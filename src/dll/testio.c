/* Test mode only (DHJP_TEST=1): windowed, unique window title "DHJP TEST", input injected through
   the game's own PeekMessage/GetMessage calls (real mouse/keyboard input is dropped), screenshots
   from the game's 16-bit screen buffer. Driven by tools/win.py through shared memory DHJP_TESTIO. */
#include "dhjp.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <intrin.h>

void *iat_hook(const char *dll, const char *fn, void *nf);

typedef struct { LONG type, a, b, c; } Cmd;
typedef struct {
    volatile LONG magic, wr, rd;
    Cmd cmd[256];
    volatile LONG shot_req, shot_done;
    char shot_path[260];
    volatile LONG frame, busy;
    volatile LONG hwnd;
} Shm;
enum { C_KEYDOWN = 1, C_KEYUP, C_MOVE, C_BDOWN, C_BUP, C_WAIT, C_CHAR };

static Shm *g_shm;
static BOOL (WINAPI *o_SetWindowPos)(HWND, HWND, int, int, int, int, UINT) = SetWindowPos;
static HWND g_hwnd;
static int g_wx = -3000;
static POINT g_mouse = { 400, 300 };
static uint8_t g_keys[256];
static MSG g_q[64]; static int g_qh, g_qt;
static DWORD g_wait_until;

static void qpush(UINT m, WPARAM w, LPARAM l)
{
    MSG *q = &g_q[g_qt & 63];
    if (g_qt - g_qh >= 64) return;
    memset(q, 0, sizeof *q);
    q->hwnd = g_hwnd; q->message = m; q->wParam = w; q->lParam = l; q->time = GetTickCount();
    q->pt = g_mouse; ClientToScreen(g_hwnd, &q->pt);
    g_qt++;
}

static WPARAM mflags(void)
{
    WPARAM w = 0;
    if (g_keys[VK_LBUTTON]) w |= MK_LBUTTON;
    if (g_keys[VK_RBUTTON]) w |= MK_RBUTTON;
    if (g_keys[VK_SHIFT]) w |= MK_SHIFT;
    if (g_keys[VK_CONTROL]) w |= MK_CONTROL;
    return w;
}

static void pump(void)
{
    if (!g_shm) return;
    g_shm->frame++;
    if (!g_hwnd) return;
    {   static int act;
        if (!act) { act = 1; qpush(WM_ACTIVATEAPP, 1, 0); qpush(WM_ACTIVATE, WA_ACTIVE, 0); qpush(WM_SETFOCUS, 0, 0); }
    }
    if (g_shm->shot_req != g_shm->shot_done) {
        fakedd_shot(g_shm->shot_path);
        g_shm->shot_done = g_shm->shot_req;
    }
    if (g_wait_until && (LONG)(GetTickCount() - g_wait_until) < 0) return;
    g_wait_until = 0;
    while (g_shm->rd != g_shm->wr && g_qt - g_qh < 48) {
        Cmd c = g_shm->cmd[g_shm->rd & 255];
        g_shm->rd++;
        switch (c.type) {
        case C_KEYDOWN:
            g_keys[c.a & 255] = 0x80;
            qpush(WM_KEYDOWN, c.a, 1 | (MapVirtualKeyA(c.a, 0) << 16));
            break;
        case C_KEYUP:
            g_keys[c.a & 255] = 0;
            qpush(WM_KEYUP, c.a, 1 | (MapVirtualKeyA(c.a, 0) << 16) | 0xC0000000);
            break;
        case C_CHAR: qpush(WM_CHAR, c.a, 1); break;
        case C_MOVE: g_mouse.x = c.a; g_mouse.y = c.b; qpush(WM_MOUSEMOVE, mflags(), MAKELPARAM(c.a, c.b)); break;
        case C_BDOWN:
            g_keys[c.a ? VK_RBUTTON : VK_LBUTTON] = 0x80;
            qpush(c.a ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, mflags(), MAKELPARAM(g_mouse.x, g_mouse.y));
            break;
        case C_BUP:
            g_keys[c.a ? VK_RBUTTON : VK_LBUTTON] = 0;
            qpush(c.a ? WM_RBUTTONUP : WM_LBUTTONUP, mflags(), MAKELPARAM(g_mouse.x, g_mouse.y));
            break;
        case C_WAIT: g_wait_until = GetTickCount() + c.a; goto out;
        }
    }
out:
    g_shm->busy = (g_shm->rd != g_shm->wr) || g_wait_until || g_qt != g_qh;
}

