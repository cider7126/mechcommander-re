# Missions at up to 4K and ultrawide, with more zoom levels (MC1-335)

The plan for the second and third pieces of MC1-333: a mission frame taller than 480 rows, up to 3840x2160 and
ultrawide (to 32:9) at that height, and zoom levels beyond the original's two. It builds on `docs/widescreen.md`
(MC1-311 to 314: the frame is 480 rows at the output's shape and is scaled up sharply). With resolution = off,
nothing changes.

## Where we start

- The frame is 480 rows. At 3840x2160 it is 854x480 scaled 4.5 times, so the battlefield looks as it does in the
  original, only wider. The panels (the tactical map, the mech bar) keep their size on screen.
- The original has two zooms (`docs/camera.md`): full size (`cameraScale` 100) and half size (`cameraScale` 1). At
  half size, the tiles come from the `90` tile file and the scaled sprites from their ready-made half-size frames
  (`docs/appearance.md`, "Scaled"). The zoom key toggles between them (`viewWindow::handleEvent` 0x006ad1e0; in a
  network game, while paused, or on a 45-degree-only machine, it only zooms out).
- The original already runs at larger screens: `prefs.cfg`'s hidden `Resolution` gives 800x600, 1024x768 and
  1280x1024, with the battlefield filling the screen (`docs/widescreen.md`, "The original already runs larger").

## The prototype: a taller frame

`mcg --frame-rows N` (branch prototype, a debug option): the frame is N rows at the output's shape. With
`--resolution 3840x2160`, `--frame-rows 1080` gives a 1920x1080 frame (shown at 2x) and `--frame-rows 2160` a
3840x2160 one (shown at 1x). Mission 3 (`--mission mis0103`), frame 200, headless:

- **1920x1080**: the battlefield fills the frame at the original's scale. Mission 3's map is small, and nearly all of
  it is in view; past the map's edge is black, as at 1280x1024 in the original.
- **3840x2160**: the same scale on a frame four times larger. On a 4K screen this is 1 screen pixel per game pixel,
  and the map is small in the middle. This is why the zoom levels below are needed.

Three things had to change. All three would be found again by anyone making the frame taller:

1. **The GUI heap** (`guiHeapSize`, 4,095,999 in `system.cfg`; `aSystem::start` 0x00612c10). Every window's port
   that isn't the screen has a buffer of its own size from this heap (`aPort::init`, `aPort::resize`). A camera's view
   window is as large as the frame, so at 1920x1080 the heap runs out. The camera's title window is then drawn with
   no buffer, and the game crashes in `VFX_pane_wipe` (`aTitleWindow::draw`, from `Camera::activate` at the mission's
   start). The prototype adds three times the frame's extra pixels to the heap, in `wideSystemInit`.
2. **The terrain window's size.** `VisibleVerticesPerSide` is 30 in all 74 maps' FITs. The terrain draws only a
   30x30-vertex diamond around the camera (`docs/terrain.md`, "Drawing"). At 1920x1080 the frame's corners fall
   outside it and keep the start noise. The prototype scales it by the frame's size against 854x480, so 68 at
   1920x1080 and 136 at 3840x2160 (`TerrainHooks::sizes`, read after the FIT). The tile cache
   (`TerrainTileHeapSize`, 3,072,000) is scaled by the frame's area, so that a frame's tiles fit and `dumpLRU` doesn't
   let go of tiles still on screen.
3. **The window's walk.** `MapBlockManager::update` (0x00747fd0) and `makeLists` (0x00748200) start the window one
   block up and left of the camera's block, and step into the next block at 15 vertices (`colInBlock >= 15`). That
   only holds while half the window (15) is less than a block (20 vertices). With 68 vertices, the window's vertices
   are taken from the wrong blocks while its `topLeft` is right, and the map draws nothing: the frame is black but
   for the units. The prototype adds a walk of its own for any size (`TerrainHooks::anySizeWindow`). It places each
   vertex by its row and column on the map (the spare block off the map, `blockNum` -1 there, which the screen-place
   table already skips).

None of these touches play. The terrain window is drawing only: the sides' sight is marked by `markSeen`, round each
unit. `cameraShowsPosition` (0x0073c8c0) reads the window's size, but nothing in the port calls it. The four places
that read the view for play (`docs/widescreen.md`, MC1-312) already ask the original's 640x480 view.

Still to check in the story that does this for real:

- **The draw list** (`ElementHeapSize`, `MaxElements`, `MaxGroups`, `docs/drawlist.md`): a frame of 3840x2160 can show
  many more objects. When the groups run out, `MaxObjectsDrawn` is set and the rest go into the open group. Scale them
  like the tile cache, and check on the largest maps (12 blocks a side) with the most units.
- **The sprite cache** (the shape heap, `SpriteManager`): more sprites in view at once.
- **A small black box** near the frame's bottom (at x 1105 to 1157, y 1033 to 1080 at 1920x1080, and the same x at
  2160 rows), past the mech bar. Not found yet; it isn't in the 854x480 frame.
