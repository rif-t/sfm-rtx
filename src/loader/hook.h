#pragma once
#include <windows.h>

namespace snl::hook {

using LauncherMainFn = int(__cdecl*)(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                                     LPSTR lpCmdLine, int nCmdShow);

// Replaces launcher.dll's Export Address Table entry for LauncherMain.
// Safe to call inside DllMain (under loader lock): only reads/patches 4 bytes
// in launcher.dll's export table and stores the original pointer.
bool install_launcher_main_eat_hook(HMODULE launcher, LauncherMainFn replacement,
                                    LauncherMainFn* out_original) noexcept;

// Optional: redirects LoadLibraryA/W/ExA/ExW calls targeting a bare/full path ending
// in `target_filename` (e.g. L"shaderapidx9.dll") to an already-preloaded HMODULE.
void register_module_redirect(const wchar_t* target_filename, HMODULE preloaded) noexcept;
void clear_module_redirects() noexcept;
bool install_iat_loadlib_hook(HMODULE target_module) noexcept;

}  // namespace snl::hook
