# Sharper ground (MC1-415): groundwork

MC1-415 asks for the battlefield's ground drawn at the screen's real resolution, so slopes and edges are crisp. This
note says how the ground is drawn today, what a higher resolution can and can't add, and the plan for a prototype.

## How the ground is drawn today

(docs/terrain.md, "Drawing", has the full account.)

- The map is a grid of vertices. Each frame `TerrainWindow::render` (0x0073ca10) places every vertex of the window
  on the screen in whole pixels:
  - the first one is projected;
  - the rest are stepped from it a column and a row at a time.
- Each square between four vertices is drawn by `TerrainBlock::draw` (0x007495e0) as **one tile picture**:
  - `VFX_nTile_draw` (0x006b89b0) copies the tile's rows of 8-bit pixels with the top left corner at the square's
    first vertex, `(v0->px, v0->py)`;
  - nothing in that path scales the picture, rotates it or fits it to the other three corners. Each tile is a
    pre-drawn picture of a piece of ground, its slope and shading drawn into it.
- The haze is a recolor table for the whole square, picked by how many of its four corners the home side sees.
- The overlays (`TerrainBlock::drawOverlay`, 0x00749860) and cliff edges are tile pictures too.
- There are two sets of tile pictures, picked by the zoom (`zoomOffset`, called from `TerrainBlock::draw`):
  - **zoomed out**: the tiles from `halfTiles` (numTiles / 2) on, read from `<name>.pak`;
  - zoomed in: the tiles offset by `field04` (+0x04, set to 0 by `TerrainTiles::init`), the first half, read from
    `<name>90.pak` (docs/terrain.md, "TerrainTiles").
  - Both halves are the same tiles at two sizes. `TILES90.PAK` holds 4014 packets, `TILES.PAK` 8028 (its first half
    empty). Packet k of the first and 4014 + k of the second:
    - the same 750 packets are empty in both (the game draws nothing there at either size);
    - the full-size pictures hold about 3.8 times the bytes;
    - their headers' first value and row-table size are about twice the half-size ones', for example 112 and 109
      rows against 55 and 56, and 0x1b4 bytes against 0xe0.
- Mechs have the same two sizes: `use90PixelSprite` and the 90-pixel files, `SpriteManager::getMechShapeData`
  (0x00643a00).

## What a higher resolution can add

- **Zoomed in: nothing finer.** The tile's own pixels are the finest the art has.
  - Drawing the same tile at 4K means each of its pixels becomes a block of output pixels. That is what the
    widescreen upgrade's sharp scaling does to the whole frame today (docs/widescreen.md, "The picture").
  - Smoothing those blocks is what MC1-414's pixel filter does (docs/pixel-filter.md).
  - There are no textures stretched over the grid whose edges a finer grid would make crisp: the slopes' edges are
    drawn into the tiles.
- **Zoomed out: four times the detail.**
  - The zoomed-out view draws the half-size pictures. On a 1080p screen its 854x480 frame is shown 2.25 times
    larger, so each half-size pixel becomes about 2x2 output pixels.
  - The full-size pictures of the same tiles and mechs have twice the pixels each way. Drawing the zoomed-out view
    with them into a battlefield buffer twice the frame's size (1708x960), then showing that at 1.125x, puts the
    art's real detail on the screen.
  - This is the only true sharpening the 1998 art allows. It is the "battlefield in a layer of its own" from
    docs/widescreen-missions.md (plan B, MC1-335), at its "half" level.
- **Smaller gains, not proposed:**
  - Placing the vertices at a finer step: the tiles are drawn whole at a vertex, so this only moves them by a
    fraction of a pixel.
  - Blending the haze across a square instead of square by square: this changes the look, not the sharpness.

## Why a second camera can't be used

The first plan was to draw the battlefield a second time with a full-size copy of the camera. The render functions
do more than draw, so a second pass through them would change the game. From the exe's direct calls (walked from
`Camera::render` and every battlefield `render`/`draw` method; 396 functions):

