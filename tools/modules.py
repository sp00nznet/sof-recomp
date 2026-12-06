#!/usr/bin/env python3
"""The five modules Soldier of Fortune runs, checked and copied to work/modules/.

SoF is Quake II's engine extended by Raven: SoF.exe loads the renderer, the
game, the player code and the sound driver with LoadLibrary and trades
function tables with them. Raven linked each at its own base, none overlap,
so nothing is rebased: the copies are byte for byte the originals, put side
by side so the host maps each from one folder by its file name (the engine
asks for "base/gamex86.dll"; the loader matches the file part).

Only the Platinum Edition 1.07f (GOG) is supported: each file's SHA-1 is
checked, since the lifted C bakes in every address of exactly these builds.

    py -3 tools/modules.py            # game/ -> work/modules/
"""
import hashlib
import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# name, path under game/, base (the linked one), SHA-1 of the 1.07f file.
# Keep in step with src/runtime/host.c (g_mods).
MODULES = [
    ('SoF.exe',     'SoF.exe',          0x20000000, 'ad55acb6ef3a'),
    ('ref_gl.dll',  'ref_gl.dll',       0x30000000, 'ff1bf85d0c11'),
    ('player.dll',  'base/player.dll',  0x40000000, '2bbd8e16594c'),
    ('gamex86.dll', 'base/gamex86.dll', 0x50000000, '36b82e1606b3'),
    ('Defsnd.dll',  'Defsnd.dll',       0x60000000, '415ce2e0812b'),
]
NAMES = [m[0] for m in MODULES]


def main():
    game = os.path.join(ROOT, 'game')
    out = os.path.join(ROOT, 'work', 'modules')
    os.makedirs(out, exist_ok=True)
    for name, rel, base, sha in MODULES:
        src = os.path.join(game, rel)
        if not os.path.exists(src):
            sys.exit('%s is missing: is game\\ your Soldier of Fortune folder?' % src)
        raw = open(src, 'rb').read()
        got = hashlib.sha1(raw).hexdigest()
        if not got.startswith(sha):
            sys.exit('%s is not the 1.07f build this supports (SHA-1 %s, expected %s...)' % (rel, got, sha))
        shutil.copyfile(src, os.path.join(out, name))
        print('%-12s 0x%08X  %s' % (name, base, rel))


if __name__ == '__main__':
    sys.exit(main())
