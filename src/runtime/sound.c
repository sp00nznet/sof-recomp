/*
 * sound.c - what the lifted Defsnd.dll mixes, to a WAV (--wav FILE), and the
 * sound events it was asked for (--sndlog), so a muted run can prove its
 * sound: the file is checked for silence and its loud moments against the
 * events (tools/wavcheck.py).
 *
 * Defsnd is Quake II's DMA sound: one DirectSound buffer (a secondary one,
 * or the primary with s_primary 1) that it locks whole each frame, mixes the
 * effects and the dynamic music (sound/music/NAME.dms, ADPCM streams) into
 * ahead of the play cursor, and unlocks. At each Unlock the tap copies what
 * the play cursor has passed since the last one: what the speakers were
 * given, after the mix. The run itself stays muted (PCRECOMP_MUTE mutes the
 * audio session, not the stream).
 *
 * DirectSoundCreate is looked up by name (Defsnd loads dsound.dll itself),
 * so native32_redirect catches it; the buffer's Unlock is hooked in its
 * vtable.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmreg.h>
#include <stdio.h>
#include <string.h>

#include "native32.h"
#include "sof.h"

static FILE* g_wav;
static WAVEFORMATEX g_fmt;
static DWORD g_data;             /* bytes of samples written */
static void* g_buf;              /* the buffer Defsnd mixes into */
static DWORD g_buf_size, g_last; /* its size; the play cursor at the last Unlock */
static int g_have_last;

typedef HRESULT (WINAPI *create_t)(const GUID*, void**, void*);
typedef HRESULT (WINAPI *csb_t)(void*, const void*, void**, void*);
typedef HRESULT (WINAPI *pos_t)(void*, DWORD*, DWORD*);
typedef HRESULT (WINAPI *unlock_t)(void*, void*, DWORD, void*, DWORD);
static csb_t g_csb;
/* Unlock in each buffer class's vtable (the primary's and the secondary's
 * differ), and the one it replaced. */
static struct { void** vt; unlock_t real; } g_unlock[4];
static unlock_t real_unlock(void* b) {
    for (int i = 0; i < 4; i++) if (g_unlock[i].vt == *(void***)b) return g_unlock[i].real;
    return NULL;
}

typedef struct { DWORD size, flags, bytes, reserved; WAVEFORMATEX* fmt; } dsbdesc_t;   /* DSBUFFERDESC */

static void* vt_hook(void** vt, int i, void* fn) {
    DWORD old;
    void* was = vt[i];
    VirtualProtect(&vt[i], sizeof(void*), PAGE_READWRITE, &old);
    vt[i] = fn;
    VirtualProtect(&vt[i], sizeof(void*), old, &old);
    return was;
}

/* The header again with the sizes so far: the run is stopped from outside. */
static void wav_header(void) {
    DWORD riff = 4 + 8 + 18 + 8 + g_data, fsize = 18;
    WAVEFORMATEX f = g_fmt;
    f.cbSize = 0;
    fseek(g_wav, 0, SEEK_SET);
    fwrite("RIFF", 1, 4, g_wav), fwrite(&riff, 4, 1, g_wav), fwrite("WAVEfmt ", 1, 8, g_wav);
    fwrite(&fsize, 4, 1, g_wav), fwrite(&f, 18, 1, g_wav);
    fwrite("data", 1, 4, g_wav), fwrite(&g_data, 4, 1, g_wav);
    fseek(g_wav, 0, SEEK_END);
}

static void tap(const uint8_t* base, DWORD from, DWORD to) {
    if (to < from) {
        fwrite(base + from, 1, g_buf_size - from, g_wav);
        g_data += g_buf_size - from;
        from = 0;
    }
    fwrite(base + from, 1, to - from, g_wav);
    g_data += to - from;
}

static HRESULT WINAPI hook_Unlock(void* b, void* p1, DWORD n1, void* p2, DWORD n2) {
    static int said;
    if (b == g_buf && said++ < 4) {
        DWORD play = 0, write = 0;
        ((pos_t)(*(void***)b)[4])(b, &play, &write);
        printf("[sound] Unlock(%p, %lu, %p, %lu): play %lu, write %lu\n", p1, (unsigned long)n1, p2,
               (unsigned long)n2, (unsigned long)play, (unsigned long)write);
    }
    if (g_wav && b == g_buf && n1 == g_buf_size && !p2) {   /* Defsnd locks the whole buffer */
        DWORD play, write;
        if (((pos_t)(*(void***)b)[4])(b, &play, &write) == S_OK) {
            if (!g_have_last) wav_header();
            if (g_have_last && play != g_last) {
                tap((const uint8_t*)p1, g_last, play);
                static DWORD said;
                if (g_data - said >= g_fmt.nAvgBytesPerSec) wav_header(), said = g_data;
            }
            g_last = play, g_have_last = 1;
        }
    }
    return real_unlock(b)(b, p1, n1, p2, n2);
}

