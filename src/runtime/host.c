/*
 * Capitalism Plus (Enlight Software / Interactive Magic, 1997) - static recompilation host.
 *
 * A 32-bit host on pcrecomp's runtime/native32 for CAPWIN.EXE, the disc's Windows 95
 * program (MSVC 4.x, static CRT), lifted whole. DirectDraw is softdd (softdd.c), so the
 * desktop's mode never changes and a shot is the game's own surface. The effects play
 * through the real DirectSound. The music is the disc's audio tracks, from the player's
 * BIN/CUE (pcrecomp's mcicd32) or, without one, whatever CD drive Windows has.
 *
 * The game wants its disc: it looks for a CD drive with CAPPLUS.EXE on it and reads the
 * scenarios and the tutorial there. Setup keeps the disc's files in game\, and the host
 * shows that folder to the game as drive D:.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "native32.h"
#include "recomp_trace.h"
#include "cdda/cdda.h"
#include "softdd.h"
#include "softdd_int.h"
#include "present/present.h"
#include "present/present_int.h"   /* present_fit */

static void set_mute(int on) { native32_session_mute(on); }
static void game_menu(void* m);
static void game_command(int id);
present_hooks present_title = { .name = "Capitalism Plus", .section = "display", .scale = PRESENT_SHARP, .mute = set_mute,
                                .menu = game_menu, .command = game_command,
                                .game_keys = PRESENT_KEY_F9 };   /* the game's: the next player */

/* The controller: the game is played with the mouse, so the pad is one. */
static const char k_pad_ini[] =
    "; The controller: a stick is the mouse's pointer, and each input presses a key\n"
    "; or a mouse button. Keys: a letter, a digit, F1-F12, ENTER, SPACE, ESCAPE,\n"
    "; TAB, PGUP, PGDN, UPARROW..., [ ] - =, MOUSE1, MOUSE2, NONE.\n"
    "pointer = left_stick\n"
    "pointer_speed = 1\n"
    "a = MOUSE1\n"
    "b = MOUSE2\n"
    "x = Q\n"            /* the clock: stop, normal, slow, fast, fastest */
    "y = R\n"
    "lb = E\n"
    "rb = T\n"
    "rt = Y\n"
    "lt = Z\n"           /* the regional map, near or far */
    "dpad_left = F5\n"   /* the firm before, after */
    "dpad_right = F6\n"
    "dpad_up = F7\n"     /* the stock market */
    "dpad_down = D\n"    /* the game's settings */
    "start = ENTER\n"
    "back = ESCAPE\n";

#define EXE_NAME "CAPWIN.EXE"
#define EXE_BASE 0x00400000u

/* The game's own data, read for the logs and the pace. */
#define GAME_DELAY   0x004A6614u   /* a game day in ms by the Speed menu: -1 frozen, 0 "Fastest" */
#define GAME_DATE    0x004A7854u   /* the date, a day number */
#define CORP_PLAYER  0x004A782Fu   /* the player's corporation */
#define CORPS        0x004A780Cu   /* the corporations: how many, bytes each, ..., the pointers at +13 */
#define CORP_CASH    0x18Au        /* a float in a corporation */

static native32_module_t g_mods[] = { { EXE_NAME, EXE_BASE } };
static char g_game_dir[MAX_PATH];
static DWORD g_watchdog_s;
static int g_fps, g_classic, g_scripted;

/* ---- the log ----------------------------------------------------------------
 * A write to a file can block for 15 seconds on a test machine's busy disk. So a
 * line goes to memory here and a thread of its own writes it out, past stdout:
 * what the toolkit prints there (mcicd32, holding the lock the music plays under)
 * stays in stdout's own buffer until the end (main's setvbuf). */
#include <stdarg.h>
static struct { volatile LONG full; char t[400]; } g_log[256];
static volatile LONG g_log_in;
static LONG g_log_out;
static void say(const char* f, ...) {
    LONG k = (InterlockedIncrement(&g_log_in) - 1) & 255;
    va_list v;
    if (g_log[k].full) return;      /* ponytail: 256 lines behind: this one is lost */
    va_start(v, f);
    _vsnprintf(g_log[k].t, sizeof g_log[k].t - 1, f, v);
    va_end(v);
    InterlockedExchange(&g_log[k].full, 1);
}
static void log_flush(void) {
    static volatile LONG busy;
    if (InterlockedExchange(&busy, 1)) return;
    for (; g_log[g_log_out & 255].full; g_log_out++) {
        const char* t = g_log[g_log_out & 255].t;
        DWORD n;
        WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), t, (DWORD)strlen(t), &n, NULL);
        InterlockedExchange(&g_log[g_log_out & 255].full, 0);
    }
    InterlockedExchange(&busy, 0);
}
static DWORD WINAPI log_thread(LPVOID unused) { for (;;) { (void)unused; log_flush(); Sleep(20); } }

/* Error boxes: logged, answered OK, never shown under --headless (nobody
 * could close one there). */
static int WINAPI cp_MessageBoxA(HWND w, LPCSTR text, LPCSTR title, UINT f) {
    say("[messagebox] %s: %s\n", title ? title : "", text ? text : "");
    log_flush();
    return softdd_headless || g_scripted ? IDOK : MessageBoxA(w, text, title, f);
}
static void WINAPI cp_ExitProcess(UINT code) { log_flush(); fflush(NULL); ExitProcess(code); }

/* ---- the heap, guarded (--guard, a debugging aid) ----------------------------
 * Every block of the game's ends exactly at a page that is not there, so the
 * first byte written or read past it faults in the function that does it. */
