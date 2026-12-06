# Bring-up log

Each wall on the way up, and its fix, in order. Where a fix lives: this
repository's host (`src/runtime/host.c`), or pcrecomp when another game would
hit it too.

## 0. The copy and the modules

The GOG Platinum Edition, 1.07f, extracted (757 MB): `SoF.exe`, `ref_gl.dll`,
`Defsnd.dll` (and the A3D and EAX sound drivers beside it), `base/gamex86.dll`,
`base/player.dll` and `base/pak0..3.pak`. All MSVC 6 (linker 6.0), 2001
builds; no copy protection, no packer. Nothing is run from it: the five
modules are copied byte for byte to `work/modules/` (`tools/modules.py`
checks each SHA-1) and the paks are read by the lifted engine.

Raven linked every module at its own base, none overlapping, so nothing is
rebased: SoF.exe `0x20000000` (no relocations), ref_gl `0x30000000`,
player `0x40000000`, gamex86 `0x50000000`, Defsnd `0x60000000`. The host is
linked at the default `0x00400000`, and the five spans are held from process
start (`native32_hold_image` + `native32_hold_range`: the host starts itself
again suspended and reserves them before its loader runs).

## 1. The catalog and the lift (pcrecomp `disasm32`, `drive32`)

Run on a netlab builder (`builder-clangcl-140`, the `sof` slot), not the
workstation: `tools/catalog.py` (rtti.py then disasm32.py, the five modules
in parallel, about 4 minutes for gamex86 and SoF.exe), then `run_lift.py`
(67 s).

| Module | Functions (disasm32) | Coverage of `.text` | Lifted bodies + alias stubs | Lines of C | Errors |
|---|---|---|---|---|---|
| SoF.exe | 9,388 | 96.9% | 5,897 + 3,491 | 734,550 | 0 |
| ref_gl.dll | 1,550 | 96.1% | 915 + 635 | 117,099 | 0 |
| gamex86.dll | 8,180 | 96.3% | 5,302 + 2,878 | 651,891 | 0 |
| player.dll | 947 | 91.0% | 648 + 299 | 55,523 | 0 |
| Defsnd.dll | 589 | 93.6% | 314 + 275 | 43,138 | 0 |
| **all five** | **20,654** | | | **1,602,201** | **0** |

