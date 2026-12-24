#include "core/json.h"
#include <charconv>
#include <cmath>
#include <cstdio>

namespace snl::json {
namespace {

class Parser {
 public:
  explicit Parser(std::string_view input) : s_(input) {}

  ParseResult run() {
    skip_ws();
    // Skip UTF-8 BOM if present.
    if (s_.size() >= 3 && static_cast<unsigned char>(s_[0]) == 0xEF &&
        static_cast<unsigned char>(s_[1]) == 0xBB && static_cast<unsigned char>(s_[2]) == 0xBF) {
      pos_ += 3;
      skip_ws();
    }
    Value v;
    if (!parse_value(v, 0)) return {false, {}, error_};
    skip_ws();
    if (pos_ != s_.size()) return {false, {}, "unexpected trailing characters at offset " + std::to_string(pos_)};
    return {true, std::move(v), {}};
  }

 private:
  std::string_view s_;
  std::size_t pos_ = 0;
  std::string error_;

  void fail(const std::string& msg) {
    if (error_.empty()) error_ = msg + " at offset " + std::to_string(pos_);
  }

  void skip_ws() {
    while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n')) {
      ++pos_;
    }
  }

  bool parse_value(Value& out, int depth) {
    if (depth > 64) {
      fail("JSON nesting too deep");
      return false;
    }
    skip_ws();
    if (pos_ >= s_.size()) {
      fail("unexpected end of JSON");
      return false;
    }
    const char c = s_[pos_];
    if (c == '{') return parse_object(out, depth + 1);
    if (c == '[') return parse_array(out, depth + 1);
    if (c == '"') {
      std::string str;
      if (!parse_string(str)) return false;
      out.data = std::move(str);
      return true;
    }
    if (c == 't') {
      if (s_.substr(pos_, 4) == "true") {
        pos_ += 4;
        out.data = true;
        return true;
      }
      fail("invalid literal");
      return false;
    }
    if (c == 'f') {
      if (s_.substr(pos_, 5) == "false") {
        pos_ += 5;
        out.data = false;
        return true;
      }
      fail("invalid literal");
      return false;
    }
    if (c == 'n') {
      if (s_.substr(pos_, 4) == "null") {
        pos_ += 4;
        out.data = nullptr;
        return true;
      }
      fail("invalid literal");
      return false;
    }
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number(out);
    fail(std::string("unexpected character '") + c + "'");
    return false;
  }

  bool parse_hex4(unsigned& val) {
    if (pos_ + 4 > s_.size()) {
      fail("truncated unicode escape");
      return false;
    }
    val = 0;
    for (int i = 0; i < 4; ++i) {
      const char ch = s_[pos_++];
      val <<= 4;
      if (ch >= '0' && ch <= '9') val |= static_cast<unsigned>(ch - '0');
      else if (ch >= 'a' && ch <= 'f') val |= static_cast<unsigned>(10 + ch - 'a');
      else if (ch >= 'A' && ch <= 'F') val |= static_cast<unsigned>(10 + ch - 'A');
      else {
        fail("invalid hex digit");
        return false;
      }
    }
    return true;
  }

  static void append_utf8(std::string& out, unsigned cp) {
    if (cp <= 0x7F) {
      out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
  }

  bool parse_string(std::string& out) {
    if (pos_ >= s_.size() || s_[pos_] != '"') {
      fail("expected '\"'");
      return false;
    }
    ++pos_;
    out.clear();
    while (pos_ < s_.size()) {
      const char c = s_[pos_++];
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) {
        fail("control character in string");
        return false;
      }
      if (c == '\\') {
        if (pos_ >= s_.size()) {
          fail("unterminated escape");
          return false;
        }
        const char e = s_[pos_++];
        switch (e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            unsigned cp = 0;
            if (!parse_hex4(cp)) return false;
            if (cp >= 0xD800 && cp <= 0xDBFF) {
              if (pos_ + 2 <= s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                pos_ += 2;
                unsigned low = 0;
                if (!parse_hex4(low)) return false;
                if (low >= 0xDC00 && low <= 0xDFFF) {
                  cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                }
              }
            }
            append_utf8(out, cp);
            break;
          }
          default:
            fail("unknown escape sequence");
            return false;
        }
      } else {
        out.push_back(c);
      }
    }
    fail("unterminated string");
    return false;
  }

