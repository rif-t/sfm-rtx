#include <windows.h>

extern "C" __declspec(dllexport) const char* __cdecl snl_test_tag() {
  return DLL_TAG;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD, LPVOID) noexcept {
  return TRUE;
}
