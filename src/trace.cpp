// Stage 1: pass-through tracing hooks. They record how the game (and jgl.dll)
// create the window, change the display mode and draw, so that the scaling
// layer can be designed against real behaviour.
#include <windows.h>
#include <intrin.h>
#include "iat.h"
#include "log.h"

#define LIMIT 40   // log at most this many calls per function
#define TRACE(fmt, ...) do { static int _n; if (_n++ < LIMIT) log_printf(fmt, __VA_ARGS__); } while (0)

static const char* who(void* ret)
{
    HMODULE m = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)ret, &m);
    static char name[MAX_PATH];
    GetModuleFileNameA(m, name, MAX_PATH);
    char* s = strrchr(name, '\\');
    return s ? s + 1 : name;
}
#define CALLER who(_ReturnAddress())

static const char* dcinfo(HDC dc)
{
    static char buf[2][96];
    static int k;
    char* b = buf[k ^= 1];
    HWND w = WindowFromDC(dc);
    DWORD t = GetObjectType(dc);
    if (w) {
        RECT r; GetClientRect(w, &r);
        wsprintfA(b, "dc%p[wnd %p %dx%d]", dc, w, r.right, r.bottom);
    } else if (t == OBJ_MEMDC) {
        BITMAP bm = {};
        GetObjectA(GetCurrentObject(dc, OBJ_BITMAP), sizeof bm, &bm);
        wsprintfA(b, "dc%p[mem %dx%dx%d]", dc, bm.bmWidth, bm.bmHeight, bm.bmBitsPixel);
    } else {
        wsprintfA(b, "dc%p[type %lu]", dc, t);
    }
    return b;
}

// ---- user32 -------------------------------------------------------------
static decltype(&CreateWindowExA) o_CreateWindowExA;
static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w, int h,
                                     HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    HWND r = o_CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    log_printf("[%s] CreateWindowExA(ex=%08lx cls=%s name=%s style=%08lx %d,%d %dx%d parent=%p) -> %p", CALLER, ex,
               HIWORD(cls) ? cls : "#atom", name ? name : "", style, x, y, w, h, parent, r);
    return r;
}

static WNDPROC g_gameproc;
static LRESULT CALLBACK trace_wndproc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_MOUSEMOVE: TRACE("msg WM_MOUSEMOVE %d,%d", (short)LOWORD(lp), (short)HIWORD(lp)); break;
    case WM_LBUTTONDOWN: TRACE("msg WM_LBUTTONDOWN %d,%d", (short)LOWORD(lp), (short)HIWORD(lp)); break;
    case WM_SETCURSOR: TRACE("msg WM_SETCURSOR"); break;
    case WM_TIMER: case WM_NCHITTEST: case WM_GETICON: break;
    default: TRACE("msg %04x wp=%08x lp=%08lx", m, wp, lp); break;
    }
    return CallWindowProcA(g_gameproc, w, m, wp, lp);
}

static decltype(&RegisterClassA) o_RegisterClassA;
static ATOM WINAPI h_RegisterClassA(const WNDCLASSA* wc)
{
    WNDCLASSA c = *wc;
    log_printf("[%s] RegisterClassA(%s style=%08x)", CALLER, HIWORD(c.lpszClassName) ? c.lpszClassName : "#", c.style);
    g_gameproc = c.lpfnWndProc;
    c.lpfnWndProc = trace_wndproc;
    return o_RegisterClassA(&c);
}

static decltype(&ChangeDisplaySettingsA) o_ChangeDisplaySettingsA;
static LONG WINAPI h_ChangeDisplaySettingsA(DEVMODEA* dm, DWORD flags)
{
    LONG r = o_ChangeDisplaySettingsA(dm, flags);
    if (dm) log_printf("[%s] ChangeDisplaySettingsA(%lux%lu %lubpp %luHz fields=%08lx flags=%lx) -> %ld", CALLER,
                       dm->dmPelsWidth, dm->dmPelsHeight, dm->dmBitsPerPel, dm->dmDisplayFrequency, dm->dmFields, flags, r);
    else log_printf("[%s] ChangeDisplaySettingsA(NULL flags=%lx) -> %ld", CALLER, flags, r);
    return r;
}

