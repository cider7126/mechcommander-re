# Changelog

## 1.1.0

- Smoother pixels by default: the Scale4x filter now redraws the game's pixel edges smoothly when the picture is
  enlarged. `--pixel-filter none` (`pixel_filter = none` in `mcg.cfg`) gives the original's sharp pixels back, and
  RESET SETTINGS puts Scale4x back.
- Full screen is now a borderless window the size of your desktop, instead of switching the display's mode, so
  switching to another program and back is instant. In full screen the pointer stays on the game's screen while the game
  has focus, and the game starts on the screen it was last on (the main display if that screen is gone).
- The setup recognizes more copies of the game.
- Fixed a crash when the game quits, and a crash in the logistics inventory when an item with no entries left gets a
  new one (the original read from an entry that wasn't there).
- Leaving a mission closes its results screen and frees what the mission held in the original's order.
- More of the game is checked against the original's code: the multiplayer code (314 functions), the terrain, and every
  branch of the campaign's logistics screens the tests can reach.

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
- The menus, the briefing, the purchasing and mech bay screens and the multiplayer lobby fill a wider display: their
  paintings and panels are widened (the original's 640 columns stay in the middle), and the round crest stays round.
- Full color blends, on by default: explosions, smoke, glows, shadows and status bars are blended in their exact color
  instead of the nearest of 256 (`--full-color off`, or `full_color = off` in `mcg.cfg`, for the original look).
- Two more looks, off by default: sharper ground (`--sharp-ground on`), the zoomed-out ground drawn from the game's
  full-size art, and a pixel filter (`--pixel-filter scale2x`, `scale3x` or `scale4x`) that smooths the game's pixel
  edges when the picture is enlarged.
- Fights play as the original's: mechs, vehicles, elementals and turrets collide, ram, land on each other and are
  destroyed as the original's code has them; mission objectives sit on their buildings.
- The connect screen's Internet button is grayed out, as the matchmaking services it used are gone.
- The tactical map's salvage list skips a mech's sensor line when the mech has no sensor (the original read past its
  inventory), and a mission with all nine objectives in use places no bonus past its table.
- The program has its own icon, and every function of the game was re-checked against the original's code.
- Network games between rebuilds (`--host`, `--join`, or the connect screen).
- Packages: a Setup and a zip for Windows, a signed and notarized disk image for macOS (Intel and Apple silicon), an
  AppImage and a tarball for Linux. The game answers the launcher's `--status` and `--update`, and a package carries a
  record of its files so they can be checked.
- It needs your own copy of the game. I include none of its files.
