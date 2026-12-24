#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace snl::cmdline {

bool has_flag(std::wstring_view cmdline, std::wstring_view flag);
std::optional<std::string> get_option_value(std::wstring_view cmdline, std::wstring_view option);
bool loader_disabled_by_env();

}  // namespace snl::cmdline
