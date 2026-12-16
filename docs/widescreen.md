# Widescreen

The original draws a 640x480 frame of 256 colors. Widescreen is an upgrade of ours (`src/upgrades/widescreen/`,
on by default since MC1-321) in four pieces: this one (MC1-311) shows the frame at any resolution and screen shape, sharply
scaled, with the mouse mapped to it; MC1-312 widens the battlefield, MC1-313 the mission interface and MC1-314 the
logistics screens. With the upgrade off, the game is exactly as before. The next step, the menu, briefing and logistics screens widened to 16:9, is planned in
`docs/widescreen-screens.md` (MC1-334). Missions at up to 4K and ultrawide, with more zoom levels, are planned in
`docs/widescreen-missions.md` (MC1-335).

## The setting

`resolution = WxH` in the rebuild's settings file (`mcg.cfg` in the write folder, `docs/fixes.md` "The bug-fix
switch"), from 640x480 to 5120x2160; `off` is the original's window. `mcg --resolution WxH` (or `off`) sets it and
writes it to the file (`resolution = off` too, so off stays off), keeping the file's other lines; the next start
reads it.

With no line and no `--resolution` (MC1-321, Owen's decision of 2026-12-13), the game takes the shape of the display
its window opens on: SDL's desktop mode of the primary display, as `WxH` (`fromDesktop`, called from `run_app`), so
the frame is 480 high at that shape (854x480 at 16:9, 1152x480 at 21:9). A display of 4:3 or taller keeps the
original 640x480. A desktop past 5120x2160 (8K, 5K at 100%, a 7680x2160 super-ultrawide) is brought inside it at
its shape (7680x4320 becomes 3840x2160), the window's size. That default isn't written to the file, so it follows the display the next time. It is
`kDefaultOn` in `src/upgrades/widescreen/widescreen.h`. The tests run on SDL's dummy video, whose desktop is
1024x768 (4:3), so every test that doesn't ask for a resolution keeps the original picture; `AppOptions::desktop`
gives a test another desktop. A bad value is reported
on stderr and not taken. The code: `upgrades::widescreen::settings()`, `parse`, `readLine` (called from
`mcfix::readSettings`), `save` (called from `run_app`).

The setup menu's DISPLAY page (MC1-322, docs/setup-menu.md) sets it too: SCREEN SHAPE's FIT MY SCREEN removes the
line, ORIGINAL 4:3 writes `resolution = off`, through `save(path, settings)`, which leaves the running settings as they
are. The frame's size is fixed at the start, so the choice takes effect at the next one.

## The picture

The window opens at W x H (resizable); in full screen the display mode nearest W x H is asked for, else the desktop.
Each frame, the game's frame (640x480 in MC1-311; the output's shape since MC1-312, below) goes where `upgrades::widescreen::fit` puts it in the window's current output:

- **Integer**: when a whole scale fills one side exactly (1280x960, 1920x1440, 2560x1440 at 3x), the frame is drawn
  at that scale, nearest-neighbor: every pixel a square block.
- **Sharp**: otherwise the frame is drawn at the next whole scale above the fit (nearest-neighbor, into a texture
  of its own) and that is filtered down to the fit (linear). The pixels stay square and sharp; only their edges are
  blended, at most one output pixel wide.
- The frame keeps its shape: the side that doesn't fill gets black bars (pillarbox at 16:9, letterbox at 5:4). It is
  never stretched.

| Output | Frame's place | How |
|---|---|---|
| 1280x720 | 960x720 at 160,0 | 2x, then down to 1.5x |
| 1920x1080 | 1440x1080 at 240,0 | 3x, then down to 2.25x |
| 3840x2160 | 2880x2160 at 480,0 | 5x, then down to 4.5x |
| 2560x1440 | 1920x1440 at 320,0 | 3x exactly |
| 1280x960 | the whole output | 2x exactly |

