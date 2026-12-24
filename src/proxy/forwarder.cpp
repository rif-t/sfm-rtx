// Thin 32-bit wsock32.dll forwarding proxy for Source Filmmaker (game\bin\wsock32.dll).
//
// Adapted from SheepyLord/Gmod-Workshop-RTX-Remix loader/proxy/forwarder.cpp (ADR 0324).
// SFM's launcher.dll statically imports WSOCK32.dll (not a KnownDLL), so Windows loads
// this proxy before launcher.dll finishes initializing and before engine.dll or
// shaderapidx9.dll load. This DLL holds no loader logic: it forwards all exports to
// SysWOW64\wsock32.dll and delegates to sfm_native_loader.dll beside itself.
#include "exports.h"
#include "handover.h"
#include <windows.h>
#include <cstddef>
#include <cstdint>

extern "C" {
// thunks.asm jumps through this table: one 32-bit slot per export in kExports order.
FARPROC nl_forward_table[snl::proxy::kExportCount]{};
}

namespace {
constexpr DWORD kCapacity = 32768;
wchar_t g_self[kCapacity]{};
wchar_t g_path[kCapacity]{};
wchar_t g_exe[kCapacity]{};
HMODULE g_loader_module{};

std::size_t wlen(const wchar_t* s) noexcept {
  std::size_t n = 0;
  while (s && s[n]) ++n;
  return n;
}

bool join_path(wchar_t* dst, const wchar_t* folder, std::size_t folder_len, const wchar_t* name) noexcept {
  const std::size_t n = wlen(name);
  if (folder_len + n >= kCapacity) return false;
  for (std::size_t i = 0; i < folder_len; ++i) dst[i] = folder[i];
  for (std::size_t i = 0; i < n; ++i) dst[folder_len + i] = name[i];
  dst[folder_len + n] = L'\0';
  return true;
}

bool ends_with_ci(const wchar_t* path, const wchar_t* suffix) noexcept {
  const std::size_t plen = wlen(path);
  const std::size_t slen = wlen(suffix);
  if (plen < slen) return false;
  const wchar_t* tail = path + (plen - slen);
  return CompareStringOrdinal(tail, -1, suffix, -1, TRUE) == CSTR_EQUAL;
}

// Loads SysWOW64\wsock32.dll and fills the table. Never called from DllMain.
bool resolve_system_exports() noexcept {
  wchar_t path[MAX_PATH]{};
  const UINT sys_len = GetSystemWow64DirectoryW(path, MAX_PATH);
  UINT base_len = sys_len;
  if (base_len == 0 || base_len >= MAX_PATH) {
    base_len = GetSystemDirectoryW(path, MAX_PATH);
  }
  if (base_len == 0 || base_len >= MAX_PATH) {
    return false;
  }
  if (path[base_len - 1] != L'\\' && path[base_len - 1] != L'/') {
    if (base_len + 1 >= MAX_PATH) return false;
    path[base_len++] = L'\\';
    path[base_len] = L'\0';
  }
  if (base_len + wlen(snl::proxy::kSystemName) >= MAX_PATH ||
      !join_path(path, path, base_len, snl::proxy::kSystemName)) {
    return false;
  }
  const HMODULE system_module = LoadLibraryW(path);
  if (!system_module) {
    return false;
  }
  for (std::size_t i = 0; i < snl::proxy::kExportCount; ++i) {
    const auto& spec = snl::proxy::kExports[i];
    FARPROC proc = nullptr;
    if (spec.name) {
      proc = GetProcAddress(system_module, spec.name);
    } else {
      proc = GetProcAddress(system_module, MAKEINTRESOURCEA(spec.ordinal));
    }
    if (proc) {
      nl_forward_table[i] = proc;
    }
  }
  return true;
}

bool is_sfm_host() noexcept {
  const DWORD n = GetModuleFileNameW(nullptr, g_exe, kCapacity);
  if (n == 0 || n >= kCapacity) return false;
  // Allow sfm.exe (real SFM) or sfm_test_host.exe (our automated test harness).
  // Any other tool in game\bin (hammer.exe, hlmv.exe, vbsp.exe, etc.) stays untouched.
  return ends_with_ci(g_exe, L"\\sfm.exe") || ends_with_ci(g_exe, L"/sfm.exe") ||
         ends_with_ci(g_exe, L"\\sfm_test_host.exe") || ends_with_ci(g_exe, L"/sfm_test_host.exe");
}

void handover_to_loader(HMODULE self) noexcept {
  if (!is_sfm_host()) return;
  const DWORD self_len = GetModuleFileNameW(self, g_self, kCapacity);
  if (self_len == 0 || self_len >= kCapacity) return;
  std::size_t dir_len = self_len;
  while (dir_len > 0 && g_self[dir_len - 1] != L'\\' && g_self[dir_len - 1] != L'/') {
    --dir_len;
  }
  if (!join_path(g_path, g_self, dir_len, L"sfm_native_loader.dll")) return;

  // Load sfm_native_loader.dll from the same folder as wsock32.dll.
  HMODULE loader = LoadLibraryExW(g_path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!loader) return;

  auto route = reinterpret_cast<NativeLoaderLauncherRouteFn>(
      GetProcAddress(loader, kNativeLoaderLauncherRoute));
  if (!route) {
    FreeLibrary(loader);
    return;
  }

  NativeLoaderHandover handover{};
  handover.size = sizeof(handover);
  handover.forwarder = g_self;
  handover.exports_total = static_cast<DWORD>(snl::proxy::kExportCount);

  if (route(&handover)) {
    g_loader_module = loader;
  } else {
    FreeLibrary(loader);
  }
}
}  // namespace

// Called by a thunk whose table slot is still empty, i.e. on the first Winsock
// call, which happens outside the loader lock.
extern "C" void __cdecl nl_resolve(unsigned index) {
  const DWORD last_error = GetLastError();  // WSAGetLastError must see it unchanged
  if (!resolve_system_exports() || !nl_forward_table[index]) {
    // A stub cannot return: these exports are stdcall with differing argument
    // sizes, so a generic "return 0" would corrupt the caller's stack.
    OutputDebugStringW(L"sfm-native-loader: cannot resolve SysWOW64\\wsock32.dll export\n");
    RaiseFailFastException(nullptr, nullptr, 0);
  }
  SetLastError(last_error);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) noexcept {
  (void)reserved;
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(instance);
    handover_to_loader(instance);
  }
  return TRUE;
}