static BYTE* guard_alloc(SIZE_T n, DWORD fl) {
    SIZE_T pages = (n + 4 + 4095) / 4096;
    BYTE* b = VirtualAlloc(NULL, (pages + 1) * 4096, MEM_RESERVE, PAGE_NOACCESS);
    if (!b || !VirtualAlloc(b, pages * 4096, MEM_COMMIT, PAGE_READWRITE)) return NULL;
    *(DWORD*)b = (DWORD)n;
    BYTE* p = b + pages * 4096 - n;
    if (!(fl & HEAP_ZERO_MEMORY)) memset(p, 0xCD, n);
    return p;
}
static BYTE* guard_base(void* p) { MEMORY_BASIC_INFORMATION mi; VirtualQuery(p, &mi, sizeof mi); return mi.AllocationBase; }
static LPVOID WINAPI cp_HeapAlloc(HANDLE h, DWORD fl, SIZE_T n) { (void)h; return guard_alloc(n, fl); }
static BOOL WINAPI cp_HeapFree(HANDLE h, DWORD fl, LPVOID p) { (void)h; (void)fl; return !p || VirtualFree(guard_base(p), 0, MEM_RELEASE); }
static SIZE_T WINAPI cp_HeapSize(HANDLE h, DWORD fl, LPCVOID p) { (void)h; (void)fl; return *(DWORD*)guard_base((void*)p); }
static LPVOID WINAPI cp_HeapReAlloc(HANDLE h, DWORD fl, LPVOID p, SIZE_T n) {
    DWORD was = *(DWORD*)guard_base(p);
    BYTE* q = guard_alloc(n, fl);
    if (q) memcpy(q, p, was < n ? was : n), cp_HeapFree(h, 0, p);
    return q;
}

/* ---- sound level ----------------------------------------------------------
 * The effects play through DirectSound. From one device and buffer of the host's
 * own, dsound's vtables are patched: secondary buffers play in the background
 * too, and Unlock notes the loudest sample mixed. */
#include <psapi.h>
#include <mmreg.h>
#include <dsound.h>
static volatile LONG g_snd_peak = -1;
typedef HRESULT (WINAPI *ds_create_t)(void*, LPCDSBUFFERDESC, void**, void*);
typedef HRESULT (WINAPI *dsb_unlock_t)(void*, void*, DWORD, void*, DWORD);
static ds_create_t g_ds_create;
static dsb_unlock_t g_dsb_unlock;
/* Each buffer's sample size, for the meter: most of the game's are 8-bit
 * (unsigned, 128 is silence). ponytail: 64 slots, oldest overwritten. */
static struct { void* b; int bits; } g_dsb[64];
static volatile LONG g_ndsb;
static HRESULT WINAPI ds_create(void* ds, LPCDSBUFFERDESC d, void** out, void* outer) {
    DSBUFFERDESC c;
    if (d && !(d->dwFlags & DSBCAPS_PRIMARYBUFFER)) {
        static int n;
        c = *d;
        c.dwFlags |= DSBCAPS_GLOBALFOCUS;
        if (n++ < 8 && d->lpwfxFormat)
            say("[sound] buffer %lu bytes, %u Hz, %u bits, %u ch\n", d->dwBufferBytes, (unsigned)d->lpwfxFormat->nSamplesPerSec,
                   d->lpwfxFormat->wBitsPerSample, d->lpwfxFormat->nChannels);
        d = &c;
    }
    HRESULT r = g_ds_create(ds, d, out, outer);
    if (r == DS_OK && out && *out && d && d->lpwfxFormat) {
        LONG k = InterlockedIncrement(&g_ndsb) & 63;
        g_dsb[k].b = *out, g_dsb[k].bits = d->lpwfxFormat->wBitsPerSample;
    }
    return r;
}
static void peak_of(const void* p, DWORD n, int bits) {
    const short* s = (const short*)p;
    LONG m = 0;
    if (bits == 8)   /* scaled to the 16-bit range */
        for (DWORD i = 0; i < n; i++) { LONG v = ((const uint8_t*)p)[i] - 128; v = (v < 0 ? -v : v) << 8; if (v > m) m = v; }
    else
        for (DWORD i = 0; i < n / 2; i++) { LONG v = s[i] < 0 ? -s[i] : s[i]; if (v > m) m = v; }
    for (LONG o = g_snd_peak; m > o && InterlockedCompareExchange(&g_snd_peak, m, o) != o; o = g_snd_peak) ;
}
static HRESULT WINAPI dsb_unlock(void* b, void* p1, DWORD n1, void* p2, DWORD n2) {
    int bits = 16;
    for (int k = 0; k < 64; k++) if (g_dsb[k].b == b) bits = g_dsb[k].bits;
    if (p1) peak_of(p1, n1, bits);
    if (p2) peak_of(p2, n2, bits);
    return g_dsb_unlock(b, p1, n1, p2, n2);
}
static void patch_slot(void** vt, int i, void* fn, void** old) {
    DWORD pr;
    if (vt[i] == fn) return;
    VirtualProtect(&vt[i], sizeof(void*), PAGE_READWRITE, &pr);
    *old = vt[i];
    vt[i] = fn;
    VirtualProtect(&vt[i], sizeof(void*), pr, &pr);
}
static void sound_hooks(void) {
    typedef HRESULT (WINAPI *dsc_t)(LPCGUID, LPDIRECTSOUND*, void*);
    HMODULE m = LoadLibraryA("dsound.dll");
    dsc_t create = m ? (dsc_t)GetProcAddress(m, "DirectSoundCreate") : NULL;
    LPDIRECTSOUND ds = NULL;
    LPDIRECTSOUNDBUFFER b = NULL;
    WAVEFORMATEX wf = { WAVE_FORMAT_PCM, 2, 22050, 22050 * 4, 4, 16, 0 };
    DSBUFFERDESC d = { sizeof d, DSBCAPS_LOCSOFTWARE, 32768, 0, &wf };
    if (!create || create(NULL, &ds, NULL) != DS_OK) { say("[sound] no DirectSound\n"); return; }
    patch_slot(*(void***)ds, 3, (void*)ds_create, (void**)&g_ds_create);
    if (g_ds_create(ds, &d, (void**)&b, NULL) == DS_OK) {
        patch_slot(*(void***)b, 19, (void*)dsb_unlock, (void**)&g_dsb_unlock);
        IDirectSoundBuffer_Release(b);
    }
    /* ds is kept: the vtables live in dsound.dll, which must stay loaded */
}


/* ---- the disc ----------------------------------------------------------------
 * The game asks each drive from C: whether it is a CD, takes the first with
 * CAPPLUS.EXE, and reads that drive's SCENARIO and TUTORIAL. D: is the game's
 * folder here, and no other drive is a CD. Everything else it opens by a
 * relative path. */