- **`screenPosX`/`Y` and `px`/`py` are 16 bits** (`TerrainWindow::render`): fine to 32767, which a 5120-wide frame
  doesn't reach.

## Speed

`Camera::render` timed on the Mac (one core, the 8-bit draw), mission 3. Two cases: a still camera for 600 frames,
and the camera made to jump every 10 frames by clicks on the tactical map, which redraws the whole map:

| Frame | Still, mean | Jumping, mean | Jumping, slowest |
|---|---|---|---|
| 854x480 | 0.9 ms | 0.5 ms | 1.1 ms |
| 1920x1080 | 3.1 ms | 2.2 ms | 5.0 ms |
| 3840x2160 | 8.8 ms | 7.9 ms | 15.1 ms |

A frame at 30 a second has 33 ms. The 4K draw fits in half of that on the Mac. Not yet measured:

- the PC (not used for this story);
- a large map with many units;
- the output's scale-up (the GPU's work).

The timer was a temporary change and isn't in the branch.

## The zoom levels

What a level is: how many screen pixels each of the art's pixels takes. The original at 640x480 on a 4K screen is
4.5x. The levels, from closest to farthest:

| Level | Art | How |
|---|---|---|
| 4x, 3x, 2x | full size | each pixel a square block, sharp |
| 1x | full size | as drawn |
| half | the half-size frames | the original's zoom out |
| quarter | the half-size frames | drawn at half, then halved again, 2 by 2 pixels made one |

There are two ways to build them:

- **A. The frame's size is the zoom.** At 4K, 2x is a 1920x1080 frame shown at 2x, 3x is 1280x720, and so on. This is
  what the prototype does. The drawing is the original's at a different screen size, so it needs nothing new. But the
  panels scale with the zoom: at 1x on a 4K screen the tactical map is 150 pixels wide. And changing the level during
  a mission means resizing the game's screen mid-mission. The original does that only through `Mission::run`'s
  `resetDisplay` and the screen-size event (0x12, `viewWindow::handleEvent`). Whether every window follows a resize
  mid-mission isn't checked.
- **B. Two layers: the game's screen at the UI scale, the battlefield at the zoom.**
  - **The game's screen** (the application's size, every window, the events, the mouse) is the output divided by the
    UI scale (below): 960x540 at 4K with scale 4, about the size of today's 854x480 frame. The panels, the text and
    the logistics screens are drawn there as now, and shown at the UI scale.
  - **The battlefield** is drawn into a buffer of its own: the output's size divided by the zoom (1920x1080 at 2x on a
    4K screen, 3840x2160 at 1x). The camera's draw is pointed at that buffer instead of the screen's pane (its width,
    height and halves are read from its pane every frame, `Camera::render`), and the output shows it at the zoom.
    For quarter, the camera draws at half size into a buffer twice the output's size, and that is halved, 2 by 2
    pixels made one through the palette.
  - **The screen's layer goes over it,** where anything is drawn there.
  - **A point on the screen goes into the battlefield** times the UI scale, divided by the zoom:
    - `Camera::inverseProject` is the one way from a screen point to the world (14 callers, and the port has a hook on
      it already, `CameraHooks::inverseProject`);
    - the object-under-the-cursor tests, the drag box and the mouse-over tags read screen positions too, and need the
      same mapping, the tags and the box drawn on the screen's layer at the mapped place.

  The panels keep their place and size at every zoom, the screen keeps its size through a mission, and the zoom
  steps freely.

