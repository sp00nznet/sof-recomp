/*
 * pad.c - an Xbox controller for Soldier of Fortune: pcrecomp's
 * present_pad_read (XInput, the first pad connected, only while the game's
 * window is in front), turned into what the engine already reads: keys and
 * mouse buttons posted to its window, and mouse motion through GetCursorPos
 * (host.c), which the engine turns into the view or the menu cursor. So the
 * player's own bindings and menus apply; nothing in the game is changed.
 *
 *   in the game                                in a menu
 *   left stick   move (W A S D; pushed all     either stick   the cursor
 *                the way, Shift: run)          A or RT        click
 *   right stick  look                          B or Start     back (Esc)
 *   RT / LT      fire / alt fire (mouse 1, 3)
 *   A / B        jump / crouch (E, C)
 *   X / Y        reload / use (R, Space)
 *   LB / RB      previous / next weapon (I, O)
 *   d-pad left / right   lean (F, G)
 *   Start / Back the menu / objectives (Esc, Tab)
 *
 * A menu is up when the menus' mouse update ran in the last frames
 * (sof_menu_tick, a run_lift.py patch in sub_200CC070).
 *
 * --fake-pad S MS BUTTONS LX LY RX RY LT RT: the pad's state from S seconds
 * after start for MS milliseconds, in place of a controller (netlab has
 * none); buttons in XInput's bits. Given more than once.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "present/present.h"
#include "sof.h"

int g_pad_on = -1;               /* [sof] pad, --no-pad, F10; -1 until the ini is read */
volatile LONG g_pad_dx, g_pad_dy;   /* mouse motion for GetCursorPos */
static volatile LONG g_menu_frame = -100;

void sof_menu_tick(void) { g_menu_frame = g_frames; }
static int in_menu(void) { return g_frames - g_menu_frame <= 3; }

static struct { DWORD at, ms; present_pad p; } g_script[128];
static int g_nscript;

int pad_arg(int argc, char** argv, int* i) {
    if (!strcmp(argv[*i], "--no-pad")) { g_pad_on = 0; return 1; }
    if (strcmp(argv[*i], "--fake-pad") || *i + 9 >= argc || g_nscript >= 128) return 0;
    char** a = argv + *i + 1;
    present_pad* p = &g_script[g_nscript].p;
    g_script[g_nscript].at = (DWORD)(atof(a[0]) * 1000);
    g_script[g_nscript].ms = strtoul(a[1], NULL, 0);
    p->buttons = strtoul(a[2], NULL, 0);
    p->lx = (float)atof(a[3]), p->ly = (float)atof(a[4]), p->rx = (float)atof(a[5]), p->ry = (float)atof(a[6]);
    p->lt = (float)atof(a[7]), p->rt = (float)atof(a[8]);
    g_nscript++;
    *i += 9;
    return 1;
}

static int pad_read(present_pad* p) {
    memset(p, 0, sizeof *p);
    if (!g_nscript) return present_pad_read(p);
    DWORD now = GetTickCount() - g_t0;
    for (int i = 0; i < g_nscript; i++)
        if (now >= g_script[i].at && now < g_script[i].at + g_script[i].ms) { *p = g_script[i].p; return 1; }
    return 0;
}

/* Past the deadzone, rescaled to 0..1 beyond it. */
static float axis(float v, float dead) {
    float m = fabsf(v);
    if (m < dead) return 0;
    return (v > 0 ? 1 : -1) * fminf(1.0f, (m - dead) / (1 - dead));
}

/* What the pad holds: keys (VKs) and mouse buttons (MK_ bits). */
enum { NKEYS = 16 };
typedef struct { WORD keys[NKEYS]; int n; unsigned mk; } held_t;
static held_t g_held;

static void hold(held_t* h, WORD vk) { if (h->n < NKEYS) h->keys[h->n++] = vk; }
static int holds(const held_t* h, WORD vk) {
    for (int i = 0; i < h->n; i++) if (h->keys[i] == vk) return 1;
    return 0;
}