With the upgrade off, the window keeps SDL's letterbox presentation of a 640x480 texture, scaled nearest, as before
(`docs/fixes.md`, "on SDL, a texture scaled to the window").

## The mouse

A window position becomes the frame's through the same rectangle (`toFrame`): the output pixel (the window's point
through SDL's render coordinates, so a high-density display maps too), less the rectangle's corner, scaled to 640x480
and clamped to it: the bars give the nearest edge. Warping the cursor goes the other way (`toOutput`, a frame pixel's
center). The game sees the same 640x480 positions as before.

## The map: where the game assumes 640x480

Sized for MC1-312 to 314. Found three ways: `tools/widescreen_scan.py` over the exe's disassembly (the immediates
640, 639, 480, 479, the size globals and fields, the float constants of the screen's size), a read of the port's
code by area, and the original's own larger screens run headless (below). Addresses are the original's; the port's
function carries the same address.

### The original already runs larger: `Resolution`

`prefs.cfg`'s hidden `l Resolution = 1|2|3` (`docs/discoveries.md`) makes the whole game 800x600, 1024x768 or
1280x1024: `systemInit` (0x007590d0) sets `displayWidth`/`displayHeight` (0x007a9e70, 0x007aa920) and `aSystem::start`
(0x00612c10) copies them into `screenWidth`/`screenHeight` (`application` +0x8fc, +0x900), which `width()` (0x00614780)
and `height()` (0x00614790) return. The port does this today (checked headless, `--mission mis0101` and the main
menu, 800x600 and 1280x1024, windowed):

- **The battlefield fills the larger screen.** The terrain, the objects and the edge scrolling all follow it.
- **The mission interface keeps its corners.** The tactical map stays at the top left, the mech bar at the bottom
  left, at their 640x480 sizes.
- **The logistics screens stay 640x480 at the top left**, with black to the right and below.

So the seam for 312 to 314 is the original's own: the upgrade sets `displayWidth`/`displayHeight` to a wider frame
(e.g. 854x480 or 1280x720, any size, not only the three presets), `fit` scales that frame as it does 640x480, and
each piece fixes what doesn't follow. `fit` and the mouse already take the frame's size from the texture, so a
wider frame needs nothing more from this piece.

### The size variables (the shell)

| What | Where | Follows a new size? |
|---|---|---|
| `GAME_SCREEN_WIDTH`/`HEIGHT` 640x480 | `RealWinMain` pushes them, 0x00610e7a, to `aSystem::start` | the request only; `systemInit` replaces it |
| `displayWidth`/`displayHeight` | set at 0x00612c10 from the request, then by `Resolution` | the source |
| `screenWidth`/`screenHeight` (`width()`, `height()`) | stored at 0x00612f25 and 0x00612f2e | yes: everything below reads them |
| `screenPort` | made at 0x00612c10 from the request (640x480), not `screenWidth` | takes the real size at the first `aLockScreen` (0x006104ff) |
| `gWidth`/`gHeight` (0x00789f70, 0x00789f74) | the DirectDraw surface's size: `startupDirectDraw` 0x0060dd47, `resetDirectDraw` 0x0060e060 and 0x0060e1a5 | yes; read by `aLockScreen`, `InitWindowMode` 0x006125fd, `InitFullScreen` 0x00612792, `UpdateDisplay` 0x0061e990, `blankScreen` 0x0061e0d9, `SaveMouseBackBuffer` 0x0061dfdc, `EraseMouseInBuffer` 0x0061f098, `LockScreen` 0x0061f387, `GrabScreenImage` 0x0075e630 (never called) |
| `Mission::run`'s `resetDirectDraw(width(), height())` | 0x0072af00 (`resetDisplay`) | yes |
| the edge-scroll rectangle | `setScrollRect` 0x0060e400, at start: 1 in from the left and top, 4 from the right and bottom | yes |
| the port's SDL texture | `display_sdl` `open`, at the size asked | yes (made at the frame's size; a frame of another size is dropped) |

