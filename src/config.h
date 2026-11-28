#pragma once
// Settings from civ3win.ini (next to Civ3Conquests.exe), section [civ3win].
struct Config {
    int enabled;      // Windowed=1: run in a window (0 = leave the game untouched)
    int scale;        // Scale=2: integer pixel scale; 0 = largest that fits the screen
    int clip_cursor;  // ClipCursor=0: let the game confine the mouse to its window
    int log;          // Log=1: write civ3win.log
    int trace;        // Trace=0: log raw API calls instead of window mode (diagnostics)
};
extern Config g_cfg;
void config_load();
