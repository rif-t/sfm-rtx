#include "core/cmdline.h"
#include "core/config.h"
#include "core/fs_util.h"
#include "core/logger.h"
#include "loader/hook.h"
#include "loader/runtime.h"
#include "proxy/handover.h"
#include <windows.h>
#include <filesystem>
#include <string>

namespace {

HMODULE g_self = nullptr;
bool g_route_started = false;
snl::hook::LauncherMainFn g_orig_launcher_main = nullptr;
snl::runtime::RuntimeActivation g_activation;
NativeLoaderHandover g_handover{};
std::filesystem::path g_bin_dir;
std::filesystem::path g_game_root;

void write_status_env(const char* status) {
  SetEnvironmentVariableA("SFM_NATIVE_LOADER_STATUS", status);
}

int __cdecl launcher_main_hook(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                               LPSTR lpCmdLine, int nCmdShow) {
  // Runs outside the loader lock, before engine.dll / materialsystem.dll / shaderapidx9.dll load.
  const std::wstring wcmd = GetCommandLineW() ? GetCommandLineW() : L"";
  const auto cfg_path = g_game_root / L"native-loader" / L"config.json";
  auto cfg_res = snl::config::load_from_file(cfg_path);

  const std::string log_rel = cfg_res.ok ? cfg_res.config.log_file : "native-loader/sfm-loader.log";
  const std::filesystem::path log_path =
      std::filesystem::path(snl::fs_util::utf8_to_wide(log_rel)).is_absolute()
          ? std::filesystem::path(snl::fs_util::utf8_to_wide(log_rel))
          : (g_game_root / snl::fs_util::utf8_to_wide(log_rel));

  snl::log::init(log_path);
  snl::log::info("==== sfm-native-loader v0.1.0 (x86) ====");
  snl::log::info("game_root=" + snl::fs_util::wide_to_utf8(g_game_root.wstring()));
  snl::log::info("bin_dir=" + snl::fs_util::wide_to_utf8(g_bin_dir.wstring()));
  snl::log::info("wsock32 exports resolved=" + std::to_string(g_handover.exports_resolved) + "/" +
                 std::to_string(g_handover.exports_total) +
                 " sys_err=" + std::to_string(g_handover.system_load_error));

  if (!cfg_res.ok) {
    snl::log::error("config error: " + cfg_res.error);
    write_status_env("config_error");
  } else {
    auto cfg = cfg_res.config;
    // Command-line overrides matching SheepyLord/Gmod-Workshop-RTX-Remix conventions.
    if (snl::cmdline::has_flag(wcmd, L"-nortx")) {
      snl::log::info("command-line flag -nortx detected; disabling RTX for this session");
      cfg.rtx_enabled = false;
    } else if (snl::cmdline::has_flag(wcmd, L"-rtx")) {
      snl::log::info("command-line flag -rtx detected; forcing RTX on for this session");
      cfg.rtx_enabled = true;
    }
    if (auto ov = snl::cmdline::get_option_value(wcmd, L"-sfmbackend")) {
      bool valid = false;
      auto b = snl::config::parse_backend(*ov, &valid);
      if (valid) {
        cfg.backend = b;
        snl::log::info("command-line override -sfmbackend=" + *ov);
      } else {
        snl::log::warn("ignoring unknown -sfmbackend value: " + *ov);
      }
    }

    std::string err;
    if (g_activation.apply(g_game_root, g_bin_dir, cfg, &err)) {
      write_status_env(g_activation.runtime_module() ? "active" : "passthrough");
    } else {
      write_status_env("rolled_back");
    }
  }

  if (g_orig_launcher_main) {
    return g_orig_launcher_main(hInstance, hPrevInstance, lpCmdLine, nCmdShow);
  }
  return 0;
}

bool is_sfm_host() noexcept {
  wchar_t exe[32768]{};
  const DWORD n = GetModuleFileNameW(nullptr, exe, 32768);
  if (n == 0 || n >= 32768) return false;
  const std::wstring_view path(exe, n);
  const auto ends_with_ci = [&](std::wstring_view suffix) {
    if (path.size() < suffix.size()) return false;
    const auto tail = path.substr(path.size() - suffix.size());
    return CompareStringOrdinal(tail.data(), static_cast<int>(tail.size()),
                                suffix.data(), static_cast<int>(suffix.size()), TRUE) == CSTR_EQUAL;
  };
  return ends_with_ci(L"\\sfm.exe") || ends_with_ci(L"/sfm.exe") ||
         ends_with_ci(L"\\sfm_test_host.exe") || ends_with_ci(L"/sfm_test_host.exe");
}

}  // namespace

extern "C" BOOL WINAPI NativeLoaderLauncherRoute(const NativeLoaderHandover* handover) {
  if (g_route_started) return TRUE;
  if (!is_sfm_host()) return FALSE;

  const std::wstring_view wcmd = GetCommandLineW() ? GetCommandLineW() : L"";
  if (snl::cmdline::has_flag(wcmd, L"-nonativeloader") || snl::cmdline::loader_disabled_by_env()) {
    write_status_env("disabled");
    return FALSE;
  }

  if (handover && handover->size >= sizeof(NativeLoaderHandover)) {
    g_handover = *handover;
  }

  wchar_t self_path[32768]{};
  const DWORD n = GetModuleFileNameW(g_self, self_path, 32768);
  if (n == 0 || n >= 32768) return FALSE;
  g_bin_dir = std::filesystem::path(self_path).parent_path();
  g_game_root = snl::fs_util::game_root_from_bin(g_bin_dir);

  HMODULE launcher = GetModuleHandleW(L"launcher.dll");
  if (!launcher) {
    return FALSE;
  }

  if (!snl::hook::install_launcher_main_eat_hook(launcher, &launcher_main_hook, &g_orig_launcher_main)) {
    write_status_env("hook_failed");
    return FALSE;
  }

  // Pin ourselves so wsock32.dll cannot unload us before LauncherMain fires.
  HMODULE pinned = nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                     reinterpret_cast<LPCWSTR>(&NativeLoaderLauncherRoute), &pinned);
  g_route_started = true;
  return TRUE;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) noexcept {
  (void)reserved;
  if (reason == DLL_PROCESS_ATTACH) {
    g_self = instance;
    DisableThreadLibraryCalls(instance);
  }
  return TRUE;
}
