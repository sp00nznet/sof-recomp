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

# Phase 2: the remaster

## 7. Sound, proven while muted

Defsnd is Quake II's DMA sound with Raven's additions: one DirectSound
buffer (11025 Hz, 16-bit stereo, 64 KB; `s_khz` and `s_primary` choose)
that it locks whole each frame and mixes into ahead of the play cursor: the
effects, the ambient sets and the dynamic music (`sound/music/<set>.dms`,
left and right ADPCM streams in `sound/music/<set>/`, switched by
`S_SetMusicIntensity` as the action rises and falls). The CD audio path is
unused (no tracks on the GOG copy).

A test run is muted (PCRECOMP_MUTE mutes the process's audio session, not
the stream), so the proof is a tap (`src/runtime/sound.c`):
`DirectSoundCreate` is looked up by name, so `native32_redirect` catches it;
`CreateSoundBuffer` and then the buffers' `Unlock` are hooked in their
vtables (the primary's and the secondary's are different classes, so each
vtable once). At each Unlock the tap copies what the play cursor passed since
the last one, which is what the speakers were given, into `--wav FILE`.
`--sndlog` (a `-DSOF_TRACE=ON` build) logs Defsnd's exports as they are
entered: `S_StartSound` with the sample's name, `S_RegisterMusicSet`,
`S_SetMusicIntensity`, each at the WAV's time. `tools/wavcheck.py` checks one
against the other.

`snd2` (New Game by clicks, then the pad: walk 4 s, fire 2.5 s, walk back):
193 s of sound, 14% of it silence (the loading and the quiet menu), 408
sounds started. The player's footsteps start the moment the pad's W goes
down, and RT's five shotgun blasts (147-149 s in the WAV) are the loudest
stretch of the run (`docs/screenshots/sound-fight.png`; the whole run in
`sound-level.png`).

The music is in it too: `snd3`, the same run with `+set s_musicvolume 0`,
is as loud as `snd2` in the menu (0-30 s, no music there) but from `music
set tsr1` on, through the intro cinematic, 10-second RMS falls from 4632,
4063, 3499 to 1843, 698, 1515.

```
tools/vm.sh snd2 210 --watchdog 205 --sndlog --conlog --wav snd2.wav --window 1024x576 \
  --opengl 'C:\netlab\sof-mesa\opengl32.dll' --click 57,130@35+300 --click 318,347@42+300 \
  --click 315,204@49+300 --fake-pad 150 4000 0 0 -1 0 0 0 0 --fake-pad 158 2500 0 0 0 0 0 0 1 \
  --fake-pad 165 3000 0 0 1 0 0 0 0 --
py -3 tools/wavcheck.py work/runs/snd2.wav work/runs/snd2.log docs/screenshots/sound-fight.png 134 156
```

The first tap wrote nothing: the primary and the secondary buffer are
different classes with different vtables, and only the primary's Unlock had
been hooked. Each vtable is hooked once now.

The sound driver: SoF picks `snd_dll` itself (sub_20055C20): A3D 2.0 or EAX
2.0 if it finds them, else Defsnd, or whatever the player set. Only Defsnd is
lifted and an original never runs, so the host's `LoadLibraryA` answers
`a3dsnd.dll` and `eaxsnd.dll` with the lifted Defsnd. With `+set snd_dll
eaxsnd.dll` the console says `Attempting EAX 2.0 support`, `EAX NOT
supported`, `Loading defsnd.dll`, and the tap has 32.5 s of sound; A3D the
same (`work/runs/eax.log`, `a3d.log`).

## 8. The window: pcrecomp's presenter on ref_gl's window

ref_gl owns its GL context and draws, so the window goes to the presenter as
Crazy Taxi's Direct3D 8 window does: `present_attach` (pcrecomp #216) right
after ref_gl's `CreateWindowExA`, on the engine's thread. It restyles the
window (resizable), puts it where it last was (`sof.ini`), and its procedure
runs ahead of the engine's: F10 the settings (the game's own Options menu,
F10, is its first item), F11 or Alt+Enter borderless fullscreen. The engine's
own moves and restyles of its window (`MoveWindow` for vid_xpos,
`SetWindowLongA`) are ignored once the presenter has it, and `win_noalttab`'s
Alt+Tab hot key is not taken. The engine's fullscreen (`vid_fullscreen 1`)
is the presenter's: the remaster starts it windowed and a WS_POPUP window
from ref_gl turns the presenter's fullscreen on. Svencoop's GL window does the
same through SDL; nothing in pcrecomp had to change.

## 9. Any size, Hor+, the HUD in proportion

The engine stays at its own 640x480 (gl_mode 3): its menus are laid out from
`viddef.width / 640` (at 1280x720 they were twice the size and cut off at the
bottom), its HUD in pixels (tiny at 4K), its menu mouse clamped to it. The
window is any size, and only where ref_gl's pictures land changes
(`src/runtime/remaster.c`). Every glViewport ref_gl sets is followed by the
projection it draws with (`--gltrace`: viewport+ortho for 2D, viewport+frustum
for the view), and both are looked up by name, so:
- 2D (menus, HUD, console, loading pictures) goes in the largest 4:3 box
  centred in the window: nothing stretches, and the menu mouse still lines up;
