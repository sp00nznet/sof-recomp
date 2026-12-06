/*
 * Soldier of Fortune (Platinum Edition 1.07f) - static recompilation host.
 *
 * A 32-bit host on pcrecomp's runtime/native32 (the native bridge, callbacks,
 * machine lock) and its shared module loader (modules32.c). SoF is Quake II's
 * engine extended by Raven: SoF.exe loads the renderer (ref_gl.dll), the game
 * (base/gamex86.dll), the player code (base/player.dll) and the sound driver
 * (Defsnd.dll) with LoadLibrary and trades function tables with them. All
 * five are lifted; each is mapped at the base Raven linked it at (no two
 * overlap) and the engine's LoadLibrary gets the lifted one back. opengl32,
 * which ref_gl loads by hand, and FFC10 (Immersion's force feedback) load
 * natively.
 *
 * The host is linked at the default 0x00400000 (CMakeLists.txt): the guest
 * lives at 0x20000000..0x6005B000, held from process start
 * (native32_hold_image / native32_hold_range).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "native32.h"
#include "recomp_trace.h"
#include "sof.h"

#define ARG(n) MEM32(g_esp + 4 + 4 * (n))
#define EXE_BASE 0x20000000u

/* Same names and bases as tools/modules.py. */
static native32_module_t g_mods[] = {
    { "SoF.exe",     EXE_BASE },
    { "ref_gl.dll",  0x30000000u },
    { "player.dll",  0x40000000u },
    { "gamex86.dll", 0x50000000u },
    { "Defsnd.dll",  0x60000000u },
};
#define NMODS ((int)(sizeof g_mods / sizeof g_mods[0]))

static char g_game_dir[MAX_PATH];
static DWORD g_watchdog_s;
int g_headless;                  /* the --headless child: on a desktop of its own */
int g_gltrace;                   /* --gltrace: the windows and GL contexts */

/* ---- shims (stdcall, inside the lifted model) --------------------------- */

static void shim_MessageBoxA(void) {
    fprintf(stderr, "[messagebox] %s: %s\n", ARG(2) ? (char*)(uintptr_t)ARG(2) : "",
            ARG(1) ? (char*)(uintptr_t)ARG(1) : "");
    recomp_dump_trace("messagebox");
    g_eax = IDOK;
    g_esp += 4 + 4 * 4;
}

/* The guest's command line: "SoF.exe" and whatever follows "--" on the
 * host's (+set vid_fullscreen 0, +map ...). */
static char g_cmdline[2048];
static void shim_GetCommandLineA(void) {
    g_eax = (uint32_t)(uintptr_t)g_cmdline;
    g_esp += 4;
}

/* Nothing the engine starts is run: that would be an original program. */
static void shim_CreateProcessA(void) {
    const char* app = (const char*)(uintptr_t)ARG(0);
    const char* cmd = (const char*)(uintptr_t)ARG(1);
    printf("[host] CreateProcessA \"%s\" \"%s\" from sub_%08X: refused\n", app ? app : "", cmd ? cmd : "", g_cur_func);
    SetLastError(ERROR_ACCESS_DENIED);
    g_eax = 0;
    g_esp += 4 + 10 * 4;
}

static void shim_ExitProcess(void) {
    printf("[host] ExitProcess(%u) from sub_%08X\n", ARG(0), g_cur_func);
    fflush(stdout);
    ExitProcess(ARG(0));
}

/* The engine's sound driver: snd_dll, Defsnd.dll unless it finds A3D 2.0 or
 * EAX 2.0 and picks A3Dsnd.dll or EAXSnd.dll (sub_20055C20), or the player
 * named one. Only Defsnd is lifted, and an original never runs: those two get
 * the lifted Defsnd, which exports everything the engine asks either for
 * (their SNDEAX_ and S_A3D_ extras are looked up but optional). Every other
 * name is native32's loader's way: a lifted module, else the DLL itself. */
static void shim_LoadLibraryA(void) {
    const char* nm = (const char*)(uintptr_t)ARG(0);
    const char* file = nm;
    for (const char* c = nm; *c; c++) if (*c == '\\' || *c == '/' || *c == ':') file = c + 1;
    native32_module_t* m = native32_module_by_name(nm);
    if (!m && (!_stricmp(file, "a3dsnd.dll") || !_stricmp(file, "eaxsnd.dll"))) {
        printf("[host] %s is not lifted: the lifted Defsnd.dll instead\n", file);
        m = native32_module_by_name("Defsnd.dll");
    }
    g_eax = m ? (native32_attach(m->base) ? m->base : 0) : (uint32_t)(uintptr_t)LoadLibraryA(nm);
    g_esp += 8;
}

