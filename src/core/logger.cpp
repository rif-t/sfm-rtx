#include "core/logger.h"
#include <windows.h>
#include <cstdio>
#include <string>

namespace snl::log {
namespace {
CRITICAL_SECTION g_cs;
bool g_cs_init = false;
HANDLE g_file = INVALID_HANDLE_VALUE;

void ensure_cs() {
  if (!g_cs_init) {
    InitializeCriticalSection(&g_cs);
    g_cs_init = true;
  }
}
}  // namespace

void init(const std::filesystem::path& path) {
  ensure_cs();
  EnterCriticalSection(&g_cs);
  if (g_file != INVALID_HANDLE_VALUE) {
    CloseHandle(g_file);
    g_file = INVALID_HANDLE_VALUE;
  }
  std::error_code ec;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
  g_file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  LeaveCriticalSection(&g_cs);
}

void write(std::string_view level, std::string_view message) {
  ensure_cs();
  SYSTEMTIME st{};
  GetLocalTime(&st);
  char prefix[96];
  const int pn = std::snprintf(prefix, sizeof(prefix), "[%04u-%02u-%02u %02u:%02u:%02u.%03u] [%.*s] ",
                               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
                               static_cast<int>(level.size()), level.data());
  std::string line;
  line.reserve(static_cast<std::size_t>(pn) + message.size() + 2);
  line.append(prefix, static_cast<std::size_t>(pn));
  line.append(message);
  line.push_back('\n');

  EnterCriticalSection(&g_cs);
  if (g_file != INVALID_HANDLE_VALUE) {
    DWORD written = 0;
    WriteFile(g_file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
  }
  LeaveCriticalSection(&g_cs);
}

void info(std::string_view message) { write("INFO", message); }
void warn(std::string_view message) { write("WARN", message); }
void error(std::string_view message) { write("ERROR", message); }

}  // namespace snl::log
