#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace snl::sha256 {

std::string hex(const std::uint8_t digest[32]);
std::optional<std::string> hash_bytes(const void* data, std::size_t size);
std::optional<std::string> hash_file(const std::filesystem::path& path);

}  // namespace snl::sha256