static int is_input(UINT m)
{
    return (m >= WM_KEYFIRST && m <= WM_KEYLAST) || (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) ||
           m == WM_NCMOUSEMOVE || (m >= WM_NCLBUTTONDOWN && m <= WM_NCMBUTTONDBLCLK);
}

static BOOL (WINAPI *o_PeekMessageA)(LPMSG, HWND, UINT, UINT, UINT);
static BOOL WINAPI h_PeekMessageA(LPMSG m, HWND h, UINT a, UINT b, UINT r)
{
    static int nlog;
    if (nlog < 30 && (a || b)) { nlog++; logf_("Peek filter %x-%x r=%x from %p", a, b, r, _ReturnAddress()); }
    pump();
    if (g_qh != g_qt && ((!a && !b) || (g_q[g_qh & 63].message >= a && g_q[g_qh & 63].message <= b))) {
        *m = g_q[g_qh & 63];
        if (r & PM_REMOVE) g_qh++;
        return TRUE;
    }
    for (;;) {
        BOOL ok = o_PeekMessageA(m, h, a, b, r);
        if (!ok) return FALSE;
        if (is_input(m->message)) {
            if (!(r & PM_REMOVE)) o_PeekMessageA(m, h, m->message, m->message, PM_REMOVE);
            continue;   /* drop real input */
        }
        if ((m->message == WM_ACTIVATEAPP && !m->wParam) || m->message == WM_KILLFOCUS) {
            if (!(r & PM_REMOVE)) o_PeekMessageA(m, h, m->message, m->message, PM_REMOVE);
            continue;
        }
        return TRUE;
    }
}
static BOOL (WINAPI *o_GetMessageA)(LPMSG, HWND, UINT, UINT);
static BOOL WINAPI h_GetMessageA(LPMSG m, HWND h, UINT a, UINT b)
{
    for (;;) {
        if (h_PeekMessageA(m, h, a, b, PM_REMOVE)) return m->message != WM_QUIT;
        MsgWaitForMultipleObjects(0, 0, FALSE, 10, QS_ALLINPUT);
    }
}
static BOOL (WINAPI *o_GetCursorPos)(LPPOINT);
static BOOL WINAPI h_GetCursorPos(LPPOINT p)
{
    if (!g_hwnd) return o_GetCursorPos(p);
    *p = g_mouse; ClientToScreen(g_hwnd, p);
    return TRUE;
}
static SHORT (WINAPI *o_GetKeyState)(int);
static SHORT WINAPI h_GetKeyState(int vk) { return g_keys[vk & 255] ? (SHORT)0xff80 : 0; }

static HWND (WINAPI *o_CreateWindowExA)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
static HWND WINAPI h_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR title, DWORD st, int x, int y, int w, int h,
                                     HWND par, HMENU menu, HINSTANCE in, LPVOID p)
{
    HWND r;
    logf_("CreateWindowExA %s %s par=%p", cls && HIWORD(cls) ? cls : "#", title ? title : "", par);
    r = o_CreateWindowExA(ex, cls, title, st, x, y, w, h, par, menu, in, p);
    if (r && !par && !g_hwnd) {
        g_hwnd = r;
        SetWindowTextA(r, "DHJP TEST");
        o_SetWindowPos(r, HWND_BOTTOM, g_wx, 100, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);   /* keep it out of the way */
        if (g_shm) g_shm->hwnd = (LONG)(LONG_PTR)r;
        logf_("window %p %s", r, title ? title : "");
    }
    return r;
}