Fixed in the shell: the cursor's first place, 320,240 (`AG_mouseX`/`Y`, 0x0078aaf0; the port's `--mission` start
too); the frame-rate graph's columns (`UpdateDisplay`, a debug overlay); the startup window's art and text
(`aStartupWindow::display`, about 60 positions, around 320,240); and the port's `wipeScreen` before a movie (the
whole screen since MC1-312; the movie itself is drawn at 640x480).

### The battlefield (MC1-312)

Follows the size: the main view's holder (`aMainWindow::init` 0x006ad940, resized to the application on event 0x12)
and its panes (`aHolderObject::Retile` 0x006163c0); the camera's width, height and halves, re-read from the pane
every frame (`Camera::render` 0x006af420; `viewWindow::resize` 0x006ad4e0); the terrain's projection and its
visible-block culling (`TerrainWindow::render` 0x0073ca10, against the pane); every object's on-screen test and
screen position (`BattleMech::onScreen` 0x0067afd0, `GroundVehicle::onScreen` 0x0066d670, `BigGameObject::onScreen`
0x00665380, the `recalcBounds` and `isVisible` of the appearances, trees, smoke, fire, artillery: all against the
camera's width and halves).

Fixed:
- `CAMERAS.FIT`'s window (70,30 to 570,362) gives the camera's size until its first frame; `Retile` replaces it.
- The pause picture at y = 60 (`Camera::render`), centered in x.
- The smooth scroll ("swoopy") is off under 250 pixels (`viewWindow::resize`) or 150 (`Camera::init` 0x006ae550, never
  called): a wider view only keeps it on.
- The story screen between missions: a 640x480 picture at 0,0 (`Mission::run`, 0x0072b5b1).
- A wider view shows more of the map. A small map shows black past its edges (mis0101 at 1280x1024 shows the whole
  map), and `Camera::setPosition` (0x006afd90) clamps the camera's center to the map, not the view's edges.

What 312 does (the frame, kept 480 high, takes the output's shape):

- **The frame's size.** `frameSize`: 480 high and as wide as the output's shape, rounded to even (854x480 at 16:9,
  1138x480 at 21:9, 768x480 at 16:10), or 640 wide and taller for an output narrower than 4:3 (640x512 at 5:4). No
  zoom: the map's scale is the original's, the view only wider. `gameHooks.systemInit` is wrapped
  (`wideSystemInit`, `src/frontend/sdl/app.cpp`): the original's `systemInit` reads `Resolution`, then the frame's size
  goes into `displayWidth`/`displayHeight`, which `aSystem::start` copies to the application, exactly the original's
  own path. The battlefield then fills it by itself (above). The mission's first cursor goes to the frame's middle.
- **Play stays the original's.** Sight, sensors, fog and the AI never read the view. Four places in the original do:
  - `Elemental::update` (0x0065dbb0): an infantry squad off screen is taken off (its pilot told, `status` 2);
  - `BattleMech::update` (0x0067b780) and `GroundVehicle::update` (0x0066df10): a unit told to leave by the map's
    edge (`checkMapEdge`) is removed once off screen;
  - `Smoke::update` (0x00693e80): a puff landing on the ground draws its sideways speed from the game's random
    numbers only while on screen.

  With the upgrade on, each asks the original's view instead: `originalView` (`battlefield.h`) runs the test with
  camera 1's width, height and halves at 640x480 around the same middle, then puts them back; the wide test still
  runs after it for what's drawn. A puff seen only in the wide margins (`active` 2) draws from the upgrade's own
  numbers (`ownRollDice`, `ownRandomNumber`).
- **The start noise** (`StepNoise`, `UpdateDisplay`) draws a random number per pixel pair across the whole screen;
  past 640x480 it draws from `ownRand`, so the game's numbers run as in the original.
- **Checked, and drawing only:** the bullets', explosions', fires', lights', lasers', trains' and artillery's
  `onScreen` set only their appearance's visibility; `Artillery`'s and `Debris`' random numbers are drawn in their
  updates whatever the view; the animations' timing ignores visibility (`SpriteTree::getGesture`,
  `ElementalTree::getGesture`); the buildings' sounds by visibility follow sound's real time already.
- The logistics screens and the front end stay 640x480 at 0,0 inside the wider frame, and the window shows only that
  part (MC1-314); the mission panels keep their corners (MC1-313).

### The mission interface (MC1-313)

Two panels, placed from the screen's corners: the tactical map (`TacticalMap::init` 0x007406c0, at 0,0; slid off the
left when hidden, `HideMe` 0x00745d50) and the mech bar (`InterfaceObject::init` 0x006cb920: `resize(640, 61)` at
0x006cb9a3, `moveTo(0, height() - 62)`; again on resize, `aMechBar::handleEvent` 0x006ca290). Everything else in them
is placed inside the panel: about 230 positions, nearly all in `TacticalMap` (`init` 42, `draw` 14,
`SetDisplayType` 13, `display` 12, `drawPilot` 10; the map's rectangle 6,34 to 135,163, its scroll buttons, the
tabs, the palette strip, the briefing and salvage views at 5,34 118x184) and the bar's icons (`aMechBar::display`,
`LanceIcon::display`, `FriendlyMechIcon`). They need no change for a wider screen; the panels' anchors do the work.
What 313 decides: the bar's 640 width (wider, or centered); the tactical map's scale (`worldToTacMap` 0x007436d0,
`tacMapToWorld` 0x007437d0: the map drawn into the panel, not the screen); and whether the panels grow at high
resolutions, where 640x480 panels are small.

