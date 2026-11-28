// Window mode for Civ3: runs the game in a normal, movable window and scales
// its output by an integer factor with nearest-neighbour (sharp) pixels.
//
// How Civ3 draws (found by tracing, see README): jgl.dll creates one popup
// window (class "JackalClass"), renders everything into an off-screen 16-bit
// DIB, and on WM_PAINT BitBlts dirty rectangles of it to the window. The mouse
// is read with GetCursorPos + ScreenToClient and from mouse messages.
//
// The game is kept in its own "logical" coordinate system: it believes the
// screen is <monitor size / scale>, and that its window sits at (0,0) with the
// size it asked for (e.g. 1024x768). Every call crossing that boundary is
// translated:
//   output  BitBlt / StretchBlt / InvalidateRect / BeginPaint   logical -> real (x scale)
//   input   GetCursorPos / ScreenToClient / mouse messages      real -> logical (/ scale)
//   window  CreateWindowExA / SetWindowPos / GetWindowRect      real frame, logical size
#include <windows.h>
#include <intrin.h>
#include "iat.h"
#include "log.h"
#include "config.h"

static HWND g_wnd;              // the game's main window
static int g_w = 1024, g_h = 768;  // logical client size the game asked for
static int g_scale = 2;         // current integer scale factor
static bool g_user_moved;       // user dragged the window; stop auto-centering
static WNDPROC g_gameproc;      // the game's original window procedure

static int fdiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int cdiv(int a, int b) { return -fdiv(-a, b); }

static bool is_game_dc(HDC dc) { return g_wnd && WindowFromDC(dc) == g_wnd; }

static DWORD frame_style() { return WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN | WS_CLIPSIBLINGS; }

static RECT monitor_work_area(HWND w)
{
    MONITORINFO mi = { sizeof mi };
    HMONITOR m = w ? MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    GetMonitorInfoA(m, &mi);
    return mi.rcWork;
}

// Choose the scale: fixed from the ini, or the largest integer that fits (Scale=0).
static int pick_scale(const RECT& wa, const RECT& frame_extra)
{
    if (g_cfg.scale > 0) return g_cfg.scale;
    int avail_w = (wa.right - wa.left) - (frame_extra.right - frame_extra.left);
    int avail_h = (wa.bottom - wa.top) - (frame_extra.bottom - frame_extra.top);
    int s = 1;
    while (g_w * (s + 1) <= avail_w && g_h * (s + 1) <= avail_h && s < 8) ++s;
    return s;
}

// Size the real window so its client area is exactly g_w*scale x g_h*scale.
static void resize_window()
{
    if (!g_wnd) return;
    DWORD style = (DWORD)GetWindowLongA(g_wnd, GWL_STYLE), ex = (DWORD)GetWindowLongA(g_wnd, GWL_EXSTYLE);
    UINT dpi = GetDpiForWindow(g_wnd);
    RECT extra = { 0, 0, 0, 0 };
    AdjustWindowRectExForDpi(&extra, style, FALSE, ex, dpi);
    RECT wa = monitor_work_area(g_wnd);
    g_scale = pick_scale(wa, extra);

    RECT r = { 0, 0, g_w * g_scale, g_h * g_scale };
    AdjustWindowRectExForDpi(&r, style, FALSE, ex, dpi);
    int ww = r.right - r.left, wh = r.bottom - r.top;

    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    int x = 0, y = 0;
    if (!g_user_moved) {   // center on the monitor until the user moves the window
        x = wa.left + ((wa.right - wa.left) - ww) / 2;
        y = wa.top + ((wa.bottom - wa.top) - wh) / 2;
        if (y < wa.top) y = wa.top;
        if (x < wa.left) x = wa.left;
    } else {
        flags |= SWP_NOMOVE;
    }
    SetWindowPos(g_wnd, nullptr, x, y, ww, wh, flags);
    log_printf("window: logical %dx%d scale %d -> client %dx%d (dpi %u)", g_w, g_h, g_scale, g_w * g_scale, g_h * g_scale, dpi);
}

// Real cursor position -> logical client coordinates.
static POINT cursor_logical()
{
    POINT p;
    ::GetCursorPos(&p);
    ::ScreenToClient(g_wnd, &p);
    return { fdiv(p.x, g_scale), fdiv(p.y, g_scale) };
}