#define CD_DRIVE 'D'
static LONGLONG g_qpf, g_t0;
static LONGLONG now_q(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static double secs(void) { return (double)(now_q() - g_t0) / g_qpf; }

static UINT WINAPI cp_GetDriveTypeA(LPCSTR root) {
    return root && (root[0] & ~32) == CD_DRIVE ? DRIVE_CDROM : DRIVE_FIXED;
}
static LPCSTR on_cd(LPCSTR p, char* buf) {
    if (!p || (p[0] & ~32) != CD_DRIVE || p[1] != ':' || p[2] != '\\') return p;
    _snprintf(buf, MAX_PATH - 1, "%s\\%s", g_game_dir, p + 3);
    buf[MAX_PATH - 1] = 0;
    return buf;
}
static HANDLE WINAPI cp_CreateFileA(LPCSTR p, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD how, DWORD fl, HANDLE t) {
    char b[MAX_PATH];
    HANDLE h = CreateFileA(on_cd(p, b), acc, share, sa, how, fl, t);
    if (g_fps || (h == INVALID_HANDLE_VALUE)) say("[file] %s%s%s\n", p, acc & GENERIC_WRITE ? " (write)" : "", h == INVALID_HANDLE_VALUE ? ": not opened" : "");
    return h;
}
/* The game's list of files (0x413C20) ends with FindClose(&find_data), not the
 * handle. Windows 95 answered with an error; today's frees what it finds there
 * and dies of a corrupt heap, from the first saved game on. The search it means
 * is the one it just made. */
static HANDLE g_find = INVALID_HANDLE_VALUE;
static HANDLE WINAPI cp_FindFirstFileA(LPCSTR p, LPWIN32_FIND_DATAA d) { char b[MAX_PATH]; return g_find = FindFirstFileA(on_cd(p, b), d); }
static BOOL WINAPI cp_FindClose(HANDLE h) {
    (void)h;
    h = g_find;
    g_find = INVALID_HANDLE_VALUE;
    return h != INVALID_HANDLE_VALUE && FindClose(h);
}
/* The tutorial's spoken pages are WAVs read through mmio, also from the CD. */
static HMMIO WINAPI cp_mmioOpenA(LPSTR p, LPMMIOINFO i, DWORD fl) {
    char b[MAX_PATH];
    HMMIO h = mmioOpenA(p ? (LPSTR)on_cd(p, b) : NULL, i, fl);
    if (g_fps || !h) say("[file] %s%s\n", p ? p : "(memory)", h ? "" : ": not opened");
    return h;
}

/* ---- the window and the mouse ----------------------------------------------
 * The game takes its window for the whole 640x480 screen. The presenter owns
 * the real window and hands over mouse messages in frame pixels, which is all
 * the game reads; the player's own pointer is never moved. */
static HWND g_wnd;
static WNDPROC g_game_proc;
static volatile LONG g_cur_x = 320, g_cur_y = 240;

static HWND WINAPI cp_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD st, int x, int y, int w, int h,
                                      HWND parent, HMENU menu, HINSTANCE hi, LPVOID p) {
    HWND r = CreateWindowExA(ex & ~WS_EX_TOPMOST, cls, present_title.name, st, x, y, w, h, parent, menu, hi, p);
    say("[window] %s %dx%d at %d,%d style %08lX -> %p\n", name ? name : "", w, h, x, y, st, (void*)r);
    if (r && !g_wnd) g_wnd = r;
    return r;
}
static BOOL WINAPI cp_SetCursorPos(int x, int y) { g_cur_x = x; g_cur_y = y; return TRUE; }
static int WINAPI cp_GetSystemMetrics(int i) {
    return i == SM_CXSCREEN ? 640 : i == SM_CYSCREEN ? 480 : GetSystemMetrics(i);
}
/* The game stops while its window is not in front. A headless desktop has no
 * front window. */
static int g_hidden;                   /* --headless --present: the presenter, on the hidden desktop */
static HWND WINAPI cp_GetForegroundWindow(void) { return softdd_headless || g_hidden ? g_wnd : GetForegroundWindow(); }
/* The game counts its cursor hidden all the time it is in front. Left to
 * Windows that hides it over the title bar and the menus too, so the count is
 * kept here and the cursor hidden over the picture only. */
static volatile LONG g_cursor;
static int WINAPI cp_ShowCursor(BOOL on) { return (int)(on ? InterlockedIncrement(&g_cursor) : InterlockedDecrement(&g_cursor)); }
/* ---- the wide view ---------------------------------------------------------
 * The game is drawn for 640x480: some 3,000 constants place its panels. Its
 * city map is the exception. It is an object with its own rectangle, and
 * drawing, scroll bars, mouse and the outline on the regional map all follow
 * that. It stands against the right edge, so --wide (or F10) makes it six cells
 * wider, 15 instead of 9, on a screen of 832x480, nearly 16:9. The rest of the
 * new strip is the game's own panel texture. A menu before the game is 640 wide
 * as ever. */
#define CITY_MAP     0x004A5264u   /* the object, a pointer */
#define PLAYER_NO    0x004A7829u   /* the player's corporation, a word: 0 outside a game */
#define VGA          0x004A53B0u   /* the game's screen object */
#define VGA_TILE     0x0042E840u   /* its panel texture over x1, y1, x2, y2 */
#define BACK_SURFACE 0x004A53F9u
#define NOT_DRAWING  0x004A527Cu
static int g_wide, g_wide_next;
static int shown_w(void) { return g_wide && MEM16(PLAYER_NO) ? 640 + SOFTDD_SPARE_W : 640; }
static void widen_map(void) {
    uint32_t m = MEM32(CITY_MAP);
    if (!m || MEM32(m + 0x38) != 0x144 || MEM32(m + 0x40) != 0x277 || MEM32(m + 0x58) != 288) {
        fprintf(stderr, "[wide] the city map is not where it should be: 640x480\n");
        g_wide = 0;
        return;
    }
    MEM32(m + 0x40) += SOFTDD_SPARE_W;    /* the frame's right edge */
    MEM32(m + 0x50) += SOFTDD_SPARE_W;    /* the cells' */
    MEM32(m + 0x58) += SOFTDD_SPARE_W;    /* the cells' width */
}
/* F10. The game sizes its map once, as it starts. */
enum { ID_WIDE = 1 };
static void game_menu(void* m) {
    if (g_classic) return;
    AppendMenuA((HMENU)m, MF_STRING | (g_wide_next ? MF_CHECKED : 0), ID_WIDE,
                g_wide_next == g_wide ? "Wider city map (from the next start)" : "Wider city map (start the game again)");
}
static void game_command(int id) {
    if (id == ID_WIDE) present_ini_set_int(present_title.section, "wide", g_wide_next = !g_wide_next);
}
static void tile(int x1, int y1, int x2, int y2) {
    uint32_t a[4] = { (uint32_t)x1, (uint32_t)y1, (uint32_t)x2, (uint32_t)y2 };
    mach_enter();                        /* first: it puts the thread's registers back */
    g_ecx = VGA;
    native32_call_guest(VGA_TILE, 4, a);
    mach_leave();
}
/* The game has drawn its 640-pixel screen when the dark line of its right edge
 * is back at x = 639. Then the edge moves to 831 and the texture follows. */