Data: `IFACE.FIT` (drag distance 20, scroll speeds; its `[ABL Window]` at 0,400 is the debugger's), `windows.fit`
(`TacHidden`, `MainZoomed`), `CAMERAS.FIT` above.

What 313 found: with the frame at the output's shape and 480 high (312), the original's own anchors lay the mission
out, and no code changes:

- The tactical map stays at the frame's top left, the mech bar at its bottom left (`moveTo(0, height() - 62)` from
  the application's height, 0x006cb9a3 and `aMechBar::handleEvent`): at 640x512 (5:4) it moves down with the frame's
  bottom. Its icons and lances are placed inside it, its 640 width is the original's. They are anchored to their
  edges, as in the original at `Resolution` 2 and 3, never stretched; the frame being 480 high, they keep their size
  on screen at any output.
- The pause picture (Pause or Escape) is drawn at the camera's middle column (`Camera::render` 0x006af420,
  `halfWidth`, y 60), and the network game's question (`asked`) at its middle: both centered on the wider frame.
- The messages live in the panels: the chat and the objectives in the tactical map (`TacticalMap::handleChatMessage`,
  its briefing view), the pilots' videos in its `VideoWindow`; the mouse-over tags (`InterfaceObject::UpdateMouseState`)
  and the mechs' name tags follow the objects' screen places.
- The mouse goes through the window's mapping at the frame's size (`toFrame` with the texture's width and height,
  `src/frontend/sdl/display_sdl.cpp`), so a click past column 640 is a click there; the scroll rectangle and the
  drag box follow the application's size.
