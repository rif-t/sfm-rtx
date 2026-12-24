#include <windows.h>
#include <cstdio>

using LauncherMainFn = int(__cdecl*)(HINSTANCE, HINSTANCE, LPSTR, int);

// Mirrors SFM's game\sfm.exe: loads game\bin\launcher.dll, looks up LauncherMain, calls it.
int wmain(int, wchar_t**) {
  wchar_t exe[MAX_PATH]{};
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  wchar_t* slash = wcsrchr(exe, L'\\');
  if (slash) *slash = L'\0';
  wchar_t bin[MAX_PATH]{};
  swprintf_s(bin, L"%s\\bin", exe);
  wchar_t launcher_path[MAX_PATH]{};
  swprintf_s(launcher_path, L"%s\\launcher.dll", bin);

  // Late bare-name loads (d3d9.dll) must find game\\bin before System32.
  if (!SetDllDirectoryW(bin)) {
    std::printf("FAIL: SetDllDirectory err=%lu\n", GetLastError());
    return 12;
  }

  HMODULE launcher = LoadLibraryExW(launcher_path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!launcher) {
    std::printf("FAIL: LoadLibrary(launcher.dll) err=%lu\n", GetLastError());
    return 10;
  }
  auto entry = reinterpret_cast<LauncherMainFn>(GetProcAddress(launcher, "LauncherMain"));
  if (!entry) {
    std::printf("FAIL: GetProcAddress(LauncherMain) err=%lu\n", GetLastError());
    return 11;
  }
  return entry(GetModuleHandleW(nullptr), nullptr, const_cast<char*>(""), SW_SHOW);
}
