#include "core/fs_util.h"
#include <windows.h>
#include <fstream>
#include <vector>

namespace snl::fs_util {

std::wstring utf8_to_wide(std::string_view text) {
  if (text.empty()) return {};
  const int count = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  if (count <= 0) return {};
  std::wstring out(static_cast<std::size_t>(count), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), count);
  return out;
}

std::string wide_to_utf8(std::wstring_view text) {
  if (text.empty()) return {};
  const int count = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
  if (count <= 0) return {};
  std::string out(static_cast<std::size_t>(count), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), count, nullptr, nullptr);
  return out;
}

std::filesystem::path game_root_from_bin(const std::filesystem::path& bin_dir) {
  auto p = bin_dir.lexically_normal();
  if (!p.has_filename() && p.has_parent_path()) p = p.parent_path();
  return p.parent_path();
}

std::filesystem::path system_dir_x86() {
  wchar_t buf[32768]{};
  UINT n = GetSystemWow64DirectoryW(buf, 32768);
  if (n == 0 || n >= 32768) n = GetSystemDirectoryW(buf, 32768);
  if (n == 0 || n >= 32768) return {};
  return std::filesystem::path(buf);
}

bool same_path_ci(const std::filesystem::path& a, const std::filesystem::path& b) {
  const auto left = a.lexically_normal().make_preferred();
  const auto right = b.lexically_normal().make_preferred();
  return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool is_reparse_point(const std::filesystem::path& path) {
  const DWORD attrs = GetFileAttributesW(path.c_str());
  if (attrs == INVALID_FILE_ATTRIBUTES) return false;
  return (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

bool is_safe_relative(std::string_view rel) {
  if (rel.empty()) return false;
  if (rel[0] == '/' || rel[0] == '\\') return false;
  if (rel.size() >= 2 && rel[1] == ':') return false;
  std::size_t i = 0;
  while (i < rel.size()) {
    std::size_t j = rel.find_first_of("/\\", i);
    const std::string_view seg = (j == std::string_view::npos) ? rel.substr(i) : rel.substr(i, j - i);
    if (seg == "..") return false;
    if (j == std::string_view::npos) break;
    i = j + 1;
  }
  return true;
}

std::optional<std::string> read_text_file(const std::filesystem::path& path, std::uint64_t max_bytes) {
  auto sz = fs_util::file_size(path);
  if (!sz.has_value() || *sz > max_bytes) return std::nullopt;
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::string out(static_cast<std::size_t>(*sz), '\0');
  if (*sz > 0) in.read(out.data(), static_cast<std::streamsize>(*sz));
  if (!in && !in.eof()) return std::nullopt;
  return out;
}

bool write_text_file_atomic(const std::filesystem::path& path, std::string_view content, std::string* error) {
  std::error_code ec;
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
      if (error) *error = "cannot create directory: " + ec.message();
      return false;
    }
  }
  const auto tmp = path.wstring() + L".tmp." + std::to_wstring(GetCurrentProcessId());
  HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    if (error) *error = "cannot create temp file, winerr=" + std::to_string(GetLastError());
    return false;
  }
  DWORD written = 0;
  const BOOL ok = content.empty() ||
                  WriteFile(h, content.data(), static_cast<DWORD>(content.size()), &written, nullptr);
  FlushFileBuffers(h);
  CloseHandle(h);
  if (!ok || written != content.size()) {
    DeleteFileW(tmp.c_str());
    if (error) *error = "write failed";
    return false;
  }
  if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    const DWORD err = GetLastError();
    DeleteFileW(tmp.c_str());
    if (error) *error = "atomic replace failed, winerr=" + std::to_string(err);
    return false;
  }
  return true;
}

std::optional<std::uint64_t> file_size(const std::filesystem::path& path) {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return std::nullopt;
  if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return std::nullopt;
  ULARGE_INTEGER sz{};
  sz.LowPart = data.nFileSizeLow;
  sz.HighPart = data.nFileSizeHigh;
  return sz.QuadPart;
}

}  // namespace snl::fs_util
