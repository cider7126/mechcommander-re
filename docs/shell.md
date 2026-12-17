# The shell

The application shell: the program's start and end, its window and the window's messages, the main loop, the screen
and its colors. The original's sources are `G:\mcx\gui\Asystem.cpp` (aSystem), `G:\mcx\gui\updisp.cpp` (the frame on
screen) and `WinMain` in `main.cpp`. The port is `src/gui/asystem.*` and `src/gui/updisp.cpp` (MC1-38). Windows and
DirectDraw are replaced by a display layer (`src/gui/display.h`), which the SDL 3 front end fills
(`src/frontend/sdl/display_sdl.cpp`). Without a front end, the defaults run headless.

## Start

`WinMain` (`0x0075f760`) does three things:

1. It switches off the CD's autorun in the registry (`NoDriveTypeAutoRun`) and loads `imagehlp` for its crash
   reports. `FatalShutDown` (`0x0075e750`) puts them back, along with the screen saver and power settings.
   - **The port (FIX (A)):** none of this exists; the crash report goes through `AssertHooks` (`errors.md`).
2. It calls `RealWinMain` (`0x00610be0`).
3. It calls `FatalShutDown`.

**RealWinMain:**

1. It checks the memory and warns when the paging file is under 48 MB. The warning goes through `GeneralMsg`, which
   is `Fatal`.
   - **The port (FIX (A)):** it drops the check, since a modern machine can't be measured this way.