static void wide_strip(void) {
    Surf* s = softdd_surf((void*)(uintptr_t)MEM32(BACK_SURFACE));
    static uint8_t right[480][4], top[3], bottom[3];
    if (shown_w() == 640 || !s || s->w < 832 || MEM32(NOT_DRAWING)) return;
#define PX(x, y) s->bits[(y) * s->pitch + (x)]
    int stone = 0;                       /* speckled, so not a black screen */
    for (int y = 8; y < 20; y++) {
        if (PX(639, y) != PX(639, 7) || PX(639, y + 440) != PX(639, 7)) return;
        stone += PX(634, y) != PX(634, 7);
    }
    if (!stone || PX(600, 0) == PX(639, 7)) return;
    for (int y = 0; y < 480; y++) memcpy(right[y], &PX(636, y), 4);
    for (int k = 0; k < 3; k++) top[k] = PX(600, k), bottom[k] = PX(600, 477 + k);
    tile(632, 0, 831, 27);
    tile(824, 28, 831, 239);
    tile(632, 240, 831, 479);
    for (int k = 0; k < 3; k++) memset(&PX(632, k), top[k], 200), memset(&PX(632, 477 + k), bottom[k], 200);
    for (int y = 0; y < 480; y++) memcpy(&PX(829, y), right[y < 28 || y > 239 ? y : 20] + 1, 3);
#undef PX
}
static void picture(present_rect* r) {   /* where it is in the client area */
    present_frame f = { NULL, shown_w(), 480, 8, 832, NULL, 0, 0 };
    int w, h;
    present_client(&w, &h);
    present_fit(w, h, &f, g_present.scale, r);
}
static volatile LONG g_keydown[256];   /* by the messages: the keyboard's, the pad's or a script's */
static SHORT WINAPI cp_GetKeyState(int vk) { return vk >= 0 && vk < 256 && g_keydown[vk] ? (SHORT)0x8000 : 0; }
/* Under the presenter's procedure. */
static LRESULT CALLBACK game_side(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST && m != WM_MOUSEWHEEL)
        g_cur_x = (short)LOWORD(lp), g_cur_y = (short)HIWORD(lp);
    if (m == WM_SIZE) lp = MAKELPARAM(640, 480);
    if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) g_keydown[wp & 255] = 1;
    if (m == WM_KEYUP || m == WM_SYSKEYUP) g_keydown[wp & 255] = 0;
    if (m == WM_KILLFOCUS) for (int i = 0; i < 256; i++) g_keydown[i] = 0;
    LRESULT r = CallWindowProcA(g_game_proc, h, m, wp, lp);
    if (m == WM_SETCURSOR) {
        present_rect d;
        POINT p;
        RECT in;
        if (LOWORD(lp) != HTCLIENT) return DefWindowProcA(h, m, wp, lp);
        picture(&d);
        SetRect(&in, d.left, d.top, d.right, d.bottom);
        GetCursorPos(&p);
        ScreenToClient(h, &p);
        SetCursor(g_cursor < 0 && PtInRect(&in, p) ? NULL : LoadCursor(NULL, IDC_ARROW));
        return TRUE;
    }
    return r;
}
/* The presenter has just taken the window. The first time it opens at a whole
 * multiple of 640x480 (832x480 with the wider map), the largest that fits; --classic, at the game's size. */
static void window_taken(void) {
    char at[64];
    g_game_proc = (WNDPROC)present_swap_game_proc((void*)game_side);
    if (!g_classic) present_pad_keys(k_pad_ini);
    present_ini_get(present_title.section, "window", "", at, sizeof at);
    if (at[0] || g_present.fullscreen) return;
    MONITORINFO mi = { sizeof mi };
    int k = 1, w = g_wide ? 640 + SOFTDD_SPARE_W : 640;
    GetMonitorInfoA(MonitorFromWindow(g_wnd, MONITOR_DEFAULTTONEAREST), &mi);
    for (RECT r; !g_classic; k++) {
        SetRect(&r, 0, 0, w * (k + 1), 480 * (k + 1));
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        if (r.right - r.left > mi.rcWork.right - mi.rcWork.left || r.bottom - r.top > mi.rcWork.bottom - mi.rcWork.top) break;
    }
    present_resize(w * k, 480 * k);
}
/* The date as the game changes it, for checking its pace against the Speed
 * menu's (the manual: 6, 3, 1 and 0.5 seconds a day). */
static float cash(void) { uint32_t c = MEM32(CORP_PLAYER); return c ? *(float*)(uintptr_t)(c + CORP_CASH) : 0; }
/* All the other corporations' cash together: they play from the first day. */
static double rivals(void) {
    double t = 0;
    uint32_t n = MEM32(CORPS), step = MEM32(CORPS + 4), at = MEM32(CORPS + 13);
    for (uint32_t i = 0; at && i < n && i < 64; i++) {
        uint32_t c = MEM32(at + i * step);
        if (c && c != MEM32(CORP_PLAYER)) t += *(float*)(uintptr_t)(c + CORP_CASH);
    }
    return t;
}
static void day_log(void) {
    static uint32_t last;
    uint32_t d = MEM32(GAME_DATE);
    if (d != last) say("[day] %.3f s: day %u, %d ms a day, cash %.0f, rivals %.0f\n", secs(), d, (int)MEM32(GAME_DELAY), cash(), rivals());
    last = d;
}
/* "Fastest" has no delay: it is as fast as the PC goes, and that is
 * 640 days a second on a test machine, ten years in six seconds. So a day takes
 * at least --fastest MS, by default as long as the game's own frame: 30 days a
 * second. 0 is the original's. */
