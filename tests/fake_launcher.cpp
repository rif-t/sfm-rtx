#include <windows.h>
#include <winsock.h>
#include <cstdio>
#include <initializer_list>
#include <string>

using TagFn = const char*(__cdecl*)();

// Mirrors SFM's launcher.dll: statically imports wsock32.dll (calling htonl/WSAGetLastError)
// and exports LauncherMain.
extern "C" int __cdecl LauncherMain(HINSTANCE, HINSTANCE, LPSTR, int) {
  // Verify wsock32.dll forwarding actually calls real SysWOW64\wsock32.dll.
  const u_long net = htonl(0x12345678u);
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

  // Also test shaderapidx9.dll lookup (both bare name and full path).
  wchar_t self[MAX_PATH]{};
  GetModuleFileNameW(GetModuleHandleW(L"launcher.dll"), self, MAX_PATH);
  std::wstring full(self);
  const auto slash = full.find_last_of(L"\\/");
  const std::wstring sfull = full.substr(0, slash + 1) + L"shaderapidx9.dll";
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
