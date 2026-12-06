# Notice

The MIT license in [LICENSE](LICENSE) covers what is ours in this repository:
the host (`src/runtime/host.c`), the lift and catalog drivers, the tools and
the documentation. It does not cover the game.

*Soldier of Fortune* is © 2000 Raven Software / Activision. Its executables,
DLLs, paks and art are not ours to license; they are not in this repository
and are excluded by `.gitignore`.

- You need your own copy of the game (the Platinum Edition, 1.07f) to use any
  of this. The pipeline reads it from `game/`.
- Lifted code is a derivative work of the binary it came from. Anything the
  pipeline writes into `work/` or `src/recomp/gen/` carries whatever license
  the original carries, not this one. The MIT grant stops at our own work.
- Nothing here comes from the GPL Quake II source or from Raven's SoF SDK:
  every module is lifted from the shipped binaries.

The host is built on [pcrecomp](https://github.com/sp00nznet/pcrecomp)'s
`native32` runtime (MIT), fetched beside this repository, not copied into it.
There is no third-party code in this repository.