static native32_shim_t g_shims[] = {
    { "LoadLibraryA", shim_LoadLibraryA },
    { "ExitProcess", shim_ExitProcess },
    { "CreateProcessA", shim_CreateProcessA },
    { "GetCommandLineA", shim_GetCommandLineA },
    { "MessageBoxA", shim_MessageBoxA },
};

/* ---- diagnostics ---------------------------------------------------------- */

void recomp_not_lifted(uint32_t va) {
    fprintf(stderr, "\n[not-lifted] sub_%08X  (called from 0x%08X)\n", va, g_cur_func);
    recomp_dump_trace("not-lifted");
    native32_dump_icalls(8);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 2);
}

recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }

/* --conlog (a -DSOF_TRACE=ON build): the engine's console on stdout. Every
 * line goes through SoF.exe's exported Com_Printf / Com_DPrintf (fmt, ...),
 * Com_Error (code, fmt, ...) or Sys_Error (fmt, ...), cdecl; the guest's
 * va_list is 32-bit stack slots, this x86 host's own layout. */
#define COM_PRINTF  0x2001C6E0u
#define COM_DPRINTF 0x2001C8E0u
#define COM_ERROR   0x2001C9A0u
#define SYS_ERROR   0x20065450u
static void conlog(uint32_t va) {
    int k = va == COM_PRINTF || va == COM_DPRINTF || va == SYS_ERROR ? 1 : va == COM_ERROR ? 2 : 0;
    if (!k) return;
    char buf[1024];
    _vsnprintf(buf, sizeof buf - 1, (const char*)(uintptr_t)MEM32(g_esp + 4 * k), (va_list)(uintptr_t)(g_esp + 4 * k + 4));
    buf[sizeof buf - 1] = 0;
    size_t n = strlen(buf);
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = 0;
    printf("[con]%s %s\n", va == COM_ERROR ? " ERROR" : va == SYS_ERROR ? " SYS_ERROR" : va == COM_DPRINTF ? " (d)" : "", buf);
}

/* The function-entry hook (a -DSOF_TRACE=ON build): --conlog, --sndlog. */
static int g_conlog, g_sndlog;
static void trace_hook(uint32_t va) {
    if (g_conlog) conlog(va);
    if (g_sndlog) sound_event(va);
}

static const char* module_of(uint32_t va) {
    for (int i = 0; i < NMODS; i++) {
        uint32_t b = g_mods[i].base;
        if (va >= b && native32_in_guest(b) &&
            va < b + ((IMAGE_NT_HEADERS32*)(uintptr_t)(b + MEM32(b + 0x3C)))->OptionalHeader.SizeOfImage)
            return g_mods[i].name;
    }
    return "";
}

static LONG CALLBACK crash(EXCEPTION_POINTERS* ep) {
    static volatile LONG once;
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    HMODULE hm;
    if ((r->ExceptionCode & 0xF0000000u) != 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    /* A fault inside a Windows DLL is its own business first (the GL driver
     * probes with __try); only the host (lifted code) and code outside any module. */
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)r->ExceptionAddress, &hm) && hm != GetModuleHandleA(NULL))
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedExchange(&once, 1)) { Sleep(5000); TerminateProcess(GetCurrentProcess(), 3); }
    fprintf(stderr, "\n=== fault 0x%08lX at %p, thread %lu ===\n", r->ExceptionCode, r->ExceptionAddress,
            GetCurrentThreadId());
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2)
        fprintf(stderr, "  %s of 0x%08X %s\n", r->ExceptionInformation[0] == 0 ? "read" :
                r->ExceptionInformation[0] == 1 ? "write" : "execute", (uint32_t)r->ExceptionInformation[1],
                module_of((uint32_t)r->ExceptionInformation[1]));
    fprintf(stderr, "  in lifted sub_%08X (%s), last native call %s\n", g_cur_func, module_of(g_cur_func),
            g_cur_import);
    fprintf(stderr, "  eax=%08X ecx=%08X edx=%08X ebx=%08X esp=%08X ebp=%08X esi=%08X edi=%08X\n",
            g_eax, g_ecx, g_edx, g_ebx, g_esp, g_ebp, g_esi, g_edi);
    native32_dump_icalls(12);
    recomp_dump_trace("fault");
    recomp_trace_flush();
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}

