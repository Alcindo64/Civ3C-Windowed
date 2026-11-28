#include <windows.h>
#include "config.h"

Config g_cfg = { 1, 2, 0, 1, 0 };

void config_load()
{
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) lstrcpyA(slash + 1, "civ3win.ini");
    g_cfg.enabled = GetPrivateProfileIntA("civ3win", "Windowed", g_cfg.enabled, path);
    g_cfg.scale = GetPrivateProfileIntA("civ3win", "Scale", g_cfg.scale, path);
    g_cfg.clip_cursor = GetPrivateProfileIntA("civ3win", "ClipCursor", g_cfg.clip_cursor, path);
    g_cfg.log = GetPrivateProfileIntA("civ3win", "Log", g_cfg.log, path);
    g_cfg.trace = GetPrivateProfileIntA("civ3win", "Trace", g_cfg.trace, path);
    if (g_cfg.scale < 0 || g_cfg.scale > 8) g_cfg.scale = 2;
}
