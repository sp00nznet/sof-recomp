/*
 * remaster.c - the display of the remaster (README "What the remaster adds"):
 * any window size and shape, Hor+ widescreen, the HUD and the menus in
 * proportion, and the window on pcrecomp's shared presenter. --classic is the
 * original: a 640x480 window and none of this.
 *
 * The engine keeps its own 640x480 (gl_mode 3: its menus, HUD and mouse are
 * laid out for it) and the window is any size: the GL drawable follows the
 * window, and only where ref_gl puts its pictures changes. Its every
 * glViewport is followed by the projection it draws with (glOrtho for 2D,
 * glFrustum for the 3D view; ref_gl looks both up by name, so
 * native32_redirect catches them), and that says how the viewport is mapped:
 *   - 2D (the menus, the HUD, the console, loading pictures): into the
 *     largest 4:3 box centred in the window, so nothing stretches and the
 *     menus' 640x480 mouse still lines up;
 *   - 3D: the window's full width and the box's height, with the frustum
 *     widened by as much (Hor+: the 4:3 view's height, more to the sides).
 *     ref_gl culls against refdef.fov_x, so V_RenderView's fov_x is widened
 *     by the same factor (sof_horplus, a run_lift.py patch).
 * A narrower window than 4:3 letterboxes both.
 *
 * The window is the presenter's from the engine's CreateWindowExA on
 * (present_attach: ref_gl owns the GL context and draws, as Crazy Taxi's
 * Direct3D 8 device does): resizable, F11 or Alt+Enter for borderless
 * fullscreen, F10 for the settings, its place kept in sof.ini. The engine's
 * own fullscreen (vid_fullscreen 1) is the presenter's.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "native32.h"
#include "present/present.h"
#include "sof.h"

int g_remaster = 1;
static int g_widescreen = 1;     /* [sof] widescreen: Hor+, else the 3D in the 4:3 box too */
static int g_win_w, g_win_h;     /* the window's first client size: --window WxH */
static double g_k = 1;           /* this frame's Hor+ factor: (window aspect) / (engine's) */

#define VID_W MEM32(0x2040365Cu)   /* viddef: the engine's size (VID_NewWindow) */
#define VID_H MEM32(0x20403660u)
#define FOV_X (*(float*)(uintptr_t)0x201E8FE8u)   /* cl.refdef.fov_x */

/* ---- the projections -------------------------------------------------------- */

static void* gl_proc(const char* name) { return (void*)GetProcAddress(LoadLibraryA("opengl32.dll"), name); }
typedef void (WINAPI *gl6d_t)(double, double, double, double, double, double);
typedef void (WINAPI *gl4i_t)(int, int, int, int);
static gl4i_t gl_viewport;
static int g_vp[4];              /* the engine's last viewport, in its pixels */

static int client(int* w, int* h) {
    RECT r;
    HWND wnd = game_window();
    if (!wnd || !GetClientRect(wnd, &r) || r.right <= 0 || r.bottom <= 0) return 0;
    *w = r.right, *h = r.bottom;
    return 1;
}

/* A rectangle in the engine's pixels (GL's, from the bottom) into the window:
 * the 4:3 box, or (wide 3D) the window's width and the box's height. 0: as is. */
static int map_rect(int wide, const int* in, int* out) {
    int W, H, vw = (int)VID_W, vh = (int)VID_H;
    if (!g_remaster || vw <= 0 || vh <= 0 || !client(&W, &H) || (W == vw && H == vh)) return 0;
    double bw = W, bh = H, bx = 0, by = 0;
    if ((double)W * vh >= (double)H * vw) bw = (double)H * vw / vh, bx = (W - bw) / 2;
    else bh = (double)W * vh / vw, by = (H - bh) / 2;
    if (wide) bw = W, bx = 0;
    double sx = bw / vw, sy = bh / vh;
    int x0 = (int)lround(bx + in[0] * sx), y0 = (int)lround(by + in[1] * sy);
    int x1 = (int)lround(bx + (in[0] + in[2]) * sx), y1 = (int)lround(by + (in[1] + in[3]) * sy);
    out[0] = x0, out[1] = y0, out[2] = x1 - x0, out[3] = y1 - y0;
    return 1;
}

