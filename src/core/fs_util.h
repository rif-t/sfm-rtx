#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snl::fs_util {

std::wstring utf8_to_wide(std::string_view text);
std::string wide_to_utf8(std::wstring_view text);

std::filesystem::path game_root_from_bin(const std::filesystem::path& bin_dir);
std::filesystem::path system_dir_x86();

bool same_path_ci(const std::filesystem::path& a, const std::filesystem::path& b);
bool is_reparse_point(const std::filesystem::path& path);
bool is_safe_relative(std::string_view rel);

std::optional<std::string> read_text_file(const std::filesystem::path& path, std::uint64_t max_bytes = 4 * 1024 * 1024);
bool write_text_file_atomic(const std::filesystem::path& path, std::string_view content, std::string* error = nullptr);
std::optional<std::uint64_t> file_size(const std::filesystem::path& path);

}  // namespace snl::fs_util
