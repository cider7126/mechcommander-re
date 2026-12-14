# The terrain

A mission's ground: the map read from the game's files, and the questions the rest of the game asks of it (how high
the ground is at a point, how steep, which way it faces, whether a unit can cross it, what each side has seen). The
original's `L:\mcx\Terrain\` (`Terrain.cpp`, `Vertex.cpp`, `TerrTxm.cpp`), `G:\mcx\Engine\Bitflag.cpp` and the
scenario map's data in `G:\mcx\ai\Move.cpp`. Ported in MC1-43: `src/Terrain/`, `src/Engine/bitflag.*`,
`src/ai/move.*`. The drawing is MC1-46's (below, "What comes next").

## The files

Each map is a name (`Achilles`, `m0506`) and a set of files in `TERRAIN.FST` under `data\terrain\` (73 maps: 46 of
6 blocks a side, 26 of 9, one of 12), plus the tile pictures, loose in `data\tiles\`.

- **`<name>.fit`**: `[TerrainData]`: `VerticesBlockSide` (20 on every map), `BlocksMapSide` (6, 9 or 12),
  `MetersPerElevLevel`, `MetersPerVertex` (128: a vertex is a square 128 meters a side), `VisibleVerticesPerSide`,
  `NumberOfWindows` (4), `TerrainHeapSize`. `[TileData]`: `TerrainTileHeapSize` (3,072,000) and `TerrainTileFile`
  (`GTiles`, `Tiles` or `tiles`). Any line missing: `Terrain::init` stops with the FIT's error.
- **`<name>.elv`**: a packet file, one packet a block: its 20 × 20 vertices, 8 bytes each (`PrecompVertex`: the
  height in levels at +0, a tile at +4, an overlay tile at +6; +1 and +2 aren't read by this part). Two file sizes,
  `0x23318` and `0x4f2ec`, are the old format, which is fatal (" Old Map format.  Resave in Teditor! ").
- **`<name>.dat`**: the scenario map, read by `Scenario::init` through `ScenarioMap::init(File*)`: three longs (rows,
  columns, the base height in levels), then a cell of 8 bytes a vertex, row after row:
  - word 0 bits 7–12: the vertex's height, in levels above the base;
  - word 0 bits 14 + 2k: whether movement cell k can be crossed (each vertex is 3 × 3 movement cells, k = row × 3 +
    column; a cell is 42.7 meters a side);
  - word 1 bits 0–6: what lies on it (0x25 to 0x28: a bridge's deck).
- **`<name>.pre`** (67 of the 73 maps): longs, the tiles to read into the cache as the map loads.
- **`data\tiles\<file>.pak`** and **`<file>90.pak`**: the tile pictures, a packet each. `TILES.PAK` and `GTILES.PAK`
  hold 8028; a tile below half that number is read from the `90` file (4014 packets), the rest from the other.

## Loading a map: `Terrain::init(name)` (`0x0073b360`)

1. The block lists cleared, the name kept, the `.fit` read (each error returned).
2. `terrainHeap`: `(verticesBlockSide² × 8 + 4) × blocksMapSide² + 0x18 + TerrainHeapSize / 100` bytes (stored back
   in the terrain's +0x1c). In it, a long a vertex for the screen positions (x filled with `0x11111111`, y left as
   it is) and each block's first vertex.
3. The tile cache (`TerrainTiles::init`, its own heap of `TerrainTileHeapSize`) and the `.pre`'s tiles read into it
   (`preload`, stamped frame -1 so they are kept: below, "Tiles").
4. The sizes: blocks a window sees (`VisibleVerticesPerSide / 20`, rounded, made odd, at least 3), meters a block and
   a map, `1 / metersPerVertex`, a movement cell's side (`metersPerVertex × 0.33333334`), the map's top left corner
   (x `-metersMapSide / 2`, y `+metersMapSide / 2`).
5. What each side sees now and has seen: two `ByteFlag`s (a byte a vertex) and two `BitFlag`s (a bit a vertex), each
   the map's vertices a side squared, in a heap of its own.
6. The windows: `NumberOfWindows` `TerrainWindow`s (0x34 bytes, empty, window number -1), made with the plain `new[]`.
7. The blocks (`MapBlockManager::init`): the whole `.elv` read into a heap of its own, `blocksMapSide² + 1` blocks.
   The last is read from a packet the file doesn't have, so it stays zero: the spare block `blockPtr` gives for a
   block off the map. Then the drawing's lists in `terrainHeap`, and the file closed. The map's top left corner
   takes the first vertex's height.
8. The windows' pools (`VertexManager`: 0x18 bytes a visible vertex a window; `TerrainTileManager`: 0x1c), each a
   heap with a table of the windows' stretches at its start.
9. The objects on the map (`ObjectBlockManager::init`) and the tactical map (made, `init(0, 0)`, handed to the
   interface at +0x9c, added to the screen's window and drawn): step 5's, hooks here (below).
10. The view's angle: sin and cos of 30 degrees at the terrain's +0x24 and +0x28, and the top left corner turned by
    it (`mapTopLeft2d100`) and both at half scale (`mapTopLeft3d50`, `mapTopLeft2d50`).

A `new` that fails returns `0xbaaa0010`. `Terrain::destroy` (`0x0073bdb0`) undoes it all, in that order.

## Heights, slopes and facing

Each vertex is split into two triangles by its diagonal from the top left to the bottom right. A point nearer the
vertex's top edge than its left edge (strictly: `|dx| > |dy|`) is over the upper right triangle (corners top left,
top right, bottom right), any other over the lower left one (top left, bottom left, bottom right). The corners'
heights are the scenario map's cells (level plus the base, times `MetersPerElevLevel`).

- **`newTerrainElevation`** (`0x00748fa0`, what `Terrain::getTerrainElevation` asks): the height of the triangle's
  plane at the point. 0 off the map, and also on the map's last row and column (the next row or column is needed).
  On a bridge's deck (the vertex's overlay 0x25 to 0x28): level with its highest corner, or one level higher when
  all four corners are level.
- **`ScenarioMap::getTerrainElevation`** (`0x006ba540`): the same plane, with the vertex held inside the map (off it,
  the nearest edge vertex's plane, carried on) and no bridge decks. A vertical triangle is fatal (" Vertical Terrain ").
  Its four corners are each asserted on the map (" Map Tile out of bounds ", `getTile` inlined), and read as `cellAt`
  reads them.
- **`MapBlockManager::terrainAngle`** (`0x00748620`): the angle between the ground's normal and straight up, in
  degrees, and the normal. Quirk (kept): the normal is the edges' cross product taken the way that points down, so
  level ground is 180 degrees and a slope less; and a normal with no height (which can't happen on a real map)
  answers the corner's height instead of an angle.
- **`MapBlockManager::terrainNormal`** (`0x00748ae0`): the normal, length 1, turned to face up.

The four are the same code written out four times in the original; the port shares it (`terrainCorner`,
`terrainTriangle` and `terrainPlane` in `src/Terrain/vertex.cpp`), with each one's own arithmetic order kept (the
tests compare them).

`terrainAngle` and `terrainNormal` keep the triangle's edges as vectors in memory, so each step is a float
(`terrainTriangle`). The two heights work it on the x87 stack (`terrainPlane`), where a step keeps a double's digits
(the tests run the original at a double's precision) unless the original stores it:

- both store the normal, the offsets from the vertex's edges (dx, dy), each edge's height and the first edge's height
  once scaled; dx is compared with the stored dy before it is stored itself;
- the lower left triangle's first edge height is taken from its corner's unrounded height, the other corners' from
  stored ones;
- `getTerrainElevation` stores the corner's height and both edges' lengths; `newTerrainElevation` keeps them, and
  sums the second edge's squares in another order.

The normal stored as a float moves a height by a float's last bits (5 of them at 154 meters, in one door's cell);
held in doubles, the port's heights drifted that far from the original's until MC1-99's review. The terrain test
compares the heights exactly.

## The scenario map's lookups

- `worldToMapPos` (`0x0064fd80`): a world position's vertex (row, column) and its movement cell in it.
  `worldToMapTilePos` (`0x006515e0`): the vertex only. Quirk (kept): the row and column are cut to 16 bits.
- `worldCoordToMapCell` (`0x006b8f70`): the movement cell, counted from the map's top left.
- `cellPassable` (`0x006b9ad0`): whether the movement cell under a position can be crossed.
- `getTile` (`0x006c3950`) and `inBounds` (`0x006c3920`).

`init(File*)` (`0x006b9840`) also fills the world-position tables of the vertices' and cells' rows and columns
(`tileRowToWorldCoord` and the rest) and the sizes (`MetersPerCell`, `MapCellDiagonal`, `HalfMapCell`). The rest of
`Move.cpp`'s base (line of sight, placing objects, `restorePreservedMap`, the object map, the paths) is MC1-70's,
in `docs/pathfinding.md`; the path searches are MC1-71's and MC1-72's.

## Tiles

`TerrainTiles` (`TerrTxm.cpp`) keeps a table of 8 bytes a tile (the picture's address in the tile heap and the frame
it was read) and reads a tile's picture into the heap when asked (`readTile`, `0x00747bc0`):

- Quirk (kept): it doesn't look whether the tile is there already; the drawing does. Read again, a tile is read into
  a new block (the old one stays taken until the heap fills) and stamped with the frame, so a preloaded tile read
  again loses its keep mark (-1).
- A tile with no picture (a packet of size 0) is marked `0xffffffff` and answers none.
- When the heap is full, `dumpLRU` (`0x00747b60`) lets go every tile read before this frame (those stamped -1 kept),
  and the read is tried once more; still full, it answers none.
- Quirk (kept): the check lets tile `numTiles` through (`tile > numTiles`); it has no entry (below, FIX (A)).

## What each side has seen

`markSeen` (`0x0073c3d0`) marks on a side's `ByteFlag` (1 the Inner Sphere's `terrainVisibleBits`, any other value
the Clans') a circle round the vertex a unit stands in, as many vertices across as `visualRangeTable` gives for the
highest of its four corners' levels (the table is the mission's). Only a look all round (arc 360) marks anything;
the facing and the range passed aren't used. `markRadiusSeen` (`0x0073c600`) marks a circle of the given range in
meters. `RevealAll` (`0x0073b1f0`, a cheat's) marks 10,000 meters round the map's middle for the Inner Sphere.

The flags (`Bitflag.cpp`): a `ByteFlag` is a byte a vertex, drawn on with VFX's ellipse fill; a `BitFlag` a bit a
vertex. Quirks (kept): a `BitFlag` row is `columns / 8` bytes, rounded down, so on a 9-block map (180 vertices a
side) a row's last four vertices share their bits with the next row's first four; `getFlag` lets the column one past
the last through; `setGroup` checks its end against `rows × columns + n` and skips the first byte of a whole-byte run.

## Drawing (MC1-46)

The map is drawn through **windows**. A window is the part of the map round a camera: `visibleVerticesPerSide`
vertices a side, and the squares between them. `Terrain::newWindow` (`0x0073bfa0`) gives a camera the first window
without one. `TerrainWindow::init` (`0x0073c740`) takes its stretch of the two pools (`VertexManager`'s `Vertex`es,
0x18 bytes, and `TerrainTileManager`'s `TerrainBlock`s, 0x1c bytes), then makes its lists for where the camera is.

**Each frame:**

1. **`TerrainWindow::update`** (`0x0073c940`). Unless the mission's FIT sets AlwaysRevealed, it first clears what
   the home side sees (the visible bits). In god mode, everything is visible and seen. Then it rebuilds the window
   round the camera:
   - `MapBlockManager::update` (`0x00747fd0`) picks the blocks the window spans and caches them.
   - `makeLists` (`0x00748200`) points each vertex at its `PrecompVertex` and makes a square between each four.
     Blocks off the map read the spare block. A first vertex a whole block in moves to the next block, once each
     way.
2. **`TerrainWindow::render`** (`0x0073ca10`, through `Terrain::render`). Each vertex is placed on the screen:
   - The first vertex is projected (`projectTerrain`) against the camera's projection and the view's middle.
   - The rest are stepped from it, a column and a row at a time. The steps are rounded to whole pixels (unless
     `useNonIntegerAdditive`). Each step also adds the change in height times the row's rise.
   - Each place is kept in `screenPosX/Y`.
   - A vertex is marked `clipped` when it is off the pane. It is marked `redraw` or `moved` when the view's move
     since the last frame (in whole pixels, from `lastScreen100` to `screen100`) uncovered it at an edge.
   - Every vertex is marked when the view moved a screen or more, or with `forceRedraw` (1 at the start).

   Then two draw-list groups are drawn:
   - The tiles (depth 50,000,000).
   - The overlays (10,000,000).

   `numTerrainFaces` counts the squares asked for.
3. **`TerrainBlock::draw`** (`0x007495e0`) draws a square's tile at its top left vertex (`VFX_nTile_draw`), only
   when a corner is marked to be redrawn. The haze depends on how many corners the home side sees:
   - all four: none;
   - fewer: the palette's fade table for the camera's `hazeLevel` and the number seen;
   - none: black (the tile drawn through the "fogged" table).

   A change in how many corners are seen since the last count also redraws the square. Squares with all four corners
   off the pane draw nothing. `hazeLevel` 0x7fff turns haze off.

   **Quirk (kept):** the screen is never cleared under the terrain. Squares that weren't marked keep last frame's
   pixels, and that is what lets the ground scroll without being drawn whole each frame.
4. **`TerrainBlock::drawOverlay`** (`0x00749860`) draws what lies on the square (its overlay tile, hazed the same way),
   when any corner is seen. Then it draws the cliff edges the map's cell marks for the home side: word1 bits 11-12
   for the Inner Sphere, 13-14 for the Clans. A value of 2 is an edge picked by the corners' heights; 3 is tile 3873.
   An overlay that isn't a shape table ends the square's overlays.

**The debug grid** (`drawTerrainGrid`, a debug key) adds three kinds of outline to the draw list as lines at depth
-78,000,000 (the cells and doors at full size only):

- the movement cells of each vertex that can't be crossed, in colors 0xfd/0xfc/0xfe (word0 bits 14+2k and 15+2k,
  word1 bit 15+k);
- the doors' boxes from `GlobalMoveMap`'s 0x3b-byte records, in 0xea;
- with `drawLines` (`0x0073eb30`), each square's outline, in 0xff.

The boxes' corners stand on the ground (`getTerrainElevation`) and are projected the way the camera does it, written
out again in `render`.

**Never called, preserved:** `Terrain::renderHaze`, `drawTopView` and `drawVertices`, and the window's own versions.
`TerrainWindow::drawTopView` and `drawVertices` place vertices at values their code never computes (`_ftol` of
whatever the FPU held). The port uses 0 (FIX (A)).

**The port:**

- The tile cache registers each picture it reads as a shape table, and forgets it when the picture is let go
  (`dumpLRU`, `destroy`). Drawing reads a tile only inside its picture (FIX (A), `sprites.md` "Damaged shapes").
- `movedX/Y` start at 0. The original left them unset on its `useOldProject` path, which is never on (FIX (A)).
- The stand-ins: the scenario's AlwaysRevealed (+0x288) and GodMode (+0x289) (`Scenario`), the home team's
  alignment (`Team`, +0x08, the Clans' -1). `GlobalMoveMap`'s doors are the fields of `GlobalMap` read so far (`ai/move.h`),
  until MC1-72 ports it.

**Tests:**

- `tests/differential/test_terrain_draw.py` (three maps, 40 frames each) and `test_terrain_draw_all.py` (every map,
  12 frames), on `drawing.py`. The original's drawing runs in the emulator on a 640x480 screen and the port's on
  its own. Each frame the view does one of these:
  - is put somewhere, or scrolled a little or past a screen;
  - is zoomed in or out;
  - has its haze changed;
  - has what the home side sees changed (`markSeen`, AlwaysRevealed off, GodMode, the Clans' side,
    `forceAlways`).

  The seen circles are a few vertices across (random `visualRangeTable` sizes), and half of them sit near where the
  camera looks, so the first frames already show squares with one to three corners seen (their haze).

  Every few frames the debug grid is on, with random doors.
- After each frame, these are compared:
  - the screen, pixel for pixel;
  - the camera;
  - the window, the blocks' column and row, the faces count, `forceRedraw` and the tile cache's counts;
  - the block list;
  - every heap byte for byte (the window's vertices and squares, `screenPosX/Y`, the tile cache);
  - the draw list's groups and lines.
- The draw list's lines are compared exactly, except their ends' heights. Those come from `getTerrainElevation`,
  which matches within 1e-5, not bit for bit, so the ends are compared within 1e-5.
- The original's draw list isn't run: its `openGroup`s and the elements added are recorded.

## Hooks (step 5)

`terrainHooks` (`src/Terrain/terrain.h`): `ObjectBlockManager::init`, `destroy` and `updateAllObjects`, and the
tactical map's making (constructor, `init(0, 0)`, the interface and the screen) and destroying. The three object
block hooks default to the real calls on `Terrain::terrainObjectManager` (`updateAllObjects` since MC1-332; the tests
stand in for them). Unset, each does nothing and succeeds.

`Terrain::updateAllObjects` (0x0073c3c0, a jump to `ObjectBlockManager::updateAllObjects` 0x0068dc90) runs at load
(`Scenario::init` at 0x007335be, before the mission's script). It gives every object on the block lists ("TBlk" and
"RBlk": buildings 0x10, tree buildings 0x1b, terrain objects 0x15/0x16, trees, bridges and other `MiscTerrainObject`s)
its first `update`, and that is the only one they ever get: `ObjectQueue::update` walks a block list only when
`updateTerrainObjects` (0x00809418) is set, and nothing in the exe sets it (one read, 0x0068ec39). Turrets (0x1e) and
gates (0x1f) go on the plain list instead (`ObjectBlockManager::setupObjectQueue` 0x0068d720), updated every frame,
so the missing load-time update didn't reach them.

That first update (`justCreated`) is where such an object takes its place: `placeOnVertex` from its block and vertex
(`position`, 0,0,0 until then), `mapVertex` (its tile row, column and elevation), for a type whose extent radius is
"automatic" (negative) its collision bounds and the type's radius, the collision flag at +0x24 for a building with
an extent and for a tree, a tree building's appearance reset when it can be refitted, a bridge's overlay set and
collision flag. Drawing works from the block and vertex, so the map looked right without it.

Before MC1-332 the hook had no default, so none of this ran in any build: every block object kept position 0,0,0,
no tile, no collision flag and, for automatic types, no bounds. A mission's init script that reads a building's
place (`getObjectPosition` on `getTerrainObjectPartId`) got 0,0,0: mis0101's `1_1INIT.ABI` puts its three objectives
on their buildings that way, so all three markers sat at the map's 0,0 with their numbers on top of each other, "3"
drawn last, and nothing at the place objective 3 names. Anything else reading these objects' place or collision
(distance checks, targeting a building, a mech walking into one) read the unplaced values; not checked in play.
`tests/differential/test_scninit_world.py` counts the call on both sides, so it showed the call made but not what
the default did; `mcg_mission_1_objectives_at_their_buildings` runs mis0101 with the real hooks, and
`mcg_campaign_objectives_at_their_targets` (`_all` for all 42 campaign missions) checks every objective against its
scripts: at the numbers a script writes for it, or on an object present at the start, never 0,0. `Terrain` is a
`BaseObject` in the original; until that is ported its first fields are kept as plain fields at their offsets.

## The port

- **Objects in the heaps** (`docs/heaps.md`, "Objects in a heap"): the tables the original keeps in its heaps hold
  32-bit heap addresses here, as there (the tile table, the blocks' table, the pools' tables), so each heap's memory
  is the original's byte for byte. The C++ objects it made in them (`MapBlockManager` 0x3c, `VertexManager` and
  `TerrainTileManager` 0x24, `TerrainWindow` 0x34, `ScenarioMap` 0x978) are bigger here: the heap gives a block of
  the original's size and the object lives beside it.
- **FIX (A), reads and writes past our memory:** the scenario map's cells are read at `map[width * row + col]`, as
  the original does once it has asserted (a column past the edge runs on into the next row), and outside the map's
  memory read as empty (the original read past its cells); the world-position tables indexed past their ends read
  0; a map of more rows or columns than the tables hold is cut to them; the flags' reads and writes past their bytes
  give 0 and are dropped (the original had a page's slack after them); `readTile` of tile `numTiles` or a negative
  one answers none (the original wrote its marks past the table, into the heap's block headers); `clearList` with a
  size past the list is cut to it; a failed `new` of the windows' pools returns `0xbaaa0010` (the original read
  address 0).
- **`systemHeap`** holds what the original put there: the files' objects, names, images and tables
  (`docs/heaps.md`, "The files' memory"), the blocks' table, the scenario map and its cells and `pathMap`. The
  tests compare it byte for byte, but the file objects' and the scenario map's blocks and the free blocks' contents.

## The structures and the functions' comments (`src/Terrain/`, MC1-141)

Struct fields (the offset and what the header says the field holds):

### TerrainWindow (`terrain.h`)

| Field | Offset | Meaning |
|---|---|---|
| `cameraActive` | +0x08 | the camera's +0xd8 when made |
| `vertices` | +0x18 | its stretch of VertexManager's heap |
| `tiles` | +0x1c | its stretch of TerrainTileManager's |

### Terrain (`terrain.h`)

| Field | Offset | Meaning |
|---|---|---|
| `field04` | +0x04 | BaseObject's (1) |
| `field08` | +0x08 | BaseObject's |
| `field0c` | +0x0c | BaseObject's (-1) |
| `windows` | +0x14 | numberOfWindows of them |
| `numberOfWindows` | +0x18 | the FIT's NumberOfWindows |
| `terrainHeapSize` | +0x1c | the FIT's TerrainHeapSize, then the heap's size |
| `viewSin` | +0x24 | sin 30 degrees |
| `viewCos` | +0x28 | cos 30 degrees |

### TerrainTiles (`terrtxm.h`)

| Field | Offset | Meaning |
|---|---|---|
| `numTiles` | +0x00 | the tile file's packets |
| `halfTiles` | +0x08 | numTiles / 2 |
| `tiles` | +0x0c | numTiles entries, in the heap |
| `tileFile` | +0x10 | name.pak: the tiles from numTiles / 2 on |
| `tile90File` | +0x14 | name90.pak: those before |
| `notDefaultTiles` | +0x1c | 1 unless the files are "tiles" |

### Vertex (`vertex.h`)

| Field | Offset | Meaning |
|---|---|---|
| `pVertex` | +0x00 | its PrecompVertex: an address in mapBlockManager's heap |
| `px` | +0x04 | where it is on the screen |
| `blockNum` | +0x0c | its block |
| `vertexNum` | +0x0e | its place in the block |
| `posTile` | +0x10 | its row on the map << 16 | its column |
| `clipped` | +0x14 | off the pane |
| `redraw` | +0x15 | its tiles drawn again (the view moved more than a screen, or forceRedraw) |
| `moved` | +0x16 | near an edge the view moved past (not read) |

### TerrainBlock (`vertex.h`)

| Field | Offset | Meaning |
|---|---|---|
| `vertices` | +0x00 | top left, top right, bottom right, bottom left: addresses in VertexManager's heap |
| `tile` | +0x10 | its tile's TerrainTile as last drawn: an address in the tile heap, 0 for none |
| `overlay` | +0x14 | its overlay's, the same way |
| `visibleCount` | +0x1b | how many of its corners drawOverlay last saw visible |

### MapBlockManager (`vertex.h`)

| Field | Offset | Meaning |
|---|---|---|
| `blockList` | +0x20 | the block each window's camera is over (numBlocks of them, -1 to start) |
| `field24` | +0x24 | each window's: that block, moved on by makeLists to its first vertex's |
| `blockCol` | +0x28 | update's and makeLists' block column and row |
| `elvFile` | +0x30 | the .elv, closed once read |
| `field34` | +0x34 | each window's first vertex inside its block (column, row) (numBlocks pairs) |
| `field38` | +0x38 | each window's: makeLists' steps right (1) and down (blocksMapSide) |

### VertexManager (`vertex.h`)

| Field | Offset | Meaning |
|---|---|---|
| `windowVertices` | +0x20 | each window's stretch (its address), the table at the heap's start |

### TerrainTileManager (`vertex.h`)

| Field | Offset | Meaning |
|---|---|---|
| `windowTiles` | +0x20 | as VertexManager's |

Functions not named above:

- `addBlockToList` (0x0073b240): A block added to the drawing's list unless there already; a full list (324) takes no more.
- `Terrain::flipBuffers` (0x0073c6e0): Empty in the original.
- `Terrain::copyBuffers` (0x0073c6f0): Empty in the original.
- `TerrainWindow::operator_new` (0x0073c700): A single window from the terrain's heap (Terrain::init makes its array with the plain new[]). Never called; preserved.
- `TerrainWindow::cameraIsActive` (0x0073c7e0): Whether its camera is active (0 without one).
- `Terrain::projectTerrain` (0x0073c0c0): A map position on the whole map's picture, at full size and at half: the ground turned 45 degrees with its rows squashed by sin 30, raised by its height, each part rounded down to a pixel (docs/camera.md, "The projection").
- `Terrain::drawTopView` (0x0073c2b0): Never called; preserved.
- `Terrain::drawVertices` (0x0073c2e0): Never called; preserved.
- `TerrainWindow::getVertexScreenPos` (0x0073c820): Where the window's vertex `vertex` of block `block` is on the screen: 0 and (-10000, -10000) when it has none.
- `TerrainWindow::cameraShowsPosition` (0x0073c8c0): Whether an active camera's window holds `pos`: the square of its vertices from its top left.
- `TerrainWindow::renderHaze` (0x0073eb00): Each square's haze (TerrainBlock::drawHaze, empty).
- `TerrainWindow::drawVertices` (0x0073ec00): A pixel of 0x10 for each vertex, at positions its code never computes (as drawTopView). FIX (A): at (0, 0). A debug view, reached only from Terrain::drawVertices; never called; preserved.
- `TerrainTiles::preload` (0x00747a30): The tiles the map's .pre lists (a long each, counted from numTiles / 2), read now, stamped turn -1 so dumpLRU keeps them. The .pre's error when there isn't one (some maps have none), else 0.
- `TerrainTiles::readTile` (0x00747bc0): A tile read into the cache (whether or not it was there already: the callers look first), from name90.pak below numTiles / 2 and name.pak from there on, stamped with the frame. nullptr past numTiles, for a tile with no picture, or when the heap stays full after dumpLRU.
- `MapBlockManager::operator_new` (0x00747cf0): From terrainHeap, a block of the original's 0x3c bytes (docs/heaps.md, "Objects in a heap").
- `MapBlockManager::blockPtr` (0x00747f70): A block off the map gives the spare one past the last (read from the packet the .elv doesn't have: zeros).
- `MapBlockManager::getTopLeftElevation` (0x00747fa0): The map's first vertex's height in meters (0 before the .elv is open).
- `MapBlockManager::setOverlayTile` (0x00748590): Quirk (kept): adds tile to what is there rather than setting it.
- `MapBlockManager::setTile` (0x007485d0): Quirk (kept): adds, as setOverlayTile.
- `MapBlockManager::makeLists` (0x00748200): Window `window`'s vertices, visibleVerticesPerSide a side from its first (update's), each pointed at its PrecompVertex across the blocks it spans (blocks off the map read the spare one), then a TerrainBlock for each square between four of them. A first vertex a whole block in moves to the next block, once each way.
- `MapBlockManager::markSeen` (0x00748610): Empty in the original.
- `MapBlockManager::generateRandomBlock` (0x00749500): A block of level ground at the map's base, tile 0x29 under and over. Never called; preserved.
- `TerrainBlock::drawLine` (0x00749ee0): The square's outline in `color` on the draw list, at its top left vertex's depth (TerrainWindow::drawLines, the debug grid). Nothing when all four corners are off the pane.
- `TerrainBlock::drawHaze` (0x0074a0a0): Empty.

## Tests

`tests/differential/test_terrain.py` (three maps: 6, 9 and 12 blocks, the three tile files) and
`test_terrain_all.py` (every map), on `tests/differential/terrain.py`: the original's `Terrain::init` and
`ScenarioMap::init` in the emulator on its own heaps (the port's heaps given the same addresses), the files through
the FastFiles. Compared: the init's result, the terrain's fields and statics, where each thing went in the heaps,
every heap's memory byte for byte, the blocks' table, the scenario map's cells, globals and tables, the windows, the
flags; then the lookups at random points on and off the map and on the vertices' corners and edges, the tiles (get
and set), `blockPtr`, the cells, the marks and `RevealAll` (the flags' memory after), the block lists, and the tile
cache read until the heap fills; last `destroy`, and `systemHeap` after it, byte for byte, on each side. Not
compared: the FIX (A) cases above.

## What comes next

1. **MC1-44**, the units on the map and the rest of the camera (following, its render of the objects).
2. **Step 5**, the game world: `ObjectBlockManager`, `TacticalMap` (with the interface), `BaseObject`, the rest of
   `Move.cpp` (`getOverlayWeight`, the path finding and its locks, line of sight, placing objects,
   `restorePreservedMap`), and the callers of `markSeen` and the lookups.
