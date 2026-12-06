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

![The main menu, drawn by the recompiled renderer](docs/screenshots/main-menu.png)

![tsr1, reached by New Game from the menu: walking and turning on scripted input](docs/screenshots/tsr1-move.png)

## Getting Started

You need **your own Soldier of Fortune Platinum Edition (1.07f)**, installed
or extracted to a writable folder (the GOG release is that build). Nothing
from the game is in this repository or downloaded for you, and no generated
source: the lifted C is made on your machine into the gitignored
`src/recomp/gen/`. Windows only.

There is no setup script yet. By hand, with Python 3.10+ (`pefile`,
`capstone`), Visual Studio 2022's C++ x86 tools and pcrecomp cloned beside
this folder as `pcrecomp`:

```
mklink /J game "D:\Games\Soldier of Fortune"
py -3 tools\modules.py        & rem checks the five modules, copies them to work\modules
py -3 tools\catalog.py        & rem the function catalog, about 5 minutes
py -3 run_lift.py             & rem the C, about a minute
build.cmd                     & rem build\sof.exe
build\sof.exe --run -- +set vid_fullscreen 0
```

`build\sof.exe` without `--run` maps and binds the five modules and stops
(expected: five `[bind] ... 0 unresolved` lines). Everything after `--` goes
to the engine as its command line (`+set`, `+map`, ...).

## Status

**Pre-alpha.** The recompiled engine boots to the main menu, starts a New Game from it and plays the first map; no release yet.

| Stage | State |
|---|---|
| Version recompiled | Platinum Edition 1.07f (GOG): `SoF.exe`, `ref_gl.dll`, `gamex86.dll`, `player.dll`, `Defsnd.dll`, all MSVC 6; no copy protection |
| Lift | 20,654 functions in five modules, 96-97% of `.text` in the three big ones, **0 errors**, 1.6 M lines of C; pcrecomp `disasm32` and `drive32`, no IDA |
| Host | every import bound; the engine's LoadLibrary gets the lifted modules; `opengl32` and Immersion's `FFC10` load natively |
| Boot | the engine's own start-up: configs, paks, Winsock, ref_gl on OpenGL, DirectSound through Defsnd, to the main menu; tested only on software OpenGL (Mesa llvmpipe, or Windows' GDI Generic) |
| In game | New Game from the menu (mouse clicks) to `tsr1`: the intro cinematic, then the player in the tunnel with the HUD, walking and turning on scripted keys and mouse |
| Window, pad, sound | the game's own window; muted test runs; no presenter or pad yet |
| Headless | `--headless --shot S FILE --click X,Y@S --key VK@S --mouse DX,DY@S`: a private desktop, a virtual cursor, frames read back from OpenGL |
| Conformance harness | none yet |

[docs/bringup.md](docs/bringup.md) is the log of each wall and its fix, and
[ROADMAP.md](ROADMAP.md) what comes next.

## Documentation

- [docs/bringup.md](docs/bringup.md): every wall so far and its fix, and the lift's numbers
- [ROADMAP.md](ROADMAP.md), [CHANGELOG.md](CHANGELOG.md), [CONTRIBUTING.md](CONTRIBUTING.md)

## Contributors

See **[CONTRIBUTORS.md](CONTRIBUTORS.md)** for who did what.

## License

MIT for this repository's own code ([LICENSE](LICENSE)). Soldier of Fortune
is © 2000 Raven Software / Activision; none of its files, and nothing
generated from them, is in this repository ([NOTICE.md](NOTICE.md)).
