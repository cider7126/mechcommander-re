"""A mission's map loaded and asked about (docs/terrain.md), against the original x86: three maps (6, 9 and 12 blocks
a side, the tile files GTiles, Tiles and tiles), many points each. test_terrain_all.py does every map.

    .venv/bin/python tests/differential/test_terrain.py

For each map, Terrain::init (the .fit, the .elv's blocks, the tile cache and its .pre, the flags of what each side
has seen, the windows and their pools) and ScenarioMap::init (the .dat), then: the terrain's fields and statics,
where each thing went in the heaps, every heap's memory byte for byte (systemHeap, terrainHeap, the tile cache's,
the flags', the blocks', the pools'), the scenario map's cells, globals and tables. Then the lookups: the height
(newTerrainElevation and the scenario map's), the slope and its normal, the ground's normal, whether a movement cell
can be crossed, and the vertex and cell of a world position, at random points on and off the map and on the
vertices' corners and edges; the tiles (get and set), blockPtr, the cells; markSeen and markRadiusSeen and RevealAll
(the flags' memory after); the block lists; the tile cache read until the heap fills and dumpLRU lets tiles go. Last,
destroy, and systemHeap as it was.

Not compared: the lookups that assert at points off the map (the port's FIX (A) reads an empty cell where the
original read past its map), and a tile one past the cache's table (FIX (A): the original writes past it).
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from terrain import Terrains, run_maps  # noqa: E402

MAPS = ('Achilles', 'Bakwoods', 'm0506')

# Terrain::init on .fit files of the test's own, each failing at one step (0x73b3e0 to 0x73b501, and the steps after:
# the tile file 0x73b68d, the elevation file 0x73b9bf), and the destroy of what a failed init left (0x73bdbf to
# 0x73bf65). Values from Achilles.fit. 'nomap' has no file.
KEYS = [('l', 'VerticesBlockSide', 20), ('l', 'BlocksMapSide', 6), ('f', 'MetersPerElevLevel', '22.000000'),
        ('f', 'MetersPerVertex', '128.000000'), ('l', 'VisibleVerticesPerSide', 30), ('l', 'NumberOfWindows', 4),
        ('ul', 'TerrainHeapSize', 1023999)]
TILES = [('ul', 'TerrainTileHeapSize', 3072000), ('st', 'TerrainTileFile', '"GTiles"')]


def fit(*blocks):
    out = 'FITini \r\n'
    for name, lines in blocks:
        out += f'[{name}]\r\n' + ''.join(f'{t} {i}={v}\r\n' for t, i, v in lines) + '\r\n'
    return (out + 'FITend \r\n').encode('latin-1')


MADE = {'nomap': None, 'nodata': fit(('Other', [('l', 'X', 1)])),
        'notiles': fit(('TerrainData', KEYS)), 'noheap': fit(('TerrainData', KEYS), ('TileData', TILES[1:])),
        'nofile': fit(('TerrainData', KEYS), ('TileData', TILES[:1])),
        'badtiles': fit(('TerrainData', KEYS), ('TileData', [TILES[0], ('st', 'TerrainTileFile', '"NoSuchTiles"')])),
        'noelv': fit(('TerrainData', KEYS), ('TileData', TILES))}
for i in range(len(KEYS)):
    MADE[f'nokey{i}'] = fit(('TerrainData', KEYS[:i] + KEYS[i + 1:]), ('TileData', TILES))


def main():
    rng = random.Random(4301)
    b, done = run_maps(MAPS + tuple(MADE), rng, points=1500, tiles=600, marks=300, reads=3000, made=MADE)
    b.o.u32(0x00809f64, 0)  # RevealAll with no land (0x73b1fe): the port's is null after its destroy
    b.call(0x0073b1f0)
    b.probe.probe_ter_reveal_all()
    calls = b.calls
    # VisibleVerticesPerSide at 5, 10, 50 and 70 (over 20 vertices a block): visibleBlocksPerSide 0 (even, then raised to 1 and
    # to 3), 1 (odd, raised to 3), 3 (odd, kept) and 4 (even, raised to 5) at 0x73b6ce to 0x73b6e5 (MC1-412).
    # and VerticesBlockSide 0 (a map of no vertices, 0x73b62d: Terrain::init refuses on both sides).
    for key, side in (('VisibleVerticesPerSide', 5), ('VisibleVerticesPerSide', 10), ('VisibleVerticesPerSide', 50),
                      ('VisibleVerticesPerSide', 70), ('VerticesBlockSide', 0)):
        keys = [(t, i, side if i == key else v) for t, i, v in KEYS]
        text = fit(('TerrainData', keys), ('TileData', TILES))
        _, n = run_maps(('Achilles',), rng, points=20, tiles=20, marks=20, reads=40, made={'Achilles': text}, terrains=b)
        done += n
    (b.folder / 'data' / 'terrain' / 'Achilles.fit').unlink()
    calls = b.calls
    # The world's parts refusing: the object blocks' init (0x73bbc7), then the tactical map's (0x73bbf7).
    for kind in ('object_result', 'tactical_result'):
        t = Terrains(**{kind: 7})
        _, n = run_maps(('Achilles',), rng, points=20, tiles=20, marks=20, reads=40, terrains=t)
        done += n
        calls += t.calls
    finish(True, f'{done} maps, {calls} calls into the original: the port matched the original')


if __name__ == '__main__':
    main()