// ---- window procedure wrapper ---------------------------------------------------------------
static LRESULT CALLBACK wndproc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (!g_wnd) g_wnd = w;   // first message for the (only) JackalClass window
    switch (m) {
    // Frame handling belongs to Windows, not the game (it was written for a frameless window).
    case WM_NCHITTEST: case WM_NCPAINT: case WM_NCACTIVATE: case WM_NCCALCSIZE:
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONUP: case WM_NCLBUTTONDBLCLK: case WM_NCMOUSEMOVE:
    case WM_NCRBUTTONDOWN: case WM_NCRBUTTONUP: case WM_GETMINMAXINFO:
        return DefWindowProcA(w, m, wp, lp);
    case WM_SETCURSOR:
        if (LOWORD(lp) != HTCLIENT) return DefWindowProcA(w, m, wp, lp);
        break;
    case WM_SYSCOMMAND:
        switch (wp & 0xFFF0) {
        case SC_MOVE: case SC_MINIMIZE: case SC_RESTORE: case SC_SIZE:
            return DefWindowProcA(w, m, wp, lp);
        case SC_CLOSE:   // X button, Alt+F4, taskbar "Close window"
            // The game was written for a frameless window and never handles a close: its window
            // got destroyed while its main loop kept the process alive. Ask, then end the process.
            if (MessageBoxA(w, "Quit Civilization III?\n\nAnything not saved will be lost.", "Civilization III",
                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                log_printf("close button: quitting");
                TerminateProcess(GetCurrentProcess(), 0);
            }
            return 0;
        }
        break;
    case WM_NCDESTROY:
        // Safety net for any other way the window gets destroyed (e.g. a plain WM_CLOSE): the
        // game's normal quit ends the process by itself; if it is still running a few seconds
        // after its window is gone, end it.
        if (w == g_wnd) {
            log_printf("game window destroyed");
            CloseHandle(CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
                Sleep(5000);
                log_printf("process still running 5 s after its window closed: ending it");
                TerminateProcess(GetCurrentProcess(), 0);
                return 0;
            }, nullptr, 0, nullptr));
        }
        break;
    case WM_EXITSIZEMOVE:
        g_user_moved = true;
        break;
    case WM_DPICHANGED: {
        // Keep our own pixel-exact size; just follow the suggested position.
        auto r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(w, nullptr, r->left, r->top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        resize_window();
        return 0;
    }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) lp = MAKELPARAM(g_w, g_h);
        break;
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {   // screen coordinates
        POINT p = cursor_logical();
        lp = MAKELPARAM(p.x, p.y);
        break;
    }
    default:
        if (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) {   // client coordinates
            lp = MAKELPARAM(fdiv((short)LOWORD(lp), g_scale), fdiv((short)HIWORD(lp), g_scale));
            static int n;
            if (g_cfg.log > 1 && n++ < 50) log_printf("mouse msg %04x -> %d,%d", m, (short)LOWORD(lp), (short)HIWORD(lp));
        } else if (g_cfg.log > 1 && m != WM_TIMER && m != WM_PAINT && m != WM_SETCURSOR) {
            static int n;
            if (n++ < 100) log_printf("msg %04x wp=%08x lp=%08lx", m, wp, lp);
        }
        break;
    }
    return CallWindowProcA(g_gameproc, w, m, wp, lp);
}

// ---- user32 hooks (jgl.dll) -------------------------------------------------------------------
static decltype(&RegisterClassA) o_RegisterClassA;
static ATOM WINAPI h_RegisterClassA(const WNDCLASSA* wc)
{
    if (!HIWORD(wc->lpszClassName) || lstrcmpA(wc->lpszClassName, "JackalClass") != 0) return o_RegisterClassA(wc);
    WNDCLASSA c = *wc;
    g_gameproc = c.lpfnWndProc;
    c.lpfnWndProc = wndproc;
    c.hCursor = LoadCursor(nullptr, IDC_ARROW);   // over the frame; the game sets its own in the client area
    return o_RegisterClassA(&c);
}

static decltype(&CreateWindowExA) o_CreateWindowExA;
static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                     HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    if (parent || !HIWORD(cls) || lstrcmpA(cls, "JackalClass") != 0)
        return o_CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    g_w = w;
    g_h = h;
    DWORD st = frame_style() | (style & WS_VISIBLE);
    HWND r = o_CreateWindowExA(ex & ~WS_EX_TOPMOST, cls, name, st, CW_USEDEFAULT, CW_USEDEFAULT, w, h, nullptr, menu, inst, param);
    log_printf("CreateWindowExA(JackalClass %dx%d style=%08lx) -> %p", w, h, style, r);
    g_wnd = r;
    resize_window();
    return r;
}