static HRESULT WINAPI hook_CreateSoundBuffer(void* ds, const void* desc, void** out, void* outer) {
    HRESULT r = g_csb(ds, desc, out, outer);
    const dsbdesc_t* d = (const dsbdesc_t*)desc;
    printf("[sound] CreateSoundBuffer flags %08lX, %lu bytes, %s = %08lX\n", (unsigned long)d->flags,
           (unsigned long)d->bytes, d->fmt ? "a format" : "no format", (unsigned long)r);
    if (r != S_OK || !*out) return r;
    if (!real_unlock(*out))
        for (int i = 0; i < 4; i++)
            if (!g_unlock[i].vt) {
                g_unlock[i].vt = *(void***)*out;
                g_unlock[i].real = (unlock_t)vt_hook(g_unlock[i].vt, 19, (void*)hook_Unlock);
                break;
            }
    /* The buffer it mixes into: the secondary, or the primary once its format is set
     * (s_primary 1); the size and format asked back from the buffer itself. */
    if (!(d->flags & 1 /* DSBCAPS_PRIMARYBUFFER */) || !g_buf) {
        struct { DWORD size, flags, bytes, unlock, play; } caps = { sizeof caps };
        typedef HRESULT (WINAPI *caps_t)(void*, void*);
        typedef HRESULT (WINAPI *fmt_t)(void*, WAVEFORMATEX*, DWORD, DWORD*);
        DWORD got;
        if (((caps_t)(*(void***)*out)[3])(*out, &caps) == S_OK &&
            ((fmt_t)(*(void***)*out)[5])(*out, &g_fmt, sizeof g_fmt, &got) == S_OK) {
            g_buf = *out, g_buf_size = caps.bytes, g_have_last = 0;
            printf("[sound] mixing into %p: %lu bytes, %lu Hz, %u bits, %u channels\n", g_buf,
                   (unsigned long)g_buf_size, (unsigned long)g_fmt.nSamplesPerSec, g_fmt.wBitsPerSample, g_fmt.nChannels);
        }
    }
    return r;
}

static HRESULT WINAPI host_DirectSoundCreate(const GUID* dev, void** out, void* outer) {
    static create_t real;
    if (!real) real = (create_t)GetProcAddress(LoadLibraryA("dsound.dll"), "DirectSoundCreate");
    HRESULT r = real(dev, out, outer);
    if (r == S_OK && *out && !g_csb) g_csb = (csb_t)vt_hook(*(void***)*out, 3, (void*)hook_CreateSoundBuffer);
    return r;
}

void sound_init(const char* wav) {
    native32_redirect("DirectSoundCreate", (void*)host_DirectSoundCreate);
    if (wav && !(g_wav = fopen(wav, "wb"))) fprintf(stderr, "cannot write %s\n", wav);
}

/* The time in the WAV now, in seconds. */
double sound_wav_time(void) {
    return g_fmt.nAvgBytesPerSec ? (double)g_data / g_fmt.nAvgBytesPerSec : 0;
}

/* --sndlog (a -DSOF_TRACE=ON build, from the function-entry hook): Defsnd's
 * exports as they are entered, with the WAV's time. */
#define S_STARTSOUND        0x60002B60u   /* (origin, entnum, entchannel, sfx_t*, vol, atten, timeofs) */
#define S_STARTLOCALSOUND   0x60002D40u   /* (name) */
#define S_REGISTERMUSICSET  0x60004D10u   /* (name) */
#define S_SETMUSICINTENSITY 0x60004C40u   /* (level) */
void sound_event(uint32_t va) {
    const char* what;
    char text[96];
    switch (va) {
    case S_STARTSOUND: what = "sound", _snprintf(text, sizeof text, "%.63s", (const char*)(uintptr_t)MEM32(g_esp + 16)); break;
    case S_STARTLOCALSOUND: what = "local", _snprintf(text, sizeof text, "%.63s", (const char*)(uintptr_t)MEM32(g_esp + 4)); break;
    case S_REGISTERMUSICSET: what = "music set", _snprintf(text, sizeof text, "%.63s", (const char*)(uintptr_t)MEM32(g_esp + 4)); break;
    case S_SETMUSICINTENSITY: what = "music intensity", _snprintf(text, sizeof text, "%u", MEM32(g_esp + 4) & 0xFF); break;
    default: return;
    }
    text[sizeof text - 1] = 0;
    printf("[snd] %8.3f %s %s\n", sound_wav_time(), what, text);
}
