# Roadmap

## Next
- **On a GPU.** Only software OpenGL (Mesa llvmpipe, GDI Generic) has run it
  so far; a run on real hardware is still to come.
- **A conformance harness:** the bind count, the main menu and tsr1 from
  `--shot`, the sound tap's level, in one netlab `qa`.
- **Further in:** the rest of tsr1 and the next maps, saves and loads.
- **The pad's buttons rebindable** (they are fixed: see the README).

## Later
- Multiplayer: the engine's own Winsock code is lifted; untested.
- The A3D and EAX sound drivers (`A3Dsnd.dll`, `EAXSnd.dll`): Defsnd stands
  in for both.
