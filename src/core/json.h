#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace snl::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::map<std::string, Value>;

struct Value {
  std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data = nullptr;

  bool is_null() const { return std::holds_alternative<std::nullptr_t>(data); }
  bool is_bool() const { return std::holds_alternative<bool>(data); }
  bool is_number() const { return std::holds_alternative<double>(data); }
  bool is_string() const { return std::holds_alternative<std::string>(data); }
  bool is_array() const { return std::holds_alternative<Array>(data); }
  bool is_object() const { return std::holds_alternative<Object>(data); }

  bool as_bool(bool def = false) const { return is_bool() ? std::get<bool>(data) : def; }
  double as_number(double def = 0.0) const { return is_number() ? std::get<double>(data) : def; }
  std::int64_t as_int(std::int64_t def = 0) const { return is_number() ? static_cast<std::int64_t>(std::get<double>(data)) : def; }
  const std::string& as_string() const { return std::get<std::string>(data); }
  const Array& as_array() const { return std::get<Array>(data); }
  const Object& as_object() const { return std::get<Object>(data); }

  const Value* get(const std::string& key) const {
    if (!is_object()) return nullptr;
    const auto& obj = std::get<Object>(data);
    auto it = obj.find(key);
    return it == obj.end() ? nullptr : &it->second;
  }
};

struct ParseResult {
  bool ok = false;
  Value value;
  std::string error;
};

ParseResult parse(std::string_view input);
std::string dump(const Value& value, int indent = 2);

}  // namespace snl::json
