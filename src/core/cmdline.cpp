#include "core/cmdline.h"
#include "core/fs_util.h"
#include <windows.h>
#include <vector>

namespace snl::cmdline {
namespace {
std::vector<std::wstring> tokenize(std::wstring_view cmdline) {
  std::vector<std::wstring> tokens;
  std::size_t i = 0;
  while (i < cmdline.size()) {
    while (i < cmdline.size() && (cmdline[i] == L' ' || cmdline[i] == L'\t')) ++i;
    if (i >= cmdline.size()) break;
    std::wstring tok;
    bool in_quotes = false;
    while (i < cmdline.size()) {
      const wchar_t c = cmdline[i++];
      if (c == L'"') {
        in_quotes = !in_quotes;
      } else if (!in_quotes && (c == L' ' || c == L'\t')) {
        break;
      } else {
        tok.push_back(c);
      }
    }
    tokens.push_back(std::move(tok));
  }
  return tokens;
}

bool eq_ci(std::wstring_view a, std::wstring_view b) {
  if (a.size() != b.size()) return false;
  return CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
                              b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}
}  // namespace

bool has_flag(std::wstring_view cmdline, std::wstring_view flag) {
  for (const auto& t : tokenize(cmdline)) {
    if (eq_ci(t, flag)) return true;
  }
  return false;
}

std::optional<std::string> get_option_value(std::wstring_view cmdline, std::wstring_view option) {
  const auto tokens = tokenize(cmdline);
  for (std::size_t i = 0; i + 1 < tokens.size(); ++i) {
    if (eq_ci(tokens[i], option)) {
      return fs_util::wide_to_utf8(tokens[i + 1]);
    }
  }
  return std::nullopt;
}

bool loader_disabled_by_env() {
  wchar_t buf[16]{};
  const DWORD n = GetEnvironmentVariableW(L"SFM_NATIVE_LOADER_DISABLE", buf, 16);
  return n > 0 && (buf[0] == L'1' || buf[0] == L'y' || buf[0] == L'Y' || buf[0] == L't' || buf[0] == L'T');
}

}  // namespace snl::cmdline