static DWORD WINAPI watchdog(LPVOID unused) {
    (void)unused;
    Sleep(g_watchdog_s * 1000);
    fprintf(stderr, "\n[watchdog] %lu s: in sub_%08X (%s), last native call %s, %u indirect calls\n",
            g_watchdog_s, g_cur_func, module_of(g_cur_func), g_cur_import, g_icall_count);
    native32_dump_icalls(8);
    recomp_trace_flush();
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}

/* ---- the window, and --shot S FILE: the frames ref_gl presents ------------
 * ref_gl swaps with opengl32's wglSwapBuffers (looked up by hand, Quake II's
 * qgl) or gdi32's SwapBuffers: both are redirected here, and a due shot reads
 * the back buffer with glReadPixels before the swap. On the private desktop
 * of --headless a GDI copy of the window is black. */
static DWORD g_shot_s[16];
static char g_shot_file[16][MAX_PATH];
static int g_shots;
static volatile LONG g_shot_due = -1;
volatile LONG g_frames;
static volatile HWND g_top;      /* the engine's own top-level window: the last it made */

static BOOL CALLBACK find_window(HWND w, LPARAM out) {
    DWORD pid;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(w)) { *(HWND*)out = w; return FALSE; }
    return TRUE;
}

HWND game_window(void) {
    HWND w = g_top;
    if (!w) EnumWindows(find_window, (LPARAM)&w);
    return w;
}

static void write_bmp(const char* file, int w, int h, const uint8_t* bgr, DWORD stride) {
    BITMAPINFOHEADER bh = { sizeof bh, w, h, 1, 24, BI_RGB };
    BITMAPFILEHEADER fh = { 0x4D42, sizeof fh + sizeof bh + stride * h, 0, 0, sizeof fh + sizeof bh };
    FILE* f = fopen(file, "wb");
    if (!f) return;
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bh, sizeof bh, 1, f);
    fwrite(bgr, stride * h, 1, f);
    fclose(f);
    printf("[shot] %dx%d -> %s\n", w, h, file);
}

typedef void (WINAPI *glReadPixels_t)(int, int, int, int, unsigned, unsigned, void*);
typedef void (WINAPI *glReadBuffer_t)(unsigned);
static void grab_frame(HWND w) {
    LONG due = g_shot_due;
    if (due < 0) return;
    static glReadPixels_t rp;
    static glReadBuffer_t rb;
    if (!rp) {
        HMODULE gl = GetModuleHandleA("opengl32.dll");
        if (!gl) return;
        rp = (glReadPixels_t)GetProcAddress(gl, "glReadPixels");
        rb = (glReadBuffer_t)GetProcAddress(gl, "glReadBuffer");
    }
    RECT r;
    if (!w || !GetClientRect(w, &r)) return;
    int wd = r.right & ~3, h = r.bottom;
    if (wd <= 0 || h <= 0) return;
    uint8_t* px = (uint8_t*)malloc((size_t)wd * h * 3);
    rb(0x0405 /* GL_BACK */);
    rp(0, 0, wd, h, 0x80E0 /* GL_BGR */, 0x1401 /* GL_UNSIGNED_BYTE */, px);
    write_bmp(g_shot_file[due], wd, h, px, (DWORD)wd * 3);
    InterlockedExchange(&g_shot_due, -1);
    free(px);
}

DWORD g_t0;                      /* when the guest was entered */

/* --fps: the frames presented, every 10 seconds. */
static DWORD WINAPI fps_thread(LPVOID unused) {
    (void)unused;
    for (LONG last = 0;;) {
        Sleep(10000);
        LONG n = g_frames;
        printf("[fps] %.1f at %lu s (%ld frames)\n", (n - last) / 10.0, (GetTickCount() - g_t0) / 1000, n);
        last = n;
    }
}

static void frame_done(HDC dc) {
    /* In session 0 (a run over SSH) the GL driver's DC may be no window's. */
    HWND w = WindowFromDC(dc);
    if (!w) w = game_window();
    if (InterlockedIncrement(&g_frames) == 1)
        printf("[host] the first frame at %lu ms, window %p\n", GetTickCount() - g_t0, (void*)w);
    grab_frame(w);
}

