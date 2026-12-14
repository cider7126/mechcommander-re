# Changelog

## 1.0.0

The first release of MechCommander Gold Rebuild: MechCommander Gold (the 1998 game with the Desperate Measures
campaign) running natively on Windows, macOS and Linux, from your own copy.

- I rebuilt the game from its program, function by function, and checked many of the functions against the original,
  running side by side in an emulator. The missions, the logistics screens, the campaigns and the network code are the original's, with SDL 3
  in place of DirectX and Windows.
- The crashes and hangs I found in the original are fixed, and a few bugs that change play; the ones a player would
  notice are in [CHANGES.md](CHANGES.md), and every change is in [docs/fixes.md](docs/fixes.md). `mcg --original` (or `bugfixes = 0` in `mcg.cfg`) plays without the ones that change play.
- Widescreen, on by default at the shape of your display (`mcg --resolution off`, or `resolution = off` in `mcg.cfg`,
  for the original 640x480; `--resolution 1920x1080` picks a size): more of the battlefield in a mission, at
  the original's scale and the screen's shape, with the mission interface laid out at the edges; the other screens
  stay 640x480 with black bars. Sharply scaled at any size, never stretched, with the mouse mapped to it; play is
  unchanged.
- The game's own cursor, moving with no lag: handed to the system as its pointer (`hardware_cursor = 0` in `mcg.cfg`
  for the original's cursor drawn into the picture).
- A first-start setup: point it at your disc, its image (`.nrg`, `.iso`, or a `.zip` holding one) or your installed
  copy, and it sets the game up, the movies that stayed on the CD included.
- Network games between rebuilds (`--host`, `--join`, or the connect screen).
- Packages: a Setup and a zip for Windows, a signed and notarized disk image for macOS (Intel and Apple silicon), an
  AppImage and a tarball for Linux. The game answers the launcher's `--status` and `--update`, and a package carries a
  record of its files so they can be checked.
- It needs your own copy of the game. I include none of its files.
