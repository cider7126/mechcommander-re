# MechCommander Gold Rebuild

A rebuild of MechCommander Gold (MechCommander, 1998, with the Desperate Measures campaign, 1999) that runs natively on
modern Windows, macOS and Linux, from your own copy of the game.

**Website:** [reverse-engineered.com](https://reverse-engineered.com/), with the other BattleTech games and their
launcher, which installs and updates this one too.

| | |
|---|---|
| ![A lance of mechs at a base's tents and barracks, firing lasers and a PPC at enemy vehicles charging up the road](docs/screenshots/mcg-battle.jpg) | ![A bridge blown up beside a coastal base, the player's two mechs on the road by the depot](docs/screenshots/mcg-bridge.jpg) |
| ![The mission briefing: the operation's map with its numbered objectives, a mech and its pilot deployed in Force Group 1 within the drop weight](docs/screenshots/mcg-briefing.jpg) | ![Purchasing: the battalion inventory of mechs for sale, each with its weight, armor, speed, weapons and cost](docs/screenshots/mcg-purchasing.jpg) |
| ![The Mech Bay: three mechs with their pilots, armor and weapon loadouts, ready to refit and repair](docs/screenshots/mcg-mech-bay.jpg) | ![Desperate Measures: enemy mechs firing lasers at the player's lance on a burned forest road](docs/screenshots/mcg-desperate-measures.jpg) |

It is not an emulator and not a patched copy of the original. The original program was decompiled and ported function
by function into C++, with many of its functions checked against the original, running side by side in an emulator,
and a thin SDL 3 layer standing in for DirectX and Windows. The aim is for the game to play as the original did: its rules, its quirks and
its missions. What differs is listed in [CHANGES.md](CHANGES.md) (every change is in [docs/fixes.md](docs/fixes.md)), and anything new (upgrades) is optional and off by
default.

## Your own copy of the game

The rebuild contains none of the original's files and never will. It plays from your own copy of MechCommander Gold
(the English release; the version this is built and checked against is the disc's `MCX.EXE` 2.99.7.2601). The first
time it starts, its setup asks for that copy: the disc, its image (`.nrg` or `.iso`, also inside a `.zip`), or the
folder where you installed it. From a disc or an image it copies what the game needs into your own folder, as the
original installer did, with the three movies the installer left on the CD; your copy is left as it was. An installed
copy is played where it is and never written to. It remembers the copy, so later starts go straight to the game.
`mcg --setup` opens the setup again to choose another.

You can also name an installed copy's folder each time, which skips the setup:

```
mcg --game "path/to/your/MechCommander Gold"
```

`mcg --status` tells what it finds, in one line of JSON: `files` is `ready`, `incomplete` or `missing`.

## Playing

Everything is the original's: the menus, the logistics screens, the missions and the campaigns, with the mouse as
the original's. The settings and your saved games are in your own folder, which an update or an uninstall leaves
alone:

| | |
|---|---|
| Windows | `%APPDATA%\MechCommander Gold Rebuild` |
| macOS | `~/Library/Application Support/MechCommander Gold Rebuild` |
| Linux | `~/.local/share/MechCommander Gold Rebuild` |

(`--write-dir DIR` picks another.) `mcg.cfg` there holds the settings, one `name = value` per line.

### Options

- **Bug fixes.** The rebuild fixes the crashes and hangs I found in the original, and a few bugs that change play (the ones a
  player would notice are in [CHANGES.md](CHANGES.md); every change is in [docs/fixes.md](docs/fixes.md)). To play exactly as the original did, `bugfixes = 0` in `mcg.cfg`, or
  `mcg --original`.
- **Widescreen.** The original draws a 640x480 picture. The rebuild fills your display's shape by default (a 4:3
  display keeps 640x480), and `mcg --resolution 1920x1080` (or `resolution = 1920x1080` in `mcg.cfg`) picks a size: in a mission you see more of the battlefield at the original's scale
  (854x480 at 16:9), with the tactical map, the mech bar and the messages in their places at the frame's edges. The
  menus, the briefing, the purchasing and mech bay screens and the multiplayer lobby fill the wider shape too, with the
  original's 640 columns kept in the middle; the other screens stay centered with black beside them. The picture is sharply scaled, never stretched, with the mouse mapped to it. Play is the original's:
  what the units do doesn't depend on how much you see. `--resolution off` (or `resolution = off` in `mcg.cfg`) goes
  back to the original picture, and stays. See [docs/widescreen.md](docs/widescreen.md).
- **The cursor.** The game's cursor is handed to your system, so it moves with your hand with no lag. To have the
  original's cursor drawn into the picture instead, `hardware_cursor = 0` in `mcg.cfg`. See
  [docs/hardware-cursor.md](docs/hardware-cursor.md).
- **Sharper ground.** `--sharp-ground on` (or `sharp_ground = on` in `mcg.cfg`) draws the zoomed-out ground from the
  game's full-size art instead of the shrunken copy; zoomed in it is unchanged. Off by default. See
  [docs/sharp-terrain.md](docs/sharp-terrain.md).
- **The pixel filter.** The game's pixel edges are redrawn smoothly (Scale4x) when the picture is enlarged; on by
  default. `--pixel-filter none` (`pixel_filter = none` in `mcg.cfg`) gives the original's sharp pixels, `scale2x` and
  `scale3x` are the milder ones. See
  [docs/pixel-filter.md](docs/pixel-filter.md).
- **Full color blends.** Explosions, smoke, glows, shadows and status bars are blended in full color instead of the
  nearest of 256; on by default. `--full-color off` (`full_color = off` in `mcg.cfg`) gives the original look. See [docs/full-color.md](docs/full-color.md).
- **The setup menu.** Shift+Alt+F1 (Cmd+Shift+F1 on the Mac) opens the setup menu over the game, which waits while
  it is open (a network game runs on). Its DISPLAY page picks the screen shape (fit my screen, or the original 4:3,
  from the next start) and a window or full screen; it also changes the game files in use, checks for updates and
  your files, and resets the settings. Esc goes back to the game. Each start opens on a short splash naming the keys;
  any key or click skips it, and `splash_seconds = 0` in `setup-kit-settings.json` in the data folder turns it off.
  See [docs/setup-menu.md](docs/setup-menu.md).
- **Network games.** `mcg --host` hosts on the default port; the multiplayer connect screen joins an address, or
  `mcg --join HOST[:PORT]` gives it one. Two rebuilds play each other; the original program can't join a rebuild's
  game.
- `mcg --help` lists every option, including the ones for testing.

## Installing

Download the file for your system from the [Releases page](https://github.com/telltaleatheist/mechcommander-re/releases)
(or let the BattleTech launcher on the website do it, and update it later):

| | |
|---|---|
| Windows | `MCG-Rebuild-<version>-setup.exe`, or the folder in `MCG-Rebuild-<version>-win64.zip` |
| macOS | `MCG-Rebuild-<version>-mac.dmg`: drag the app to Applications (Intel and Apple silicon) |
| Linux | `MCG-Rebuild-<version>-x86_64.AppImage`, or `MCG-Rebuild-<version>-linux-x86_64.tar.gz` |

Each has a `.sha256` beside it.

## Reporting a problem

Open an issue on [GitHub](https://github.com/telltaleatheist/mechcommander-re/issues). Say your system, what you did
and what happened; the log in your own folder helps.

## Building

See [docs/building.md](docs/building.md). In short, with CMake, a C++20 compiler and SDL 3:

```
git clone --recurse-submodules https://github.com/telltaleatheist/mechcommander-re.git
cmake -S mechcommander-re -B build -G Ninja
cmake --build build
```

How the packages are made is in [docs/packaging.md](docs/packaging.md); what the code is and how it is checked, in
[docs/README.md](docs/README.md) and [docs/testing.md](docs/testing.md).

## License

The code is MIT licensed (see `LICENSE`); the other libraries' licenses are in a package's `licenses` folder.
MechCommander is a trademark of its owners; this project is not affiliated with them.