| Writes outside the picture | Where |
|---|---|
| Sounds started and stopped | `playDigitalSample` / `stopDigitalSample` from `Building::render`, `BattleMech::render` (6 calls), `GroundVehicle::render` (6), `Elemental::render` (3), `Fire::render` (3) |
| Objects created | `Laser::render`: `createObject`, `ObjectQueueNode::addNode`, `CraterManager::addCrater` |
| The interface's selection and the pilots' alarms | `Elemental::render` calls `InterfaceObject::RemoveMech` (which reaches `DeselectMech`, `Parser::RemoveSubject`) and `MechWarrior::triggerAlarm` |
| Orders | `GroundVehicle::render` and `BattleMech::render` unpack the queued orders (`getTacOrderQueue`, `TacticalOrder::init`, `unpack`, `destroy`) to draw their lines; whether that writes outside a local isn't checked |
| The sprite cache | `getShapeData`, `getMechShapeData`, `dumpLRU`, `dumpALL` (the LRU list, its turn marks, the heaps); `Camera::render` lets every frame go when the zoom differs from `lastZoom` |
| The tile cache | `TerrainBlock::draw` and `drawOverlay` (`readTile`, `dumpLRU`, `tileCacheReqs`, `numTerrainFaces`) |
| The squares' own fields | `TerrainBlock::draw`: `visibleCount`, the corners' `moved` and `redraw` |
| Object fields | `VFXAppearance::render` steps `flashTime`; the appearances keep their frame, bounds and screen position |
| The draw list | `ElementPool`'s `elementCount`/`dataEdge`, the groups, `MaxObjectsDrawn`, `numElements` |
| The crash report's names | `VFXElement::draw` copies to `CurrentVFX`/`CurrentVFX2` |
| Drawing scratch | `AG_shape_lookaside`'s table, `tempBuffer` (from `systemHeap` when first needed), `SqrtCount`'s block |

The pass that calls none of these is one that reads only what the game's own pass has already made.

## How the replay works (`src/upgrades/sharp/`, setting `sharp_ground`, off by default)

**The game draws its frame exactly as today.** Its camera, zoom, projection and `inverseProject` stay the original's,
so the mouse picks the same cell by construction. Zoomed out, a **replay** then draws the same battlefield into a
buffer twice the frame's size (1708x960 for the 854x480 frame). It calls no game function that writes. It reads the
terrain window, the draw list and the art.

- **Where in the frame:** `Camera::render` calls the hook `cameraHooks.afterList` right after `ElementList->draw()`,
  before the camera circle and the pause shade. The draw list is whole at that point: `ElementPool::reset` and
  `ElementList->reset` empty it only at the start of the next `Camera::render`. The replay reads it there and keeps
  nothing from it.
- **The ground:** for every square of the terrain window not fully clipped, the replay picks the same haze table the
  game picked, from the same count of corners seen (`terrainCornersSeen`, `terrainHazeTable`: read-only wrappers in
  `vertex.cpp`). The full-size tile, packet `number` of `<name>90.pak`, is drawn at `(2*px, 2*py)`. The pak is read
  whole into our own memory: the seek table from offset 8, `(u32 at 4 >> 2) - 2` entries, type in the top 3 bits, LZ
  packets led by their size (`PacketFile::afterOpen` 0x0064d050). The game's tile cache is not touched. The overlays
  and cliff edges are drawn the same way, as `drawOverlay` does.
- **The objects:** the sorted list is drawn again in order at twice the positions.
  - A sprite the game halved through `scaleDraw` already holds the full-size frame, so it is drawn at full size.
  - A mech's parts, read zoomed out from the small files: `SpriteManager::getMechShapeData` reports each frame it
    reads (file, packet, part) to a record-only hook (`shapeReadHook`). The replay reads the same packet of
    `legs90`/`torsos90`/`rArms90`/`lArms90.pak` into its own memory and skips the 6-byte header as `Shape::init`
    (0x006b4f50) does.
  - Anything else is drawn at the small size into a scratch buffer, then blended 2x2.
  - Lines, polygons and ellipses are drawn at twice the coordinates; text is doubled.
  - Selection boxes and health bars are list elements, so they are redrawn too.
  - The replay keeps its own temp buffers, saves and restores `lookaside`, `textureWindow`, `globalPane` and
    `globalWindow`, and calls none of the side-effect functions in the table above.
