#include "loader/hook.h"
#include <cstdint>
#include <cstring>

namespace snl::hook {
namespace {

struct RedirectEntry {
  wchar_t filename[128]{};
  HMODULE module = nullptr;
};

constexpr int kMaxRedirects = 4;
RedirectEntry g_redirects[kMaxRedirects]{};

using LoadLibraryAFn = HMODULE(WINAPI*)(LPCSTR);
using LoadLibraryWFn = HMODULE(WINAPI*)(LPCWSTR);
using LoadLibraryExAFn = HMODULE(WINAPI*)(LPCSTR, HANDLE, DWORD);
using LoadLibraryExWFn = HMODULE(WINAPI*)(LPCWSTR, HANDLE, DWORD);

bool match_filename_w(const wchar_t* path, const wchar_t* target) noexcept {
  if (!path || !target) return false;
  std::size_t plen = 0;
  while (path[plen]) ++plen;
  const wchar_t* base = path + plen;
  while (base > path && base[-1] != L'\\' && base[-1] != L'/') --base;
  return CompareStringOrdinal(base, -1, target, -1, TRUE) == CSTR_EQUAL;
}

HMODULE lookup_redirect_w(const wchar_t* path) noexcept {
  if (!path) return nullptr;
  for (const auto& e : g_redirects) {
    if (e.module && match_filename_w(path, e.filename)) return e.module;
  }
  return nullptr;
}

HMODULE lookup_redirect_a(const char* path) noexcept {
  if (!path) return nullptr;
  wchar_t wbuf[512]{};
  const int n = MultiByteToWideChar(CP_ACP, 0, path, -1, wbuf, 512);
  if (n <= 0) return nullptr;
  return lookup_redirect_w(wbuf);
}

HMODULE WINAPI hook_LoadLibraryA(LPCSTR lpLibFileName) {
  if (HMODULE m = lookup_redirect_a(lpLibFileName)) return m;
  return LoadLibraryA(lpLibFileName);
}

HMODULE WINAPI hook_LoadLibraryW(LPCWSTR lpLibFileName) {
  if (HMODULE m = lookup_redirect_w(lpLibFileName)) return m;
  return LoadLibraryW(lpLibFileName);
}

HMODULE WINAPI hook_LoadLibraryExA(LPCSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
  if (HMODULE m = lookup_redirect_a(lpLibFileName)) return m;
  return LoadLibraryExA(lpLibFileName, hFile, dwFlags);
}

HMODULE WINAPI hook_LoadLibraryExW(LPCWSTR lpLibFileName, HANDLE hFile, DWORD dwFlags) {
  if (HMODULE m = lookup_redirect_w(lpLibFileName)) return m;
  return LoadLibraryExW(lpLibFileName, hFile, dwFlags);
}

bool patch_iat_entry(HMODULE mod, const char* dll_name, const char* func_name, void* replacement) noexcept {
  if (!mod) return false;
  auto* base = reinterpret_cast<std::uint8_t*>(mod);
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
  const auto& imp_dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!imp_dir.VirtualAddress || !imp_dir.Size) return false;

  auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + imp_dir.VirtualAddress);
  bool patched = false;
  for (; desc->Name; ++desc) {
    const char* name = reinterpret_cast<const char*>(base + desc->Name);
    if (_stricmp(name, dll_name) != 0) continue;
    auto* orig_thunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(
        base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
    auto* iat_thunk = reinterpret_cast<IMAGE_THUNK_DATA32*>(base + desc->FirstThunk);
    for (; orig_thunk->u1.AddressOfData; ++orig_thunk, ++iat_thunk) {
      if (IMAGE_SNAP_BY_ORDINAL32(orig_thunk->u1.Ordinal)) continue;
      auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + orig_thunk->u1.AddressOfData);
      if (std::strcmp(reinterpret_cast<const char*>(ibn->Name), func_name) != 0) continue;
      DWORD old_prot = 0;
      if (VirtualProtect(&iat_thunk->u1.Function, sizeof(DWORD), PAGE_READWRITE, &old_prot)) {
        iat_thunk->u1.Function = static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(replacement));
        VirtualProtect(&iat_thunk->u1.Function, sizeof(DWORD), old_prot, &old_prot);
        patched = true;
      }
    }
  }
  return patched;
}

}  // namespace

