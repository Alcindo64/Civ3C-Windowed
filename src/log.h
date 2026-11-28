#pragma once
// Simple thread-safe file logger writing civ3win.log next to the game exe.
void log_open();
void log_printf(const char* fmt, ...);
