#include "loader/runtime.h"
#include "core/fs_util.h"
#include "core/logger.h"
#include "core/manifest.h"
#include "loader/hook.h"
#include <algorithm>
#include <chrono>

namespace snl::runtime {
namespace {

std::filesystem::path resolve_path(const std::filesystem::path& base, const std::string& raw) {
  std::filesystem::path p = fs_util::utf8_to_wide(raw);
  if (p.is_absolute()) return p.lexically_normal();
  return (base / p).lexically_normal();
}

}  // namespace

RuntimeActivation::~RuntimeActivation() {
  if (touched_ && !committed_) {
    rollback();
  }
}

bool RuntimeActivation::set_env(const std::wstring& name, const std::wstring& value) {
  SavedEnv saved;
  saved.name = name;
  const DWORD needed = GetEnvironmentVariableW(name.c_str(), nullptr, 0);
  if (needed > 0) {
    std::wstring prev(needed, L'\0');
    const DWORD got = GetEnvironmentVariableW(name.c_str(), prev.data(), needed);
    if (got > 0 && got < needed) {
      prev.resize(got);
      saved.previous = std::move(prev);
    }
  }
  if (!SetEnvironmentVariableW(name.c_str(), value.c_str())) return false;
  saved_env_.push_back(std::move(saved));
  touched_ = true;
  return true;
}

bool RuntimeActivation::preload_dll(const std::filesystem::path& path, HMODULE* out_mod, DWORD* out_err) {
  HMODULE mod = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!mod) {
    if (out_err) *out_err = GetLastError();
    return false;
  }
  if (out_mod) *out_mod = mod;
  return true;
}

bool RuntimeActivation::rollback() noexcept {
  bool ok = true;
  if (redirects_added_) {
    hook::clear_module_redirects();
    redirects_added_ = false;
  }
  for (auto it = saved_env_.rbegin(); it != saved_env_.rend(); ++it) {
    const BOOL r = it->previous.has_value()
                       ? SetEnvironmentVariableW(it->name.c_str(), it->previous->c_str())
                       : SetEnvironmentVariableW(it->name.c_str(), nullptr);
    if (!r) ok = false;
  }
  saved_env_.clear();
  if (dll_dir_cookie_) {
    if (!RemoveDllDirectory(dll_dir_cookie_)) ok = false;
    dll_dir_cookie_ = nullptr;
  }
  for (auto it = preloaded_.rbegin(); it != preloaded_.rend(); ++it) {
    if (*it) FreeLibrary(*it);
  }
  preloaded_.clear();
  if (runtime_) {
    FreeLibrary(runtime_);
    runtime_ = nullptr;
  }
  if (vulkan_) {
    FreeLibrary(vulkan_);
    vulkan_ = nullptr;
  }
  touched_ = false;
  return ok;
}