static decltype(&EnumDisplaySettingsA) o_EnumDisplaySettingsA;
static BOOL WINAPI h_EnumDisplaySettingsA(LPCSTR dev, DWORD i, DEVMODEA* dm)
{
    BOOL r = o_EnumDisplaySettingsA(dev, i, dm);
    TRACE("[%s] EnumDisplaySettingsA(%ld) -> %d %lux%lu %lubpp", CALLER, (long)i, r, r ? dm->dmPelsWidth : 0,
          r ? dm->dmPelsHeight : 0, r ? dm->dmBitsPerPel : 0);
    return r;
}

static decltype(&GetSystemMetrics) o_GetSystemMetrics;
static int WINAPI h_GetSystemMetrics(int i)
{
    int r = o_GetSystemMetrics(i);
    TRACE("[%s] GetSystemMetrics(%d) -> %d", CALLER, i, r);
    return r;
}

static decltype(&SetWindowPos) o_SetWindowPos;
static BOOL WINAPI h_SetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT f)
{
    TRACE("[%s] SetWindowPos(%p after=%p %d,%d %dx%d flags=%x)", CALLER, w, after, x, y, cx, cy, f);
    return o_SetWindowPos(w, after, x, y, cx, cy, f);
}

static decltype(&ShowWindow) o_ShowWindow;
static BOOL WINAPI h_ShowWindow(HWND w, int cmd)
{
    TRACE("[%s] ShowWindow(%p %d)", CALLER, w, cmd);
    return o_ShowWindow(w, cmd);
}

static decltype(&GetDC) o_GetDC;
static HDC WINAPI h_GetDC(HWND w)
{
    HDC r = o_GetDC(w);
    TRACE("[%s] GetDC(%p) -> %p", CALLER, w, r);
    return r;
}

static decltype(&ReleaseDC) o_ReleaseDC;
static int WINAPI h_ReleaseDC(HWND w, HDC dc)
{
    TRACE("[%s] ReleaseDC(%p %p)", CALLER, w, dc);
    return o_ReleaseDC(w, dc);
}

static decltype(&BeginPaint) o_BeginPaint;
static HDC WINAPI h_BeginPaint(HWND w, PAINTSTRUCT* ps)
{
    HDC r = o_BeginPaint(w, ps);
    TRACE("[%s] BeginPaint(%p) -> %p rc=%d,%d,%d,%d", CALLER, w, r, ps->rcPaint.left, ps->rcPaint.top,
          ps->rcPaint.right, ps->rcPaint.bottom);
    return r;
}

static decltype(&GetWindowRect) o_GetWindowRect;
static BOOL WINAPI h_GetWindowRect(HWND w, RECT* r)
{
    BOOL b = o_GetWindowRect(w, r);
    TRACE("[%s] GetWindowRect(%p) -> %d,%d,%d,%d", CALLER, w, r->left, r->top, r->right, r->bottom);
    return b;
}

static decltype(&GetCursorPos) o_GetCursorPos;
static BOOL WINAPI h_GetCursorPos(POINT* p)
{
    BOOL b = o_GetCursorPos(p);
    TRACE("[%s] GetCursorPos -> %ld,%ld", CALLER, p->x, p->y);
    return b;
}

static decltype(&ScreenToClient) o_ScreenToClient;
static BOOL WINAPI h_ScreenToClient(HWND w, POINT* p)
{
    POINT in = *p;
    BOOL b = o_ScreenToClient(w, p);
    TRACE("[%s] ScreenToClient(%p %ld,%ld) -> %ld,%ld", CALLER, w, in.x, in.y, p->x, p->y);
    return b;
}

static decltype(&InvalidateRect) o_InvalidateRect;
static BOOL WINAPI h_InvalidateRect(HWND w, const RECT* r, BOOL erase)
{
    if (r) TRACE("[%s] InvalidateRect(%p %d,%d,%d,%d)", CALLER, w, r->left, r->top, r->right, r->bottom);
    else TRACE("[%s] InvalidateRect(%p NULL)", CALLER, w);
    return o_InvalidateRect(w, r, erase);
}