- Escape in a mission pauses (`aSystem`'s event handler, key 0x1b: `gamePaused`, or `gameAsked` in a network game)
  rather than opening a menu; the options, load and save screens are the logistics screens (314).

### The logistics screens (MC1-314)

Every screen is a 640x480 object at 0,0 with its art and controls placed inside: `BriefingScreen::init` 0x006da4b0
(push 640, 480 at 0x006da4c0), `PurchaseScreen::init` 0x007064c0, `RepairScreen::init` 0x00707410,
`Logistics::init` 0x006edcc0 (the load, save and preferences screens at 0x006eed3c, the session screen in the
same function). Inside them: about 95 positions in the
briefing screen, 133 in the purchase screen, 168 in the repair screen, 78 in the shared inventory blocks
(`invblock.cpp`), each a copy, a text, a hit rectangle or a pane, in screen coordinates (the screen is at 0,0), and
the full-screen backgrounds (`lsbbk00.tga`, `lspbk00.tga`, `lsrbk00.tga` and the like). One absolute rectangle in the
exe: `BriefingScreen::handleEvent`'s 211,367 to 639,479 (0x006dc727).

The rest, also placed in screen coordinates: the session (lobby) screen, 640x480 at 0,0 (about 50 positions); the
chat window (25); the dialogs (42): the purchase dialog at 229,162 (`Logistics::init`, 0x006eef3b), `ReusableDialog`
centered on 320,240 (`activate` 0x006e0b20) or on the application's width at y = 200 (`init` 0x006e0420, which
follows); the main menu, preferences, load and save screens and the network menus, placed from their FIT files
(`mainScreen.fit`, `mpscreen.fit`, `lanscreen.fit`, `prefScreen.fit` and the like: data, about 60 positions in code);
the slide between screens, a 427x462 pane copied to 211,16 (`Logistics::transition` 0x006fce70 and the `setUp`
screens); and the mission results screen (`MissionResultsScreen::init` 0x0072c5b0, its children placed from 40,15,
about 120 positions; its haze follows the application's size, `display` 0x0072cf00).

What 314 does: the frame stays the wide one throughout (the game is never resized), and the window shows only the
part that's drawn. Off the mission view, it shows the frame's top-left 640x480, where every one of these screens
draws, centered at the sharp scale with black bars, like MC1-311's picture; in the mission view, the whole frame.
The mission view is the flow's state 7 with a scenario running (`Mission::run` 0x0072af00: 3 logistics and the menus,
6 the results, 8, 10 and 13 the movies, 20 the features; `wideMissionView` in `src/frontend/sdl/app.cpp`, through
`upgrades::widescreen::wholeFrameView`). The mouse maps through the shown part (`toFrame` with its size), so the
screens' clicks land and the cursor can't leave them. Each present clears the window first and the scaled texture
is remade at a new size, so a switch leaves no stale border; the start noise covers the whole frame as a mission
begins. The mission results screen shows centered over the mission behind it, as the original's at 640x480.

The screen a view asks about is the one the GUI last drew into the frame (MC1-425), not the current one. A screen
change makes the new screen current at once, but the frame keeps the old picture until `UpdateDisplay` (0x0061e2e0)
next draws the screens: through the campaign's load and the palette fade (`fadeDownCurrentPalette` 0x00614f90, which
presents the old frame as it darkens). Starting a campaign from the main menu showed that stretch with the briefing's
layout: the whole 854 columns, so the fading menu sat at the left with no sides. `UpdateDisplay` now notes the screen
after the screens' display (`upgrades::widescreen::screenDrawn`), and the menu and panel views follow that one, so
the fade keeps the menu centered with its sides and the briefing turns wide when it first draws. What it notes is the
screen's kind (menu or panel) and whether the draw was a scenario's load: launching a mission, the load's noise and
connecting bar fill the whole frame while the mission is still state 3, so about 65 frames showed only the middle 640
columns. A load's draw is now shown whole, as the mission after it. The mission view (state 7 with a scenario) is
still asked live; the results screen over it stays centered, as above. Loading a mission from the main menu's Load
screen keeps the menu centered until the briefing draws, with no change needed.

The screen's movies (MC1-331). `aSystem::startSmackerMovie` (0x00614390) centers a full-screen movie's window on
the application's width: in the 854 x 480 frame OPENING (640 x 348) sits at x 107 to 746. Before MC1-331 the window
then showed the frame's top-left 640 x 480, so the movie's right 107 columns were cut, and what remained sat right
of center at the screen's shape (Owen's "off center video", 12-14). Now, while the application's `smackerWindow` has
a movie open (`wideMovieView` in `src/frontend/sdl/app.cpp`, through `upgrades::widescreen::movieView`), the output
shows that window's rectangle alone, fitted whole at its own shape and centered, black in the rest: OPENING at 16:9
fills the width with bars above and below, at 21:9 the height with bars at the sides. The mouse and the cursor's
warp map through the same rectangle. LOGOS1, OPENING and CLOSING all play this way; a briefing's movie plays in
its own window inside the screen, not through `smackerWindow`, and is unchanged. With resolution off the frame is
640 x 480 and the movie shows where the original puts it.

