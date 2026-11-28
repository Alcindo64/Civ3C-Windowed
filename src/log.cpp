#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include "log.h"

static HANDLE g_file = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION g_cs;

void log_open()
{
    InitializeCriticalSection(&g_cs);
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) lstrcpyA(slash + 1, "civ3win.log");
    g_file = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
}

void log_printf(const char* fmt, ...)
{
    if (g_file == INVALID_HANDLE_VALUE) return;
    char buf[1024];
    int n = _snprintf_s(buf, sizeof buf, _TRUNCATE, "%8lu ", GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    int m = _vsnprintf_s(buf + n, sizeof buf - n - 2, _TRUNCATE, fmt, ap);
    va_end(ap);
    n += (m < 0) ? (int)strlen(buf + n) : m;
    buf[n++] = '\r';
    buf[n++] = '\n';
    EnterCriticalSection(&g_cs);
    DWORD w;
    WriteFile(g_file, buf, n, &w, nullptr);
    LeaveCriticalSection(&g_cs);
}
