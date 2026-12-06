/* sof.h - what the host's files share. */
#pragma once
#include <stdint.h>
#include <windows.h>

/* host.c */
extern int g_headless;           /* the --headless child: on a desktop of its own */
extern int g_gltrace;            /* --gltrace */
extern volatile LONG g_frames;   /* frames presented */
extern DWORD g_t0;               /* GetTickCount when the guest was entered */
HWND game_window(void);

/* remaster.c: the display (--classic: off) */
extern int g_remaster;
void remaster_settings(void);    /* before the command line */
int remaster_arg(int argc, char** argv, int* i);
void remaster_init(void);        /* after it */
void remaster_window(HWND w, DWORD style);
void remaster_frame(void);       /* after each swap */

/* pad.c: the Xbox pad */
extern int g_pad_on;
extern volatile LONG g_pad_dx, g_pad_dy;
int pad_arg(int argc, char** argv, int* i);
void pad_frame(HWND w);

/* sound.c: the DirectSound tap (--wav FILE), Defsnd's events (--sndlog) */
void sound_init(const char* wav);
void sound_event(uint32_t va);
double sound_wav_time(void);