static int g_fastest_ms = 33;
static void pace(int message) {
    static uint32_t day;
    static double t;
    uint32_t d = MEM32(GAME_DATE);
    int fastest = !MEM32(GAME_DELAY);
    if (d != day) {
        day = d;
        if (fastest) while (secs() - t < g_fastest_ms / 1000.0) Sleep(1);
        t = secs();
    }
    /* The game's loops poll without a pause, the menus' too: a breath when there
     * is no message. A day at Fastest takes some 50 polls: none in there. */
    if (!message && !(fastest && secs() - t < 0.05)) Sleep(1);
}
static volatile LONG g_pumps, g_msgs, g_last_msg;
static BOOL WINAPI cp_PeekMessageA(LPMSG m, HWND w, UINT lo, UINT hi, UINT rm) {
    for (;;) {
        InterlockedIncrement(&g_pumps);
        if (g_wide) wide_strip();
        if (softdd_flush() && !g_game_proc) window_taken();
        if (g_fps) day_log();
        BOOL r = PeekMessageA(m, w, lo, hi, rm);
        if (r) InterlockedIncrement(&g_msgs), g_last_msg = (LONG)m->message;
        if (r && (rm & PM_REMOVE) && !softdd_headless && present_takes_message(m)) {
            TranslateMessage(m);
            DispatchMessageA(m);
            continue;
        }
        pace(r);
        return r;
    }
}

/* native32's headless desktop posts a WM_PAINT for each of these. The game
 * makes one inside every paint and draws at once, so it would never end. */
static BOOL WINAPI cp_InvalidateRect(HWND w, const RECT* r, BOOL erase) { return InvalidateRect(w, r, erase); }

static HRESULT WINAPI cp_DirectDrawCreate(GUID* g, void** out, IUnknown* u) {
    (void)g; (void)u;
    if (g_wide) widen_map();
    return softdd_create(out);
}

/* ---- diagnostics ------------------------------------------------------------ */
void recomp_not_lifted(uint32_t va) {
    fprintf(stderr, "\n[not-lifted] sub_%08X  (called from 0x%08X)\n", va, g_cur_func);
    recomp_dump_trace("not-lifted");
    native32_dump_icalls(8);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 2);
}

recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

static HANDLE g_main_thread;
static void where(const char* who, HANDLE t);
static DWORD WINAPI where_main(LPVOID who) { where((const char*)who, g_main_thread); return 0; }
static LONG CALLBACK crash(EXCEPTION_POINTERS* ep) {
    static volatile LONG once;
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    HMODULE hm;
    /* Page heap (gflags) stops at a bad heap block with a breakpoint. */
    if (r->ExceptionCode == EXCEPTION_BREAKPOINT || r->ExceptionCode == 0xC0000374u) {
        log_flush();
        uint32_t* sp = (uint32_t*)(uintptr_t)ep->ContextRecord->Esp;
        fprintf(stderr, "\n=== heap stop, stack:");
        for (int i = 0; i < 48; i++) fprintf(stderr, " %08X", sp[i]);
        fprintf(stderr, "\n");
        HANDLE h = CreateThread(NULL, 0, where_main, "heap stop", 0, NULL);
        WaitForSingleObject(h, 3000);
        native32_dump_icalls(16);
        fflush(stderr);
        TerminateProcess(GetCurrentProcess(), 5);
    }
    if ((r->ExceptionCode & 0xF0000000u) != 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    /* A fault inside a DLL is its own business first (drivers probe with __try). */
    /* (Heap corruption is found in ntdll, long after somebody made it.) */
    if (r->ExceptionCode != 0xC0000374u && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)r->ExceptionAddress, &hm) && hm != GetModuleHandleA(NULL))
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedExchange(&once, 1)) { Sleep(5000); TerminateProcess(GetCurrentProcess(), 3); }
    fprintf(stderr, "\n=== fault 0x%08lX at %p, thread %lu ===\n", r->ExceptionCode, r->ExceptionAddress,
            GetCurrentThreadId());
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2) {
        uint32_t at = (uint32_t)r->ExceptionInformation[1];
        fprintf(stderr, "  %s of 0x%08X\n", r->ExceptionInformation[0] == 0 ? "read" :
                r->ExceptionInformation[0] == 1 ? "write" : "execute", at);
    }
    fprintf(stderr, "  in lifted sub_%08X, last native call %s\n", g_cur_func, g_cur_import);
    fprintf(stderr, "  eax=%08X ecx=%08X edx=%08X ebx=%08X esp=%08X ebp=%08X esi=%08X edi=%08X\n",
            g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    native32_dump_icalls(12);
    log_flush();
    recomp_trace_flush();
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}


/* Where a thread is: the module it runs in and the lifted functions whose
 * return addresses are on its stack, innermost first. */
