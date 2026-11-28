// Stubs for the four wsock32 exports that the system wsock32.dll implements
// itself (not forwarded to ws2_32). They jump into the real system wsock32.dll,
// which is loaded by full path so it does not resolve back to this proxy.
#include <windows.h>

static FARPROC g_real[4];

static FARPROC resolve(int i)
{
    static HMODULE sys;
    if (!sys) {
        char path[MAX_PATH];
        GetSystemDirectoryA(path, MAX_PATH);   // SysWOW64 for a 32-bit process
        lstrcatA(path, "\\wsock32.dll");
        sys = LoadLibraryA(path);
    }
    static const char* names[4] = { "getsockopt", "recv", "recvfrom", "setsockopt" };
    if (!g_real[i] && sys) g_real[i] = GetProcAddress(sys, names[i]);
    return g_real[i];
}

#define PROXY_STUB(idx, name)                                   \
    extern "C" __declspec(naked) void proxy_##name()            \
    {                                                           \
        __asm { push idx }                                      \
        __asm { call resolve }                                  \
        __asm { add esp, 4 }                                    \
        __asm { jmp eax }                                       \
    }

PROXY_STUB(0, getsockopt)
PROXY_STUB(1, recv)
PROXY_STUB(2, recvfrom)
PROXY_STUB(3, setsockopt)
