#pragma once
#include <windows.h>

// Replace the import address table entry for dll!func inside module `mod`.
// Returns the previous function pointer, or nullptr if the module does not import it.
void* iat_hook(HMODULE mod, const char* dll, const char* func, void* replacement);