bool install_launcher_main_eat_hook(HMODULE launcher, LauncherMainFn replacement,
                                    LauncherMainFn* out_original) noexcept {
  if (!launcher || !replacement || !out_original) return false;
  auto* base = reinterpret_cast<std::uint8_t*>(launcher);
  auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  auto* nt = reinterpret_cast<IMAGE_NT_HEADERS32*>(base + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) return false;

  const auto& exp_dir_entry = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
  if (!exp_dir_entry.VirtualAddress || !exp_dir_entry.Size) return false;

  auto* exp = reinterpret_cast<IMAGE_EXPORT_DIRECTORY*>(base + exp_dir_entry.VirtualAddress);
  auto* names = reinterpret_cast<DWORD*>(base + exp->AddressOfNames);
  auto* ordinals = reinterpret_cast<WORD*>(base + exp->AddressOfNameOrdinals);
  auto* funcs = reinterpret_cast<DWORD*>(base + exp->AddressOfFunctions);

  for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
    const char* name = reinterpret_cast<const char*>(base + names[i]);
    if (std::strcmp(name, "LauncherMain") != 0) continue;
    const WORD ord = ordinals[i];
    if (ord >= exp->NumberOfFunctions) return false;
    const DWORD orig_rva = funcs[ord];
    if (orig_rva >= exp_dir_entry.VirtualAddress &&
        orig_rva < exp_dir_entry.VirtualAddress + exp_dir_entry.Size) {
      return false;  // unexpected forwarder
    }
    const DWORD new_rva = static_cast<DWORD>(
        reinterpret_cast<std::uintptr_t>(replacement) - reinterpret_cast<std::uintptr_t>(base));
    // Ensure GetProcAddress won't misinterpret new_rva as an export forwarder string.
    if (new_rva >= exp_dir_entry.VirtualAddress &&
        new_rva < exp_dir_entry.VirtualAddress + exp_dir_entry.Size) {
      return false;
    }

    DWORD old_prot = 0;
    if (!VirtualProtect(&funcs[ord], sizeof(DWORD), PAGE_READWRITE, &old_prot)) return false;
    *out_original = reinterpret_cast<LauncherMainFn>(base + orig_rva);
    funcs[ord] = new_rva;
    DWORD unused = 0;
    VirtualProtect(&funcs[ord], sizeof(DWORD), old_prot, &unused);
    FlushInstructionCache(GetCurrentProcess(), &funcs[ord], sizeof(DWORD));
    return true;
  }
  return false;
}

void register_module_redirect(const wchar_t* target_filename, HMODULE preloaded) noexcept {
  if (!target_filename || !preloaded) return;
  for (auto& e : g_redirects) {
    if (!e.module) {
      wcsncpy_s(e.filename, target_filename, _TRUNCATE);
      e.module = preloaded;
      return;
    }
  }
}

void clear_module_redirects() noexcept {
  for (auto& e : g_redirects) {
    e.filename[0] = L'\0';
    e.module = nullptr;
  }
}

bool install_iat_loadlib_hook(HMODULE target_module) noexcept {
  if (!target_module) return false;
  bool any = false;
  any |= patch_iat_entry(target_module, "KERNEL32.dll", "LoadLibraryA", reinterpret_cast<void*>(&hook_LoadLibraryA));
  any |= patch_iat_entry(target_module, "KERNEL32.dll", "LoadLibraryW", reinterpret_cast<void*>(&hook_LoadLibraryW));
  any |= patch_iat_entry(target_module, "KERNEL32.dll", "LoadLibraryExA", reinterpret_cast<void*>(&hook_LoadLibraryExA));
  any |= patch_iat_entry(target_module, "KERNEL32.dll", "LoadLibraryExW", reinterpret_cast<void*>(&hook_LoadLibraryExW));
  return any;
}

}  // namespace snl::hook
