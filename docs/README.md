# Docs

Findings about the original program go here, one topic per file (the exe, file formats, systems), with the evidence:
addresses, what was checked and how, and open questions. `discoveries.md` collects quirks and hidden mechanics in
plain words for players.

- `game-files.md`: the disc, the installer and the files a player's copy holds.
- `compact.md`: the compact original (our smaller copy of the install for the launcher's DOWNLOAD), what it leaves out, how the setup takes it.
- `exe.md`: the exe: its compiler, libraries, copy protection, display, and the debug information it ships with.
- `analysis.md`: the map of the exe (the Ghidra project, the decompiled functions, `symbols.csv`), and how the
  game opens files and finds its art.
- `module-map.md`: every object file of the original build, grouped into the engine and the game.
- `symbols.csv`: every function and global, with its name, source file and line.
- `platform.md`: every call the game makes to Windows, DirectX, MCI and Smacker, and its x86-only code: what the
  SDL layer stands in for.
- `building.md`: building the program and its tests.
- `testing.md`: the tests, the break each new one gets, the test ledger.
- `fixes.md`: every difference from the original, marked at the line (`CHANGES.md` has them in plain words).
- `discoveries.md`: quirks and hidden mechanics, for players.
- `porting-order.md`: the order the original's code is ported in, from which code calls which: the steps, the
  hooks between them, and the epics in order.
- `fastfile.md`: the packed data archives (`.fst`), their LZW compression, and how the game opens a file.
- `packetfile.md`: the packet files (`.pak`): the format, the packet types, reading and writing them.
- `fit.md`: the FIT files (`.fit`), the game's typed text settings: the format, the readers, the writers, the quirks.
- `strings.md`: the game's text from the exe's string table (`cLoadString`).
- `errors.md`: the error report every assert, fatal error and crash makes (`AssertTest`, `Fatal`).
- `vfx.md`: the drawing primitives (windows, panes, pixels, lines, copies, shapes) and the palettes and color
  tables, with the order for the rest of VFX.
- `fonts.md`: the bitmap fonts (`.FNT`) and the line font (`font.bin`): their formats and how they are drawn.
- `sprites.md`: the game's own sprite drawing over VFX: shapes recolored, scaled and blended, the blend table
  (`AlphaPal.ini`), the status bars, the terrain tiles and overlays, and the sprite encoder.
- `shell.md`: the application shell: the start and end, the window and its messages, the main loop, the screen and
  its colors, the command line, and the display layer SDL fills.
- `widescreen.md`: the widescreen upgrade (ours, off by default): the setting, the sharp scaling, the mouse, and the map
  of every place the game assumes a 640x480 screen, with addresses: the plan for the battlefield, the mission
  interface and the logistics screens.
- `screen.md`: full screen as the desktop's borderless window, the pointer held on the game's screen, and the screen the game starts on (ours).
- `pixel-filter.md`: the pixel filter upgrade (ours, Scale4x on by default since 1.1.0): the setting, where it runs in the display, the
  scalers and their sources, the checks.
- `full-color.md`: the full color blend upgrade (ours, off by default): the setting, the side record, what is left alone.
- `startup.md`: HonorB.cpp: the real start and shutdown (`systemInit`, `userInit`, `userDestroy`), the CD check and `killTheGame`.
- `gui.md`: the interface's base: its fonts, the objects every screen is made of (their tree, drawing, states and
  slides), their drawing surfaces and animations, and the timers.
- `drawlist.md`: the draw list: each frame's elements (lines, ellipses, shapes, polygons) gathered in groups, sorted
  by depth and drawn, and the pool they are made in.
- `calendar.md`: the campaign calendar (`HBDate`), which nothing in the game calls: dates from the year 3000 and
  minutes, and its quirks.
- `heaps.md`: the game's memory pools (`HeapManager`, `UserHeap`), its lists, priority queue and sorting, and the memory routines.
- `sound.md`: the sound: the renderer's channels and streams over a DirectSound of our own that SDL plays, the
  sound effects, the music and when each tune plays, the radio's messages.
- `movies.md`: the movies: the Smacker decoder of our own and how the library answered, the movie window, which
  movies the game plays where, and their quirks.
- `mcgng.md`: MCG-NG (a newer engine for the game's data, MIT) checked against the exe as a cross-check for file
  formats: what it gets right, and where it is wrong.
- `mc2.md`: MechCommander 2's released source as a cross-check, file by file, and its license's limits.
- `debug-types.h`: the structures in the exe's own debug information, for Ghidra (generated).
- `class-layouts.md`: the game classes' layouts read from the exe's code, and MechCommander 2's against them.
- `game-types.h`: those layouts, for Ghidra (generated).

## The code

- `src/`: the game, plain C++ with no SDL; it mirrors the original's source tree as the exe's own strings name it.
  Every ported function starts with its original address.
- `src/crt/`: the 1999 C runtime's behavior where the game depends on it. Every ported float-to-int cast goes
  through `crt_ftol` (`src/crt/ftol.h`, `vfx.md`): the original's `_ftol` wraps past 32 bits, a plain cast doesn't.
- `src/gui/display.h`: the interface the game reaches the window, the screen and the clock through (`shell.md`).
- `src/frontend/sdl/`: the SDL 3 layer standing in for DirectX and Win32, one to one.
- `src/upgrades/`: anything the original didn't have, optional and off by default.
- `tests/`: the tests (`testing.md`); `tests/differential/`, the checks against the original's code.
- `tools/`: the test ledger and the analysis tools.
- `extern/re-kit/`: the shared setup kit (a submodule), which finds and imports the player's copy.
