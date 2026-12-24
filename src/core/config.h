#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace snl::config {

enum class Backend {
  D3d9Preload,      // Preload RTX Remix / NvRemixBridge / DXVK d3d9.dll from runtime folder (ADR 0004)
  ShaderApiPreload, // Preload SourcePT / OpenRemix x86 shaderapidx9.dll without clobbering game\bin
};

struct Config {
  int schema = 1;
  bool enabled = true;
  bool rtx_enabled = true;
  bool from_file = false;
  Backend backend = Backend::D3d9Preload;
  std::string active_package;            // e.g. "remix/1.0.0" relative to native-loader/packages/
  std::string runtime_dir;               // optional override relative to game root or absolute
  std::string runtime_dll = "d3d9.dll";  // "d3d9.dll" or "shaderapidx9.dll"
  bool preload_system_vulkan = true;     // ADR 0004: bind SysWOW64\vulkan-1.dll before runtime
  std::vector<std::string> preload_dlls; // ADR 0030: late bare-name DLLs in runtime folder
  std::string dxvk_config;               // optional lower-layer DXVK_CONFIG_FILE
  std::string rtx_config;                // optional lower-layer DXVK_RTX_CONFIG_FILE
  std::map<std::string, std::string> extra_env;
  std::vector<std::string> extra_args;
  bool borderless_window = false;        // ADR 0018: hint borderless mode for RTX sessions
  bool allow_shaderapi_redirect = true;  // hook LoadLibraryA/W for shaderapi-preload mode
  std::string log_file = "native-loader/sfm-loader.log";
};

struct LoadResult {
  bool ok = true;
  Config config;
  std::string error;
};

std::string backend_name(Backend b);
Backend parse_backend(const std::string& name, bool* valid = nullptr);
LoadResult load_from_file(const std::filesystem::path& path);
bool save_to_file(const std::filesystem::path& path, const Config& cfg, std::string* error = nullptr);

}  // namespace snl::config