static decltype(&SetWindowPos) o_SetWindowPos;
static BOOL WINAPI h_SetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT f)
{
    if (w != g_wnd) return o_SetWindowPos(w, after, x, y, cx, cy, f);
    log_printf("game SetWindowPos(%d,%d %dx%d flags=%x)", x, y, cx, cy, f);
    if (!(f & SWP_NOSIZE) && cx > 0 && cy > 0 && (cx != g_w || cy != g_h)) {
        g_w = cx;
        g_h = cy;
        resize_window();
    }
    // Keep our position, size and z-order; forward show/hide/frame requests only.
    UINT rest = f & (SWP_SHOWWINDOW | SWP_HIDEWINDOW | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    if (rest) o_SetWindowPos(w, nullptr, 0, 0, 0, 0, rest | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    return TRUE;
}

static decltype(&GetWindowRect) o_GetWindowRect;
static BOOL WINAPI h_GetWindowRect(HWND w, RECT* r)
{
    if (w != g_wnd) return o_GetWindowRect(w, r);
    *r = { 0, 0, g_w, g_h };
    return TRUE;
}

static decltype(&GetCursorPos) o_GetCursorPos;
static BOOL WINAPI h_GetCursorPos(POINT* p)
{
    if (!g_wnd) return o_GetCursorPos(p);
    *p = cursor_logical();   // logical screen == logical client (window is at 0,0)
    static int n;
    if (g_cfg.log > 1 && (n++ % 200) == 0) log_printf("GetCursorPos #%d -> %ld,%ld", n, p->x, p->y);
    return TRUE;
}

static decltype(&ScreenToClient) o_ScreenToClient;
static BOOL WINAPI h_ScreenToClient(HWND w, POINT* p)
{
    if (w != g_wnd) return o_ScreenToClient(w, p);
    return TRUE;   // identity in logical coordinates
}

static decltype(&InvalidateRect) o_InvalidateRect;
static BOOL WINAPI h_InvalidateRect(HWND w, const RECT* r, BOOL erase)
{
    if (w != g_wnd || !r) return o_InvalidateRect(w, r, erase);
    RECT s = { r->left * g_scale, r->top * g_scale, r->right * g_scale, r->bottom * g_scale };
    return o_InvalidateRect(w, &s, erase);
}

static decltype(&BeginPaint) o_BeginPaint;
static HDC WINAPI h_BeginPaint(HWND w, PAINTSTRUCT* ps)
{
    HDC dc = o_BeginPaint(w, ps);
    if (w == g_wnd && dc) {
        RECT& r = ps->rcPaint;
        r = { fdiv(r.left, g_scale), fdiv(r.top, g_scale), cdiv(r.right, g_scale), cdiv(r.bottom, g_scale) };
    }
    return dc;
}

static decltype(&EndPaint) o_EndPaint;
static BOOL WINAPI h_EndPaint(HWND w, const PAINTSTRUCT* ps) { return o_EndPaint(w, ps); }

static decltype(&GetSystemMetrics) o_GetSystemMetrics;
static int WINAPI h_GetSystemMetrics(int i)
{
    // The game sizes its window/buffers from the screen size; report the monitor in logical pixels.
    if (i == SM_CXSCREEN || i == SM_CYSCREEN) {
        RECT wa = monitor_work_area(g_wnd);
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoA(MonitorFromPoint({ wa.left, wa.top }, MONITOR_DEFAULTTOPRIMARY), &mi);
        int s = g_cfg.scale > 0 ? g_cfg.scale : 2;
        return i == SM_CXSCREEN ? (mi.rcMonitor.right - mi.rcMonitor.left) / s : (mi.rcMonitor.bottom - mi.rcMonitor.top) / s;
    }
    return o_GetSystemMetrics(i);
}

static decltype(&ChangeDisplaySettingsA) o_ChangeDisplaySettingsA;
static LONG WINAPI h_ChangeDisplaySettingsA(DEVMODEA* dm, DWORD flags)
{
    // Never change the real display mode in window mode.
    if (dm) log_printf("ignored ChangeDisplaySettingsA(%lux%lu %lubpp)", dm->dmPelsWidth, dm->dmPelsHeight, dm->dmBitsPerPel);
    return DISP_CHANGE_SUCCESSFUL;
}

// ---- gdi32 hooks (jgl.dll) --------------------------------------------------------------------
static decltype(&BitBlt) o_BitBlt;
static BOOL WINAPI h_BitBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, DWORD rop)
{
    if (!is_game_dc(d)) return o_BitBlt(d, x, y, w, h, s, sx, sy, rop);
    if (g_scale == 1) return o_BitBlt(d, x, y, w, h, s, sx, sy, rop);
    SetStretchBltMode(d, COLORONCOLOR);   // nearest neighbour: each pixel becomes scale x scale
    return StretchBlt(d, x * g_scale, y * g_scale, w * g_scale, h * g_scale, s, sx, sy, w, h, rop);
}

static decltype(&StretchBlt) o_StretchBlt;
static BOOL WINAPI h_StretchBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, int sw, int sh, DWORD rop)
{
    if (is_game_dc(d)) {
        SetStretchBltMode(d, COLORONCOLOR);
        x *= g_scale; y *= g_scale; w *= g_scale; h *= g_scale;
    }
    return o_StretchBlt(d, x, y, w, h, s, sx, sy, sw, sh, rop);
}