static void map_viewport(int wide) {
    int r[4];
    if (!map_rect(wide, g_vp, r)) memcpy(r, g_vp, sizeof r);
    gl_viewport(r[0], r[1], r[2], r[3]);
}

/* The menus clip their panels with glScissor, in the engine's pixels too. */
static void WINAPI host_glScissor(int x, int y, int w, int h) {
    static gl4i_t real;
    int in[4] = { x, y, w, h }, r[4];
    if (!real) real = (gl4i_t)gl_proc("glScissor");
    if (!map_rect(0, in, r)) memcpy(r, in, sizeof r);
    real(r[0], r[1], r[2], r[3]);
}

static void WINAPI host_glViewport(int x, int y, int w, int h) {
    if (!gl_viewport) gl_viewport = (gl4i_t)gl_proc("glViewport");
    if (g_gltrace && g_frames % 500 < 2) printf("[gl] f%ld glViewport(%d, %d, %d, %d)\n", g_frames, x, y, w, h);
    g_vp[0] = x, g_vp[1] = y, g_vp[2] = w, g_vp[3] = h;
    map_viewport(0);             /* as 2D until a frustum says otherwise */
}

static void WINAPI host_glOrtho(double l, double r, double b, double t, double n, double f) {
    static gl6d_t real;
    if (!real) real = (gl6d_t)gl_proc("glOrtho");
    if (g_gltrace && g_frames % 500 < 2) printf("[gl] f%ld glOrtho(%g, %g, %g, %g, %g, %g)\n", g_frames, l, r, b, t, n, f);
    real(l, r, b, t, n, f);
}

static void WINAPI host_glFrustum(double l, double r, double b, double t, double n, double f) {
    static gl6d_t real;
    if (!real) real = (gl6d_t)gl_proc("glFrustum");
    if (g_gltrace && g_frames % 500 < 2) printf("[gl] f%ld glFrustum(%g, %g, %g, %g, %g, %g) k %.3f\n", g_frames, l, r, b, t, n, f, g_k);
    if (g_k > 1) {
        map_viewport(1);
        l *= g_k, r *= g_k;
    }
    real(l, r, b, t, n, f);
}

/* The patch in V_RenderView (run_lift.py), each frame before the 3D: the
 * factor for this frame, and refdef.fov_x widened by it for ref_gl's culling
 * (tan of the half angle times k; fov_y, already made from the 4:3 fov_x,
 * stays). The engine sets fov_x again from the player's each frame. */
void sof_horplus(void) {
    int W, H;
    double vw = VID_W, vh = VID_H;
    g_k = 1;
    if (!g_remaster || !g_widescreen || vw <= 0 || vh <= 0 || !client(&W, &H)) return;
    g_k = ((double)W / H) / (vw / vh);
    if (g_k <= 1.0001) { g_k = 1; return; }
    const double d2r = 3.14159265358979 / 360;   /* degrees to half-angle radians */
    FOV_X = (float)(atan(tan(FOV_X * d2r) * g_k) / d2r);
}

/* ---- the window ------------------------------------------------------------- */

/* The engine moves and restyles its window (vid_xpos, the Alt+Tab hotkey):
 * once the presenter has it, those are the presenter's. */