static void post_key(HWND w, WORD vk, int down) {
    UINT sc = MapVirtualKeyA(vk, 0);
    LPARAM lp = 1 | ((LPARAM)sc << 16) | (down ? 0 : 0xC0000000);
    PostMessageA(w, down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
    printf("[pad] key 0x%02X %s\n", vk, down ? "down" : "up");
}

/* The engine takes the buttons' state from wParam (Quake II's MK_ bits). */
static void post_buttons(HWND w, unsigned was, unsigned now) {
    static const struct { unsigned mk; UINT down, up; } b[] = {
        { MK_LBUTTON, WM_LBUTTONDOWN, WM_LBUTTONUP }, { MK_MBUTTON, WM_MBUTTONDOWN, WM_MBUTTONUP },
    };
    for (int i = 0; i < 2; i++)
        if ((was ^ now) & b[i].mk) {
            PostMessageA(w, now & b[i].mk ? b[i].down : b[i].up, now, 0);
            printf("[pad] mouse %s %s\n", b[i].mk == MK_LBUTTON ? "1" : "3", now & b[i].mk ? "down" : "up");
        }
}

/* Mouse motion for GetCursorPos, the fractions kept for the next frame. */
static void move(double dx, double dy) {
    static double fx, fy;
    LONG ix = (LONG)(fx += dx), iy = (LONG)(fy += dy);
    fx -= ix, fy -= iy;
    InterlockedExchangeAdd(&g_pad_dx, ix);
    InterlockedExchangeAdd(&g_pad_dy, iy);
}

/* Each frame, on the engine's thread (host.c frame_done). */
void pad_frame(HWND w) {
    static DWORD last;
    static unsigned said = ~0u;
    DWORD now = GetTickCount();
    double dt = last ? fmin((now - last) / 1000.0, 0.1) : 0;
    present_pad p;
    held_t h = { { 0 }, 0, 0 };
    last = now;
    if (!w || !g_pad_on) return;
    int have = pad_read(&p);
    if (have && p.buttons != said) printf("[pad] buttons %04X%s\n", said = p.buttons, in_menu() ? " (menu)" : "");
    if (have) {
        float lx = axis(p.lx, 0.24f), ly = axis(p.ly, 0.24f), rx = axis(p.rx, 0.2f), ry = axis(p.ry, 0.2f);
        unsigned b = p.buttons;
        if (in_menu()) {
            /* the cursor, in the menus' 640x480: across in about a second */
            float mx = fabsf(lx) > fabsf(rx) ? lx : rx, my = fabsf(ly) > fabsf(ry) ? ly : ry;
            move(mx * 600 * dt, my * 600 * dt);
            if (mx || my) PostMessageA(w, WM_MOUSEMOVE, 0, 0);   /* the menus' hover */
            if ((b & PRESENT_PAD_A) || p.rt > 0.5f) h.mk |= MK_LBUTTON;
            if (b & (PRESENT_PAD_B | PRESENT_PAD_START)) hold(&h, VK_ESCAPE);
        } else {
            if (ly < -0.3f) hold(&h, 'W');
            if (ly > 0.3f) hold(&h, 'S');
            if (lx < -0.3f) hold(&h, 'A');
            if (lx > 0.3f) hold(&h, 'D');
            if (hypotf(lx, ly) > 0.95f) hold(&h, VK_SHIFT);
            /* look: up to 1200 pixels of mouse a second, finer near the centre */
            move(rx * fabsf(rx) * 1200 * dt, ry * fabsf(ry) * 900 * dt);
            if (p.rt > 0.5f) h.mk |= MK_LBUTTON;
            if (p.lt > 0.5f) h.mk |= MK_MBUTTON;
            static const struct { unsigned bit; WORD vk; } map[] = {
                { PRESENT_PAD_A, 'E' }, { PRESENT_PAD_B, 'C' }, { PRESENT_PAD_X, 'R' }, { PRESENT_PAD_Y, VK_SPACE },
                { PRESENT_PAD_LB, 'I' }, { PRESENT_PAD_RB, 'O' }, { PRESENT_PAD_LEFT, 'F' }, { PRESENT_PAD_RIGHT, 'G' },
                { PRESENT_PAD_START, VK_ESCAPE }, { PRESENT_PAD_BACK, VK_TAB },
            };
            for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
                if (b & map[i].bit) hold(&h, map[i].vk);
        }
    }
    for (int i = 0; i < g_held.n; i++) if (!holds(&h, g_held.keys[i])) post_key(w, g_held.keys[i], 0);
    for (int i = 0; i < h.n; i++) if (!holds(&g_held, h.keys[i])) post_key(w, h.keys[i], 1);
    post_buttons(w, g_held.mk, h.mk);
    g_held = h;
}
