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
