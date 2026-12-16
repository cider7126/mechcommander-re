"""A mission's map loaded on both sides, as the game loads it, for the terrain tests (docs/terrain.md): the original's
Terrain::init and ScenarioMap::init in the emulator with its own heaps (heaps.py's way: VirtualAlloc's reservations
from a region of their own, the port's heaps given the same addresses, so their memory must match byte for byte),
reading TERRAIN.FST through the FastFiles and the tile files from the install, beside the port's through the probe.

What the game world would add (ObjectBlockManager, the tactical map and the interface) is stood in for: step 5's.
"""
import atexit
import ctypes
import math
import os
import random
import struct
from pathlib import Path

from fastfiles import FAST_FILES, FF_INIT, MAX_FAST_FILES, NUM_FAST_FILES, archives, s32, scratch
from heaps import (CTOR as HEAP_CTOR, ERROR_HANDLER, FREE as HEAP_FREE, GET_SYSTEM_INFO, INIT as HEAP_INIT,
                   MALLOC as HEAP_MALLOC, VIRTUAL_ALLOC, VIRTUAL_FREE)
from original import ROOT, finish
from packfiles import FILE_CLOSE, FILE_CTOR, Fits
from winfiles import HEAP_FREE as WF_HEAP_FREE, HEAP_MALLOC as WF_HEAP_MALLOC, fst_entries

FILE_OPEN = 0x00645480
# Terrain.cpp, TerrTxm.cpp, Vertex.cpp, ai\Move.cpp.
TER_CTOR_INIT, TER_INIT, TER_DESTROY = 0x0073b340, 0x0073b360, 0x0073bdb0
TER_SET_OVERLAY, TER_GET_OVERLAY, TER_SET_TILE, TER_GET_TILE = 0x0073c040, 0x0073c060, 0x0073c080, 0x0073c0a0
TER_ELEVATION, TER_ANGLE, TER_NORMAL = 0x0073c340, 0x0073c360, 0x0073c380
TER_MARK_SEEN, TER_MARK_RADIUS, REVEAL_ALL = 0x0073c3d0, 0x0073c600, 0x0073b1f0
ADD_BLOCK, ADD_MOVER, CLEAR_LIST, CLEAR_MOVERS = 0x0073b240, 0x0073b280, 0x0073b2c0, 0x0073b2f0
READ_TILE, DUMP_LRU, BLOCK_PTR, NEW_ELEVATION = 0x00747bc0, 0x00747b60, 0x00747f70, 0x00748fa0
SMAP_INIT, SMAP_DESTROY, SMAP_ELEVATION, SMAP_PASSABLE = 0x006b9840, 0x006bb3f0, 0x006ba540, 0x006b9ad0
SMAP_TO_MAP, SMAP_TO_TILE, TO_CELL, SMAP_IN_BOUNDS, SMAP_GET_TILE = (0x0064fd80, 0x006515e0, 0x006b8f70, 0x006c3920,
                                                                     0x006c3950)
ASSERT = 0x00644250
# What init calls of the game world, stood in for.
OBJECT_BLOCKS_INIT, OBJECT_BLOCKS_DESTROY = 0x0068d180, 0x0068d120
AOBJECT_NEW, TACMAP_CTOR, TACMAP_INIT = 0x0060e4e0, 0x007404d0, 0x007406c0
THE_INTERFACE, SCREEN_WINDOW = 0x007ab1dc, 0x007ab154
# Globals.
TERRAIN_PATH, TILE_PATH, TILE90_PATH, TURN = 0x007aa8d0, 0x007943dc, 0x0079442c, 0x007f09c0
SYSTEM_HEAP, LAND, GAME_MAP = 0x007aaf8c, 0x00809f64, 0x00807fd8
TERRAIN_HEAP, TERRAIN_TILES, MAP_BLOCKS, VERTEX_MANAGER, TILE_MANAGER = (0x00809f48, 0x00809ee8, 0x00809ee0,
                                                                        0x00809eec, 0x00809ef0)
VISIBLE_BITS, IS_SEEN_BITS, CLAN_VISIBLE_BITS, CLAN_SEEN_BITS = 0x00809ef8, 0x00809efc, 0x00809f00, 0x00809f04
SCREEN_POS_X, SCREEN_POS_Y, BLOCK_OFFSETS = 0x00809f58, 0x00809f5c, 0x00809f60
TILE_CACHE_REQS, BLOCK_MEM_SIZE, VISUAL_RANGE = 0x0080a3fc, 0x00809f70, 0x008087c0
USED_BLOCKS, MOVER_BLOCKS = 0x00809498, 0x008099cc
TOP_LEFT_3D100, TOP_LEFT_3D50, TOP_LEFT_2D100, TOP_LEFT_2D50, PREV_POSITION = (0x008099a8, 0x008099c0, 0x00809488,
                                                                               0x008099b8, 0x00809490)
SMAP_FLOATS = (0x00808014, 0x00807ff4, 0x00807ff8, 0x00807ffc, 0x00808000)
SMAP_TABLES = ((0x00807be4, 240), (0x0080304c, 3), (0x008035b8, 240), (0x00803058, 240), (0x00803be8, 720),
               (0x0080250c, 720))

