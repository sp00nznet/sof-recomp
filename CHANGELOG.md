# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[SemVer](https://semver.org/).

## [Unreleased]

### Added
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

### Fixed
- `--fps` no longer starts a counter in the held launcher process too.
