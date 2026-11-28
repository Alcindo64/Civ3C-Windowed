# Design notes

How Civ3C-Windowed turns the full-screen-only *Civilization III: Conquests* into a sharp, scaled window, and why it is built this way.

## 1. How the game draws (found by tracing)

The first step was the `Trace=1` mode (src/trace.cpp): pass-through hooks that log every window, display-mode and drawing call, and which module made it. It showed:

- The game's graphics library **`jgl.dll`** is loaded by `Civ3Conquests.exe` at run time with `LoadLibraryA`, not at start-up.
- It creates **one borderless popup window** of class `JackalClass`, first sized to the screen (`GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)`), then resized with `SetWindowPos` to the game resolution (1024×768 with `Video Mode=1024`).
- Everything is rendered into **off-screen DIBs** (memory bitmaps): an 8-bit palette image and a 1024×768 16-bit back buffer. Changed areas are reported with `InvalidateRect`; on `WM_PAINT` the game calls `BeginPaint` and copies the back buffer to the window with **GDI `BitBlt`** (sometimes `StretchBlt`).
- In full screen the game calls `ChangeDisplaySettingsA` to switch the monitor to its resolution (not with `KeepRes=1`), and `ClipCursor` to keep the mouse inside.
- Mouse input comes from the coordinates in mouse messages; `GetCursorPos` is used only once.
- The exe uses OpenGL only on a memory DC, to draw lines into the back buffer, never on screen. The display is **not DirectDraw or Direct3D**. That is why DirectDraw wrappers (cnc-ddraw, dgVoodoo2) have no effect on this game.

So the whole job is a GDI problem: a window, some blits and mouse coordinates.

## 2. Getting loaded: a `wsock32.dll` proxy

Windows looks for a program's DLLs in the program's own folder first. `Civ3Conquests.exe` imports `wsock32.dll` (the old Winsock network library), so a `wsock32.dll` placed next to the exe is loaded automatically: **no launcher, no patched exe, no injector**.

- The game imports wsock32 **by ordinal**, so the export table (src/exports.cpp) reproduces all 75 ordinals of the system DLL exactly.
- 71 exports are **forwarders** to `ws2_32.dll` / `mswsock.dll`, exactly as in the real `wsock32.dll`. The four functions the real DLL implements itself (`getsockopt`, `recv`, `recvfrom`, `setsockopt`) are tiny stubs (src/proxy.cpp) that jump into the real `wsock32.dll`, which is loaded **by full path** from the system folder (`SysWOW64` for this 32-bit game) so it can't load the proxy again.
- Network behaviour is therefore unchanged; multiplayer calls go straight to Windows.
- Uninstalling is deleting one file.

## 3. Hooking: import-table patching

The DLL changes behaviour by **patching import address tables** (src/iat.cpp): the entries through which a module calls a Windows function are pointed at a replacement, which can call the original.

- **No code is overwritten** (no inline hooks or trampolines), which is simpler, safer and easy to undo.
- When `DllMain` runs, the exe's imports are already bound, so its table can be patched immediately (`LoadLibraryA`, `ClipCursor`).
- `jgl.dll` is loaded later by the exe, so the DLL hooks the exe's `LoadLibraryA` and patches `jgl.dll`'s imports the moment it is mapped, before it creates the window.
- Only calls made by the game's own modules are affected; Windows itself and other DLLs are untouched.

## 4. The core idea: a "logical" coordinate system

The game is never told it is scaled. It keeps believing it draws a 1024×768 window at the top-left of a screen whose size is the monitor size divided by the scale. Every call that crosses this boundary is translated:

| Direction | Calls | Translation |
|---|---|---|
| Output | `BitBlt`, `StretchBlt`, `InvalidateRect`, `BeginPaint` | logical → real (× scale) |
| Input | `GetCursorPos`, `ScreenToClient`, mouse messages, mouse wheel | real → logical (÷ scale) |
| Window | `CreateWindowExA`, `SetWindowPos`, `GetWindowRect`, `WM_SIZE` | real frame and position, logical size reported to the game |
| Screen | `GetSystemMetrics(SM_CXSCREEN/SM_CYSCREEN)` | monitor size ÷ scale |

Because the game only ever sees its own resolution, its layout, hit testing and edge scrolling keep working without any knowledge of the scale.

- Divisions round towards minus infinity (and paint rectangles are rounded outwards), so pixels at the window edges and negative coordinates map correctly.
- `ScreenToClient` becomes an identity: in logical space the window sits at (0,0), so screen and client coordinates are the same.

## 5. Sharp pixels: integer scaling with nearest neighbour