static void where(const char* who, HANDLE t) {
    CONTEXT c = { CONTEXT_CONTROL };
    MEMORY_BASIC_INFORMATION mi;
    HMODULE m = NULL;
    char mod[MAX_PATH] = "?";
    uint32_t lo = (uint32_t)(uintptr_t)GetModuleHandleA(NULL), hi = lo + ((IMAGE_NT_HEADERS32*)(uintptr_t)(lo + MEM32(lo + 0x3C)))->OptionalHeader.SizeOfImage;
    if (!t || SuspendThread(t) == (DWORD)-1) return;
    if (GetThreadContext(t, &c) && VirtualQuery((void*)(uintptr_t)c.Esp, &mi, sizeof mi)) {
        static uint32_t found[4000];
        int nf = 0;
        uint32_t end = (uint32_t)(uintptr_t)mi.BaseAddress + (uint32_t)mi.RegionSize;
        for (uint32_t p = c.Esp; p < end && nf < 4000; p += 4) if (MEM32(p) > lo && MEM32(p) < hi) found[nf++] = MEM32(p);
        ResumeThread(t);
        if (GetModuleHandleExA(6, (LPCSTR)(uintptr_t)c.Eip, &m)) GetModuleBaseNameA(GetCurrentProcess(), m, mod, sizeof mod);
        fprintf(stderr, "[where] %s: %s+0x%lX;", who, mod, c.Eip - (uint32_t)(uintptr_t)m);
        for (int i = 0, shown = 0; i < nf && shown < 16; i++) {
            uint32_t va = 0, best = 0;
            for (uint32_t k = 0; k < recomp_dispatch_count; k++) {
                uint32_t f = (uint32_t)(uintptr_t)recomp_dispatch_table[k].func;
                if (f <= found[i] && f > best) best = f, va = recomp_dispatch_table[k].address;
            }
            if (best && found[i] - best < 0x20000) fprintf(stderr, " sub_%08X+%X", va, found[i] - best), shown++;
        }
        fprintf(stderr, "\n");
    } else ResumeThread(t);
}

static DWORD WINAPI watchdog(LPVOID unused) {
    (void)unused;
    Sleep(g_watchdog_s * 1000);
    log_flush();
    fprintf(stderr, "\n[watchdog] %lu s: in sub_%08X, last native call %s, %u indirect calls, %ld draws\n",
            g_watchdog_s, g_cur_func, g_cur_import, g_icall_count, softdd_frames);
    where("main", g_main_thread);
    recomp_trace_flush();
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}

static DWORD WINAPI fps_thread(LPVOID unused) {
    (void)unused;
    for (LONG last = 0, lp = 0;;) {
        Sleep(5000);
        LONG now = softdd_frames, p = g_pumps;
        say("[5s] %.1f s: %ld draws, %ld message polls, %ld messages (last %lX), effects' peak %ld, CD %s track %d sector %u\n", secs(), now - last, p - lp,
            InterlockedExchange(&g_msgs, 0), g_last_msg,
            InterlockedExchange(&g_snd_peak, 0), cdda_playing() ? "playing" : "stopped", cdda_tracks() ? cdda_track_of(cdda_pos()) : 0, cdda_pos());
        if (p == lp && p) where("main, no poll in 5 s", g_main_thread);
        last = now, lp = p;
    }
}

/* ---- the script: what a player does -----------------------------------------
 * --script FILE runs these lines in order; --mailbox FILE is polled, taken and
 * run the same way, so a run can be driven from outside. X Y are the game's own
 * pixels: with a window they go through the presenter's mapping like a player's.
 *   wait S | click X Y | rclick X Y | dclick X Y | move X Y | drag X Y X2 Y2
 *   down X Y | up X Y (the left button held and let go)
 *   key VK (hex or decimal) | ckey VK (with Ctrl) | type TEXT
 *   shot FILE.bmp | peek ADDR N (dwords) | until ADDR OP VALUE S (OP = > <, at most S seconds)
 *   winshot FILE.bmp (the next frame in the window, as the presenter drew it)
 *   size W H | where | quit                                                     */
