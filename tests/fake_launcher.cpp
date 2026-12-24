#include <windows.h>
#include <cstdio>
#include <initializer_list>
#include <string>

using TagFn = const char*(__cdecl*)();
using HtonlFn = unsigned long(WINAPI*)(unsigned long);

// Mirrors SFM's launcher.dll exports LauncherMain. The test loads the local
// wsock32 proxy explicitly so it can validate forwarding without depending on
// the platform-specific Winsock import-library aliases.
extern "C" int __cdecl LauncherMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  wchar_t self[MAX_PATH]{};
  const HMODULE launcher_module = GetModuleHandleW(L"launcher.dll");
  const DWORD self_length =
      launcher_module ? GetModuleFileNameW(launcher_module, self, MAX_PATH) : 0;
  if (self_length == 0 || self_length >= MAX_PATH) {
    std::printf("FAIL: could not locate launcher.dll (err=%lu)\n", GetLastError());
    return 2;
  }

  const std::wstring full(self);
  const auto slash = full.find_last_of(L"\\/");
  if (slash == std::wstring::npos) {
    std::printf("FAIL: launcher.dll path has no directory\n");
    return 2;
  }
  const std::wstring bin_dir = full.substr(0, slash + 1);

  // Load the proxy beside launcher.dll, not the system copy.
  const std::wstring wsock32_path = bin_dir + L"wsock32.dll";
  const HMODULE wsock32 = LoadLibraryW(wsock32_path.c_str());
  if (!wsock32) {
    std::printf("FAIL: could not load local wsock32.dll (err=%lu)\n", GetLastError());
    return 2;
  }
  const auto htonl_fn = reinterpret_cast<HtonlFn>(GetProcAddress(wsock32, "htonl"));
  if (!htonl_fn) {
    std::printf("FAIL: local wsock32.dll does not export htonl (err=%lu)\n", GetLastError());
    return 2;
  }
  const unsigned long net = htonl_fn(0x12345678u);
  if (net != 0x78563412u) {
    std::printf("FAIL: wsock32 htonl returned 0x%08lX\n", net);
    return 2;
  }

  // Print loader status env var.
  char status[128]{};
  if (GetEnvironmentVariableA("SFM_NATIVE_LOADER_STATUS", status, sizeof(status)) == 0) {
    strcpy_s(status, "(unset)");
  }
  std::printf("STATUS=%s\n", status);

  // Print env vars if set.
  for (const char* k : {"DXVK_CONFIG_FILE", "DXVK_RTX_CONFIG_FILE", "TEST_EXTRA_ENV"}) {
    char val[512]{};
    if (GetEnvironmentVariableA(k, val, sizeof(val)) > 0) {
      std::printf("ENV_%s=%s\n", k, val);
    }
  }

  // Load d3d9.dll by bare name just like shaderapidx9.dll does.
  if (HMODULE d3d9 = LoadLibraryA("d3d9.dll")) {
    if (auto tag = reinterpret_cast<TagFn>(GetProcAddress(d3d9, "snl_test_tag"))) {
      std::printf("D3D9_TAG=%s\n", tag());
    }
  }

  // Also test shaderapidx9.dll lookup by full path.
  const std::wstring sfull = bin_dir + L"shaderapidx9.dll";
  if (HMODULE sa = LoadLibraryW(sfull.c_str())) {
    if (auto tag = reinterpret_cast<TagFn>(GetProcAddress(sa, "snl_test_tag"))) {
      std::printf("SHADERAPI_TAG=%s\n", tag());
    }
  }
  std::printf("LAUNCHER_MAIN_OK\n");
  return 0;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) noexcept {
  return TRUE;
}