**Recommendation: B.** It keeps the panels readable at every level, needs no resize mid-mission, and can draw finer
than the UI scale (1x at 4K under a UI scale of 4). It costs a buffer for the battlefield, the mouse mapping and the
two-layer output. It is the bigger story, but A runs into the panels' size and the resize anyway. The prototype's
taller frame (above) is what the battlefield's buffer needs in both.

**Which level a mission starts at:** the one closest to the original's look at the output's size: 4x at 4K (4.5),
2x at 1080p (2.25), 3x at 1440p, 1x at 480 rows. The keys stay the original's: the zoom key steps out through the
levels and back in, rather than toggling between two. In a network game, while paused and on a 45-degree-only
machine, the original allows only zooming out; that stays.

**Fairness.** The original shows a 640x480 view. Sight, sensors and the fog are the sides', not the view's: a wider
view shows more terrain (which the tactical map shows anyway), and only units some side has seen or sensed. Hidden
units stay hidden at any level. What a far level adds is a view of more of the battle at once. At 4K, 1x already
shows 27 times the original's area, half 108 times and quarter 432 times: the whole of every map. The setting caps
the farthest level (`farthest_zoom`), half by default; quarter is there because Owen asked for more zoom out.

## The panels and text

At 1920x1080 and 4K, the panels drawn at 1x are small: the tactical map is 150 pixels wide in a 3840-pixel frame
(the prototype's 2160-row shot). The UI scale is a whole number, the output's rows divided by 480, rounded down: 1
below 960 rows, 2 at 1080p, 3 at 1440p, 4 at 4K. So the panels stay about the size they are today (shown at 2.25x at
1080p, 4.5x at 4K), sharp. The game's screen is the output divided by it: 960x540 at 1080p and at 4K, 853x480 at
1440p. Everything the original draws in screen coordinates (the panels, the text, the pause picture, the cursor) is
the original's size times the scale.

## Settings

- `mcg.cfg`: `mission_zoom = auto | 4 | 3 | 2 | 1 | half | quarter` (the level a mission starts at),
  `ui_scale = auto | 1 | 2 | 3 | 4`, and `farthest_zoom = half | quarter` (half by default).
- The setup menu's DISPLAY page: MISSION ZOOM and UI SCALE, beside SCREEN SHAPE, written through the same `save`.
- With resolution = off, none of them apply.

## The stories

| Story | What | Points |
|---|---|---|
| 1 | **A larger battlefield.** The camera's draw at any size: the GUI heap (or the battlefield's own buffer, story 2), the terrain window's size and walk, the tile cache, the draw list and the sprite cache sized to it, the black box found. Tests: the battlefield plays the same at 1080 and 2160 rows (`mcg_widescreen_battlefield_plays_the_same`, extended), the shot at each, and a 12-block map with many units. | 5 |
| 2 | **Two layers (B).** The battlefield's buffer at the output's size, the camera pointed at it, the screen's layer over it in the output, a point mapped into the battlefield (`inverseProject`, the cursor's object, the drag box, the tags). Tests: a click lands on the same map point at each output and UI scale, the shots, play unchanged. | 8 |
| 3 | **Zoom levels and the UI scale.** The levels from 4x to quarter on the zoom key, the starting level by output; the game's screen at the output divided by the UI scale, the menu, briefing and logistics screens (MC1-311 to 314, 337, 345) at that scale. Tests: a click at every level, the panels' clicks at each scale, the screens at 1080p, 1440p and 4K. | 5 |
| 4 | **Settings.** `mcg.cfg` lines, the DISPLAY page's MISSION ZOOM and UI SCALE, the starting level by output. | 3 |
| 5 | **Speed on the PC and the GPU's share.** The 4K draw timed on Windows and on a large map, and the output's scale-up. Needs the PC. | 2 |

The order: 1, 2, 3, 4; 5 when the PC is free.
