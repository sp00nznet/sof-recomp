# Roadmap

## Next
- **In game.** New Game from the menu to the first map (`tsr1`), and the
  player moving, by scripted input.
- **Sound** through the lifted Defsnd (DirectSound), heard, not just started.
- **The window:** pcrecomp's shared presenter on the game's own OpenGL
  window (any size, Alt+Enter, F10), then a pad.
- **A setup script** and a launcher entry, in the house layout.
- **A conformance harness:** the bind count, the main menu from `--shot`.
- **On a GPU.** Only Windows' software OpenGL (GDI Generic) has run it so far.

## Later
- Multiplayer: the engine's own Winsock code is lifted; untested.
- The A3D and EAX sound drivers (`A3Dsnd.dll`, `EAXSnd.dll`): Defsnd only.
