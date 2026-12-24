#pragma once
#include <filesystem>
#include <string_view>

namespace snl::log {

void init(const std::filesystem::path& path);
void write(std::string_view level, std::string_view message);
void info(std::string_view message);
void warn(std::string_view message);
void error(std::string_view message);

}  // namespace snl::log
