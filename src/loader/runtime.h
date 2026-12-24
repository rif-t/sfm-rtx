#pragma once
#include "core/config.h"
#include <windows.h>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace snl::runtime {

// Mirrors SheepyLord/Gmod-Workshop-RTX-Remix RuntimeActivation (ADR 0004 / ADR 0009).
// Performs transactional activation at LauncherMain (outside the loader lock) and
// rolls back environment variables, DLL directories, and redirects if anything fails.
class RuntimeActivation {
 public:
  ~RuntimeActivation();
  RuntimeActivation() = default;
  RuntimeActivation(const RuntimeActivation&) = delete;
  RuntimeActivation& operator=(const RuntimeActivation&) = delete;

  bool apply(const std::filesystem::path& game_root,
             const std::filesystem::path& bin_dir,
             const config::Config& cfg,
             std::string* out_error = nullptr);
  bool rollback() noexcept;
  void commit() noexcept { committed_ = true; }
  bool committed() const noexcept { return committed_; }
  HMODULE runtime_module() const noexcept { return runtime_; }
  const std::filesystem::path& resolved_runtime_dll() const noexcept { return runtime_dll_path_; }

 private:
  struct SavedEnv {
    std::wstring name;
    std::optional<std::wstring> previous;
  };

  bool set_env(const std::wstring& name, const std::wstring& value);
  bool preload_dll(const std::filesystem::path& path, HMODULE* out_mod, DWORD* out_err);

  std::vector<SavedEnv> saved_env_;
  HMODULE vulkan_ = nullptr;
  HMODULE runtime_ = nullptr;
  std::vector<HMODULE> preloaded_;
  DLL_DIRECTORY_COOKIE dll_dir_cookie_ = nullptr;
  std::filesystem::path runtime_dll_path_;
  bool touched_ = false;
  bool committed_ = false;
  bool redirects_added_ = false;
};

}  // namespace snl::runtime