  bool parse_number(Value& out) {
    const std::size_t start = pos_;
    if (s_[pos_] == '-') ++pos_;
    if (pos_ >= s_.size()) {
      fail("invalid number");
      return false;
    }
    if (s_[pos_] == '0') {
      ++pos_;
    } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
    } else {
      fail("invalid number");
      return false;
    }
    if (pos_ < s_.size() && s_[pos_] == '.') {
      ++pos_;
      if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
        fail("invalid fraction");
        return false;
      }
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
    }
    if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
      if (pos_ >= s_.size() || s_[pos_] < '0' || s_[pos_] > '9') {
        fail("invalid exponent");
        return false;
      }
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
    }
    double v = 0.0;
    const auto res = std::from_chars(s_.data() + start, s_.data() + pos_, v);
    if (res.ec != std::errc{}) {
      fail("number out of range");
      return false;
    }
    out.data = v;
    return true;
  }

  bool parse_array(Value& out, int depth) {
    ++pos_;  // '['
    Array arr;
    skip_ws();
    if (pos_ < s_.size() && s_[pos_] == ']') {
      ++pos_;
      out.data = std::move(arr);
      return true;
    }
    for (;;) {
      Value item;
      if (!parse_value(item, depth)) return false;
      arr.push_back(std::move(item));
      skip_ws();
      if (pos_ >= s_.size()) {
        fail("unterminated array");
        return false;
      }
      if (s_[pos_] == ']') {
        ++pos_;
        out.data = std::move(arr);
        return true;
      }
      if (s_[pos_] != ',') {
        fail("expected ',' or ']'");
        return false;
      }
      ++pos_;
    }
  }

  bool parse_object(Value& out, int depth) {
    ++pos_;  // '{'
    Object obj;
    skip_ws();
    if (pos_ < s_.size() && s_[pos_] == '}') {
      ++pos_;
      out.data = std::move(obj);
      return true;
    }
    for (;;) {
      skip_ws();
      std::string key;
      if (!parse_string(key)) return false;
      skip_ws();
      if (pos_ >= s_.size() || s_[pos_] != ':') {
        fail("expected ':'");
        return false;
      }
      ++pos_;
      Value val;
      if (!parse_value(val, depth)) return false;
      obj[std::move(key)] = std::move(val);
      skip_ws();
      if (pos_ >= s_.size()) {
        fail("unterminated object");
        return false;
      }
      if (s_[pos_] == '}') {
        ++pos_;
        out.data = std::move(obj);
        return true;
      }
      if (s_[pos_] != ',') {
        fail("expected ',' or '}'");
        return false;
      }
      ++pos_;
    }
  }
};

void escape_string(std::string& out, std::string_view s) {
  out.push_back('"');
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  out.push_back('"');
}

void write_value(std::string& out, const Value& v, int indent, int level) {
  if (v.is_null()) {
    out += "null";
  } else if (v.is_bool()) {
    out += v.as_bool() ? "true" : "false";
  } else if (v.is_number()) {
    double d = v.as_number();
    if (!std::isfinite(d)) {
      out += "null";
    } else if (std::floor(d) == d && std::abs(d) < 9e15) {
      out += std::to_string(static_cast<std::int64_t>(d));
    } else {
      char buf[64];
      std::snprintf(buf, sizeof(buf), "%.17g", d);
      out += buf;
    }
  } else if (v.is_string()) {
    escape_string(out, v.as_string());
  } else if (v.is_array()) {
    const auto& arr = v.as_array();
    if (arr.empty()) {
      out += "[]";
      return;
    }
    out += "[\n";
    for (std::size_t i = 0; i < arr.size(); ++i) {
      out.append(static_cast<std::size_t>((level + 1) * indent), ' ');
      write_value(out, arr[i], indent, level + 1);
      if (i + 1 < arr.size()) out.push_back(',');
      out.push_back('\n');
    }
    out.append(static_cast<std::size_t>(level * indent), ' ');
    out.push_back(']');
  } else if (v.is_object()) {
    const auto& obj = v.as_object();
    if (obj.empty()) {
      out += "{}";
      return;
    }
    out += "{\n";
    std::size_t i = 0;
    for (const auto& [k, val] : obj) {
      out.append(static_cast<std::size_t>((level + 1) * indent), ' ');
      escape_string(out, k);
      out += ": ";
      write_value(out, val, indent, level + 1);
      if (++i < obj.size()) out.push_back(',');
      out.push_back('\n');
    }
    out.append(static_cast<std::size_t>(level * indent), ' ');
    out.push_back('}');
  }
}

}  // namespace

ParseResult parse(std::string_view input) {
  return Parser(input).run();
}

std::string dump(const Value& value, int indent) {
  std::string out;
  write_value(out, value, indent, 0);
  out.push_back('\n');
  return out;
}

}  // namespace snl::json