// ---- exe hooks ------------------------------------------------------------------------------------
static decltype(&ClipCursor) o_ClipCursor;
static BOOL WINAPI h_ClipCursor(const RECT* r)
{
    if (!r || !g_wnd) return o_ClipCursor(r);
    if (!g_cfg.clip_cursor) return TRUE;   // don't trap the mouse in window mode
    POINT a = { r->left * g_scale, r->top * g_scale }, b = { r->right * g_scale, r->bottom * g_scale };
    ::ClientToScreen(g_wnd, &a);
    ::ClientToScreen(g_wnd, &b);
    RECT s = { a.x, a.y, b.x, b.y };
    return o_ClipCursor(&s);
}

// ---- installation ---------------------------------------------------------------------------------
#define HOOK(mod, dll, fn) \
    do { void* p = iat_hook(mod, dll, #fn, (void*)h_##fn); if (p) *(void**)&o_##fn = p; else log_printf("hook %s: not imported", #fn); } while (0)

static void hook_jgl(HMODULE jgl)
{
    log_printf("hooking jgl.dll at %p", jgl);
    HOOK(jgl, "user32.dll", RegisterClassA);
    HOOK(jgl, "user32.dll", CreateWindowExA);
    HOOK(jgl, "user32.dll", SetWindowPos);
    HOOK(jgl, "user32.dll", GetWindowRect);
    HOOK(jgl, "user32.dll", GetCursorPos);
    HOOK(jgl, "user32.dll", ScreenToClient);
    HOOK(jgl, "user32.dll", InvalidateRect);
    HOOK(jgl, "user32.dll", BeginPaint);
    HOOK(jgl, "user32.dll", EndPaint);
    HOOK(jgl, "user32.dll", GetSystemMetrics);
    HOOK(jgl, "user32.dll", ChangeDisplaySettingsA);
    HOOK(jgl, "gdi32.dll", BitBlt);
    HOOK(jgl, "gdi32.dll", StretchBlt);
}

// jgl.dll is loaded by the exe at runtime; patch it as soon as it is mapped.
static decltype(&LoadLibraryA) o_LoadLibraryA;
static HMODULE WINAPI h_LoadLibraryA(LPCSTR name)
{
    HMODULE before = GetModuleHandleA(name);
    HMODULE r = o_LoadLibraryA(name);
    if (r && !before) {
        const char* base = strrchr(name, '\\');
        base = base ? base + 1 : name;
        if (lstrcmpiA(base, "jgl.dll") == 0) hook_jgl(r);
    }
    return r;
}

void window_install()
{
    // Draw at real pixels; stop Windows from stretching (and blurring) the game for DPI.
    BOOL dpi = SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    log_printf("window mode: scale=%d clip_cursor=%d dpi-aware=%d (err %lu)", g_cfg.scale, g_cfg.clip_cursor, dpi,
               dpi ? 0 : GetLastError());
    HMODULE exe = GetModuleHandleA(nullptr);
    HOOK(exe, "kernel32.dll", LoadLibraryA);
    HOOK(exe, "user32.dll", ClipCursor);
    if (HMODULE jgl = GetModuleHandleA("jgl.dll")) hook_jgl(jgl);
}