RESERVE, RESERVE_SIZE = 0x20000000, 0x08000000
SYSTEM_HEAP_SIZE = 0x400000
OBJECT_SIZES = {'mapBlockManager': 0x3c, 'vertexManager': 0x24, 'terrainTileManager': 0x24}
HEAP_NAMES = ('terrainHeap', 'tile heap', 'terrainVisibleBits', 'ISSeenBits', 'ClanVisibleBits', 'ClanSeenBits',
              'mapBlockManager', 'vertexManager', 'terrainTileManager')
ADDRESS_NAMES = ('screenPosX', 'screenPosY', 'blockOffsets', 'mapBlockManager', 'blocks', 'blockList', '+0x24',
                 '+0x38', '+0x34', 'vertexManager', 'its table', 'terrainTileManager', 'its table', 'tiles')

I32, U32, F, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_float, ctypes.c_void_p, ctypes.c_char_p
SIGNATURES = {
    'probe_ter_setup': ([S, S, S, I32, I32], None), 'probe_ter_unhook': ([], None), 'probe_ter_hook_calls': ([ctypes.POINTER(I32)], None),
    'probe_ter_turn': ([I32], None), 'probe_heap_next_address': ([U32], None),
    'probe_heap_new': ([], P), 'probe_heap_init': ([P, U32, U32, S], I32), 'probe_set_heaps': ([P, P], None),
    'probe_heap_fields': ([P, ctypes.POINTER(U32)], None),
    'probe_ter_new': ([], P), 'probe_ter_init': ([P, S], I32), 'probe_ter_destroy': ([P], None),
    'probe_ter_fields': ([P, ctypes.POINTER(U32)], None), 'probe_ter_heaps': ([ctypes.POINTER(P)], None),
    'probe_heapmanager_fields': ([P, ctypes.POINTER(U32)], None), 'probe_heapmanager_memory': ([P], P),
    'probe_ter_addresses': ([ctypes.POINTER(U32)], None), 'probe_ter_tiles': ([ctypes.POINTER(U32)], None),
    'probe_ter_window': ([I32, ctypes.POINTER(U32)], None), 'probe_ter_flag': ([I32, ctypes.POINTER(U32)], None),
    'probe_ter_read_tile': ([I32], U32), 'probe_ter_dump_lru': ([I32], None),
    'probe_ter_elevation': ([F, F, F], F), 'probe_ter_angle': ([F, F, F, ctypes.POINTER(F)], F),
    'probe_ter_normal': ([F, F, F, ctypes.POINTER(F)], None), 'probe_ter_get_tile': ([I32, I32, I32], I32),
    'probe_ter_set_tile': ([I32, I32, I32, I32], None), 'probe_ter_block_ptr': ([I32], U32),
    'probe_ter_mark': ([I32, F, F, F, F, F, I32], None), 'probe_ter_reveal_all': ([], None),
    'probe_ter_list': ([I32, I32], None), 'probe_ter_block_mem': ([U32], None), 'probe_ter_clear_lists': ([], None), 'probe_ter_lists': ([I32], P),
    'probe_ter_visual_range': ([], P), 'probe_smap_init': ([S], I32), 'probe_smap_destroy': ([], None),
    'probe_smap_fields': ([ctypes.POINTER(U32)], None), 'probe_smap_globals': ([ctypes.POINTER(U32)], None),
    'probe_smap_elevation': ([F, F, F], F), 'probe_ter_new_elevation': ([F, F, F], F),
    'probe_smap_passable': ([F, F, F], I32), 'probe_smap_positions': ([F, F, F, ctypes.POINTER(I32)], None),
    'probe_smap_tile': ([I32, I32, ctypes.POINTER(U32)], None),
    'probe_ter_blocks_table': ([ctypes.POINTER(U32)], None), 'probe_smap_cells': ([], P),
    'probe_smap_path_map': ([], P),
}