Left unimplemented: AMD 3DNow! in SoF.exe and ref_gl (`pfadd`, `pfacc`,
`pfmul`, `pfcmpge`, `pfcmpgt`, `femms`; 60 sites each, and one `femms` in
Defsnd), the engine's 3DNow! math paths, taken only on a CPU that reports
3DNow! (no current one does); and 2 `fnstenv`/`fldenv` each in SoF.exe and
ref_gl (the C runtime's floating-point exception code). The whole lift builds
with clang-cl at `/Od` on the farm in about 17 s.

## 2. Binding

Every import binds: SoF.exe 201 native + 13 shimmed, ref_gl 67 + 17,
player 40 + 8, gamex86 50 + 9, Defsnd 40 native + 20 from SoF.exe (the
engine's exports, which land on lifted code) + 9 shimmed. `FFC10.dll`
(Immersion's force feedback, a C++ class library SoF.exe imports 42 methods
of) loads natively from the game folder and finds no device.

## 3. Seeing the console

`+set logfile 2` (Quake II's log to a file) faulted at once: the engine's
`fopen` of `<gamedir>/sof.log` failed on the test VM and the next write
`fclose`d the NULL it got back (`sub_2001C...` -> `sub_200FA9AE`), the
original's own behaviour. Instead `--conlog` (a `-DSOF_TRACE=ON` build)
prints the console from the outside: SoF.exe exports `Com_Printf`,
`Com_DPrintf`, `Com_Error` and `Sys_Error`, and the trace build's
function-entry hook formats their arguments.

## 4. OpenGL without a GPU

ref_gl loads `opengl32.dll` itself (Quake II's qgl) and looks every function
up by name; native32's loader returns the real ones and the lifted code calls
them through the native bridge. The test VMs have no GPU (the GPU testbox's
RX 6700 was not attached), so the pixel format is Windows' GDI Generic, which
ref_gl refuses ("GLimp_Init() - no hardware acceleration detected") and then
tries the 3Dfx drivers. Quake II's `gl_allow_software` cvar is still in
ref_gl: `+set gl_allow_software 1` takes the software pixel format. The game
also asks for 640x480 full screen; `+set vid_fullscreen 0` keeps a window,
and the host accepts any display change without making it.

With both, the engine comes up to `====== Soldier of Fortune Initialized
======`, DirectSound initialises (muted), the CD audio and the joystick are
not found, and the first frame is the main menu, the Armed Response Conduit
(`docs/screenshots/main-menu.png`).

## 5. A faster OpenGL: Mesa's llvmpipe

GDI Generic is OpenGL 1.1 on one core: the menu ran at about 24 fps but a
map at 2. `--opengl DLL` loads another `opengl32.dll` by its full path before
the engine starts, so ref_gl's `LoadLibrary("opengl32")` gets the one already
loaded. On the test VM that is Mesa's (pal1000/mesa-dist-win 26.3.1, x86,
MIT; kept on the VM, not in this repository) with `GALLIUM_DRIVER=llvmpipe`
(`tools/vmrun.ps1`): without that, Mesa picks D3D12 over Microsoft's Basic
Render Driver. llvmpipe reports a hardware pixel format, so
`gl_allow_software` is no longer needed. The menu runs at about 29 fps and the
first map at 13-33.

## 6. The mouse and the menus

SoF's menus are mouse-only (Raven's `.rmf` pages; each item is a console
command on `mouse1`). The engine has no DirectInput: each frame
(`sub_2004A420`) it reads `GetCursorPos`, takes the distance from the window's
centre, adds it to the menu cursor (clamped to the 640x480 screen) or turns
the view by it, and recentres with `SetCursorPos`. A private desktop has no
usable cursor, so under `--headless` the host answers both: a virtual cursor,
plus a move that waits for the next `GetCursorPos`. `--click X,Y@S` moves far
up and left (the menu cursor stops at 0,0), then by X,Y, and posts
`WM_LBUTTONDOWN`/`UP`, which the window procedure (`sub_20066580`) turns into
`mouse1`. `--mouse DX,DY@S+MS` turns the view.

New Game, by clicks alone: the first icon of the Armed Response Conduit
(57,130) opens Start Game, START GAME (318,347) the difficulty page, Medium
(315,204) runs `set menu_skill 2;freshgame`, which runs `menus/newgame.cfg`
and `map tsr1`. The intro cinematic plays (a subway station, the hostages)
and about 75 s later the player stands in the tunnel with the HUD
(`docs/screenshots/tsr1.png`).

Then the player moves (`tools/vm.sh move1`, `docs/screenshots/tsr1-move.png`,
left to right): at 140 s the tunnel; W held 3 s walks to its end; the right
arrow 1.2 s turns toward the stairs; `--mouse 300,0` turns further; the up
arrow 3 s walks on. Movement is the stock bindings (`configs/DEFAULT_KEYS.cfg`:
W and UPARROW `+forward`, the arrows `+left`/`+right`).

```
tools/vm.sh move1 200 --fps --opengl 'C:\netlab\sof-mesa\opengl32.dll' --conlog \
  --click 57,130@35+300 --click 318,347@42+300 --click 315,204@49+300 \
  --shot 140 move1a.bmp --key 0x57@143+3000 --shot 148 move1b.bmp \
  --key 0x27@151+1200 --shot 154 move1c.bmp --mouse 300,0@157+800 \
  --shot 161 move1d.bmp --key 0x26@164+3000 --shot 169 move1e.bmp -- +set vid_fullscreen 0
```