static void mouse(UINT m, int x, int y) {
    WPARAM b = (g_keydown[VK_LBUTTON] ? MK_LBUTTON : 0) | (g_keydown[VK_RBUTTON] ? MK_RBUTTON : 0);
    if (g_game_proc) {
        present_rect r;
        picture(&r);
        x = r.left + (2 * x + 1) * (r.right - r.left) / (2 * shown_w());
        y = r.top + (2 * y + 1) * (r.bottom - r.top) / (2 * 480);
    } else g_cur_x = x, g_cur_y = y;
    if (g_wnd) PostMessageA(g_wnd, m, b, MAKELPARAM(x, y));
}
static void click(int right, int x, int y, int ms) {
    int vk = right ? VK_RBUTTON : VK_LBUTTON;
    mouse(WM_MOUSEMOVE, x, y);
    Sleep(120);
    g_keydown[vk] = 1, mouse(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, x, y);
    Sleep(ms);
    g_keydown[vk] = 0, mouse(right ? WM_RBUTTONUP : WM_LBUTTONUP, x, y);
}
static void press(int vk, int ctrl) {
    LPARAM lp = 1 | (LPARAM)MapVirtualKeyA(vk, 0) << 16;
    if (ctrl) g_keydown[VK_CONTROL] = 1, PostMessageA(g_wnd, WM_KEYDOWN, VK_CONTROL, 0x1D0001);
    PostMessageA(g_wnd, WM_KEYDOWN, vk, lp);      /* TranslateMessage makes the WM_CHAR */
    Sleep(60);
    PostMessageA(g_wnd, WM_KEYUP, vk, lp | 0xC0000000);
    if (ctrl) g_keydown[VK_CONTROL] = 0, PostMessageA(g_wnd, WM_KEYUP, VK_CONTROL, 0xC01D0001);
    Sleep(60);
}
void present_d3d_shot(const char* path);
static int readable(uint32_t a) { return !IsBadReadPtr((void*)(uintptr_t)a, 4); }
static void run_line(char* l) {
    char op[16], o[4], s[MAX_PATH];
    int x, y, x2, y2, at = 0;
    unsigned a, n;
    double t;
    l[strcspn(l, "\r\n")] = 0;
    if (sscanf(l, "%15s%n", op, &at) != 1 || op[0] == '#') return;
    const char* r = l + at;
    if (g_fps) say("[script] %.2f s: %s\n", secs(), l);
    if (!strcmp(op, "wait") && sscanf(r, "%lf", &t) == 1) Sleep((DWORD)(t * 1000));
    else if (!strcmp(op, "click") && sscanf(r, "%d %d", &x, &y) == 2) click(0, x, y, 120);
    else if (!strcmp(op, "rclick") && sscanf(r, "%d %d", &x, &y) == 2) click(1, x, y, 120);
    else if (!strcmp(op, "dclick") && sscanf(r, "%d %d", &x, &y) == 2) {
        click(0, x, y, 60), Sleep(60);
        g_keydown[VK_LBUTTON] = 1, mouse(WM_LBUTTONDBLCLK, x, y), Sleep(60), g_keydown[VK_LBUTTON] = 0, mouse(WM_LBUTTONUP, x, y);
    }
    else if (!strcmp(op, "move") && sscanf(r, "%d %d", &x, &y) == 2) mouse(WM_MOUSEMOVE, x, y);
    else if (!strcmp(op, "down") && sscanf(r, "%d %d", &x, &y) == 2) mouse(WM_MOUSEMOVE, x, y), Sleep(120), g_keydown[VK_LBUTTON] = 1, mouse(WM_LBUTTONDOWN, x, y);
    else if (!strcmp(op, "up") && sscanf(r, "%d %d", &x, &y) == 2) g_keydown[VK_LBUTTON] = 0, mouse(WM_LBUTTONUP, x, y);
    else if (!strcmp(op, "drag") && sscanf(r, "%d %d %d %d", &x, &y, &x2, &y2) == 4) {
        mouse(WM_MOUSEMOVE, x, y), Sleep(120);
        g_keydown[VK_LBUTTON] = 1, mouse(WM_LBUTTONDOWN, x, y);
        for (int k = 1; k <= 25; k++) Sleep(20), mouse(WM_MOUSEMOVE, x + (x2 - x) * k / 25, y + (y2 - y) * k / 25);
        Sleep(100);
        g_keydown[VK_LBUTTON] = 0, mouse(WM_LBUTTONUP, x2, y2);
    }
    else if ((!strcmp(op, "key") || !strcmp(op, "ckey")) && sscanf(r, "%i", &x) == 1) press(x & 255, op[0] == 'c');
    else if (!strcmp(op, "type")) { for (r += *r == ' '; *r; r++) press(VkKeyScanA(*r) & 255, 0); }
    else if (!strcmp(op, "shot") && sscanf(r, " %259[^\n]", s) == 1) softdd_shot(s);
    else if (!strcmp(op, "peek") && sscanf(r, "%x %u", &a, &n) == 2) {
        char b[300] = "";
        for (unsigned i = 0; i < n && i < 16 && readable(a + 4 * i); i++) sprintf(b + strlen(b), " %08X", MEM32(a + 4 * i));
        say("[peek] %.2f s: %08X:%s\n", secs(), a, b);
    }
    else if (!strcmp(op, "dump") && sscanf(r, "%x %x %n", &a, &n, &x) == 2) {
        FILE* h = fopen(r + x, "wb");
        if (h && readable(a) && readable(a + n - 1)) fwrite((void*)(uintptr_t)ADDR(a), 1, n, h);
        if (h) fclose(h);
    }
    else if (!strcmp(op, "until") && sscanf(r, "%x %1[=<>] %i %lf", &a, o, &x, &t) == 4) {
        for (double end = secs() + t;; Sleep(20)) {
            int v = readable(a) ? (int)MEM32(a) : 0;
            if (o[0] == '=' ? v == x : o[0] == '<' ? v < x : v > x) break;
            if (secs() > end) { say("[script] %.2f s: gave up on: %s (it is %d)\n", secs(), l, v); break; }
        }
    }
    else if (!strcmp(op, "size") && sscanf(r, "%d %d", &x, &y) == 2) present_resize(x, y);
    else if (!strcmp(op, "winshot") && sscanf(r, "%259s", s) == 1) present_d3d_shot(s);
    else if (!strcmp(op, "where")) where("main", g_main_thread);
    else if (!strcmp(op, "quit")) { Sleep(300); log_flush(); fflush(NULL); TerminateProcess(GetCurrentProcess(), 0); }
    else say("[script] not understood: %s\n", l);
}
static int run_file(const char* path) {
    static char line[400];
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) run_line(line);
    fclose(f);
    return 1;
}
static char g_script[MAX_PATH], g_mailbox[MAX_PATH];
static DWORD WINAPI script_thread(LPVOID unused) {
    char taken[MAX_PATH + 8];
    (void)unused;
    while (!g_wnd || !softdd_frames) Sleep(20);
    if (g_script[0] && !run_file(g_script)) fprintf(stderr, "cannot read %s\n", g_script);
    sprintf(taken, "%s.run", g_mailbox);
    while (g_mailbox[0]) {
        Sleep(50);
        if (MoveFileExA(g_mailbox, taken, MOVEFILE_REPLACE_EXISTING)) run_file(taken), DeleteFileA(taken);
    }
    return 0;
}