def bits(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


def f32(v):
    return struct.unpack('<f', struct.pack('<f', float(v)))[0]


def maps():
    """Every map in TERRAIN.FST: the names of its .fit files, in the archive's order."""
    found = archives()
    return [Path(e[3].replace('\\', '/')).stem for e in fst_entries(found['TERRAIN.FST'])
            if e[3].lower().startswith('data\\terrain\\') and e[3].lower().endswith('.fit')]


NAN_RNG = random.Random(5)  # (its own, so the main sequence's draws stay as they were)

class Fail(Exception):
    pass


class Terrains(Fits):
    def __init__(self, object_result=0, tactical_result=0):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        self.calls = 0
        atexit.register(p.probe_ter_unhook)  # the seam (terrainHooks.tacticalMapInit) let go at exit
        # The heaps run as the original's: UserHeap's own malloc and free, VirtualAlloc from a region of its own.
        del o.stubs[WF_HEAP_MALLOC]
        del o.stubs[WF_HEAP_FREE]
        o.uc.mem_map(RESERVE, RESERVE_SIZE)
        o.uc.mem_map(0x11000000, 0x4000000)  # more room for the plain allocations (the files' images)
        self.next_reserve = RESERVE
        o.stub_import(VIRTUAL_ALLOC, self.virtual_alloc, 16)
        o.stub_import(VIRTUAL_FREE, lambda o: 1, 12)
        o.stub_import(GET_SYSTEM_INFO, self.system_info, 4)

        def heap_error(o):
            raise SystemExit(f'FAIL: the original\'s heap called ErrorHandler({o.arg(0):#x}, '
                             f'{self.text(o.arg(1))!r})')
        o.stub_import(ERROR_HANDLER, heap_error, 0)
        self.asserts = []
        o.stub_function(ASSERT, self.assert_hit)
        # The game world's parts.
        self.object_result, self.tactical_result = object_result, tactical_result
        self.orig_hooks = [0, 0]

        def object_init(o):
            self.orig_hooks[0] += 1
            return self.object_result & 0xffffffff
        o.stub_function(OBJECT_BLOCKS_INIT, object_init, 4)
        o.stub_function(OBJECT_BLOCKS_DESTROY, lambda o: 0)
        o.stub_function(AOBJECT_NEW, lambda o: o.alloc(max(o.arg(0), 1)))
        tac_vtable = o.alloc(0x48)
        for slot in range(0, 0x48, 4):
            o.stub_import(tac_vtable + slot, lambda o: 0, 4 if slot == 0 else 0)

        def tac_ctor(o):
            o.u32(o.ecx, tac_vtable)
            return o.ecx
        o.stub_function(TACMAP_CTOR, tac_ctor)

        def tac_init(o):
            self.orig_hooks[1] += 1
            return self.tactical_result & 0xffffffff
        o.stub_function(TACMAP_INIT, tac_init, 8)
        o.u32(THE_INTERFACE, o.alloc(0x100))
        window, window_vtable = o.alloc(0x40), o.alloc(0x40)
        for slot in range(0, 0x40, 4):
            o.stub_import(window_vtable + slot, lambda o: 0, 4)
        o.u32(window, window_vtable)
        o.u32(SCREEN_WINDOW, window)
        p.probe_ter_setup(b'data\\terrain\\', b'data\\tiles\\', b'data\\tiles\\', object_result, tactical_result)
        for addr, text in ((TERRAIN_PATH, b'data\\terrain\\'), (TILE_PATH, b'data\\tiles\\'),
                           (TILE90_PATH, b'data\\tiles\\')):
            o.write(addr, text + b'\0')
        # The files: TERRAIN.FST through the FastFiles on both sides, the tiles from the install.
        found = archives()
        self.folder = scratch('test_terrain')
        (self.folder / 'data').mkdir()
        os.symlink(ROOT / 'game' / 'install' / 'data' / 'tiles', self.folder / 'data' / 'tiles')
        slots = o.alloc(4)
        o.u32(FAST_FILES, slots)
        o.u32(NUM_FAST_FILES, 0)
        o.u32(MAX_FAST_FILES, 1)
        p.probe_fastfiles_setup(1)
        fst = str(found['TERRAIN.FST'])
        a, c = self.call(FF_INIT, args=(self.cstr(fst),)), p.probe_fastfile_init(fst.encode())
        if a != c:
            raise SystemExit(f'FAIL: FastFileInit TERRAIN.FST: original {a}, port {c}')
        # systemHeap, first in the region on both sides.
        self.sys_orig = o.alloc(0x40)
        self.call(HEAP_CTOR, ecx=self.sys_orig)
        a = self.call(HEAP_INIT, ecx=self.sys_orig, args=(SYSTEM_HEAP_SIZE, 0))
        self.sys_port = p.probe_heap_new()
        c = p.probe_heap_init(self.sys_port, RESERVE, SYSTEM_HEAP_SIZE, None)
        if a != c:
            raise SystemExit(f'FAIL: systemHeap init: original {a}, port {c}')
        o.u32(SYSTEM_HEAP, self.sys_orig)
        p.probe_set_heaps(self.sys_port, None)
        self.after_setup = (self.next_reserve,)
        self.system_heaps = self.system_heap_fields()
        self.land = self.gamemap = self.port_land = None

    # Stand-ins.
    def virtual_alloc(self, o):
        addr, size, kind = o.arg(0), o.arg(1), o.arg(2)
        if kind == 0x2000:
            a = self.next_reserve
            self.next_reserve += (size + 0xffff) & ~0xffff
            if self.next_reserve > RESERVE + RESERVE_SIZE:
                raise SystemExit('terrain.py: out of reservation room')
            o.write(a, bytes(self.next_reserve - a))  # fresh pages are zero (an earlier map's heap was here)
            return a
        return addr

    def system_info(self, o):
        o.write(o.arg(0), bytes(0x24))
        o.u32(o.arg(0) + 4, 0x1000)
        return 0

    def assert_hit(self, o):
        if o.arg(0) == 0:
            self.asserts.append(self.text(o.arg(2)))
        return 0

    def call(self, addr, ecx=0, args=()):
        self.calls += 1
        return super().call(addr, ecx=ecx, args=args)

    def check(self, what, orig, port):
        if orig != port:
            raise Fail(f'{what}: original {orig}, port {port}')

    def words(self, addr, n):
        return list(struct.unpack(f'<{n}I', self.o.read(addr, 4 * n)))

    # Loading and unloading a map.
    def load(self, name):
        """Terrain::init(name), then GameMap from the .dat, on both sides; returns the init's result."""
        o, p = self.o, self.probe
        self.asserts.clear()
        o.u32(TURN, 0)
        p.probe_ter_turn(0)
        self.land = o.alloc(0x40)
        o.u32(LAND, self.land)
        self.call(TER_CTOR_INIT, ecx=self.land)
        self.port_land = p.probe_ter_new()
        a = s32(self.call(TER_INIT, ecx=self.land, args=(self.cstr(name),)))
        c = p.probe_ter_init(self.port_land, name.encode())
        self.check(f'{name}: Terrain::init', a, c)
        if a != 0:
            return a
        f = o.alloc(0x60)
        self.call(FILE_CTOR, ecx=f)
        a = s32(self.call(FILE_OPEN, ecx=f, args=(self.cstr(f'data\\terrain\\{name}.dat'), 1, 50)))
        self.gamemap = self.call(HEAP_MALLOC, ecx=self.sys_orig, args=(0x978,))
        o.u32(GAME_MAP, self.gamemap)
        a = a or s32(self.call(SMAP_INIT, ecx=self.gamemap, args=(f,)))
        self.call(FILE_CLOSE, ecx=f)
        c = p.probe_smap_init(name.encode())
        self.check(f'{name}: ScenarioMap::init', a, c)
        self.check(f'{name}: asserts while loading', [], self.asserts)
        return 0

    def unload(self, name, loaded=True):
        o, p = self.o, self.probe
        if loaded:
            self.call(SMAP_DESTROY, ecx=self.gamemap)
            self.call(HEAP_FREE, ecx=self.sys_orig, args=(self.gamemap,))
            p.probe_smap_destroy()
        self.call(TER_DESTROY, ecx=self.land)
        p.probe_ter_destroy(self.port_land)
        # Each side's systemHeap as it was before the map (their layouts differ: the port's files don't use it yet).
        self.gamemap = None
        self.check(f'{name}: systemHeap after destroy (original, port)', self.system_heaps,
                   self.system_heap_fields())
        self.compare_system_heap(f'{name} after destroy')
        # The heaps the map made are gone: the next map's take the same addresses. (The plain allocations stay: the
        # FastFiles keep some.)
        self.next_reserve = self.after_setup[0]
        p.probe_heap_next_address(self.after_setup[0])
        if o.heap_next > 0x14000000:
            raise SystemExit('terrain.py: out of room for plain allocations')

    def system_heap_fields(self):
        out = (U32 * 10)()
        self.probe.probe_heap_fields(self.sys_port, out)
        return ([self.o.r32(self.sys_orig + off) for off in (0x1c, 0x20, 0x24, 0x28)],
                [out[3], out[4], out[5], out[6]])

    # What init made.
    def compare_user_heap(self, what, orig, port):
        out = (U32 * 10)()
        self.probe.probe_heap_fields(port, out)
        a = [self.o.r32(orig + off) for off in (0x08, 0x0c, 0x10, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30)]
        self.check(f'{what}: fields', a, list(out)[:9])

    def orig_heaps(self):
        o = self.o
        r32 = o.r32
        tiles = r32(TERRAIN_TILES)
        return [r32(TERRAIN_HEAP), r32(tiles + 0x18) if tiles else 0] + \
            [r32(r32(a)) if r32(a) else 0 for a in (VISIBLE_BITS, IS_SEEN_BITS, CLAN_VISIBLE_BITS, CLAN_SEEN_BITS)] + \
            [r32(MAP_BLOCKS), r32(VERTEX_MANAGER), r32(TILE_MANAGER)]

    def port_heaps(self):
        out = (P * 9)()
        self.probe.probe_ter_heaps(out)
        return [v or 0 for v in out]

    def heap_memory(self, what, oh, ph, masks=()):
        """A heap's memory on both sides, from its address for its size; `masks` are (address, size) left out."""
        out = (U32 * 4)()
        self.probe.probe_heapmanager_fields(ph, out)
        address, size = out[0], out[1]
        orig_fields = [self.o.r32(oh + 4), self.o.r32(oh + 0xc), self.o.r32(oh + 0x10), self.o.r32(oh + 8)]
        self.check(f'{what}: address, size, committed, reserved', [address] + orig_fields[1:],
                   [orig_fields[0]] + list(out)[1:])
        a = bytearray(self.o.read(address, size))
        c = bytearray(ctypes.string_at(self.probe.probe_heapmanager_memory(ph), size))
        for at, n in masks:
            a[at - address:at - address + n] = c[at - address:at - address + n] = bytes(n)
        if a != c:
            k = next(i for i in range(size) if a[i] != c[i])
            raise Fail(f'{what}: memory differs from {address + k:#x}: original {a[k:k + 16].hex()}, port '
                       f'{c[k:k + 16].hex()}')

    def compare_load(self, name):
        o, p = self.o, self.probe
        r32 = o.r32
        out = (U32 * 64)()
        p.probe_ter_fields(self.port_land, out)
        orig = self.words(self.land + 4, 4) + self.words(self.land + 0x18, 6) + self.words(0x00809f08, 16) + self.words(TOP_LEFT_3D100, 3) + \
            self.words(TOP_LEFT_3D50, 3) + self.words(TOP_LEFT_2D100, 2) + self.words(TOP_LEFT_2D50, 2) + \
            self.words(PREV_POSITION, 2) + [r32(BLOCK_MEM_SIZE)]
        port = list(out)[:len(orig)]
        if orig != port:
            k = next(i for i in range(len(orig)) if orig[i] != port[i])
            raise Fail(f'{name}: the terrain\'s fields and statics differ at word {k}: original {orig[k]:#x}, port '
                       f'{port[k]:#x}')
        hooks = (I32 * 2)()
        p.probe_ter_hook_calls(hooks)
        self.check(f'{name}: ObjectBlockManager and TacticalMap inits', self.orig_hooks, list(hooks))
        # Where each thing went in the heaps.
        mbm, vm, tm, tt = r32(MAP_BLOCKS), r32(VERTEX_MANAGER), r32(TILE_MANAGER), r32(TERRAIN_TILES)
        orig_addr = [r32(SCREEN_POS_X), r32(SCREEN_POS_Y), r32(BLOCK_OFFSETS), mbm, r32(mbm + 0x1c), r32(mbm + 0x20),
                     r32(mbm + 0x24), r32(mbm + 0x38), r32(mbm + 0x34), vm, r32(vm + 0x20), tm, r32(tm + 0x20),
                     r32(tt + 0xc)]
        out = (U32 * 14)()
        p.probe_ter_addresses(out)
        for k, (a, c) in enumerate(zip(orig_addr, out)):
            if ADDRESS_NAMES[k] == 'blocks':
                continue  # in systemHeap (above); its contents below
            self.check(f'{name}: the address of {ADDRESS_NAMES[k]}', hex(a), hex(c))
        n = s32(r32(0x00809f18)) + 1
        table = (U32 * n)()
        p.probe_ter_blocks_table(table)
        self.check(f'{name}: the blocks\' addresses', self.words(r32(mbm + 0x1c), n), list(table))
        # The tile cache's numbers, the windows, the flags.
        out = (U32 * 8)()
        p.probe_ter_tiles(out)
        orig = [r32(tt), r32(tt + 4), r32(tt + 8), r32(tt + 0x1c)] + self.words(TILE_CACHE_REQS, 3) + \
            [r32(r32(tt + 0x18) + 0x2c)]
        self.check(f'{name}: TerrainTiles', orig, list(out))
        windows = r32(self.land + 0x14)
        for i in range(s32(r32(self.land + 0x18))):
            out = (U32 * 12)()
            p.probe_ter_window(i, out)
            w = windows + 0x34 * i
            orig = [int(r32(w + 4) != 0), r32(w + 8)] + self.words(w + 0xc, 3) + \
                [int(r32(w + 0x18) != 0), int(r32(w + 0x1c) != 0)] + self.words(w + 0x20, 3) + self.words(w + 0x2c, 2)
            self.check(f'{name}: window {i}', orig, list(out))
        for which, addr in enumerate((VISIBLE_BITS, IS_SEEN_BITS, CLAN_VISIBLE_BITS, CLAN_SEEN_BITS)):
            out = (U32 * 8)()
            p.probe_ter_flag(which, out)
            f = r32(addr)
            if which in (0, 2):
                orig = self.words(f + 4, 4) + [0, 0, 0, 0]
            else:
                orig = self.words(f + 8, 2) + self.words(f + 0x1c, 2) + [o.read(f + 4, 1)[0], o.read(f + 0x10, 1)[0]] + \
                    self.words(f + 0x14, 2)
            self.check(f'{name}: flag {which}', orig, list(out))
        # The scenario map and its globals.
        out = (U32 * 6)()
        p.probe_smap_fields(out)
        gm = self.gamemap
        self.check(f'{name}: ScenarioMap', self.words(gm + 4, 3), list(out)[:3])
        cells = s32(r32(gm + 4)) * s32(r32(gm + 8))
        self.check(f'{name}: the scenario map\'s cells', o.read(r32(gm), cells * 8),
                   ctypes.string_at(p.probe_smap_cells(), cells * 8))
        self.check(f'{name}: pathMap', o.read(r32(gm + 0x974), cells), ctypes.string_at(p.probe_smap_path_map(), cells))
        n = 5 + sum(k for _, k in SMAP_TABLES)
        out = (U32 * n)()
        p.probe_smap_globals(out)
        orig = [r32(a) for a in SMAP_FLOATS]
        for addr, k in SMAP_TABLES:
            orig += self.words(addr, k)
        port = list(out)
        if orig != port:
            k = next(i for i in range(n) if orig[i] != port[i])
            raise Fail(f'{name}: the scenario map\'s globals differ at word {k}: original {orig[k]:#x}, port '
                       f'{port[k]:#x}')
        self.compare_heaps(name)

    def compare_heaps(self, name):
        oh, ph = self.orig_heaps(), self.port_heaps()
        objects = [(self.o.r32(a), size) for a, size in ((MAP_BLOCKS, 0x3c), (VERTEX_MANAGER, 0x24),
                                                         (TILE_MANAGER, 0x24))]
        for k, (a, c) in enumerate(zip(oh, ph)):
            if not a or not c:
                self.check(f'{name}: {HEAP_NAMES[k]} made', bool(a), bool(c))
                continue
            # The objects in terrainHeap hold the original's pointers (and a vtable); the port's live beside them.
            self.heap_memory(f'{name}: {HEAP_NAMES[k]}', a, c, objects if k == 0 else ())
            if k <= 1:
                self.compare_user_heap(f'{name}: {HEAP_NAMES[k]}', a, c)
        self.compare_system_heap(name)

    def free_blocks(self, heap):
        """(address, size) of each free block's bytes after its 16-byte header, walking the original's heap."""
        r32 = self.o.r32
        at, end, out = r32(heap + 0x1c), r32(heap + 0x20), []
        while at < end:
            size = r32(at)
            if size & ~1 == 0:
                break
            if not size & 1 and size > 16:
                out.append((at + 16, size - 16))
            at += size & ~1
        return out

    def compare_system_heap(self, name):
        """systemHeap byte for byte (the files' names, images, tables and child tables, the blocks' table, the
        scenario map's cells), less the objects the original made in it, whose bytes are its pointers and vtables
        (the port's live beside their blocks): the open packet files and the scenario map."""
        r32 = self.o.r32
        masks = []
        tt, mbm = r32(TERRAIN_TILES), r32(MAP_BLOCKS)
        files = ([r32(tt + 0x10), r32(tt + 0x14)] if tt else []) + ([r32(mbm + 0x30)] if mbm else [])
        masks += [(f, 0x6c) for f in files if f]
        if self.gamemap:
            masks.append((self.gamemap, 0x978))
        # A free block's bytes past its header are what was there before; where that was one of those objects, the
        # original's hold its fields and the port's the heap's own marks. Nothing reads them: left out.
        masks += self.free_blocks(self.sys_orig)
        self.compare_user_heap(f'{name}: systemHeap', self.sys_orig, self.sys_port)
        self.heap_memory(f'{name}: systemHeap', self.sys_orig, self.sys_port, masks)

    # The lookups.
    def side(self):
        return self.o.r32(0x00809f10) * self.o.r32(0x00809f0c)

    def half(self):
        return struct.unpack('<f', self.o.read(0x00809f40, 4))[0] * 0.5

    def mpv(self):
        return struct.unpack('<f', self.o.read(0x00809f2c, 4))[0]

    def st0(self):
        return f32(self.o.st0())

    def vec(self, x, y, z):
        a = self.o.alloc(12)
        self.o.write(a, struct.pack('<3f', x, y, z))
        return a

    def close(self, what, a, c, rel=1e-5):
        same = a == c or (math.isnan(a) and math.isnan(c)) or abs(a - c) <= rel * max(1.0, abs(a))
        if not same:
            raise Fail(f'{what}: original {a!r}, port {c!r}')

    def scribble_levels(self, name, rng, on):
        """Random elevation levels (bits 7..12 of a cell's first word) in every cell, flat runs among them, the same
        on both sides, then the lookups again: the four-level max and the flat case of newTerrainElevation (MC1-412)."""
        o, p = self.o, self.probe
        gm = o.r32(0x00807fd8)
        cells = s32(o.r32(gm + 4)) * s32(o.r32(gm + 8))
        base = o.r32(gm)
        data = bytearray(o.read(base, cells * 8))
        flat = rng.randrange(0, 64)
        for i in range(cells):
            word = struct.unpack_from('<I', data, i * 8)[0] & ~(0x3f << 7)
            level = flat if rng.random() < 0.4 else rng.randrange(0, 64)
            struct.pack_into('<I', data, i * 8, word | (level << 7))
            if rng.random() < 0.3:  # (the overlays 0x25 to 0x28 take newTerrainElevation's four-level path)
                w1 = struct.unpack_from('<I', data, i * 8 + 4)[0] & ~0x7f
                struct.pack_into('<I', data, i * 8 + 4, w1 | rng.choice((0x25, 0x26, 0x27, 0x28, 0x24, 0x29)))
        o.write(base, bytes(data))
        ctypes.memmove(p.probe_smap_cells(), bytes(data), cells * 8)
        for pt in on:
            self.lookups_on_map(name, *pt)
        self.lookups_anywhere(name, *on[0]) if on else None

    def lookups_anywhere(self, name, x, y, z):
        """The lookups that check the map's edges themselves: any point, on the map or off it."""
        o, p = self.o, self.probe
        where = f'{name} at ({x!r}, {y!r}, {z!r})'
        self.call(NEW_ELEVATION, args=(self.vec(x, y, z),))
        self.close(f'{where}: newTerrainElevation', self.st0(), p.probe_ter_new_elevation(x, y, z), rel=0)
        self.call(SMAP_ELEVATION, ecx=self.gamemap, args=(bits(x), bits(y), bits(z)))
        self.close(f'{where}: ScenarioMap::getTerrainElevation', self.st0(), p.probe_smap_elevation(x, y, z), rel=0)
        r = o.alloc(32)
        o.write(r, bytes(32))
        self.call(SMAP_TO_MAP, ecx=self.gamemap, args=(bits(x), bits(y), bits(z), r, r + 4, r + 8, r + 12))
        self.call(SMAP_TO_TILE, ecx=self.gamemap, args=(bits(x), bits(y), bits(z), r + 16, r + 20))
        self.call(TO_CELL, args=(bits(x), bits(y), bits(z), r + 24, r + 28))
        out = (I32 * 8)()
        p.probe_smap_positions(x, y, z, out)
        orig, port = [s32(v) for v in struct.unpack('<8I', o.read(r, 32))], list(out)
        if not (0 <= orig[0] < 240 and 0 <= orig[1] < 240):
            # Past the world-coordinate tables: the original's cell reads its neighbors (FIX (A): the port's 0).
            orig[2:4] = port[2:4] = [None, None]
        self.check(f'{where}: worldToMapPos, worldToMapTilePos, worldCoordToMapCell', orig, port)
        if self.asserts:
            raise Fail(f'{where}: the original asserted {self.asserts}')

    def lookups_on_map(self, name, x, y, z):
        """The lookups that assert the point is on the map (its vertex and the next row and column)."""
        o, p = self.o, self.probe
        where = f'{name} at ({x!r}, {y!r}, {z!r})'
        v = self.vec(x, y, z)
        self.call(TER_ELEVATION, ecx=self.land, args=(v,))
        self.close(f'{where}: getTerrainElevation', self.st0(), p.probe_ter_elevation(x, y, z), rel=0)
        n = o.alloc(12)
        self.call(TER_ANGLE, ecx=self.land, args=(v, n))
        normal = (F * 3)()
        angle = p.probe_ter_angle(x, y, z, normal)
        self.close(f'{where}: getTerrainAngle', self.st0(), angle)
        for k, (a, c) in enumerate(zip(struct.unpack('<3f', o.read(n, 12)), normal)):
            self.close(f'{where}: getTerrainAngle\'s normal [{k}]', a, c)
        self.call(TER_NORMAL, ecx=self.land, args=(n, v))
        p.probe_ter_normal(x, y, z, normal)
        for k, (a, c) in enumerate(zip(struct.unpack('<3f', o.read(n, 12)), normal)):
            self.close(f'{where}: getTerrainNormal [{k}]', a, c)
        a = s32(self.call(SMAP_PASSABLE, ecx=self.gamemap, args=(bits(x), bits(y), bits(z))))
        self.check(f'{where}: cellPassable', a, p.probe_smap_passable(x, y, z))
        if self.asserts:
            raise Fail(f'{where}: the original asserted {self.asserts}')

    def points(self, rng, count):
        """(anywhere, on the map): random points, the vertices' corners and edges, and just inside the map."""
        h, m, side = self.half(), self.mpv(), self.side()
        anywhere, on = [], []
        for _ in range(count):
            anywhere.append((rng.uniform(-1.2 * h, 1.2 * h), rng.uniform(-1.2 * h, 1.2 * h), rng.uniform(-50, 500)))
            on.append((rng.uniform(-h, h - m * 1.01), rng.uniform(-h + m * 1.01, h * 0.9999), rng.uniform(0, 300)))
        for _ in range(count // 4):
            # A vertex's top left corner (its row and column not the map's last), and points in it: on its diagonal
            # (as far from the left edge as from the top: the triangles' border), either side of it, on its edges.
            i, j = rng.randrange(side - 1), rng.randrange(side - 1)
            left, top = -h + i * m, h - j * m
            for dx, dy in ((m * 0.25, m * 0.25), (m * 0.5, m * 0.5), (m * 0.75, m * 0.75), (m * 0.5, m * 0.25),
                           (m * 0.25, m * 0.5), (0, m * 0.5), (m * 0.5, m * 0.001), (m * 0.999, m * 0.001)):
                on.append((f32(left + dx), f32(top - dy), 0.0))
            anywhere.append((f32(left), f32(top), 0.0))
        anywhere += [(-h, h, 0.0), (h, -h, 0.0), (h - 0.001, -h + 0.001, 0.0), (0.0, 0.0, 0.0)]
        return anywhere, on

    def tiles(self, name, rng, count):
        """getTile and setTile (which adds), blockPtr, the scenario map's cells."""
        o, p = self.o, self.probe
        blocks = s32(o.r32(0x00809f18))
        vertices = s32(o.r32(0x00809f1c))
        for _ in range(count):
            b, v = rng.randrange(blocks), rng.randrange(vertices)
            for overlay, get, put in ((0, TER_GET_TILE, TER_SET_TILE), (1, TER_GET_OVERLAY, TER_SET_OVERLAY)):
                self.check(f'{name}: get {("tile", "overlay")[overlay]} ({b}, {v})',
                           s32(self.call(get, ecx=self.land, args=(b, v))), p.probe_ter_get_tile(overlay, b, v))
                if rng.random() < 0.1:
                    t = rng.choice((1, -1, 0x7fff, rng.randrange(-40000, 40000)))
                    self.call(put, ecx=self.land, args=(b, v, t & 0xffffffff))
                    p.probe_ter_set_tile(overlay, b, v, t)
            b = rng.randrange(-3, blocks + 3)
            self.check(f'{name}: blockPtr({b})', hex(self.call(BLOCK_PTR, ecx=o.r32(MAP_BLOCKS), args=(b & 0xffffffff,))),
                       hex(p.probe_ter_block_ptr(b)))
            rows, cols = s32(o.r32(self.gamemap + 4)), s32(o.r32(self.gamemap + 8))
            r, c = rng.randrange(-2, rows + 2), rng.randrange(-2, cols + 2)
            inside = s32(self.call(SMAP_IN_BOUNDS, ecx=self.gamemap, args=(r & 0xffffffff, c & 0xffffffff)))
            out = (U32 * 3)()
            p.probe_smap_tile(r, c, out)
            orig = [inside, 0, 0]
            if inside:
                t = o.alloc(8)
                self.call(SMAP_GET_TILE, ecx=self.gamemap, args=(t, r, c))
                orig[1:] = struct.unpack('<2I', o.read(t, 8))
            self.check(f'{name}: inBounds and getTile ({r}, {c})', orig, list(out))

    def seen(self, name, rng, count):
        """markSeen and markRadiusSeen at points on the map, then RevealAll; the flags' memory after."""
        o, p = self.o, self.probe
        ranges = [rng.randrange(0, 40) for _ in range(256)]
        o.write(VISUAL_RANGE, struct.pack('<256i', *ranges))
        ctypes.memmove(p.probe_ter_visual_range(), struct.pack('<256i', *ranges), 1024)
        _, on = self.points(rng, count)
        facing = self.vec(0, 0, 0)
        for x, y, z in on[:count]:
            radius = rng.random() < 0.4
            arc = 360.0 if rng.random() < 0.9 else 90.0
            if NAN_RNG.random() < 0.05:  # a NaN arc marks, as 360 (0x73c3e4, 0x73c616)
                arc = math.nan
            rng_m = rng.uniform(0, 1500)
            who = rng.choice((1, 1, 0, 2))
            self.call(TER_MARK_RADIUS if radius else TER_MARK_SEEN, ecx=self.land,
                      args=(self.vec(x, y, z), facing, bits(arc), bits(rng_m), who))
            p.probe_ter_mark(int(radius), x, y, z, arc, rng_m, who)
            if self.asserts:
                raise Fail(f'{name}: mark at ({x}, {y}): the original asserted {self.asserts}')
        self.compare_heaps(f'{name}: after marking')
        self.call(REVEAL_ALL)
        p.probe_ter_reveal_all()
        self.compare_heaps(f'{name}: after RevealAll')

    def lists(self, name, rng):
        o, p = self.o, self.probe
        for step in range(3):
            if step == 2:  # every slot used (0x144), two blocks past them; the movers' clear with a size of 0 (0x73b2f8)
                o.u32(BLOCK_MEM_SIZE, 0)
                p.probe_ter_block_mem(0)
            for addr in ((CLEAR_MOVERS, CLEAR_LIST) if step == 2 else (CLEAR_LIST, CLEAR_MOVERS)):
                self.call(addr)
            p.probe_ter_clear_lists()
            for _ in range(rng.choice((50, 400)) if step < 2 else 0):
                mover, b = rng.randrange(2), rng.randrange(-2, 200)
                self.call(ADD_MOVER if mover else ADD_BLOCK, args=(b & 0xffffffff,))
                p.probe_ter_list(mover, b)
            if step == 2:
                for mover in (0, 1):
                    for b in range(0x144 + 2):
                        self.call(ADD_MOVER if mover else ADD_BLOCK, args=(b,))
                        p.probe_ter_list(mover, b)
            for mover, addr in ((0, USED_BLOCKS), (1, MOVER_BLOCKS)):
                self.check(f'{name}: list {mover}', o.read(addr, 0x510),
                           ctypes.string_at(p.probe_ter_lists(mover), 0x510))

    def cache(self, name, rng, count):
        """readTile at random tiles and frames until the heap fills and dumpLRU lets tiles go; the cache after."""
        o, p = self.o, self.probe
        tt = o.r32(TERRAIN_TILES)
        num = s32(o.r32(tt))
        turn = 0
        for k in range(count):
            if rng.random() < 0.05:
                turn = rng.choice((turn + 1, turn + 1, -1, turn + 5))
                o.u32(TURN, turn)
                p.probe_ter_turn(turn)
            i = rng.randrange(num)
            a = self.call(READ_TILE, ecx=tt, args=(i,))
            self.check(f'{name}: readTile({i}) (read {k})', hex(a), hex(p.probe_ter_read_tile(i)))
            if rng.random() < 0.01:
                self.call(DUMP_LRU, ecx=tt, args=(0,))
                p.probe_ter_dump_lru(0)
        a = self.call(READ_TILE, ecx=tt, args=(num + 1,))
        self.check(f'{name}: readTile past the end', a, p.probe_ter_read_tile(num + 1))
        self.compare_heaps(f'{name}: after reading tiles')


def run_maps(names, rng, points, tiles, marks, reads, extra=None, made=None, terrains=None):
    b = terrains or Terrains()
    done = 0
    for name, text in (made or {}).items():  # the test's own .fit files, on disk in the folder both sides read
        if text is not None:
            (b.folder / 'data' / 'terrain').mkdir(exist_ok=True)
            (b.folder / 'data' / 'terrain' / f'{name}.fit').write_bytes(text)
    try:
        for name in names:
            r = b.load(name)
            if r == 0:
                b.compare_load(name)
                anywhere, on = b.points(rng, points)
                for pt in anywhere:
                    b.lookups_anywhere(name, *pt)
                for pt in on:
                    b.lookups_on_map(name, *pt)
                b.scribble_levels(name, rng, on)
                b.tiles(name, rng, tiles)
                b.seen(name, rng, marks)
                b.lists(name, rng)
                b.cache(name, rng, reads)
                if extra:
                    extra(b, name)
            b.unload(name, r == 0)
            done += 1
    except Fail as e:
        finish(False, f'FAIL: {e}')
    return b, done