/* settings.cfg は試験用（窓・音なし）を読む */
static HANDLE (WINAPI *o_CreateFileA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static HANDLE WINAPI h_CreateFileA(LPCSTR p, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD c, DWORD f, HANDLE t)
{
    static char cfg[MAX_PATH];
    if (g_test > 1) logf_("open %s", p ? p : "(null)");
    if (p && !_stricmp(p, "settings.cfg") && GetEnvironmentVariableA("DHJP_CFG", cfg, sizeof cfg)) {
        if (a & GENERIC_WRITE) return o_CreateFileA("nul", a, s, sa, c, f, t);
        p = cfg;
    }
    return o_CreateFileA(p, a, s, sa, c, f, t);
}
static BOOL WINAPI h_SetForegroundWindow(HWND h) { return TRUE; }
static BOOL WINAPI h_ClipCursor(const RECT *r) { return TRUE; }
static BOOL WINAPI h_SetCursorPos(int x, int y) { return TRUE; }
static BOOL WINAPI h_SetWindowPos(HWND h, HWND a, int x, int y, int w, int hh, UINT f)
{
    if (h == g_hwnd) { f |= SWP_NOACTIVATE | SWP_NOZORDER; f &= ~SWP_SHOWWINDOW; x = g_wx; y = 100; f &= ~SWP_NOMOVE; }
    return o_SetWindowPos(h, a, x, y, w, hh, f);
}
static SHORT WINAPI h_GetAsyncKeyState(int vk) { return g_keys[vk & 255] ? (SHORT)0x8000 : 0; }
static BOOL (WINAPI *o_ShowWindow)(HWND, int);
static BOOL WINAPI h_ShowWindow(HWND h, int c)
{
    if (h == g_hwnd && c != SW_HIDE) { o_SetWindowPos(h, HWND_BOTTOM, g_wx, 100, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE); c = SW_SHOWNOACTIVATE; }
    return o_ShowWindow(h, c);
}
static BOOL (WINAPI *o_MoveWindow)(HWND, int, int, int, int, BOOL);
static BOOL WINAPI h_MoveWindow(HWND h, int x, int y, int w, int hh, BOOL r) { return o_MoveWindow(h, h == g_hwnd || !g_hwnd ? g_wx : x, h == g_hwnd || !g_hwnd ? 100 : y, w, hh, r); }

static LONG CALLBACK veh(EXCEPTION_POINTERS *e)
{
    static int n;
    DWORD c = e->ExceptionRecord->ExceptionCode;
    if ((c == EXCEPTION_ACCESS_VIOLATION || c == EXCEPTION_INT_DIVIDE_BY_ZERO || c == EXCEPTION_ILLEGAL_INSTRUCTION) && n < 5) {
        CONTEXT *x = e->ContextRecord; uint32_t *sp = (uint32_t *)x->Esp; int i;
        n++;
        logf_("EXCEPTION %08x at %08x addr %08x eax %08x ebx %08x ecx %08x edx %08x esi %08x edi %08x ebp %08x esp %08x",
              c, x->Eip, (uint32_t)e->ExceptionRecord->ExceptionInformation[1], x->Eax, x->Ebx, x->Ecx, x->Edx, x->Esi, x->Edi, x->Ebp, x->Esp);
        __try { for (i = 0; i < 2048; i++) if (sp[i] >= 0x401000 && sp[i] < 0x7e3000) logf_("  [esp+%03x] %08x", i * 4, sp[i]); } __except (1) {}
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void test_init(void)
{
    AddVectoredExceptionHandler(1, veh);
    { char v[16]; if (GetEnvironmentVariableA("DHJP_X", v, sizeof v)) g_wx = atoi(v); }
    fakedd_init();
    o_SetWindowPos = api_hook("user32.dll", "SetWindowPos", h_SetWindowPos);
    api_hook("user32.dll", "SetForegroundWindow", h_SetForegroundWindow);
    api_hook("user32.dll", "ClipCursor", h_ClipCursor);
    api_hook("user32.dll", "SetCursorPos", h_SetCursorPos);
    api_hook("user32.dll", "GetAsyncKeyState", h_GetAsyncKeyState);
    o_ShowWindow = api_hook("user32.dll", "ShowWindow", h_ShowWindow);
    o_MoveWindow = api_hook("user32.dll", "MoveWindow", h_MoveWindow);
    HANDLE m = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Shm), "DHJP_TESTIO");
    if (m) g_shm = MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shm));
    if (g_shm) { memset(g_shm, 0, sizeof *g_shm); g_shm->magic = 0x504a4844; }
    o_PeekMessageA = api_hook("user32.dll", "PeekMessageA", h_PeekMessageA);
    o_GetMessageA = api_hook("user32.dll", "GetMessageA", h_GetMessageA);
    o_GetCursorPos = api_hook("user32.dll", "GetCursorPos", h_GetCursorPos);
    o_GetKeyState = api_hook("user32.dll", "GetKeyState", h_GetKeyState);
    o_CreateWindowExA = api_hook("user32.dll", "CreateWindowExA", h_CreateWindowExA);
    o_CreateFileA = iat_hook("kernel32.dll", "CreateFileA", h_CreateFileA);
}