static int hocp_main(int argc, char** argv) {
    const char *game = "game", *cd = NULL;
    char yes[8] = "0";
    int run = 0;
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 1; i < argc; i++) {
        int rc;
        if (!strcmp(argv[i], "--headless") && (rc = native32_headless()) >= 0) return rc;
    }
    setvbuf(stdout, NULL, _IOFBF, 1 << 16);         /* the log, above */
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--classic")) g_classic = 1;
    if (g_classic) present_title.section = "classic", present_title.scale = PRESENT_INTEGER;   /* settings of its own */
    present_load_settings();
    softdd_width = shown_w;
    if (!g_classic) present_ini_get(present_title.section, "wide", "0", yes, sizeof yes), g_wide = g_wide_next = atoi(yes);
    for (int i = 1; i < argc; i++) {
        const char* a = argv[i];
        int more = i + 1 < argc, n = recomp_trace_arg(argc, argv, i);
        if (n) { i += n - 1; continue; }
        if (present_arg(argc, argv, &i)) continue;
        if (!strcmp(a, "--run")) run = 1;
        else if (!strcmp(a, "--classic")) ;   /* above */
        else if (!strcmp(a, "--headless")) softdd_headless = 1;
        else if (!strcmp(a, "--game") && more) game = argv[++i];
        else if (!strcmp(a, "--cd") && more) cd = argv[++i];
        else if (!strcmp(a, "--watchdog") && more) g_watchdog_s = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(a, "--log")) g_fps = 1;
        else if (!strcmp(a, "--script") && more) GetFullPathNameA(argv[++i], MAX_PATH, g_script, NULL), g_scripted = 1;
        else if (!strcmp(a, "--mailbox") && more) GetFullPathNameA(argv[++i], MAX_PATH, g_mailbox, NULL), g_scripted = 1;
        else if (!strcmp(a, "--guard")) {
            native32_redirect("HeapAlloc", (void*)cp_HeapAlloc);
            native32_redirect("HeapFree", (void*)cp_HeapFree);
            native32_redirect("HeapReAlloc", (void*)cp_HeapReAlloc);
            native32_redirect("HeapSize", (void*)cp_HeapSize);
        }
        else if (!strcmp(a, "--present")) g_hidden = 1;
        else if (!strcmp(a, "--wide")) g_wide = 1;
        else if (!strcmp(a, "--narrow")) g_wide = 0;
        else if (!strcmp(a, "--fastest") && more) g_fastest_ms = atoi(argv[++i]);
        else if (!strcmp(a, "--native-trace")) native32_trace_native = 1;
        else {
            printf("usage: capplus --run [--game game] [--cd DISC.CUE] [--classic] [--scale NAME] [--look natural|vivid]\n"
                   "       [--wide] [--fullscreen] [--windowed] [--no-pad] [--fastest MS]\n"
                   "       [--headless [--present]] [--watchdog S] [--log] [--script FILE] [--mailbox FILE] [--native-trace] [--guard]\n");
            recomp_trace_help();
            return !strcmp(a, "--help") || !strcmp(a, "-h") ? 0 : 1;
        }
    }
    if (g_classic) g_wide = 0;
    char exe_full[MAX_PATH], line[MAX_PATH + 32], cue[MAX_PATH];
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    g_qpf = f.QuadPart;
    g_t0 = now_q();
    GetFullPathNameA(game, MAX_PATH, g_game_dir, NULL);
    _snprintf(cue, sizeof cue - 1, "%s", cd ? cd : g_game_dir);
    cue[sizeof cue - 1] = 0;
    _snprintf(exe_full, sizeof exe_full - 1, "%s\\" EXE_NAME, g_game_dir);
    exe_full[sizeof exe_full - 1] = 0;
    native32_hold_image(exe_full, EXE_BASE);

    native32_init();
    timeBeginPeriod(1);             /* the breaths of cp_PeekMessageA */
    if (g_hidden) softdd_headless = 0;
    softdd_presenter = !softdd_headless;
    if (!softdd_headless) present_dpi_aware();
    sound_hooks();
    if (g_present.muted) set_mute(1);

    static const struct { const char* name; void* fn; } redir[] = {
        { "DirectDrawCreate", (void*)cp_DirectDrawCreate }, { "MessageBoxA", (void*)cp_MessageBoxA },
        { "ExitProcess", (void*)cp_ExitProcess }, { "GetDriveTypeA", (void*)cp_GetDriveTypeA },
        { "CreateFileA", (void*)cp_CreateFileA }, { "FindFirstFileA", (void*)cp_FindFirstFileA },
        { "FindClose", (void*)cp_FindClose },
        { "mmioOpenA", (void*)cp_mmioOpenA },
        { "CreateWindowExA", (void*)cp_CreateWindowExA }, { "SetCursorPos", (void*)cp_SetCursorPos },
        { "GetSystemMetrics", (void*)cp_GetSystemMetrics }, { "GetForegroundWindow", (void*)cp_GetForegroundWindow },
        { "PeekMessageA", (void*)cp_PeekMessageA }, { "GetKeyState", (void*)cp_GetKeyState },
        { "ShowCursor", (void*)cp_ShowCursor }, { "InvalidateRect", (void*)cp_InvalidateRect },
    };
    for (int i = 0; i < (int)(sizeof redir / sizeof redir[0]); i++) native32_redirect(redir[i].name, redir[i].fn);
    native32_cdaudio(cue);          /* the music; it says so when there is no CUE */
    _snprintf(line, sizeof line - 1, "\"%s\"", exe_full);
    line[sizeof line - 1] = 0;
    native32_set_command_line(line);
    AddVectoredExceptionHandler(0, crash);
    printf("Capitalism Plus recomp host: %u lifted functions, %s\n", recomp_dispatch_count, exe_full);
    if (!native32_modules_map(g_game_dir, g_game_dir, g_mods, 1)) {
        fprintf(stderr, "cannot map %s\n", exe_full);
        return 1;
    }
    int missing = native32_modules_bind(NULL, 0);
    if (missing) fprintf(stderr, "warning: %d imports unresolved\n", missing);
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(uintptr_t)(EXE_BASE + MEM32(EXE_BASE + 0x3C));
    uint32_t entry = EXE_BASE + nt->OptionalHeader.AddressOfEntryPoint;
    if (nt->FileHeader.TimeDateStamp != 0x3365FE9Cu) { fprintf(stderr, "not the CAPWIN.EXE this was built from\n"); return 1; }
    CloseHandle(CreateThread(NULL, 0, log_thread, NULL, 0, NULL));
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    if (!run) {
        printf("(dry run: mapped and bound; --run enters 0x%08X)\n", entry);
        return missing ? 1 : 0;
    }
    if (!SetCurrentDirectoryA(g_game_dir)) { fprintf(stderr, "cannot enter %s\n", g_game_dir); return 1; }
    if (g_watchdog_s) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    if (g_fps) CloseHandle(CreateThread(NULL, 0, fps_thread, NULL, 0, NULL));
    if (g_scripted) CloseHandle(CreateThread(NULL, 0, script_thread, NULL, 0, NULL));
    if (!native32_attach_imports(EXE_BASE)) return 1;
    native32_call_guest(entry, 0, NULL);
    log_flush();
    return (int)g_eax;
}

/* Lifted code runs on the host's C stack and nests deeply, so it gets 16 MB on
 * a thread of its own; the first thread is linked with 256 KB (CMakeLists.txt)
 * so its stack fits below the image (native32_hold_image). */
static int g_argc;
static char** g_argv;
static DWORD WINAPI hocp_thread(LPVOID unused) { (void)unused; return (DWORD)hocp_main(g_argc, g_argv); }

int main(int argc, char** argv) {
    DWORD code = 1;
    g_argc = argc;
    g_argv = argv;
    HANDLE t = CreateThread(NULL, 16u << 20, hocp_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    GetExitCodeThread(t, &code);
    return (int)code;
}