- The scale is a **whole number** (`Scale=2` by default, `Scale=0` picks the largest that fits the monitor's work area including the window frame). With a whole number every game pixel becomes an exact *n×n* block; with fractional factors some pixels would be wider than others or blended.
- Each blit to the game window becomes a `StretchBlt` with **`COLORONCOLOR`** (nearest neighbour): pixels are copied, never interpolated, so text and unit outlines stay crisp.
- Only blits whose target is the game window are scaled (checked with `WindowFromDC`); the game's work in memory bitmaps is untouched.
- Dirty rectangles stay dirty rectangles: `InvalidateRect` is scaled up and `BeginPaint`'s paint rectangle scaled down, so the game still redraws only what changed.

## 6. Undoing Windows scaling (high-DPI and 4K)

On a monitor with Windows scaling at 150% or 200%, Windows treats an old, non-DPI-aware program as if it drew at 96 DPI and **stretches its window with a bilinear filter**. That is what makes old games look blurry on 4K screens, and it would also blur the integer scaling.

- At start-up the DLL makes the process **per-monitor DPI aware (v2)** with `SetProcessDpiAwarenessContext`. Windows then stops stretching the game: one window pixel is one screen pixel, and the DLL does the (sharp) scaling itself.
- This is done from code, so you **don't need** the "Override high DPI scaling" compatibility setting, and should leave it at the default.
- The window's outer size is calculated with `AdjustWindowRectExForDpi` for the monitor's DPI, so the **client area is exactly 1024·scale × 768·scale**, with no partial pixels.
- When the window is dragged to a monitor with a different scaling (`WM_DPICHANGED`), it follows Windows' suggested position but keeps its own pixel-exact size, recalculated for the new monitor. With `Scale=0` the scale is chosen again for that monitor.
- Windows draws the mouse pointer at its normal size for your display settings, independent of the game's scale.

## 7. Leaving the display alone

- `ChangeDisplaySettingsA` is answered with "success" without changing anything, so the monitor never switches resolution, and other windows and monitors are unaffected.
- `KeepRes=1` in conquests.ini additionally tells the game not to ask for a resolution change; `Video Mode=1024` fixes the game resolution at 1024×768, the tested size.
- The window is created without `WS_EX_TOPMOST`, so it doesn't cover other programs.

## 8. A normal window

- The popup window is created with a normal frame: title bar, system menu and minimise button. Sizing isn't offered, because the size is set by the scale.
- The game was written for a frameless window, so **frame messages** (non-client hit testing, painting, dragging, minimise/restore, `WM_GETMINMAXINFO`) go to Windows' default handling, not to the game.
- The window **starts centred** on the primary monitor's work area; once you move it, it stays where you put it.
- Over the frame the normal arrow pointer is shown; inside the window the game sets its own pointer.
- The game's `SetWindowPos` calls can't move or resize the window: only show/hide and frame changes are passed on, and a request for a new game resolution re-sizes the window at the current scale.

## 9. Mouse

- All mouse positions the game sees are divided by the scale (`GetCursorPos`, client-coordinate mouse messages, and the wheel, whose message carries screen coordinates).
- **`ClipCursor` is ignored by default** (`ClipCursor=0`). In a window, trapping the mouse is annoying and makes it impossible to reach other programs. Map scrolling still works by moving the pointer to the edge of the window, and with the arrow keys. With `ClipCursor=1` the game's confinement rectangle is scaled and moved to the window's position on screen.

## 10. Closing

The game never expected a close button, and originally the process kept running invisibly after its window was closed.

- **Close button / Alt+F4 / taskbar close** (`SC_CLOSE`): the DLL asks *"Quit Civilization III? Anything not saved will be lost."* and on Yes ends the process.
- **Safety net:** if the game window is destroyed by any other route and the process is still alive 5 seconds later, it is ended. The game's own *Quit* exits normally before that.

## 11. Diagnostics

- `Log=1` writes `civ3win.log` next to the exe (overwritten at each start): scale, DPI, window size and any hook that couldn't be installed.
- `Log=2` adds mouse positions and window messages.
- `Trace=1` turns window mode off and only records how the game creates its window and draws: the tool used to design all of the above. Useful if a different release of the game behaves differently.

## 12. Choices that were considered and not taken

- **DirectDraw / Direct3D wrappers:** not applicable, the game draws with GDI.
- **A launcher or injector:** the DLL proxy needs neither and survives Steam starting the game.
- **Patching `Civ3Conquests.exe` or `jgl.dll` on disk:** Steam "verify files" would undo it, it differs per release, and it's harder to uninstall.
- **Fractional or smoothed scaling:** blurry or uneven pixels; the whole point is a sharp picture.
- **Resizable window:** would need fractional scaling; changing `Scale` gives the sizes that look right.

## 13. Compatibility

- Built and tested with the Steam release of *Civilization III Complete* (Conquests, v1.22) at 1024×768 on Windows 11 with a 4K monitor (3840×2160) at 200% scaling, `Scale=2`:

| Area | Result |
|---|---|
| Window frame, centring, moving, minimising, focus loss | works |
| Sharp 2× output (checked with pixel crops) | works |
| Mouse position and clicks, map scrolling at the window edge | works |
| Mouse pointer | normal Windows size |
| Close button and Alt+F4 | asks, then ends the game |
| In-game movies (Bink, e.g. wonders) | not tested |
| Multiplayer | not tested (network calls are passed through unchanged) |

- Windows 10 1703+ is required for per-monitor DPI awareness v2.
- Built as a 32-bit DLL with the static C runtime (`/MT`), so no Visual C++ redistributable is needed.
