#!/usr/bin/env python3
"""tools/wavcheck.py RUN.wav RUN.log [out.png [FROM TO]]: is the tapped sound real?

The host's --wav writes what the lifted Defsnd mixed (src/runtime/sound.c)
and --sndlog its events ([snd] TIME sound|local|music set|music intensity
NAME, TIME in the WAV's seconds). This prints the WAV's level, how much of it
is silence, and for each kind of sound started how loud the WAV is in the
half second after it against the half second before; with out.png, the
level over time with the events marked. Exits 1 if the WAV is silent.
"""
import re
import struct
import sys
import wave
from array import array


def levels(path, win=0.05):
    w = wave.open(path)
    ch, rate, bits = w.getnchannels(), w.getframerate(), w.getsampwidth() * 8
    raw = w.readframes(w.getnframes())
    if bits != 16:
        sys.exit('16-bit only (this is %d-bit)' % bits)
    s = array('h', raw[:len(raw) // 2 * 2])
    n = int(rate * win) * ch
    out = []
    for i in range(0, len(s) - n + 1, n):
        chunk = s[i:i + n]
        out.append((sum(v * v for v in chunk) / n) ** 0.5)
    return out, win, rate, ch, len(s) / ch / rate


def events(log):
    ev = []
    for line in open(log, errors='replace'):
        m = re.match(r'\[snd\]\s+([\d.]+) (sound|local|music set|music intensity) (.*)', line)
        if m:
            ev.append((float(m.group(1)), m.group(2), m.group(3).strip()))
    return ev


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    lv, win, rate, ch, secs = levels(sys.argv[1])
    ev = events(sys.argv[2])
    silent = sum(1 for v in lv if v < 30)
    print('%s: %.1f s, %d Hz, %d channels; RMS %.0f, peak window %.0f; %.0f%% of 50 ms windows silent'
          % (sys.argv[1], secs, rate, ch, (sum(v * v for v in lv) / max(1, len(lv))) ** 0.5, max(lv or [0]),
             100.0 * silent / max(1, len(lv))))
    by = {}
    for t, kind, name in ev:
        if kind == 'sound':
            i = int(t / win)
            before = max(lv[max(0, i - 10):i] or [0])
            after = max(lv[i:i + 10] or [0])
            k = name.split('/')[0] if '/' in name else name
            by.setdefault(k, []).append((after, before))
        elif kind != 'local':    # a local sound is started again as a sound
            print('  %8.2f s  %s %s' % (t, kind, name))
    print('  sounds started, by folder: how many, and the loudest 50 ms in the half second after vs before')
    for k, v in sorted(by.items(), key=lambda kv: -len(kv[1])):
        a = sorted(x[0] for x in v)[len(v) // 2]
        b = sorted(x[1] for x in v)[len(v) // 2]
        print('    %-28s %4d   median %6.0f after, %6.0f before' % (k[:28], len(v), a, b))
    if len(sys.argv) > 3:    # out.png [FROM TO]: the level from FROM to TO seconds, events marked
        from PIL import Image, ImageDraw
        t0 = float(sys.argv[4]) if len(sys.argv) > 5 else 0
        t1 = float(sys.argv[5]) if len(sys.argv) > 5 else secs
        W, H = 1200, 260
        im = Image.new('RGB', (W, H), (16, 18, 22))
        d = ImageDraw.Draw(im)
        top = max(lv or [1])
        for x in range(W):
            a, b = int((t0 + (t1 - t0) * x / W) / win), int((t0 + (t1 - t0) * (x + 1) / W) / win) + 1
            v = max(lv[a:b] or [0]) / top
            d.line([(x, H - 20), (x, H - 20 - int(v * (H - 60)))], fill=(90, 170, 110))
        key = [('fire.wav', (235, 70, 60), 'gunfire'), ('player/foot', (80, 190, 230), 'footsteps'),
               ('', (230, 180, 60), 'other sounds')]
        for t, kind, name in ev:
            if kind == 'local' or not t0 <= t <= t1:
                continue
            x = int((t - t0) / (t1 - t0) * W)
            if kind != 'sound':
                d.line([(x, 0), (x, H - 20)], fill=(200, 80, 200))
                d.text((x + 3, 2), kind + ' ' + name, fill=(200, 80, 200))
                continue
            for i, (k, col, _) in enumerate(key):
                if k in name:
                    d.line([(x, 16 + 8 * i), (x, 22 + 8 * i)], fill=col)
                    break
        for i, (_, col, label) in enumerate(key):
            d.text((W - 110, 14 + 12 * i), label, fill=col)
        step = 10 if t1 - t0 > 60 else 2
        for s in range(int(t0 + step - 1) // step * step, int(t1) + 1, step):
            x = int((s - t0) / (t1 - t0) * W)
            d.line([(x, H - 18), (x, H - 12)], fill=(150, 150, 150))
            d.text((x + 2, H - 14), '%ds' % s, fill=(150, 150, 150))
        im.save(sys.argv[3])
        print('  ->', sys.argv[3])
    sys.exit(1 if silent == len(lv) else 0)


if __name__ == '__main__':
    main()