static BOOL WINAPI host_MoveWindow(HWND w, int x, int y, int cx, int cy, BOOL paint) {
    if (g_remaster && g_present_owns_window && w == game_window()) return TRUE;
    return MoveWindow(w, x, y, cx, cy, paint);
}
static LONG WINAPI host_SetWindowLongA(HWND w, int i, LONG v) {
    if (g_remaster && g_present_owns_window && w == game_window() && (i == GWL_STYLE || i == GWL_EXSTYLE))
        return GetWindowLongA(w, i);
    return SetWindowLongA(w, i, v);
}
/* win_noalttab 1 (the default) takes Alt+Tab with a hot key: not in a window. */
static BOOL WINAPI host_RegisterHotKey(HWND w, int id, UINT mods, UINT vk) {
    if (g_remaster) return TRUE;
    return RegisterHotKey(w, id, mods, vk);
}

/* ref_gl made the game's window (its client 640x480; WS_POPUP when the
 * engine wants fullscreen): the presenter's from now on. */
#define SECTION "sof"

/* --window past the screen (a test VM's 1024x768 desktop at 1920x1080 or
 * 2560x1080): the window's largest size raised from the screen's. The parts
 * off screen are drawn all the same by Mesa's llvmpipe and read back by --shot;
 * a GPU driver need not draw them. */
static WNDPROC g_proc;
static LRESULT CALLBACK big_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    LRESULT r = CallWindowProcA(g_proc, w, m, wp, lp);
    if (m == WM_GETMINMAXINFO) ((MINMAXINFO*)lp)->ptMaxTrackSize.x = ((MINMAXINFO*)lp)->ptMaxTrackSize.y = 16384;
    return r;
}

void remaster_window(HWND w, DWORD style) {
    if (!g_remaster) return;
    RECT r, work;
    int cw = g_win_w, ch = g_win_h;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    int aw = (work.right - work.left) * 85 / 100, ah = (work.bottom - work.top) * 85 / 100;
    int exact = cw > 0;          /* --window WxH: that size, even past the screen */
    if (!cw) cw = 1280, ch = 720;
    if (!exact && (cw > aw || ch > ah)) {   /* its shape, smaller */
        double s = fmin((double)aw / cw, (double)ah / ch);
        cw = (int)(cw * s), ch = (int)(ch * s);
    }
    SetRect(&r, 0, 0, cw, ch);
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowLongA(w, GWL_STYLE, WS_OVERLAPPEDWINDOW | (style & WS_VISIBLE));
    SetWindowPos(w, HWND_NOTOPMOST, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_FRAMECHANGED);
    present_attach(w);   /* which goes fullscreen if sof.ini says so */
    if (style & WS_POPUP) present_set_fullscreen(1);
    else if (exact && (cw > aw || ch > ah)) {   /* past the screen: Windows caps a window there */
        g_proc = (WNDPROC)SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)big_proc);
        SetWindowPos(w, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    }
    GetClientRect(w, &r);
    printf("[remaster] the window %dx%d, the engine at %ux%u%s\n", (int)r.right, (int)r.bottom, VID_W, VID_H,
           style & WS_POPUP ? ", fullscreen" : "");
}

/* After each swap: the back buffer black, so the bars beside a 4:3 picture
 * (the menus, with no 3D behind them) hold nothing of the last frame. */
void remaster_frame(void) {
    typedef void (WINAPI *clear_t)(unsigned);
    typedef void (WINAPI *cc_t)(float, float, float, float);
    typedef void (WINAPI *getf_t)(unsigned, float*);
    static clear_t clear;
    static cc_t clear_color;
    static getf_t getf;
    float was[4];
    if (!g_remaster) return;
    if (!clear) clear = (clear_t)gl_proc("glClear"), clear_color = (cc_t)gl_proc("glClearColor"),
                getf = (getf_t)gl_proc("glGetFloatv");
    getf(0x0C22 /* GL_COLOR_CLEAR_VALUE */, was);
    clear_color(0, 0, 0, 1);
    clear(0x4000 /* GL_COLOR_BUFFER_BIT */);
    clear_color(was[0], was[1], was[2], was[3]);
}