/* After the swap: the remaster's bars cleared, the pad read. */
static void frame_after(void) {
    remaster_frame();
    pad_frame(game_window());
}

static BOOL WINAPI host_SwapBuffers(HDC dc) {
    frame_done(dc);
    BOOL r = SwapBuffers(dc);
    frame_after();
    return r;
}

typedef BOOL (WINAPI *wglSwapBuffers_t)(HDC);
static BOOL WINAPI host_wglSwapBuffers(HDC dc) {
    static wglSwapBuffers_t real;
    if (!real) real = (wglSwapBuffers_t)GetProcAddress(LoadLibraryA("opengl32.dll"), "wglSwapBuffers");
    frame_done(dc);
    BOOL r = real(dc);
    frame_after();
    return r;
}

typedef BOOL (WINAPI *wglMakeCurrent_t)(HDC, HGLRC);
static BOOL WINAPI host_wglMakeCurrent(HDC dc, HGLRC rc) {
    static wglMakeCurrent_t real;
    if (!real) real = (wglMakeCurrent_t)GetProcAddress(LoadLibraryA("opengl32.dll"), "wglMakeCurrent");
    BOOL r = real(dc, rc);
    if (g_gltrace) printf("[gl] wglMakeCurrent(%p, %p) = %d (error %lu), window %p\n", (void*)dc, (void*)rc, r,
                          r ? 0 : GetLastError(), (void*)WindowFromDC(dc));
    return r;
}

typedef HGLRC (WINAPI *wglCreateContext_t)(HDC);
static HGLRC WINAPI host_wglCreateContext(HDC dc) {
    static wglCreateContext_t real;
    if (!real) real = (wglCreateContext_t)GetProcAddress(LoadLibraryA("opengl32.dll"), "wglCreateContext");
    HGLRC r = real(dc);
    if (g_gltrace) printf("[gl] wglCreateContext(%p) = %p (error %lu)\n", (void*)dc, (void*)r, r ? 0 : GetLastError());
    return r;
}

static int WINAPI host_ChoosePixelFormat(HDC dc, const PIXELFORMATDESCRIPTOR* want) {
    int r = ChoosePixelFormat(dc, want);
    if (g_gltrace) printf("[gl] ChoosePixelFormat(%p: flags %08lX color %d depth %d) = %d (error %lu)\n", (void*)dc,
                          (unsigned long)want->dwFlags, want->cColorBits, want->cDepthBits, r, r ? 0 : GetLastError());
    return r;
}
static BOOL WINAPI host_SetPixelFormat(HDC dc, int fmt, const PIXELFORMATDESCRIPTOR* want) {
    PIXELFORMATDESCRIPTOR d = { sizeof d };
    int n = DescribePixelFormat(dc, fmt, sizeof d, &d);
    BOOL r = SetPixelFormat(dc, fmt, want);
    if (g_gltrace) printf("[gl] SetPixelFormat(%p, %d of %d: flags %08lX color %d depth %d) = %d (error %lu)\n",
                          (void*)dc, fmt, n, (unsigned long)d.dwFlags, d.cColorBits, d.cDepthBits, r, r ? 0 : GetLastError());
    return r;
}
static int WINAPI host_GetDeviceCaps(HDC dc, int what) {
    int r = GetDeviceCaps(dc, what);
    if (g_gltrace) printf("[gl] GetDeviceCaps(%p, %d) = %d\n", (void*)dc, what, r);
    return r;
}

/* Windowed only: a full-screen mode change is accepted and not made. */
static LONG WINAPI host_ChangeDisplaySettingsA(DEVMODEA* dm, DWORD flags) {
    if (g_gltrace) printf("[gl] ChangeDisplaySettingsA(%p, %lu): not made\n", (void*)dm, (unsigned long)flags);
    return DISP_CHANGE_SUCCESSFUL;
}

static HWND WINAPI host_CreateWindowExA(DWORD ex, LPCSTR cls, LPCSTR name, DWORD style, int x, int y, int w,
                                        int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    /* --headless: never shown; a maximized window refuses wglMakeCurrent in
     * session 0 (Tribes 2's bring-up). */
    if (g_headless) style &= ~(WS_VISIBLE | WS_MAXIMIZE);
    HWND r = CreateWindowExA(ex, cls, name, style, x, y, w, h, parent, menu, inst, param);
    if (r && !parent) {
        g_top = r;
        remaster_window(r, style);
    }
    if (g_gltrace)
        printf("[host] CreateWindowExA \"%s\" %dx%d style %08lX -> %p\n",
               name && (uintptr_t)name > 0xFFFF ? name : "", w, h, (unsigned long)style, (void*)r);
    return r;
}

