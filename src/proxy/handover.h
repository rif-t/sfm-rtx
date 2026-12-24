#pragma once
#include <windows.h>

// Mirrors SheepyLord/Gmod-Workshop-RTX-Remix loader/proxy/handover.h (ADR 0324).
// wsock32.dll holds none of the loader: when Windows loads it into sfm.exe via
// launcher.dll's static WSOCK32.dll import, it hands off to sfm_native_loader.dll
// in the same folder through NativeLoaderLauncherRoute.
struct NativeLoaderHandover {
  DWORD size;                 // sizeof(NativeLoaderHandover) as the forwarder was built
  const wchar_t* forwarder;   // full path: <sfm>\game\bin\wsock32.dll
  DWORD exports_resolved;     // exports resolved from SysWOW64\wsock32.dll
  DWORD exports_total;        // total exports forwarded
  DWORD system_load_error;    // GetLastError() loading SysWOW64\wsock32.dll, 0 on success
};

// Returns TRUE when sfm_native_loader.dll accepted responsibility for the process
// (and pinned itself). Returns FALSE when the host is not sfm.exe or an off switch
// disabled the loader, so wsock32.dll may free it.
using NativeLoaderLauncherRouteFn = BOOL(WINAPI*)(const NativeLoaderHandover* handover);
inline constexpr char kNativeLoaderLauncherRoute[] = "NativeLoaderLauncherRoute";