- the 3D view gets the window's full width and the box's height, and its
  frustum is widened by the same factor k = (window aspect) / (4:3): the 4:3
  view's height, more to the sides (Hor+);
- ref_gl culls against `refdef.fov_x`, so a run_lift.py patch in V_RenderView,
  after the inlined CalcFov stores `fov_y` (0x20016EDA), widens `fov_x` by k
  (the tangent of its half angle times k) for the same frame.
After each swap the back buffer is cleared, so the bars beside a menu hold
nothing of the frame before.

The menus also clip their panels with `glScissor`, in the engine's pixels:
unmapped, a window much bigger than 640x480 showed only the menu's
bottom-left 640x480 (it looked like a framebuffer that had not grown, and was
first taken for one). It is mapped into the box like the 2D viewport.

`ar43` and `ar169` are the same spot of tsr1 (`+map tsr1`, 138 s) in a
768x576 and a 1024x576 window (870x489 on the VM's 1024x768 desktop):
`docs/screenshots/widescreen.png`. The HUD is the same size in both, the
16:9 one sees the doorway at the left the 4:3 one does not.

## 10. The pad, and setup

`src/runtime/pad.c` reads `present_pad_read` each frame and gives the
engine what it already reads: keys and mouse buttons posted to its window,
the sticks as mouse motion through the host's `GetCursorPos`. Which mode is
up comes from a second run_lift.py patch, in the menus' mouse update
(sub_200CC070): it ran in the last 3 frames, a menu is up. So the player's
bindings apply, and the game's code is not changed. `--fake-pad S MS BUTTONS
LX LY RX RY LT RT` scripts it (`pad5`, `docs/screenshots/pad.png`: the
whole New Game by the left stick at half tilt and A, then in tsr1 look, RB
the knife, RT, A, B, LB the shotgun, Start the menu and B back). Two fixes on
the way: the stick's motion keeps its fractions from frame to frame (rounded
per frame, a short push overshot the first icon by 20 pixels), and a stick
moving the menu cursor posts `WM_MOUSEMOVE`, as a real mouse would.

`tools/setup.ps1` is earthsiege2's: the tools (asks before installing),
pcrecomp beside the repo, the game linked as `game\` (GOG's registry entry
for gameId 1828104558, or `-GameDir`), modules, catalog, lift, build, the
shortcut. `launcher/launcher.json` finds the folder by `SoF.exe` and
`base/gamex86.dll`.

From a fresh clone on testbox3 (a bundle of `origin/main`: the repository is
private and the VM has no GitHub login), as recomp-launcher runs it:
`RECOMP_LAUNCHER=1`, `tools\setup.ps1 -Yes -GameDir C:\netlab\sofgame`. It
found Python and the Build Tools, cloned pcrecomp beside the repo, linked the
game, catalogued 20,654 functions, lifted them (0 errors, the two patches one
site each), built `build\sof.exe` and made the shortcut; exit 0. The build,
run the shortcut's way (`build\sof.exe --run` in the repo, plus headless,
muted and Mesa for the VM), opened its 870x489 window at the main menu and
wrote `build\sof.ini`. A launcher run has to stay in one SSH session: a
process detached from it dies when the session closes.

## 11. The 3D at the window's own resolution

How the engine picks its size: `gl_mode` indexes `vid_modes` in SoF.exe
(0x2013AAA8): ten 4:3 modes, 320x240 to 1600x1200, of which
`VID_GetModeInfo` takes 3 to 9. There is no custom mode (no `vid_width`,
`r_customwidth` or the like in either module). The mode becomes `viddef`,
which sizes ref_gl's window and lays out the 2D: the menus scale by
`viddef.width / 640` from the top left, the HUD is in pixels.

So the engine's own way can't give a 1920x1080 or 2560x1080 picture, and it
doesn't need to. The remaster leaves `viddef` at 640x480 (the 2D's layout)
and maps every `glViewport` ref_gl sets into the real window (section 9).
The rasteriser draws in the window's pixels, so the 3D view has been drawn
at the window's full resolution since then, not 640x480 scaled up. Only the
numbers that lay it out are 640x480.

The 2D goes through the same mapping: ref_gl's quads, drawn with its own
texture filtering into the 4:3 box at the box's size. Its art is 640x480
bitmaps (the menu pages, the HUD, the font). A bigger `gl_mode` would draw
those same bitmaps at the same size, or at one pixel per texel with a HUD a
third of the size, so there is nothing sharper for the engine's 2D to draw.

Proof (testbox3, Mesa llvmpipe; `--window` now takes the size as given, and
past the 1024x768 desktop the window's largest size is raised for it):
- `cls` (`--classic`), `big1080` and `big2560`: the same spot of tsr1
  (`+map tsr1`, 150 s). Frames per second there (the 10 s counts once in the
  tunnel): 640x480 34, 1920x1080 19.5, 2560x1080 16.5. The cost grows with
  the pixels drawn, as it would if they were all drawn.
- `docs/screenshots/sharpness.png`: the far end of the tunnel, `cls`
  scaled up 2.25 times next to `big1080`. The tiles, the sign and the
  lamp's cable are sharp only at 1920x1080.
- `docs/screenshots/res-1080.png`, `res-2560.png`: the full frames.
- `menu1080`: the menus at 1920x1080, the left stick and A through the first
  two pages, a mouse click on Medium, then tsr1.
