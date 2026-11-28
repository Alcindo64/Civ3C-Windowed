// Civ3C-Windowed: entry point of the wsock32.dll proxy.
#include <windows.h>
#include "config.h"
#include "log.h"

void trace_install();
void window_install();
#ifdef CIV3WIN_EXTRA_HOOKS
void extra_hooks_install();   // optional extra hooks compiled in by other projects
#endif

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        config_load();
        if (g_cfg.log || g_cfg.trace) log_open();
        log_printf("civ3win loaded");
        // All static imports of the exe are bound before DllMain runs, so its import table
        // can be patched here; jgl.dll is loaded later by the exe and patched when it loads.
        if (g_cfg.trace) trace_install();
        else if (g_cfg.enabled) window_install();
#ifdef CIV3WIN_EXTRA_HOOKS
        extra_hooks_install();
#endif
    }
    return TRUE;
}
