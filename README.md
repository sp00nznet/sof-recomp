# Soldier of Fortune: Static Recompilation

Static recompilation of **Soldier of Fortune** (Raven Software, 2000;
the Platinum Edition, 1.07f) from its shipping binaries to native C. SoF is
Quake II's engine, extended by Raven: `SoF.exe` loads the OpenGL renderer
(`ref_gl.dll`), the game (`base/gamex86.dll`), the player code
(`base/player.dll`) and the sound driver (`Defsnd.dll`) and trades function
tables with them. All five are lifted, and one 32-bit host, `sof.exe`, runs
the engine's own start-up and hands it the lifted modules wherever it asks
Windows for the originals. No emulator, no wrapper DLLs, and nothing from the
GPL Quake II source or Raven's SDK: every line comes from the binaries.

Built on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain, on
its `main` branch.

![4:3 and 16:9 side by side: the same spot in tsr1, the wider window sees more to the sides, the HUD the same size](docs/screenshots/widescreen.png)

## What the remaster adds

- **Any window size, widescreen included, Hor+**: drag the window to any
  shape; at 16:9 or 21:9 the view keeps the 4:3 picture's height and shows
  more to the sides, not a stretched 4:3 picture.
- **The 3D at the window's own resolution**: 1920x1080, 2560x1080, 4K,
  every pixel drawn by the renderer, not a 640x480 picture scaled up.
- **The HUD and the menus in proportion**: drawn in a 4:3 box centred in the
  window, the size the game laid them out at, never stretched or cut off.
- **Its window**: resizable, borderless fullscreen on F11 or Alt+Enter, an F10
  settings menu (widescreen, the pad, the window; the game's own Options is
  its first item), its place remembered in `sof.ini` beside the program:
  pcrecomp's shared presenter, attached to the game's own OpenGL window.
- **An Xbox pad**: the left stick moves (pushed all the way, runs), the right
  stick looks, RT fires and LT is the alternate fire, A jumps, B crouches,
  X reloads, Y uses, LB/RB cycle the weapons, the d-pad leans, Start is the
  menu and Back the objectives; in the menus either stick moves the cursor
  and A clicks. The keyboard and mouse work as before, with your bindings.
- **Sound** through the recompiled Defsnd: the effects, the ambience and
  Raven's dynamic music. If the config asks for the A3D or EAX driver, the
  game falls back to Defsnd by itself.