2. It seeds `rand` with the time.
3. It stops when Windows gives a previous instance.
4. It sets the default paths:
   - `c:\Program Files\Honor Bound\` (the game's working title);
   - `data\terrain\`, `data\palette\`, `data\art\`, `data\fonts\`, `data\sound\`, `data\sprites\`, `data\iface\`;
   - `palette.gif`.
5. It makes the application (`aSystem`, 0xb0c bytes) and calls `start(…, 640, 480)`. A failed start returns -4.
6. It runs `run`, then `stop`, then deletes the application.

The screen's size lives in one place, `GAME_SCREEN_WIDTH`/`GAME_SCREEN_HEIGHT` (`asystem.h`); MC1-22 widens it.

**aSystem::start** (`0x00612c10`), in the original's order. Each step that belongs to a later story is a named
slot in the code:

1. It zeroes its fields.
2. It reads strings `0x284`, `0x283`, `0x280`, `0x281` and `0x282`. The title is `0x283` (it overwrites `0x284`);
   the other three are read and never used. The title goes to `appName` and `WindowTitle`.
3. **One copy at a time:** the original leaves with -1 if its window ("MCX") or a file mapping of that name exists.
   - **The port (FIX (A)):** it takes a lock on `mcx.lock` in the player's write folder (`gui/instance.h`). Two
     copies on one save folder still refuse, and runs with folders of their own (the tests) don't collide. `stop`
     lets go of the lock; the system does too, however the program ends.
4. It registers the window class.
5. **The processor:** `cpuid` sets `Processor` (0 none, 1 a Pentium, 2 with MMX). 0 stops the game ("Pentium or
   better CPU required"), and 2 makes `UpdateDisplay` copy with MMX.
   - **The port (FIX (A)):** always 1, the plain path (`platform.md`).
6. It sets `displayWidth`/`displayHeight`, then calls `systemInit` (the game's settings and paths, and the
   FastFiles; step 6). `systemInit` also reads `system.cfg`'s `[systemHeap]` block: `systemHeapSize` and
   `guiHeapSize` (4,095,999 bytes each on the disc), which the heaps below are made with.
7. It sets the screen's size (+0x8fc, +0x900) and zeroes the 99 callback slots.
8. It makes `systemHeap` and `guiHeap` (from `systemHeapSize`/`guiHeapSize`: 1 MB each when `system.cfg` doesn't
   set them, `mallocFatals` -1), then calls `ParseCommandLine`.
9. **The window:** style 0xcb0000 sized to hold the screen, or a bare one full screen. None returns -2.
10. It makes the 26 `aFont` (`loadGuiFonts`, `gui.md`), then the line font (`Font`, `"font"`; `fonts.md`).
11. It makes `gamePalette` (`PaletteBlock` 0xb8 bytes, `init()`, then `init("palette")`) and calls
    `InitAlphaLookup` with it.
12. It opens `artFile` (`data\art\art.pak`).
13. It calls `startupDirectDraw(w, h, 8)`.
14. **The cursors** (`input.md`): up to 127 shapes from `cursors.pak` into `cursorShapes` (128 slots from
    `systemHeap`), `ShowCursor(0)`, the cursor (+0xb08) -1 and `MouseTimerInit`.
    - **The port (FIX (A)):** each shape is registered as a table for the shape readers (`sprites.md`), and the
      slots hold 128 of the port's pointers.
15. `screenPort` (an `aPort` the size of the screen, "Unable to create screenPort" when it can't be made; its pixels
    are the screen buffer, set by `aLockScreen`) and `screenWindow` (an `aObject` the size of the screen at depth
    -100, whose children are the game's screens; `gui.md`).
16. It calls `gamePalette->activate(0, 0)`, then `QueryPerformanceFrequency`, `UpdateDisplay` and `aUnlockScreen`.
17. The `aTimerManager` (+0xae4) and its `Init` (`gui.md`).
18. **Step 5:** `theInterface` (`InterfaceObject`). Then `userInit` builds the game's first screen; non-zero
    returns -10.
19. `setScrollRect`, +0xae0 0, `SetCurrentCursor(0)`, `showCursor(0)` (the cursor hidden until the first screen
    shows it), +0xae8 0xddac0000, and the mouse tracker callback (`aCallback`, its routine `CheckMouse`), added with
    `addCallback`.

`systemInit`, `userInit` and `userDestroy` (`HonorB.cpp`) are hooks (`gameHooks`) until steps 5 and 6.

**aSystem::stop** (`0x00613b70`) undoes `start`:

- The mouse tracker callback removed and deleted, then the mission's results screen (the field at +8, destroyed through its
  vtable and deleted, `0x613bb3` to `0x613be0`), `userDestroy`, the multiplayer object if one is left (`0x613be7`), `MouseTimerKill`, `ShowCursor(-1)`, the
  display, `ClipCursor(0)`, no current object, the palette, `artFile`, `screenWindow` (destroyed and deleted), the
  fonts (`freeGuiFonts`: each font's globals cleared, the table keeping its old pointers), the timer manager
  (`destroy`, then its block freed without its destructor), both heaps and the LZ packet buffer.
- **The port (FIX (A)):** the cursor shapes' table registrations are dropped before `systemHeap` goes.
- **The port (FIX (A)):** it also frees the palette `activatePalette` held. The original leaves that pointer
  dangling and destroys the heap under it; a second start in one process (the tests) would use it.


### aSystem (`asystem.h`)

| Field | Offset | Meaning |
|---|---|---|
| `directDraw` | +0x4ac | /+0x4b0 DirectDraw made |
| `primarySurface` | +0x4b4 | the full-screen surface |
| `flipToGDIFlag` | +0x4cc | setFlipToGDI's -1 |
| `palette` | +0x4d0 | the colors as last set, before gamma |
| `gamma` | +0x7d0 | 0 to 3: GammaColorTranslation applied that many times |
| `screenOffsetXValue` | +0x904 | the window's place (WM_MOVE) |
| `windowMade` | +0x90c | the window |
| `callbacks` | +0x914 | run each frame |
| `grabbedObjectValue` | +0xaa0 | the object that has the mouse (grab) |
| `textObjectValue` | +0xaa4 | the text box that has the keys (setText) |
| `currentObjectValue` | +0xaa8 | the object under the cursor |
| `cursorType` | +0xadc | the cursor asked for (SetCurrentCursor) |
| `fieldae0` | +0xae0 | -1: the cursor hidden (showCursor), SetCurrentCursor does nothing |
| `smackerWindow` | +0xaec | the movie the screen shows alone (startSmackerMovie's last) |
| `smackerMovie` | +0xaf0 | never set in this exe; ended and cleared as +0xaec is |
| `openingMovie` | +0xaf4 | aOpeningSmackerWindow::init's (never called) |
| `scrollLeft` | +0xaf8 | the screen's edges where the map scrolls (setScrollRect) |
| `cursor` | +0xb08 | the cursor shape shown (cursorShapes), -1 none |
- `FatalMsg` (0x006440d0): The crash report's header (McMsg1: the message, missionAppName, the scenario's time and turn) comes with the mission; then Fatal.
- `RollDice` (0x00644b80): True `percent` times in a hundred: rand() scaled to 0..99 (rand's 15 bits times 100, shifted).

## The main loop (`aSystem::run`, `0x00614490`)

Before the loop, each of `screenWindow`'s children is drawn (`draw`, vtable +0x40), then `UpdateDisplay`. Each pass of
the loop:

1. **The clock:** `QueryPerformanceCounter` into `startTime`.
2. **The messages:** they are taken out one by one; `WM_QUIT` ends the loop after this pass. Each one goes through
   `TranslateMessage` to `WndProc`.
   - **The port (FIX (A)):** `winput::translate` makes `TranslateMessage`'s characters (`input.md`).
3. **Not active** (`applicationActive` 0): it waits for a message. When quitting, it ends any movie and removes
   `featureScreen`.
4. **Active:**
   - unless a movie plays, each callback in the slots (+0x914, count +0x910) runs (`aCallback::exec`, its vtable's
     first slot: its routine, then its message to its object);
   - then `UpdateDisplay(takeScreenShot, scenario's static…)`, and `takeScreenShot` is cleared.
4a. **The steps (the port, FIX (A), docs/fixes.md `aSystem::run`):** the callbacks above don't run once per pass. Time is
   owed in exact steps of 1/30 s (1/15 s with `lockFrameRate`) from the display's counter, each pass's measured time
   (at most 0.25 s) added to what is owed. A pass runs the whole callback list once for each step owed, 0 or more, then
   `UpdateDisplay` once. Inside a step `frameLength` is 1/30 and `frameRate` 30 (the lock's 1/15 and 15 as the original);
   the frame-rate graph shows 30 for that reason. `--frames N` and the debug start's frame hook count steps.
   What follows (the original's own timing) is what the steps stand in for:
5. **The frame's time:**
   - The counts are the high halves' difference times 2^32 plus the low halves' difference (signed); 0 becomes
     0.0001.
   - `frameLength` is that over the low half of `countsPerSecond`, at most 0.25 s.
   - `frameRate` is the whole `countsPerSecond` over it, at least 4.
   - With `lockFrameRate`: it sleeps `67 - frameLength*1000` ms when that is positive, then sets 1/15 s and 15
     frames.

**The callbacks** (`addCallback` `0x006147f0`, `removeCallback` `0x00614840`):

- `addCallback` returns 3 once 98 are held, so the last of the 99 slots is never used. It returns 2 for none,
  else 0.
- `removeCallback` takes out the first slot holding the callback and moves the rest down. It returns 1 when the
  callback isn't there.
- The decompiler shows a different removal (all matches, skipping one after each); the assembly and the test settle
  it.
- `aSystem::RemoveTimer` (0x006155f0): Nothing without the manager (before start's, after stop's), as RemoveTimers.
- `aSystem::addCallback` (0x006147f0): 3 when 98 are held (the last of the 99 slots is never used), 2 for none, else 0.
- `aSystem::removeCallback` (0x00614840): The first slot holding it taken out, the rest moved down: 0; 1 when it isn't there, 2 for none.
- `smackWindowPointer` (0x007ab144): last (written, never read).

## The window's messages (`WndProc`, `0x00612080`)

**Handled here first:**

- **`WM_DESTROY`:** `PostQuitMessage`.
- **`WM_MOVE`:** the screen's offsets.
- **`WM_SIZE`:** a window sized other than the screen is put back with `SetWindowPos`.
  - **The port (FIX (A)):** the display layer scales the screen to the window and keeps its shape.
- **`WM_PAINT`:** a redraw in a window.
- **`WM_ERASEBKGND`:** -1 once the screen is up.
- **The palette messages:** `WM_QUERYNEWPALETTE` and `WM_PALETTECHANGED` select and realize the desktop's palette.
  - **The port (FIX (A)):** there is no desktop palette; it keeps the return values.
- **`WM_ACTIVATEAPP`:**
  - It ends a movie.
  - It sets `applicationActive`, except in a network game, which leaves full screen and stays active.
  - Coming back, it redraws.
- **Escape (`WM_KEYDOWN` 0x1b):** it ends a movie, blanking the screen twice for one on the whole screen.

**After that:** `translateMessage` (`0x00611860`, the game's input: `input.md`) gets every message the cases
above don't end, and a non-zero result ends there (it always returns 0). Then:

- **Alt+Enter (`WM_SYSKEYDOWN` 0xd), when `allowMagicWindowSwitching` (on):** it switches between a window and the
  whole display (`InitWindowMode` `0x006125d0`, `InitFullScreen` `0x00612710`), or beeps during a movie.
- **`WM_SYSCHAR`:** swallowed.
- **`WM_SYSCOMMAND`:**
  - the menu key and minimize are swallowed;
  - maximize goes full screen.
- **Anything else:** `DefWindowProc`.

**The port:** messages come from the display layer, with Windows' numbers.

- SDL's close request is `WM_CLOSE`, and the layer's `DefWindowProc` sends `WM_DESTROY` for it, as Windows does.
- Focus gives `WM_ACTIVATEAPP`, exposure `WM_PAINT`, and moves and resizes `WM_MOVE` and `WM_SIZE`.
- The keys, the characters and the mouse go into Windows' input (`winput`, `input.md`).

## The screen

**`startupDirectDraw`** (`0x0060db20`):

- The screen is an 8-bit, top-down DIB section of w by h (`OffScreenPointer`). Its colors start as the system
  palette's.
- Full screen, it adds exclusive mode, the display mode, the primary and back surfaces and a DirectDraw palette.
- `resetDirectDraw` (`0x0060df40`) remakes them after a switch; `shutdownDirectDraw` (`0x0060e330`) releases them.
- **The port (FIX (A)):**
  - The buffer is ours; the window, the scaling and the colors on screen are the display layer's.
  - Colors 0..9 and 246..255 start as Windows' 20 reserved colors, which is what the system palette gave in
    256-color modes.

**`UpdateDisplay`** (`0x0061e2e0`) is one frame:

1. The `+0xaf0` movie (never set in this exe) draws and, once over, ends; nothing more. While `MouseTimer` holds the
   screen (`InMouseCritSec`) it returns at once.
2. With a palette held by `activatePalette`, it calls `fadeDownCurrentPalette` first.
3. It takes `MouseCritSec`.
4. With a movie the screen shows alone (`+0xaec`, `movies.md`), only it draws, the screen locked round it.
   Otherwise `screenWindow`'s children show themselves (`display`, vtable +0xc8: each object's port copied to the screen,
   then its children's; `gui.md`). With the logistics screen up (`logisticsUp`, a hook until step 5),
   `screenWindow`'s pane is wiped first.
5. **A screenshot:** `scrn%04d.tga` through `writeTGA8Bit`, numbered from 1 each run. Its colors come from
   `gamePalette`, not from the screen (`pictures.md`).
6. **Static** (a scenario's): each row, with `RollDice(odds)`, filled with random colors 0..31, two pixels to a
   `rand`.
7. **The network game's "connecting" picture:** with a bar 7 pixels high, `connectTime` hundredths of 188 pixels
   long, in color 0xe4 (a flat polygon).
8. **The frame-rate record:** 512 frames, capped at 60. With `AndyFramerate`, it draws a debug graph: its labels
   "60+ f/s" and "0   f/s" in `whiteFont` on `screenWindow`'s pane, two white lines, ticks, and each frame at 3
   pixels a frame per second.
9. With `keepScreenBlack`, it wipes the screen.
10. The movie the screen shows alone: its colors when it brings new ones (`checkSmackerPalette`) and the frame shown
    without the cursor, or, once over, ended, destroyed and deleted. The frame ends there.
11. **The cursor** (`input.md`): its place read, its box saved, its shape drawn into the frame. Then the screen
    goes up:
    - in a window, `BitBlt` of the DIB section;
    - full screen, a copy into the back surface and a flip, restoring lost surfaces;
    - **the port (FIX (A)):** the display layer's `present`; full screen, the frame is copied onto the primary
      surface (`shell.primaryPointer`) first, which is what the display shows and `MouseTimer` draws on.
12. **The held palette:** after `Sleep(17)`, `tweakDDPalette(first, count, held, 6-bit)` (not at 16 bits), and the
    held block is freed.

`blankScreen` (`0x0061e080`) wipes the screen to color 0 and shows it at once, with the cursor.
`LockScreen`/`UnLockScreen` (`0x0061f2f0`, `0x0061f3f0`) are the mouse thread's: the primary surface locked (1, or
1 when already locked; 0 when it can't be), then unlocked, which shows what was drawn (`input.md`).
- `aSystem::setScrollRect` (0x0060e400): The map scrolls when the cursor leaves 1..width-4, 1..height-4 (ScrollScreen).
- `aSystem::resetDirectDraw` (0x0060df40): After a switch between a window and the whole display: the old surface wiped and released, the new one made.

## The colors

- **`activatePalette(rgb, first, count)`** (`0x006151c0`):
  - From a first color past 0: on screen at once, through `tweakDDPalette(first, count, rgb + first*3, 6-bit)`.
  - From 0: copied to a block from `guiHeap` (`paletteRgb`) and held until after the next frame, so a new
    screen's colors go up with its first picture.
  - `Palette::activate` reaches it through `activatePaletteHook` (`vfx.md`).
  - **The port (FIX (A)):** it holds at most 256 colors (the block's size).
- **`tweakDDPalette(first, count, rgb, sixBit)`** (`0x00614a70`):
  - Outside a movie in a window, it keeps to colors 10..245, so Windows' 20 stay.
  - It stores the colors as set (+0x4d0, shifted to 8 bits when `sixBit`).
  - Then it fills both tables the screen reads (LogicalPalette's entries, red green blue; the DIB section's, blue
    green red), through `GammaColorTranslation` (a 256-byte curve in the exe) at the gamma level (+0x7d0):
    - level 0: none;
    - levels 1 and 3: once;
    - level 2: twice.
- **`gammaCorrectCurrentPalette`:**
  - With a level (`0x00614da0`), it applies the curve to colors 10..245 that many times, so level 3 does go three
    times here.
  - Without one (`0x00614d60`), it steps the level 0→1→2→3→0.
- **`fadeDownCurrentPalette`** (`0x00614f90`):
  - It only runs when color 10's red isn't 0 (it checks the byte at +0x4ee).
  - Each step takes `step` off every value of colors 10..245 and shows them, then waits at least 1/256 s.
  - The next step is the time that took, in 256ths, so a slow machine fades in fewer, larger steps. It stops after
    256 in all.
  - **The port (FIX (A)):** each step is presented, as the original's palette change showed at once.
- **`activatePaletteFromGIF`** (`0x00615400`) reads a GIF's colors into a local and drops them. Never called;
  preserved.
- `aSystem::tweakDDPalette` (0x00614a70): `count` colors from `first` (6-bit values when `sixBit`, taken to 8 by a shift) into the colors as set (+0x4d0), then on screen through the gamma level. Outside a movie in a window, colors 0..9 and 246..255 stay Windows'.
- `aSystem::gammaCorrectCurrentPalette` (0x00614d60): The next gamma level, 0 after 3.
- `aSystem::activatePaletteFromGIF` (0x00615400): Reads a GIF (palettePath + name, else the name as given) and takes its colors out, into a local that is then dropped: nothing changes on screen (docs/discoveries.md). Never called; preserved.

## The command line (`ParseCommandLine`, `0x00610940`)

**The options:**

| Option | Effect |
|---|---|
| `-mission N` (any case) | `globalGameSegment` = N when 1..99, else 0 |
| `+ N` (exactly `+`) | the same, for 1..50 |
| `-network ADDRESS` | after the loop, `StartMultiplayerGame(ADDRESS)` (`0x006106a0`, MC1 multiplayer) |
| `-load FILE` | `startupPakFile` = a copy of FILE |

`--version` (the port's own, not the original's; `src/frontend/sdl/main.cpp`) prints `src/build_info.h`'s build: the version (git's describe at configure time, a `v` tag or the commit, `unknown` outside git), the build number (the commit count, which only grows) and the game's name as the program shows it.

**Splitting the words:**

- The line is split at spaces in place: each run of spaces becomes NULs, and a leading space gives an empty first
  word.
- Each option takes the next word when there is one.
- The words' pointers go in a 30-entry array on the stack, with no bound. The 31st, 32nd and 33rd land on the three
  locals after it:
  - the network address;
  - the network flag;
  - the count, which is set again after the split.
- So **32 words or more start a network game at the 31st word**.
- `-network` reads its argument before it writes the flag. With `-network` as the 31st word, both are the 32nd
  word's slot.

**The port:** the frame is an array of 33 slots. That keeps all of this, and the differential test checks it.

- **From the 33rd word on (FIX (A)):** the original read the count, or a flag of -1, as a word and crashed. It also
  wrote a 34th word over the saved frame and return address. The port splits every word, keeps none past the 33rd,
  and stops reading at the first slot that isn't a word.

**`mcg`'s own options** (`--game`, `--write-dir`, `--original`, `--frames`, `--show-gif`, `--screenshot-frame`,
`--log-events`, `--show-window`, `--sound`, `--play-sample`, `--play-music`, `--play-movie`, `--movie-in-window`,
`--resolution`) are taken out. Before the game starts, `mcg` reads its own settings file, `mcg.cfg` in the write folder (`bugfixes = 0`
turns the bug-fix switch off, `docs/fixes.md`); `--original` turns it off over the file. `resolution = WxH` there (or `--resolution`, which writes it) turns on
the widescreen upgrade, `docs/widescreen.md`.
The rest is joined with spaces into the game's line.

## Where the game writes (FIX (B))

The original writes beside its exe: the campaign's saves and result files (`data\savegame\*.sav`, `*.pkk`, the profiles it packs, under `data\savegame\temp\`). The rebuild's game folder is the player's own copy and is never written, so the file layer (`src/Lib/win32file.cpp`) sends writes to the write folder (`mcg --write-dir`; the program calls `win32::setWriteRedirect` with it):

| Call | With a write folder set |
|---|---|
| read (`CreateFileA` for reading, `GetFileAttributesA`, `CopyFileA`'s source) | the write folder's file when it is there, else the game's |
| create (`CreateFileA` with `CREATE_ALWAYS`, `CopyFileA`'s target) | the write folder, its folders made |
| write to a file that is there | the write folder's; a file only the game has is copied up first, the game's stays as it was |
| `DeleteFileA` | removes the write folder's file; a game file stays on disk and is hidden from the game for the rest of the run |
| a scan (`listDirectory`) | both folders merged, a name in both once, a hidden one left out |

An absolute name is not redirected. With no redirect set (the unit tests, which keep their files in the working folder) everything happens in the working folder as before. A game file the game deletes comes back in the next run: nothing the game "deletes" is deleted from the game folder. Case is matched in both folders as in `diskPath`.

## The display layer (FIX (A))

`src/gui/display.h` has one entry for each thing Windows and DirectDraw did:

- open, switch, close;
- present the 8-bit screen through its 256 colors;
- peek and wait for messages;
- `PostQuitMessage`, `DefWindowProc`;
- the counter and its frequency;
- sleep, beep.

`display_sdl.cpp` does these on SDL 3:

- a resizable window with a streaming texture, scaled with its shape kept, nearest pixel;
- vsync on;
- the screen converted through the color table each present.

The headless default (`display.cpp`) has no window, only `WM_QUIT` messages, and the steady clock.

**The game's folder:**

- The game opens its files relative to its folder, as when Windows started it there. `mcg --game DIR` starts in
  DIR; without it, in the current folder.
- The game's strings come from that folder's `MCX.EXE` (`strings.md`).
- The player's files (screenshots, the lock, the error report) go to `--write-dir`, or by default to SDL's folder for the program
  (`Lib/writefolder.h`).

## The debug start

This is the port's own, not the original's (`src/gui/debugstart.*`). It fills `systemInit`, `userInit` and
`userDestroy` until those are ported:

- **`systemInit`:** opens every `*.fst` in the game's folder, as the original's does, and reads the two heaps'
  sizes and the sound switches from `system.cfg` as the original's does (without them `guiHeap` is 1 MB, too small for the fonts and a
  full-screen object).
  - **The port (FIX (A)):** `_findfirst` gives them by name on Windows, ignoring case; the port sorts them so.
- **`userInit`:**
  - It makes one `aObject` the size of the screen (its port wiped to 0) and adds it to `screenWindow`, as the
    game's screens are: `UpdateDisplay` copies it to the screen each frame.
  - With `--show-gif NAME`, it draws that GIF (through the game's `File`, so FastFiles count) at the top left of
    that object's port, and holds its colors with `activatePalette`.
  - With `--show-window`, a framed object (400 by 300 at 120, 90; `drawFramed`'s bevel, filled with color 0x16)
    under it, whose paint routine writes a line in each of the 13 interface fonts: the ten colors small, then white
    in the three sizes (`gui.md`).
  - It adds a callback (a real `aCallback`) that takes a screenshot at `--screenshot-frame` and posts quit after
    `--frames`, and shows the game's cursor from the first frame.
  - The screen-sized object is under every point, so every event reaches it (`input.md`); with `--log-events` each
    event it gets is a line in `events.log` in the write folder (frame, type, key, place, buttons, keys held, scan
    code, wParam).
  - With `--sound`, it makes `SoundSystem` from `sound.snd` as the game's `userInit` does (when `system.cfg` has
    `[UseSound]` and `[UseMusic]`, which `systemInit` reads); `--play-sample N` plays sound effect N and
    `--play-music N` tune N (looped) at the first frame, and `SoundSystem::update` runs each frame (`sound.md`).
  - With `--play-movie NAME`, it plays that movie at the first frame through `aSystem::startSmackerMovie`, as the game
    plays its opening: the screen shows it alone and the frames don't count until it is over (Escape ends it); with
    `--movie-in-window`, in a window over the picture, in its colors, as the briefing plays one (`movies.md`).
  - With `--show-map NAME` (MC1-46), it shows that map with no units (`camera.md`, `terrain.md` "Drawing"). It
    loads the game's palette (`data\palette\palette.fit`: its tables, and its colors shown), starts the object system
    (`startObjects` with `MIS0101.FIT`'s `[ObjectSystem]` values, as `Scenario::init` does) and the sprites, then the map
    (`Terrain::init`, whose object blocks make the map's trees and buildings and whose tactical map is made, added to the
    screen and drawn) and its scenario map (the `.dat`). It makes a draw list and a camera at the map's middle,
    looking down at 30 degrees, with the map's first window. Each frame:
    - the cursor within 8 pixels of an edge scrolls the view 24 pixels that way (`scrollCamera`);
    - `Camera::update` runs;
    - `Camera::render` draws into the screen object's pane (MC1-48: the list reset, `Terrain::render`, the grid
      with `--map-grid`, the objects, the list sorted and drawn).

    It makes the sprite manager and the appearance types too (`data\sprites\`, a 14 MB shape heap), which
    `Camera::render` reaches when the zoom changes. With `--map-units` (MC1-48), twelve units stand in rows around the
    view's middle: two of each appearance kind (an explosion and a tree, two vehicles, a bullet and a missile, two
    buildings, two kinds of elemental, a gate and a turret; `appearance.md`, "The debug start"), drawn as
    `Camera::render`'s objects. Every 3 seconds each turns 45 degrees and takes its next state.

    Everything is shown and seen (GodMode). The Inner Sphere is the player's side. `system.cfg`'s paths are set as
    the game's `systemInit` would set them. `--map-zoomed-out` starts at half size.
- **`userDestroy`:** destroys and deletes its objects, a movie it started still playing, and `SoundSystem`, then
  closes the FastFiles; with a
  map, it first destroys the map, the scenario map, the draw list and the palette.

The game's one full-screen GIF is `data\palette\palettex.gif` (640x400, in `MISC.FST`):

```
mcg --game game/install --write-dir <scratch> --show-gif 'data\palette\palettex.gif' --frames 5 --screenshot-frame 3
mcg --game game/install --write-dir <scratch> --show-gif 'data\palette\palettex.gif' --log-events
mcg --game game/install --write-dir <scratch> --show-gif 'data\palette\palettex.gif' --show-window
mcg --game game/install --write-dir <scratch> --sound --play-sample 3 --play-music 21
mcg --game game/install --write-dir <scratch> --show-map m0101
mcg --game game/install --write-dir <scratch> --show-map m0101 --map-grid
mcg --game game/install --write-dir <scratch> --show-map m0101 --map-units
```

## The SDL front end (`src/frontend/sdl/`)

`AppOptions` (`src/frontend/sdl/app.h`) holds the program's own options. The debug start's fields are in its section above.

| Field | Meaning |
|---|---|
| `writeDir` | the player's write folder (screenshots, the single-copy lock); empty: SDL's pref path |
| `commandLine` | the game's own command line (-mission N, + N, -network X, -load F) |
| `frames` | quit by itself after this many frames (0: run until the window is closed) |

`src/frontend/sdl/app.cpp` takes the player's write folder as given, or SDL's folder for this program's own files. It reads
the rebuild's settings (see `docs/fixes.md`), then the command line over them.

### The campaign loop, headless (`mcg --script`)

A script (`docs/fixes.md`, `AppOptions::script`) plays the campaign from the real start: main menu, the briefing, mission 1 (`mis0101`), `win 4` (a win is a scenario result above 3), the results, NEXT MISSION (`Logistics::saveCampaign`, `logisticsSaveGame`), the second briefing and mission 2. The test `mcg_campaign_plays_into_mission_2` runs it on SDL's dummy video and audio and checks the eight screenshots by region hash (the briefings share their chrome; mission 2 stands still; its left strip, x 69-110 y 86-108, changes from run to run and is left out) and that `start1.pkk`, `start2.pkk` and `MIS0101.pkk` are in the write folder. The game's folder is not written (FIX (B), "Where the game writes").

The run found four things in code the earlier tests never reached, each fixed with a note in `docs/fixes.md`: the logistics fade table starts as `AlphaTable`'s row 256 (`0x00794738`); `Logistics::darken` reads the lab screen's pane, as `0x006fd090` does; `loadCampaign`'s results file sits in the frame slot MSVC keeps to the function's end (`local_230`); `aCallback::exec` reads its message and target before the routine, which may free the callback (`0x00615830`). At shutdown `aSystem::stop` destroys the screen window with no children left, so the "Number of Children NOT Zero" assert (`aObject::destroy`, `src/gui/aobject.cpp`; `0x0060e7b6`) does not fire, plain or under ASan, after a campaign run that ends inside a mission or a briefing. With the mission results screen up it would: the original's `aSystem::stop` closes that screen (the mission's field +8) before `userDestroy` (`0x613bb3`), and `Mission::destroy` (`0x0072ac80`) never touches it, so `stop` does as the original does; `mcg_quits_from_the_results_screen` runs it.

`display_sdl.cpp` is the display layer on SDL:

- `SetCursorPos` (on a pixel of the game's screen): the window's place for it; the screen is scaled to the window.
- The game's screen is scaled to the window, its shape kept (a window sized other than the screen).
- The 8-bit screen goes through its colors (blue, green, red, unused) into the texture, then is shown.
- SDL's events go first through translate (the input ones into winput's queue), then the queue's next.
- An SDL event becomes the window message Windows would have sent (or is fed to winput, which queues it); false for one the
  game never saw.
- `DefWindowProc`: closing the window destroys it, and the window gets WM_DESTROY.
- `beep` (`MessageBeep`): no system beep here.
- `SDL_StartTextInput`: the layout's characters (WM_CHAR).
- Windows' virtual-key codes and set-1 scan codes for SDL's scan codes.
- `MouseTimer`'s change on the primary surface is shown on the main thread (SDL draws only there).

## Tests

- **`diff_shell`** (`tests/differential/test_shell.py`, about 15 seconds), against the original in the emulator:
  - **`ParseCommandLine`:** 20,000 random lines of 0 to 32 words. It compares the split line, the mission number,
    the `-load` copy, and whether and at which word a network game starts. Where the original crashed (a number
    read as a word), it only checks that the port stopped.
  - **`tweakDDPalette`:** every first, count, bit depth, gamma level, movie and window state; the colors as set,
    both tables and the result.
  - **`gammaCorrectCurrentPalette`:** both forms.
  - **`fadeDownCurrentPalette`:** each step's colors, on a clock both sides read alike.
  - **`activatePalette`:** both paths.
  - **`addCallback` and `removeCallback`:** runs that fill all 98 slots.
- **`shell_command_line_frame`, `shell_second_copy_refused`, `shell_error_report_in_write_folder`**
  (`tests/test_shell.cpp`, in `mcgtests`, also under the address sanitizer): the FIX (A) cases.
- **`mcg_shows_a_picture_and_screenshots`, `mcg_screen_and_its_colors`, `mcg_passes_the_game_its_command_line`,
  `mcg_loads_the_interface_fonts_and_shows_a_window`** (`tests/test_window.cpp`, in `mcgsdltests`, on SDL's dummy
  video and audio), the program as a player starts it:
  - the debug start's screenshot is compared with the GIF drawn apart, and with the game palette's colors;
  - every frame the window got is recorded: the last is the picture with the game's arrow at the top left (the
    mouse never moved), with the GIF's colors in 10..245 and Windows' in the rest;
  - `-mission 12` reaches the game;
  - the 26 fonts in their places, each the file's bytes, freed at the end; the debug start's window over the
    picture: its frame, its fill and a line of text in each of its 13 rows, the rest of the screen the picture.
- **`mcg_shows_a_map_and_scrolls_with_the_cursor`** (`tests/test_window.cpp`): the debug start's map view. The
  ground fills the screen; the cursor moved to the right edge scrolls the camera (x and y each up by the step) and
  the screen changes. The drawing itself is checked pixel for pixel against the original in
  `diff_terrain_draw` (`terrain.md`).
- The input's tests (`diff_input`, `input_*`, `sdl_windows_keys`, `sdl_input_becomes_the_games_events`):
  `input.md`.
- **CTest's `mcg_starts`:** `mcg` on the game's copy with a scratch write folder, three frames.