static BOOL WINAPI host_ShowWindow(HWND w, int how) {
    if (g_headless && how != SW_HIDE) return IsWindowVisible(w);
    return ShowWindow(w, how);
}

static BOOL WINAPI host_DestroyWindow(HWND w) {
    if (w == g_top) g_top = NULL;
    return DestroyWindow(w);
}

static DWORD WINAPI shot_thread(LPVOID unused) {
    (void)unused;
    DWORD t0 = GetTickCount();
    for (int i = 0; i < g_shots; i++) {
        DWORD at = t0 + g_shot_s[i] * 1000, now = GetTickCount();
        if (at > now) Sleep(at - now);
        InterlockedExchange(&g_shot_due, i);
        for (int k = 0; k < 150 && g_shot_due >= 0; k++) Sleep(20);
        if (InterlockedExchange(&g_shot_due, -1) >= 0) printf("[shot] no frame presented in 3 s\n");
    }
    return 0;
}

/* ---- --key VK@S[+MS], --click X,Y@S, --mouse DX,DY@S[+MS] ----------------
 * Input posted to the game window, each at its time (one thread each).
 * Posted, not SendInput: under --headless the window is on a desktop of its
 * own, and SendInput would type into the user's session. The engine reads
 * keys from WM_KEYDOWN / WM_KEYUP (the scancode in lParam) and the buttons
 * from WM_xBUTTONDOWN.
 *
 * The mouse moves from GetCursorPos: each frame the engine (sub_2004A420)
 * takes the cursor's distance from the window's centre, adds it 1:1 to the
 * menu cursor (clamped to the screen) or turns the view by it, and puts the
 * cursor back with SetCursorPos. A private desktop has no cursor of its own,
 * so under --headless both are the host's: a virtual cursor, and a move
 * waiting for the next GetCursorPos. A --click first moves far up and left
 * (the menu cursor stops at 0,0), then by X,Y, so it lands on X,Y of the
 * 640x480 menu. */
enum { IN_KEY, IN_CLICK, IN_MOUSE };
static struct { int kind, x, y; WORD vk; DWORD at, ms; } g_input[64];
static int g_ninput;
static DWORD g_input_t0;
static volatile LONG g_cur_x, g_cur_y, g_move_x, g_move_y;

static BOOL WINAPI host_GetCursorPos(POINT* p) {
    if (!g_headless && !GetCursorPos(p)) return FALSE;
    if (g_headless) p->x = g_cur_x + InterlockedExchange(&g_move_x, 0), p->y = g_cur_y + InterlockedExchange(&g_move_y, 0);
    p->x += InterlockedExchange(&g_pad_dx, 0);   /* the pad's sticks (pad.c) */
    p->y += InterlockedExchange(&g_pad_dy, 0);
    return TRUE;
}
static BOOL WINAPI host_SetCursorPos(int x, int y) {
    if (!g_headless) return SetCursorPos(x, y);
    InterlockedExchange(&g_cur_x, x);
    InterlockedExchange(&g_cur_y, y);
    return TRUE;
}

/* Wait until the engine has taken the move (a frame or so). */
static void mouse_move(int dx, int dy) {
    InterlockedExchangeAdd(&g_move_x, dx);
    InterlockedExchangeAdd(&g_move_y, dy);
    for (int k = 0; k < 200 && (g_move_x || g_move_y); k++) Sleep(10);
}