static decltype(&ClipCursor) o_ClipCursor;
static BOOL WINAPI h_ClipCursor(const RECT* r)
{
    if (r) TRACE("[%s] ClipCursor(%d,%d,%d,%d)", CALLER, r->left, r->top, r->right, r->bottom);
    else TRACE("[%s] ClipCursor(NULL)", CALLER);
    return o_ClipCursor(r);
}

static decltype(&ShowCursor) o_ShowCursor;
static int WINAPI h_ShowCursor(BOOL s)
{
    int r = o_ShowCursor(s);
    TRACE("[%s] ShowCursor(%d) -> %d", CALLER, s, r);
    return r;
}

static decltype(&GetWindowLongA) o_GetWindowLongA;
static LONG WINAPI h_GetWindowLongA(HWND w, int i)
{
    LONG r = o_GetWindowLongA(w, i);
    TRACE("[%s] GetWindowLongA(%p %d) -> %08lx", CALLER, w, i, r);
    return r;
}

// ---- gdi32 --------------------------------------------------------------
static decltype(&BitBlt) o_BitBlt;
static BOOL WINAPI h_BitBlt(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, DWORD rop)
{
    TRACE("[%s] BitBlt(%s %d,%d %dx%d <- %s %d,%d rop=%08lx)", CALLER, dcinfo(d), x, y, w, h, s ? dcinfo(s) : "-",
          sx, sy, rop);
    return o_BitBlt(d, x, y, w, h, s, sx, sy, rop);
}

static decltype(&StretchBlt) o_StretchBlt_jgl, o_StretchBlt_exe;
static BOOL WINAPI h_StretchBlt_jgl(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, int sw, int sh, DWORD rop)
{
    TRACE("[jgl] StretchBlt(%s %d,%d %dx%d <- %s %d,%d %dx%d)", dcinfo(d), x, y, w, h, dcinfo(s), sx, sy, sw, sh);
    return o_StretchBlt_jgl(d, x, y, w, h, s, sx, sy, sw, sh, rop);
}
static BOOL WINAPI h_StretchBlt_exe(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy, int sw, int sh, DWORD rop)
{
    TRACE("[exe] StretchBlt(%s %d,%d %dx%d <- %s %d,%d %dx%d)", dcinfo(d), x, y, w, h, dcinfo(s), sx, sy, sw, sh);
    return o_StretchBlt_exe(d, x, y, w, h, s, sx, sy, sw, sh, rop);
}

static decltype(&CreateDIBSection) o_CreateDIBSection;
static HBITMAP WINAPI h_CreateDIBSection(HDC dc, const BITMAPINFO* bi, UINT usage, void** bits, HANDLE sec, DWORD off)
{
    HBITMAP r = o_CreateDIBSection(dc, bi, usage, bits, sec, off);
    TRACE("[%s] CreateDIBSection(%ldx%ld %dbpp comp=%lu) -> %p", CALLER, bi->bmiHeader.biWidth, bi->bmiHeader.biHeight,
          bi->bmiHeader.biBitCount, bi->bmiHeader.biCompression, r);
    return r;
}

static decltype(&TextOutA) o_TextOutA;
static BOOL WINAPI h_TextOutA(HDC dc, int x, int y, LPCSTR s, int n)
{
    TRACE("[%s] TextOutA(%s %d,%d '%.*s')", CALLER, dcinfo(dc), x, y, n > 40 ? 40 : n, s);
    return o_TextOutA(dc, x, y, s, n);
}

// ---- opengl32 -----------------------------------------------------------
static HGLRC (WINAPI* o_wglCreateContext)(HDC);
static HGLRC WINAPI h_wglCreateContext(HDC dc)
{
    HGLRC r = o_wglCreateContext(dc);
    log_printf("[exe] wglCreateContext(%s) -> %p", dcinfo(dc), r);
    return r;
}