![The far end of tsr1's tunnel: the original 640x480 scaled up 2.25 times (left), the remaster drawing it at 1920x1080 (right)](docs/screenshots/sharpness.png)

![2560x1080](docs/screenshots/res-2560.png)

`--classic` gives the original: the 640x480 4:3 window, no presenter, no pad.

![The main menu in a 16:9 window: whole, in proportion, the bars black](docs/screenshots/menu-16x9.png)

![F11 borderless fullscreen (left) and --classic (right)](docs/screenshots/fullscreen-classic.png)

![The pad alone, --fake-pad on the VM, left to right and down: the left stick and A through the menus (the first icon, START GAME, Medium) into tsr1; the right stick looks right; RB the knife; RT slashes; A jumps; B crouches; LB back to the shotgun; Start the menu; B back to the game](docs/screenshots/pad.png)

## Getting Started

You need **your own Soldier of Fortune Platinum Edition (1.07f)**, installed
or extracted to a writable folder (the GOG release is that build). Nothing
from the game is in this repository or downloaded for you, and no generated
source: the lifted C is made on your machine into the gitignored
`src/recomp/gen/`. Windows only.

### The installer

Download the installer from the
[latest release](https://github.com/sp00nznet/sof-recomp/releases/latest) and run
it. It finds your copy (or asks for the folder), downloads this repository and
builds it with the setup script below, so the result is the same.

### The setup script

1. Download this repository (the green **Code** button, then **Download ZIP**)
   and unzip it somewhere with 4 GB free.
2. Double-click **`Setup.cmd`**.
3. Play with the **`Soldier of Fortune`** shortcut in that folder.

The script checks for Python 3.10+ (`pefile`, `capstone`), git and the Visual
Studio 2022 C++ tools and **asks** before installing any of them. It clones
pcrecomp beside the repo (`main`), finds the game (GOG's install from the
registry, or asks; `Setup.cmd -GameDir D:\Games\SoF` skips the question,
`-Yes` answers every install question), then checks the five modules,
catalogs, lifts and builds `build\sof.exe`: about 15 minutes the first time.
A rerun skips finished steps; if it stops, it says why, with the details in
`setup.log`. `setup.sh` (Linux, macOS) only says there is no build there yet.

### By hand

With Python 3.10+ (`pefile`, `capstone`), Visual Studio 2022's C++ x86 tools
and pcrecomp cloned beside this folder as `pcrecomp`:

```
mklink /J game "D:\Games\Soldier of Fortune"
py -3 tools\modules.py        & rem checks the five modules, copies them to work\modules
py -3 tools\catalog.py        & rem the function catalog, about 5 minutes
py -3 run_lift.py             & rem the C, about a minute
build.cmd                     & rem build\sof.exe
build\sof.exe --run
```

`build\sof.exe` without `--run` maps and binds the five modules and stops
(expected: five `[bind] ... 0 unresolved` lines). Everything after `--` goes
to the engine as its command line (`+set`, `+map`, ...).

## Status

**v0.1.0, pre-alpha.** The recompiled engine boots to the main menu, starts a New Game from it and plays the first map, remastered (any window, Hor+, the pad, sound proven by a tap); on a real GPU (GeForce RTX 5070, NVIDIA OpenGL 4.6) it holds 60 fps at 1920x1080 in tsr1, and it runs on software OpenGL too (Mesa llvmpipe).

| Stage | State |
|---|---|
| Version recompiled | Platinum Edition 1.07f (GOG): `SoF.exe`, `ref_gl.dll`, `gamex86.dll`, `player.dll`, `Defsnd.dll`, all MSVC 6; no copy protection |
| Lift | 20,654 functions in five modules, 96-97% of `.text` in the three big ones, **0 errors**, 1.6 M lines of C; pcrecomp `disasm32` and `drive32`, no IDA |
| Host | every import bound; the engine's LoadLibrary gets the lifted modules; `opengl32` and Immersion's `FFC10` load natively |
| Boot | the engine's own start-up: configs, paks, Winsock, ref_gl on OpenGL, DirectSound through Defsnd, to the main menu; on a GeForce RTX 5070 (NVIDIA OpenGL 4.6) and on software OpenGL (Mesa llvmpipe, or Windows' GDI Generic) |
| In game | New Game from the menu (mouse clicks) to `tsr1`: the intro cinematic, then the player in the tunnel with the HUD, walking and turning on scripted keys and mouse |
| Window | pcrecomp's presenter on ref_gl's window: resizable, F11/Alt+Enter, F10, `sof.ini`; Hor+, the 3D at the window's resolution (1920x1080 and 2560x1080 shown, menus by mouse and pad there); RTX 5070: 60 fps at 1920x1080 ([shot](docs/screenshots/gpu-1080.png)); llvmpipe: 34 fps at 640x480, 19.5 at 1920x1080, 16.5 at 2560x1080; `--classic` the original |
| Pad | `present_pad_read`; proven with `--fake-pad`: the menus to New Game, move, look, fire, jump, crouch, weapon cycle, Start |
| Sound | Defsnd mixing effects, ambience and the dynamic music; a muted run's tap (`--wav`): 193 s, the footsteps and the shotgun where the log has them; A3D/EAX fall back to Defsnd |
| Setup | proven from a fresh clone on the test VM as recomp-launcher runs it (`RECOMP_LAUNCHER=1`, `-Yes`, the game folder): pcrecomp cloned, catalog, lift (0 errors), build, shortcut; the build then starts to the main menu |
| Headless | `--headless --shot S FILE --click X,Y@S --key VK@S --mouse DX,DY@S`: a private desktop, a virtual cursor, frames read back from OpenGL |
| Conformance harness | none yet |

[docs/bringup.md](docs/bringup.md) is the log of each wall and its fix, and
[ROADMAP.md](ROADMAP.md) what comes next.

## Documentation

- [docs/bringup.md](docs/bringup.md): every wall so far and its fix, the lift's numbers, and how the remaster works (sections 7-10)
- [ROADMAP.md](ROADMAP.md), [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md)

## Contributors

See **[CONTRIBUTORS.md](CONTRIBUTORS.md)** for who did what.

## License

MIT for this repository's own code ([LICENSE](LICENSE)). Soldier of Fortune
is © 2000 Raven Software / Activision; none of its files, and nothing
generated from them, is in this repository ([NOTICE.md](NOTICE.md)).