The test (`mcg_widescreen_full_screen_movies_fill_the_screen`) plays the real start. While a movie has the screen
`aSystem::run` (0x00614490) runs no callbacks, so the test works from its `peekMessage`, once per pass: it keeps the
output window at the resolution under test (SDL's dummy desktop is 1024 x 768, and the display may open again between
movies), and tells movies apart by window, Smack, height and the frame number going back (a new movie can reuse the
last one's window). At the first present with 30% of the movie's rectangle lit (by frame 20 for LOGOS1, which goes
dark, 60 for the others) it keeps the frame and its colors as presented and takes the output's shot, then presses
Escape and clears `escapedSmackerMovie` so the next movie plays. MC1-358 adds the opening at 1280 x 720 and 16:10 (a 768 x 480 frame): centered in the frame and in the output, as at 1920 x 1080. (Owen's off-center opening on 12-14 came from a build before MC1-331.) The closing is started the way a won campaign starts
it (Mission +0x14 = 3, state 10). The setup kit's corner hint draws over movies (MC1-325, which has its own test), so
the test sets `RE_KIT_TEST=1` itself before each of its runs and puts the variable back after: a run without it in
the environment showed the hint in the bars of the first movie shot at each resolution. It sets both the process's
environment and SDL's copy of it: SDL makes its copy again from the process's at its next start, so a variable set in
the copy alone is gone after the first `run_app`.

MC1-337 widens what is shown off the mission view: up to 854 columns (`kScreenColumns`, 16:9 at 480 rows; the whole frame
when it is narrower), with the 640 screen in the middle at `(shown - 640) / 2` and black beside it. At 16:9 that is
107 columns a side, at 16:10 (a 768-column frame) 64, at 4:3 none; a 21:9 or wider frame still shows 854 with black
beyond. The mouse maps through the shown part and takes the margin off, so the position is the screen's, clamped to
its edge in a margin: the pointer can cross a margin, a button press there does nothing (a release always passes,
so a drag that ends there lets go). The hardware cursor and `warpCursor` add the margin back. The columns beside the
screen are filled by the stories that follow (the widened panels, the menu painting).

MC1-345 widens the four screens that hold a main pane (briefing, purchasing, mech bay, lobby) by `panelExtra()` columns
(`min(frame width, 854) - 640`: 214 at 16:9, 128 at 16:10, none at 4:3 or with the upgrade off). Each screen's init
asks for `640 + panelExtra()` (`BriefingScreen::init` 0x006da4c0, `PurchaseScreen::init` 0x007064c0,
`RepairScreen::init` 0x00707410, the session screen in `Logistics::init`), and `lPort::init(name)` loads its
background (`lsbbk00`, `lspbk00`, `lsrbk00`, `ses_bk00`) through `widenPanel`, the recipe of `tools/widescreen_screens.py`
(variant B, docs/widescreen-screens.md): a band of the picture's own pixels, cut at one column per run of rows,
mirrored and tiled across the new columns. While one of the four is the current screen (`panelScreenView`, set in
`app.cpp`) the window shows its whole width, so the screen fills it with no margin. Nothing else on them moves in
this story: the controls keep their 640 positions until MC1-346 (briefing), MC1-347 (purchasing and mech bay) and
MC1-348 (lobby). The script's `rects` command prints the screen and every object under it with its place and size
(`rect <class> x y w h`), the dump those stories read their positions from.

### What the scan's hits are

`python3 tools/widescreen_scan.py` lists 182 instructions. Outside the C runtime, after dropping a symbol's offset
(`<function+0x280>`) and stack frames: the size globals (42, the shell above), `application`'s size fields (5), and
20 immediates. Of those, the real sizes are `RealWinMain` 0x00610e7a, `InterfaceObject::init` 0x006cb9a3, the logistics
screens' inits and `Mission::run` above, and `BriefingScreen::handleEvent` 0x006dc727; 640 at 0x0061120d, 0x00612cee
and 0x00724c38 is a string's number (`cLoadString`), and `Scenario::init` 0x0073049b's is a structure's offset. The
float constants of the screen's size: none (0.75 at 0x0077c248 is a damage ratio). Positions inside a panel or a
screen are smaller numbers the scan can't tell from others; they were counted from the port's code.

## Tests

- `tests/test_widescreen.cpp` (mcgtests): the setting's values, the fit at each output (the table above and more),
  the mapping both ways at 1280x720, 1920x1080, 3840x2160 and 1280x960, and `mcg.cfg` read, replaced and dropped.
- `sdl_widescreen_mouse_through_the_window` (mcgsdltests): the real SDL display opened at each of the three outputs,
  window points mapped to the frame's corners, its middle, a quarter point and the bars; off, the window is the
  frame's.
- `mcg_widescreen_shows_the_game_at_each_resolution` (mcgsdltests): the game in a window (a write folder's prefs.cfg
  with `DirectDraw` off) at the three outputs; the script's `shot` writes the output (`out0001.bmp`, only with the
  upgrade on) beside the frame (`scrn0001.tga`): its size, black bars, the frame's pixels where the fit puts them; the
  setting written to `mcg.cfg`, kept for the next start, dropped by `off`.
- `widescreen_frame_size`, `widescreen_original_view_and_own_numbers` (mcgtests, MC1-312): the frame at each shape;
  the camera at 640x480 during an original-view test and restored after; the own numbers leave the game's seed.
- `mcg_widescreen_battlefield_plays_the_same` (mcgsdltests, MC1-312): the first campaign's mission 3 with combat, off
  and at 1920x1080 and 3840x2160, on the script's `steady` clocks and `seed 7` with the sound off (the music's and the
  radio's random numbers follow sound's real time): the same selection and orders (107 pixels right, the view's
  middle), then `world` at 1000, 2000 and 3000 frames must match line for line (`docs/testing.md`); the wide shot
  shows the map past column 640.