bool RuntimeActivation::apply(const std::filesystem::path& game_root,
                              const std::filesystem::path& bin_dir,
                              const config::Config& cfg,
                              std::string* out_error) {
  (void)bin_dir;
  const auto t0 = std::chrono::steady_clock::now();

  auto fail = [&](std::string reason) {
    log::error("activation failed: " + reason);
    if (touched_) {
      const bool rb = rollback();
      log::warn(std::string("activation rolled back: ") + (rb ? "ok" : "partial"));
    }
    if (out_error) *out_error = std::move(reason);
    return false;
  };

  if (!cfg.enabled) {
    log::info("loader disabled in config.json (enabled=false)");
    return true;
  }
  if (!cfg.rtx_enabled) {
    log::info("RTX disabled in config.json (rtx_enabled=false); launching stock SFM");
    return true;
  }

  // Resolve runtime folder from explicit runtime_dir or active_package under native-loader/packages/.
  std::filesystem::path runtime_dir;
  std::string entry_dll = cfg.runtime_dll;
  std::string dxvk_cfg = cfg.dxvk_config;
  std::string rtx_cfg = cfg.rtx_config;
  std::vector<std::string> preload_list = cfg.preload_dlls;
  config::Backend backend = cfg.backend;

  if (!cfg.runtime_dir.empty()) {
    runtime_dir = resolve_path(game_root, cfg.runtime_dir);
    log::info("using explicit runtime_dir: " + fs_util::wide_to_utf8(runtime_dir.wstring()));
  } else if (!cfg.active_package.empty()) {
    if (!fs_util::is_safe_relative(cfg.active_package)) {
      return fail("unsafe active_package path: " + cfg.active_package);
    }
    const auto pkg_dir = game_root / L"native-loader" / L"packages" / fs_util::utf8_to_wide(cfg.active_package);
    const auto manifest_path = pkg_dir / L"manifest.json";
    if (std::filesystem::exists(manifest_path)) {
      auto ml = manifest::load_from_file(manifest_path);
      if (!ml.ok) return fail("invalid package manifest: " + ml.error);
      auto vr = manifest::verify_package(pkg_dir, ml.manifest, false);
      if (!vr.ok) return fail("package check failed: " + vr.error);
      bool valid_b = false;
      const auto mb = config::parse_backend(ml.manifest.backend, &valid_b);
      if (valid_b) backend = mb;
      if (!ml.manifest.entry_dll.empty()) entry_dll = ml.manifest.entry_dll;
      runtime_dir = ml.manifest.runtime_subdir.empty()
                        ? pkg_dir
                        : (pkg_dir / fs_util::utf8_to_wide(ml.manifest.runtime_subdir));
      if (dxvk_cfg.empty() && !ml.manifest.dxvk_config.empty()) {
        dxvk_cfg = fs_util::wide_to_utf8((pkg_dir / fs_util::utf8_to_wide(ml.manifest.dxvk_config)).wstring());
      }
      if (rtx_cfg.empty() && !ml.manifest.rtx_config.empty()) {
        rtx_cfg = fs_util::wide_to_utf8((pkg_dir / fs_util::utf8_to_wide(ml.manifest.rtx_config)).wstring());
      }
      for (const auto& d : ml.manifest.preload_dlls) preload_list.push_back(d);
      log::info("active package verified (size/presence): " + ml.manifest.id + " " + ml.manifest.version +
                " (" + std::to_string(vr.checked) + " files)");
    } else {
      runtime_dir = pkg_dir / L"runtime";
      if (!std::filesystem::exists(runtime_dir)) runtime_dir = pkg_dir;
    }
  } else {
    log::info("no active_package or runtime_dir configured; leaving stock SFM rendering untouched");
    return true;
  }

  if (fs_util::is_reparse_point(runtime_dir)) {
    return fail("runtime_dir is a reparse point (refused)");
  }
  if (!std::filesystem::is_directory(runtime_dir)) {
    return fail("runtime_dir does not exist: " + fs_util::wide_to_utf8(runtime_dir.wstring()));
  }

  runtime_dll_path_ = (runtime_dir / fs_util::utf8_to_wide(entry_dll)).lexically_normal();
  if (!std::filesystem::is_regular_file(runtime_dll_path_)) {
    return fail("runtime DLL not found: " + fs_util::wide_to_utf8(runtime_dll_path_.wstring()));
  }

  // ADR 0004: Preload SysWOW64\vulkan-1.dll first so rogue copies in game\bin cannot shadow it.
  if (cfg.preload_system_vulkan) {
    const auto sys_vulkan = fs_util::system_dir_x86() / L"vulkan-1.dll";
    if (std::filesystem::is_regular_file(sys_vulkan)) {
      DWORD err = 0;
      if (preload_dll(sys_vulkan, &vulkan_, &err)) {
        touched_ = true;
        log::info("preloaded system vulkan-1.dll: " + fs_util::wide_to_utf8(sys_vulkan.wstring()));
      } else {
        log::warn("could not preload system vulkan-1.dll (winerr=" + std::to_string(err) + "); continuing");
      }
    }
  }

  // Register runtime folder for late bare-name LoadLibrary calls (ADR 0004 / ADR 0030).
  dll_dir_cookie_ = AddDllDirectory(runtime_dir.c_str());
  if (dll_dir_cookie_) touched_ = true;

  // Set DXVK/RTX config layer environment variables (keeping root rtx.conf as top layer).
  if (!dxvk_cfg.empty()) {
    const auto p = resolve_path(game_root, dxvk_cfg);
    if (!set_env(L"DXVK_CONFIG_FILE", p.wstring())) return fail("cannot set DXVK_CONFIG_FILE");
    log::info("DXVK_CONFIG_FILE=" + fs_util::wide_to_utf8(p.wstring()));
  }
  if (!rtx_cfg.empty()) {
    const auto p = resolve_path(game_root, rtx_cfg);
    if (!set_env(L"DXVK_RTX_CONFIG_FILE", p.wstring())) return fail("cannot set DXVK_RTX_CONFIG_FILE");
    log::info("DXVK_RTX_CONFIG_FILE=" + fs_util::wide_to_utf8(p.wstring()));
  }
  for (const auto& [k, v] : cfg.extra_env) {
    if (!set_env(fs_util::utf8_to_wide(k), fs_util::utf8_to_wide(v))) {
      return fail("cannot set extra_env " + k);
    }
    log::info("env " + k + "=" + v);
  }

  // Preload the runtime DLL (d3d9.dll for RTX Remix/DXVK, shaderapidx9.dll for SourcePT/OpenRemix).
  DWORD load_err = 0;
  if (!preload_dll(runtime_dll_path_, &runtime_, &load_err)) {
    return fail("LoadLibraryExW failed for " + fs_util::wide_to_utf8(runtime_dll_path_.wstring()) +
                " (winerr=" + std::to_string(load_err) + ")");
  }
  touched_ = true;
  log::info("preloaded runtime (" + config::backend_name(backend) + "): " +
            fs_util::wide_to_utf8(runtime_dll_path_.wstring()));

  // Preload any late bare-name helper DLLs declared by the package or config (ADR 0030).
  for (const auto& dll_name : preload_list) {
    if (!fs_util::is_safe_relative(dll_name)) {
      return fail("unsafe preload_dlls entry: " + dll_name);
    }
    const auto helper_path = runtime_dir / fs_util::utf8_to_wide(dll_name);
    HMODULE h = nullptr;
    DWORD herr = 0;
    if (!preload_dll(helper_path, &h, &herr)) {
      return fail("failed to preload helper DLL " + dll_name + " (winerr=" + std::to_string(herr) + ")");
    }
    preloaded_.push_back(h);
    log::info("preloaded helper DLL: " + dll_name);
  }

  // For SourcePT/OpenRemix shaderapi-preload mode, also register redirect hook so full-path loads
  // of shaderapidx9.dll resolve to our preloaded module instead of game\bin\shaderapidx9.dll.
  if (backend == config::Backend::ShaderApiPreload && cfg.allow_shaderapi_redirect) {
    hook::register_module_redirect(L"shaderapidx9.dll", runtime_);
    redirects_added_ = true;
    // Install IAT hook on launcher.dll (and any already-loaded engine/materialsystem).
    for (const wchar_t* mod_name : {L"launcher.dll", L"materialsystem.dll", L"engine.dll"}) {
      if (HMODULE m = GetModuleHandleW(mod_name)) {
        if (hook::install_iat_loadlib_hook(m)) {
          log::info("installed LoadLibrary redirect IAT hook in " + fs_util::wide_to_utf8(mod_name));
        }
      }
    }
  }

  commit();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  log::info("activation committed in " + std::to_string(ms) + " ms");
  return true;
}

}  // namespace snl::runtime