/* ---- settings: sof.ini beside the program ----------------------------------- */
static const char k_ini_defaults[] =
    "; Soldier of Fortune recomp settings (F10 in the game changes them). The command line wins.\r\n"
    "[sof]\r\n"
    "; 1: a wide window shows more to the sides (Hor+); 0: the 4:3 view, with bars\r\n"
    "widescreen=1\r\n"
    "; 1: borderless fullscreen (F11 and Alt+Enter switch)\r\n"
    "fullscreen=0\r\n"
    "; 0: no Xbox pad\r\n"
    "pad=1\r\n";

enum { ID_WIDESCREEN = 1, ID_PAD };

static void title_menu(void* menu) {
    AppendMenuA((HMENU)menu, MF_STRING | (g_widescreen ? MF_CHECKED : 0), ID_WIDESCREEN, "Widescreen (Hor+)");
    AppendMenuA((HMENU)menu, MF_STRING | (g_pad_on ? MF_CHECKED : 0), ID_PAD, "Xbox pad");
}

static void title_command(int id) {
    if (id == ID_WIDESCREEN) present_ini_set_int(SECTION, "widescreen", g_widescreen ^= 1);
    else if (id == ID_PAD) present_ini_set_int(SECTION, "pad", g_pad_on ^= 1);
}

present_hooks present_title = {
    .name = "Soldier of Fortune", .ini = "sof.ini", .section = SECTION, .shape_w = 16, .shape_h = 9,
    /* F10 is the game's Options menu: the settings offer it first. F9 and F12
     * (join, quit) stay the game's; F11 (its screenshot) is fullscreen. */
    .menu_key = 0x44, .menu_label = "The game's Options (F10)",
    .game_keys = PRESENT_KEY_F9 | PRESENT_KEY_F12,
    .menu = title_menu, .command = title_command,
};

/* --classic, --window WxH, --widescreen 0|1, and the presenter's own
 * (--fullscreen, --windowed, ...): 1 if argv[*i] was one. */
int remaster_arg(int argc, char** argv, int* i) {
    if (!strcmp(argv[*i], "--classic")) g_remaster = 0;
    else if (!strcmp(argv[*i], "--window") && *i + 1 < argc) sscanf(argv[++*i], "%dx%d", &g_win_w, &g_win_h);
    else if (!strcmp(argv[*i], "--widescreen") && *i + 1 < argc) g_widescreen = atoi(argv[++*i]) + 2;   /* 2, 3: given */
    else return present_arg(argc, argv, i);
    return 1;
}

/* Before the command line (which wins): the ini, with the defaults the
 * first time, and the presenter's settings in it. */
void remaster_settings(void) {
    const char* ini = present_ini();
    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) {
        FILE* f = fopen(ini, "wb");
        if (f) fwrite(k_ini_defaults, 1, sizeof k_ini_defaults - 1, f), fclose(f);
    }
    present_load_settings();
}

/* After the command line, before the engine: the hooks. */
void remaster_init(void) {
    native32_redirect("glViewport", (void*)host_glViewport);
    native32_redirect("glOrtho", (void*)host_glOrtho);
    native32_redirect("glFrustum", (void*)host_glFrustum);
    native32_redirect("glScissor", (void*)host_glScissor);
    if (!g_remaster) return;
    g_widescreen = g_widescreen >= 2 ? g_widescreen - 2 : present_ini_int(SECTION, "widescreen", 1) != 0;
    if (g_pad_on < 0) g_pad_on = present_ini_int(SECTION, "pad", 1) != 0;
    present_dpi_aware();   /* the window's real pixels: the game draws at them */
    native32_redirect("MoveWindow", (void*)host_MoveWindow);
    native32_redirect("SetWindowLongA", (void*)host_SetWindowLongA);
    native32_redirect("RegisterHotKey", (void*)host_RegisterHotKey);
    printf("[remaster] %s, widescreen %s, pad %s\n", present_ini(), g_widescreen ? "on" : "off", g_pad_on ? "on" : "off");
}