static DWORD WINAPI input_one(LPVOID arg) {
    int i = (int)(intptr_t)arg;
    DWORD at = g_input_t0 + g_input[i].at, now = GetTickCount(), ms = g_input[i].ms;
    if (at > now) Sleep(at - now);
    HWND w = game_window();
    if (!w) { printf("[input] no window\n"); return 0; }
    if (g_input[i].kind == IN_KEY) {
        WORD vk = g_input[i].vk;
        UINT sc = MapVirtualKeyA(vk, 0);
        DWORD ext = (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE;
        LPARAM lp = 1 | ((LPARAM)sc << 16) | (ext ? 1 << 24 : 0);
        PostMessageA(w, WM_KEYDOWN, vk, lp);
        Sleep(ms);
        PostMessageA(w, WM_KEYUP, vk, lp | 0xC0000000);
        printf("[key] 0x%02X for %lu ms at %lu ms\n", vk, ms, GetTickCount() - g_input_t0);
    } else if (g_input[i].kind == IN_MOUSE) {
        int steps = ms / 50 ? ms / 50 : 1;     /* spread over the time, a step every 50 ms */
        for (int k = 0; k < steps; k++) {
            InterlockedExchangeAdd(&g_move_x, g_input[i].x / steps);
            InterlockedExchangeAdd(&g_move_y, g_input[i].y / steps);
            Sleep(50);
        }
        printf("[mouse] %d,%d over %lu ms at %lu ms\n", g_input[i].x, g_input[i].y, ms, GetTickCount() - g_input_t0);
    } else {
        LPARAM xy = MAKELPARAM(g_input[i].x, g_input[i].y);
        mouse_move(-4000, -4000);
        mouse_move(g_input[i].x, g_input[i].y);
        PostMessageA(w, WM_MOUSEMOVE, 0, xy);
        Sleep(100);
        PostMessageA(w, WM_LBUTTONDOWN, MK_LBUTTON, xy);
        Sleep(ms);
        PostMessageA(w, WM_LBUTTONUP, 0, xy);
        printf("[click] %d,%d at %lu ms\n", g_input[i].x, g_input[i].y, GetTickCount() - g_input_t0);
    }
    return 0;
}

static int add_input(const char* spec, int kind) {
    const char* at = strchr(spec, '@');
    const char* plus = at ? strchr(at, '+') : NULL;
    if (!at || g_ninput >= 64) return 0;
    g_input[g_ninput].kind = kind;
    if (kind == IN_KEY) g_input[g_ninput].vk = (WORD)strtoul(spec, NULL, 0);
    else if (sscanf(spec, "%d,%d", &g_input[g_ninput].x, &g_input[g_ninput].y) != 2) return 0;
    g_input[g_ninput].at = (DWORD)(atof(at + 1) * 1000);
    g_input[g_ninput++].ms = plus ? (DWORD)atoi(plus + 1) : kind == IN_MOUSE ? 500 : 150;
    return 1;
}

static int host_main(int argc, char** argv) {
    const char* game = "game";
    char mods[MAX_PATH] = "work\\modules";
    const char* opengl = NULL;
    const char* wav = NULL;
    int run = 0, fps = 0;
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);
    /* Silent test runs: --mute, and --headless unless PCRECOMP_MUTE says
     * otherwise (native32_init mutes the audio session). Set before the
     * relaunches, which inherit it. */
    for (int i = 1; i < argc && strcmp(argv[i], "--"); i++)
        if (!strcmp(argv[i], "--mute") ||
            (!strcmp(argv[i], "--headless") && !GetEnvironmentVariableA("PCRECOMP_MUTE", NULL, 0)))
            SetEnvironmentVariableA("PCRECOMP_MUTE", "1");
    for (int i = 1; i < argc && strcmp(argv[i], "--"); i++) {
        int rc;
        if (!strcmp(argv[i], "--headless") && (rc = native32_headless()) >= 0) return rc;
    }
    remaster_settings();             /* sof.ini: the command line wins */
    strcpy(g_cmdline, "SoF.exe");
    for (int i = 1; i < argc; i++) {
        int n = recomp_trace_arg(argc, argv, i);
        if (n) { i += n - 1; continue; }
        if (!strcmp(argv[i], "--")) {
            while (++i < argc) {
                strncat(g_cmdline, " ", sizeof g_cmdline - strlen(g_cmdline) - 1);
                strncat(g_cmdline, argv[i], sizeof g_cmdline - strlen(g_cmdline) - 1);
            }
            break;
        }
        if (!strcmp(argv[i], "--run")) run = 1;
        else if (!strcmp(argv[i], "--headless") || !strcmp(argv[i], "--mute")) ;
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) game = argv[++i];
        else if (!strcmp(argv[i], "--modules") && i + 1 < argc) strcpy_s(mods, sizeof mods, argv[++i]);
        else if (!strcmp(argv[i], "--watchdog") && i + 1 < argc) g_watchdog_s = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--shot") && i + 2 < argc && g_shots < 16) {
            g_shot_s[g_shots] = strtoul(argv[++i], NULL, 0);
            GetFullPathNameA(argv[++i], MAX_PATH, g_shot_file[g_shots++], NULL);
        }
        else if (!strcmp(argv[i], "--key") && i + 1 < argc) { if (!add_input(argv[++i], IN_KEY)) return 1; }
        else if (!strcmp(argv[i], "--click") && i + 1 < argc) { if (!add_input(argv[++i], IN_CLICK)) return 1; }
        else if (!strcmp(argv[i], "--mouse") && i + 1 < argc) { if (!add_input(argv[++i], IN_MOUSE)) return 1; }
        else if (!strcmp(argv[i], "--opengl") && i + 1 < argc) opengl = argv[++i];
        else if (!strcmp(argv[i], "--gltrace")) g_gltrace = 1;
        else if (!strcmp(argv[i], "--conlog")) g_conlog = 1, recomp_trace_extra = trace_hook;
        else if (!strcmp(argv[i], "--sndlog")) g_sndlog = 1, recomp_trace_extra = trace_hook;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (remaster_arg(argc, argv, &i) || pad_arg(argc, argv, &i)) ;
        else if (!strcmp(argv[i], "--fps")) fps = 1;
        else if (!strcmp(argv[i], "--native-trace")) native32_trace_native = 1;
        else if (!strcmp(argv[i], "--callbacks")) native32_trace_callbacks = 1;
        else {
            printf("usage: sof [--run] [--headless] [--mute] [--game DIR] [--modules DIR] [--watchdog S]\n"
                   "           [--classic] [--window WxH] [--widescreen 0|1] [--fullscreen] [--windowed]\n"
                   "           [--no-pad] [--fake-pad S MS BUTTONS LX LY RX RY LT RT] [--opengl DLL]\n"
                   "           [--shot S FILE.bmp] [--key VK@S[+MS]] [--click X,Y@S[+MS]] [--mouse DX,DY@S[+MS]]\n"
                   "           [--wav FILE] [--sndlog] [--conlog] [--fps] [--gltrace] [--native-trace]\n"
                   "           [--callbacks] [-- ENGINE ARGS]\n");
            recomp_trace_help();
            return argv[i][1] == 'h' || argv[i][2] == 'h' ? 0 : 1;
        }
    }
    g_headless = GetEnvironmentVariableA("NATIVE32_HEADLESS", NULL, 0) != 0;
    /* The remaster's window starts as a window: the presenter's fullscreen
     * setting (F11) decides, and the engine's own switch is the presenter's. */
    if (g_remaster) {
        char rest[sizeof g_cmdline];
        strcpy(rest, g_cmdline + 7);
        _snprintf(g_cmdline, sizeof g_cmdline - 1, "SoF.exe +set vid_fullscreen 0%s", rest);
    }
    GetFullPathNameA(game, MAX_PATH, g_game_dir, NULL);
    {
        char path[MAX_PATH], full[MAX_PATH];
        GetFullPathNameA(mods, MAX_PATH, full, NULL);
        strcpy_s(mods, sizeof mods, full);
        /* The DLLs' spans first: the relaunch reserves them with the exe's. */
        for (int i = 1; i < NMODS; i++) {
            HANDLE f;
            IMAGE_DOS_HEADER dos;
            IMAGE_NT_HEADERS32 nt;
            DWORD got;
            _snprintf(path, sizeof path - 1, "%s\\%s", mods, g_mods[i].name);
            path[MAX_PATH - 1] = 0;
            f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
            if (f == INVALID_HANDLE_VALUE) { fprintf(stderr, "cannot open %s (py -3 tools/modules.py)\n", path); return 1; }
            ReadFile(f, &dos, sizeof dos, &got, NULL);
            SetFilePointer(f, dos.e_lfanew, NULL, FILE_BEGIN);
            ReadFile(f, &nt, sizeof nt, &got, NULL);
            CloseHandle(f);
            native32_hold_range(g_mods[i].base, nt.OptionalHeader.SizeOfImage);
        }
        _snprintf(path, sizeof path - 1, "%s\\SoF.exe", mods);
        path[MAX_PATH - 1] = 0;
        native32_hold_image(path, EXE_BASE);
    }
    SetDllDirectoryA(g_game_dir);     /* FFC10.dll */

    native32_init();
    remaster_init();
    sound_init(wav);
    native32_redirect("SwapBuffers", (void*)host_SwapBuffers);
    native32_redirect("wglSwapBuffers", (void*)host_wglSwapBuffers);
    native32_redirect("wglMakeCurrent", (void*)host_wglMakeCurrent);
    native32_redirect("wglCreateContext", (void*)host_wglCreateContext);
    native32_redirect("ChangeDisplaySettingsA", (void*)host_ChangeDisplaySettingsA);
    native32_redirect("ChoosePixelFormat", (void*)host_ChoosePixelFormat);
    native32_redirect("SetPixelFormat", (void*)host_SetPixelFormat);
    native32_redirect("GetDeviceCaps", (void*)host_GetDeviceCaps);
    native32_redirect("CreateWindowExA", (void*)host_CreateWindowExA);
    native32_redirect("ShowWindow", (void*)host_ShowWindow);
    native32_redirect("DestroyWindow", (void*)host_DestroyWindow);
    native32_redirect("GetCursorPos", (void*)host_GetCursorPos);
    native32_redirect("SetCursorPos", (void*)host_SetCursorPos);
    /* --opengl: another OpenGL in place of Windows' own (Mesa's llvmpipe on a
     * test VM with no GPU). Loaded first by its full path, so ref_gl's
     * LoadLibrary("opengl32") gets the module already loaded by that name. */
    if (opengl && !LoadLibraryExA(opengl, NULL, LOAD_WITH_ALTERED_SEARCH_PATH)) {
        fprintf(stderr, "cannot load %s (error %lu)\n", opengl, GetLastError());
        return 1;
    }
    AddVectoredExceptionHandler(0, crash);
    printf("Soldier of Fortune recomp host (process %lu)\n  lifted functions in dispatch: %u\n",
           GetCurrentProcessId(), recomp_dispatch_count);
    if (!native32_modules_map(mods, g_game_dir, g_mods, NMODS)) return 1;
    for (int i = 0; i < NMODS; i++) printf("  mapped %-12s 0x%08X\n", g_mods[i].name, g_mods[i].base);
    int missing = native32_modules_bind(g_shims, (int)(sizeof g_shims / sizeof g_shims[0]));
    if (missing) fprintf(stderr, "warning: %d imports unresolved\n", missing);
    IMAGE_NT_HEADERS32* nt = (IMAGE_NT_HEADERS32*)(uintptr_t)(EXE_BASE + MEM32(EXE_BASE + 0x3C));
    uint32_t entry = EXE_BASE + nt->OptionalHeader.AddressOfEntryPoint;
    printf("  guest %s\n", g_cmdline);
    if (!run) {
        printf("\n(dry run: mapped and bound; --run enters 0x%08X)\n", entry);
        return missing ? 1 : 0;
    }
    if (!SetCurrentDirectoryA(g_game_dir)) { fprintf(stderr, "cannot enter %s\n", g_game_dir); return 1; }
    if (g_watchdog_s) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    if (g_shots) CloseHandle(CreateThread(NULL, 0, shot_thread, NULL, 0, NULL));
    g_t0 = g_input_t0 = GetTickCount();
    if (fps) CloseHandle(CreateThread(NULL, 0, fps_thread, NULL, 0, NULL));
    for (int i = 0; i < g_ninput; i++)
        CloseHandle(CreateThread(NULL, 0, input_one, (LPVOID)(intptr_t)i, 0, NULL));
    if (!native32_attach_imports(EXE_BASE)) return 1;
    printf("  entering 0x%08X\n\n", entry);
    native32_call_guest(entry, 0, NULL);
    printf("\nentry returned eax=%08X\n", g_eax);
    return (int)g_eax;
}

/* Lifted code runs on the host's C stack and nests deeply, so it gets 16 MB on
 * a thread of its own; the first thread is linked with 256 KB (CMakeLists.txt). */
static int g_argc;
static char** g_argv;
static DWORD WINAPI host_thread(LPVOID unused) { (void)unused; return (DWORD)host_main(g_argc, g_argv); }

int main(int argc, char** argv) {
    DWORD code = 1;
    g_argc = argc;
    g_argv = argv;
    HANDLE t = CreateThread(NULL, 16u << 20, host_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    GetExitCodeThread(t, &code);
    return (int)code;
}
