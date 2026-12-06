# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[SemVer](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-12-05

### Added
- Tested on a real GPU: a GeForce RTX 5070 (NVIDIA OpenGL 4.6) holds 60 fps
  at 1920x1080 in tsr1 (`docs/screenshots/gpu-1080.png`).
- The lift: `tools/modules.py` (the five 1.07f modules, checked by SHA-1),
  `tools/catalog.py` (pcrecomp rtti.py + disasm32), `run_lift.py` (drive32):
  20,654 functions, 0 errors.
- The host, `sof.exe`, on pcrecomp native32 and its module loader: SoF.exe's
  own start-up with the lifted ref_gl, gamex86, player and Defsnd; boots to the
  main menu on OpenGL (`+set gl_allow_software 1` on a machine without a GPU).
- Headless runs: `--headless`, `--shot`, `--key`, `--click`, `--watchdog`,
  `--conlog` (the engine console, in a `-DSOF_TRACE=ON` build), `--fps`,
  `--gltrace`; `tools/farm.sh` and `tools/vm.sh` for the netlab farm.
- In game: a virtual cursor under `--headless` (`GetCursorPos`/`SetCursorPos`),
  so `--click` drives the menus and `--mouse` turns the view; New Game from the
  menu reaches `tsr1` and the player moves.
- `--opengl DLL`: another OpenGL (Mesa's llvmpipe on the GPU-less test VM).

- The remaster (`--classic` turns it off): pcrecomp's shared presenter on
  ref_gl's own OpenGL window (`present_attach`): resizable, F11 and Alt+Enter
  borderless fullscreen, F10 settings, `sof.ini` beside the program.
- Any window size with a Hor+ view: the engine stays at 640x480, its 2D
  (menus, HUD, console) is mapped into a centred 4:3 box and its 3D view to the
  window's width, the frustum and `fov_x` widened to match (`glViewport`,
  `glScissor`, `glFrustum` redirected; a run_lift.py patch in V_RenderView).
- The 3D drawn at the window's own resolution (shown at 1920x1080 and
  2560x1080), the 2D scaled into its 4:3 box; `--window WxH` takes that size
  exactly, past the screen if need be (for test VMs).
- The Xbox pad (`present_pad_read`): move, look, fire, alt fire, jump, crouch,
  reload, use, weapon cycle, lean, the menus; `--fake-pad` scripts it, `--no-pad`.
- Sound proof: `--wav FILE` taps what Defsnd's DirectSound buffer plays,
  `--sndlog` logs the sounds and music it is asked for; `tools/wavcheck.py`
  checks one against the other.
- `snd_dll a3dsnd.dll` or `eaxsnd.dll` loads the recompiled Defsnd.
- `Setup.cmd`/`tools/setup.ps1` (GOG's install from the registry, or
  `-GameDir`), `setup.sh`, `launcher/launcher.json`, and a manual
  installer workflow.

### Fixed
- `--fps` no longer starts a counter in the held launcher process too.