- `mcg_widescreen_mission_interface` (mcgsdltests, MC1-313): mission 3 at 1920x1080 (854x480), 1280x960 (640x480) and
  1280x1024 (640x512): a click on the mech bar's first icon at the frame's bottom selects, a click 54 pixels from the
  frame's right side lands there (the `state` line's mouse) and the mech walks toward it, a click in the tactical map
  moves the camera, Pause stops the turns and its picture is centered (the shot). `sdl_widescreen_mouse_through_the_window`
  maps the wider and taller frames' corners, middle and right side through the real window.
- `mcg_widescreen_campaign` (mcgsdltests, MC1-314): MC1-295's campaign script (main menu to mission 3) at 1920x1080:
  the menu, deployments, results and briefings in the output (`outNNNN.bmp`) are the frame's 640x480 at the fit with
  black bars, the missions the whole frame; the orders land and the saves are written.
  `sdl_widescreen_mouse_through_the_window` maps the 640x480 view inside the wide frame too.
- The breaks: a bound, the upscale, the mapping's offset and the save's replace (the unit tests); the window's
  mapping and the stretch (the SDL tests); the frame's rounding, the original view's halves and the own numbers on
  the game's `crt_rand` (the 312 unit tests); the start noise on the game's numbers (the play test); the bar at a
  fixed 480, the pause picture at 320 (the interface test) and the window's mapping at 640x480 (the SDL test), for
  313; the whole frame shown on every screen and the window cleared no more (the campaign test), and the mouse mapped
  through the whole frame off the mission view (the SDL test), for 314.
