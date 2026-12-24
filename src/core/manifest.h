#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace snl::manifest {

struct FileEntry {
  std::string path;   // relative to package root
  std::uint64_t size = 0;
  std::string sha256; // lowercase hex
};

struct Manifest {
  int schema = 1;
  std::string id;
  std::string version;
  std::string arch = "x86";
  std::string backend = "d3d9-preload";
  std::string entry_dll = "d3d9.dll";
  std::string runtime_subdir = "runtime";
  std::string dxvk_config;
  std::string rtx_config;
  std::vector<std::string> preload_dlls;
  std::vector<FileEntry> files;
};

struct LoadResult {
  bool ok = false;
  Manifest manifest;
  std::string error;
};

struct VerifyResult {
  bool ok = false;
  std::size_t checked = 0;
  std::string error;
};

LoadResult load_from_file(const std::filesystem::path& path);
VerifyResult verify_package(const std::filesystem::path& package_dir, const Manifest& m, bool check_hashes = true);
bool write_manifest(const std::filesystem::path& path, const Manifest& m, std::string* error = nullptr);

}  // namespace snl::manifest