- **The frame:** when the frame is shown, each frame pixel inside the battlefield that still holds what the list
  drew (compared with a snapshot taken by the hook) comes from the replay as its 2x2 block. Every other pixel is the
  frame's own, doubled. Anything drawn after the list therefore shows as today: the hover name tag, the cursor drawn
  into the frame, the camera circle, the pause and question shades. While paused, the shade changes every pixel, so
  the battlefield shows at today's sharpness.
- **Off:** the hooks are not set (`afterList` and `shapeReadHook` null), and nothing of this runs.

**Cost** (the Mac Studio, Release, averaged over about 840 replays of the first mission zoomed out): the replay
takes 2.3 ms; composing the 2x picture and coloring it through the palette takes 1.6 ms. The frame is 854x480 at
both 1080p and 4K, so the CPU's part is the same at both; only the GPU's scaling of the final picture differs.

**Full color (MC1-416):** with `full_color` on, the replay binds its own buffer to the full-color planes
(`fullcolor::bind`). The blends it draws through the game's functions record their exact colors through
`Canvas::blend`, and its own 2x2 blend of small art records them the same way. When the frame is shown, the screen's
RGB takes its exact colors first. The replay's RGB is made through the same palette and takes its own
(`fullcolor::apply` on the replay's buffer). The compose then picks each output pixel from one of the two RGB
pictures, and the palette is stored for the next frame (`setPalette`) only after both.

## The game is the same with it on

`mcg_sharp_ground_plays_the_same` plays the first campaign's mission 3 with combat four times: off, on, off with
every frame slowed by 40 ms, and off again (the two controls). It runs zoomed out, on the steady clocks and the same
seed, and compares every frame from 460 to 2000:

- the random numbers, a hash of the objects that count (place, status, damage, order, contacts) and the sounds asked
  for are the same in all four;
- the movers are the same at 2000;
- each heap's bytes are hashed, leaving out each aligned 8-byte word that reads as a host address (2^32 to 2^47). A
  heap the setting changes must be one a control changes too. Between two plain runs, heaps differ by whole blocks
  that one run holds and the other left zeroed (the mission heap, the world systems', a terrain heap), and the system
  heap differs for a few frames after the screenshot. An earlier mask over every 8-byte window, not only aligned
  ones, let fragments of host addresses through (the mission file's heap);
- the game's own 8-bit frame is the same, but for pixels where a control's differs too. Two single pixels over
  water change with the wall clock at the start (runs started together share them): they are the load screen's noise,
  seeded from the wall clock, in pixels the battlefield never draws over, as in the original (MC1-418; a script's
  `0 seed N` fixes them, docs/testing.md).

What the test found on the way:

- **The run loop's steps follow the real clock.** `aSystem::run` counts its 1/30 s steps with the real performance
  counter. The render pass changes the game (the table above), so how many steps fall between two drawn frames
  changes play. A slower frame alone, with the setting off, changes the random numbers from the first frames on. The
  same holds for the original on a slower PC. A replay that slows the frame changes play the same way, though it
  writes nothing. The script's `lockstep` gives the loop one step for each frame drawn, which makes runs comparable.
- `mcg_sharp_ground_keeps_the_overlay_and_the_mouse`: the first mission at 1920x1080, zoomed out. The hover name tag
  and the cursor over a mech are in place in the sharp picture, pixel for pixel within one pixel (the two pictures
  are scaled differently). A drag and a click made while zoomed out give the same orders and places on and off.

## Open

- While paused, the battlefield is today's (the shade changes every pixel). The replay could take the same shade.