// ---- kernel32 -----------------------------------------------------------
static decltype(&GetProcAddress) o_GetProcAddress_exe, o_GetProcAddress_jgl;
static FARPROC WINAPI h_GetProcAddress_exe(HMODULE m, LPCSTR n)
{
    if (HIWORD(n)) TRACE("[exe] GetProcAddress(%s)", n);
    return o_GetProcAddress_exe(m, n);
}
static FARPROC WINAPI h_GetProcAddress_jgl(HMODULE m, LPCSTR n)
{
    if (HIWORD(n)) TRACE("[jgl] GetProcAddress(%s)", n);
    return o_GetProcAddress_jgl(m, n);
}

#define HOOK(mod, dll, fn, var, repl) \
    do { *(void**)&(var) = iat_hook(mod, dll, fn, (void*)(repl)); log_printf("hook %s!%s in %p: %s", dll, fn, mod, (var) ? "ok" : "not imported"); } while (0)

static void hook_module(HMODULE m);

// jgl.dll is loaded at runtime by the exe, so its imports are patched right after it loads.
static decltype(&LoadLibraryA) o_LoadLibraryA;
static HMODULE WINAPI h_LoadLibraryA(LPCSTR name)
{
    HMODULE already = GetModuleHandleA(name);
    HMODULE r = o_LoadLibraryA(name);
    log_printf("[exe] LoadLibraryA(%s) -> %p", name, r);
    if (r && !already) {
        const char* base = strrchr(name, '\\');
        base = base ? base + 1 : name;
        if (lstrcmpiA(base, "jgl.dll") == 0) {
            hook_module(r);
            HOOK(r, "gdi32.dll", "StretchBlt", o_StretchBlt_jgl, h_StretchBlt_jgl);
            HOOK(r, "kernel32.dll", "GetProcAddress", o_GetProcAddress_jgl, h_GetProcAddress_jgl);
        }
    }
    return r;
}

void trace_install()
{
    HMODULE exe = GetModuleHandleA(nullptr);
    log_printf("trace_install exe=%p", exe);
    hook_module(exe);
    HOOK(exe, "gdi32.dll", "StretchBlt", o_StretchBlt_exe, h_StretchBlt_exe);
    HOOK(exe, "opengl32.dll", "wglCreateContext", o_wglCreateContext, h_wglCreateContext);
    HOOK(exe, "kernel32.dll", "GetProcAddress", o_GetProcAddress_exe, h_GetProcAddress_exe);
    HOOK(exe, "kernel32.dll", "LoadLibraryA", o_LoadLibraryA, h_LoadLibraryA);
}

static void hook_module(HMODULE m)
{
    // Functions with a single shared original pointer: keep the first non-null.
    {
        void* p;
#define BOTH(dll, fn) p = iat_hook(m, dll, #fn, (void*)h_##fn); if (p) *(void**)&o_##fn = p; log_printf("hook %s in %p: %s", #fn, m, p ? "ok" : "-")
        BOTH("user32.dll", CreateWindowExA);
        BOTH("user32.dll", RegisterClassA);
        BOTH("user32.dll", ChangeDisplaySettingsA);
        BOTH("user32.dll", EnumDisplaySettingsA);
        BOTH("user32.dll", GetSystemMetrics);
        BOTH("user32.dll", SetWindowPos);
        BOTH("user32.dll", ShowWindow);
        BOTH("user32.dll", GetDC);
        BOTH("user32.dll", ReleaseDC);
        BOTH("user32.dll", BeginPaint);
        BOTH("user32.dll", GetWindowRect);
        BOTH("user32.dll", GetCursorPos);
        BOTH("user32.dll", ScreenToClient);
        BOTH("user32.dll", InvalidateRect);
        BOTH("user32.dll", ClipCursor);
        BOTH("user32.dll", ShowCursor);
        BOTH("user32.dll", GetWindowLongA);
        BOTH("gdi32.dll", BitBlt);
        BOTH("gdi32.dll", CreateDIBSection);
        BOTH("gdi32.dll", TextOutA);
#undef BOTH
    }
}
