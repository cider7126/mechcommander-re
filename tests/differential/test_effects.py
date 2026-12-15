"""The effects (docs/effects.md): explosions, lights, debris, smoke and its manager, the craters, against the original
x86 on a loaded map (Achilles).

    .venv/bin/python tests/differential/test_effects.py [rounds]

startObjects, then SmokeManager::init from a FIT file's [Smoke Manager] block (the missions' numbers, and the
scenario's totals gamesys.fit gives), then createObject for every packet of OBJECT2.PAK of kind 4 (explosion, which
makes its light), 0x17 (light), 9 (debris) and 7 (smoke), each twice: compared the object's block (in objectCache, or
a smoke's in the smoke manager's heap), every byte of the original's object (its pointers by what they name), the
Fatal reports and every heap byte for byte (systemHeap, the sprite manager's, the appearances', the types', the
objects', the smoke manager's two, less the original's objects: the port's live beside their blocks).

Then `rounds` random calls on those objects and on fresh ones (createObject, CreateExplosion), in a world drawn at
random (the frame's length, the turn, the clock, the random seed, the pause, multiplayer, the camera and where it
looks): update, render (the draw list compared, element by element), onScreen, handleStaticCollision (the blocks'
lists of objects, the real detectStaticCollision on both sides), kill, init, the extent's radius, the types'
handleCollision (a mover, a turret, a gate or anything else hit) and handleDestruction, Debris's randomAngle,
setPaintScheme, velocity and frame, Smoke's stopSmoking, startSmoking, isVisible, newSmokeSphere and its owner,
getAppearancePtr; after each: the answer, the object's every byte (an explosion's light's too, a smoke's puffs), the
random seed. Some objects deleted on the way. The craters: CraterManager::init with the game's two files (feet, 100
records; crater, 10), addCrater at random places (some seen, then RevealAll), render (the draw list) and update,
getCrater, destroy. Last every object deleted, the heaps again, SmokeManager::destroy.

Stood in for on the original's side: the draw list (test_appearance_render.py's way), camera 1 (cameraList's
findCameraFromIDNumber), GetTickCount, and the sound (its calls counted: the port has none here, as in a world with
no sound system, FIX (A)).
"""
import ctypes
import math
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP  # noqa: E402

from appearance import EYE  # noqa: E402
from fastfiles import s32  # noqa: E402
from objtypes import (OBJECT_CACHE, OBJECT_TYPE_MANAGER, TYPE_CACHE, DATA_HEAP, LIST_HEAP, SHAPE_HEAP,  # noqa: E402
                      FATAL_PACKETS, SMOKE_MANAGER, GameEnded, ObjectTypes, packet_kinds)
from original import finish  # noqa: E402
from packfiles import FIT_CLOSE, FIT_CTOR, FIT_OPEN  # noqa: E402
from drawing import TER_PROJECT  # noqa: E402
from terrain import LAND, MAP_BLOCKS, REVEAL_ALL, TER_MARK_SEEN, TERRAIN_TILES, Fail, bits, f32  # noqa: E402
from test_move import FILE_DELETE, FILE_NEW  # noqa: E402
from vfx import SIGNATURES as VFX_SIGNATURES  # noqa: E402

START_OBJECTS, CREATE_OBJECT, CREATE_EXPLOSION = 0x0068df00, 0x0068dea0, 0x00660430
QUEUE_NODE_CTOR, QUEUE_ADD_LIST, QUEUE_ADD_NODE = 0x0068e220, 0x0068e260, 0x00674550
SMOKE_INIT, SMOKE_DESTROY, GET_SPHERES, FREE_SPHERES = 0x00694a80, 0x00694c30, 0x00694c80, 0x00694cd0
CRATER_INIT, CRATER_DESTROY, CRATER_GET, CRATER_ADD = 0x006b4000, 0x006b4280, 0x006b42f0, 0x006b4360
CRATER_UPDATE, CRATER_RENDER = 0x006b4570, 0x006b4580
FIND_CAMERA, PLAY_SAMPLE, GET_TICK_COUNT = 0x006b12f0, 0x0073a6f0, 0x0077a09c
ELEMENT_NEW, LIST_ADD, OPEN_GROUP_AT = 0x006b1930, 0x006b15b0, 0x006b1850
# The globals.
NEXT_ID, OBJECT_LIST, WATCHERS = 0x007928dc, 0x007e3718, 0x007e3740
FRAME_LENGTH, TURN, WUPM, MPLAYER, GAME_PAUSED = 0x00794730, 0x007f09c0, 0x007a1c1c, 0x007a9e2c, 0x007ab160
RAND_SEED, SOUND_SYSTEM, COLLISION_SYSTEM, CAMERA_LIST = 0x007a7074, 0x00809454, 0x007dd05c, 0x007f0948
TOTAL_SPHERES, TOTAL_SHAPE_SIZE, TOTAL_SMOKES, CRATER_MANAGER = 0x00809428, 0x0080942c, 0x007e3fc4, 0x007f09b4
GLOBAL_PANE, ELEMENT_LIST, TEMP_BUFFER, UNIT_X = 0x007f09c8, 0x007f094c, 0x007f09bc, 0x007d8f30
HOME_TEAM, DRAW_GRID, GAME_PALETTE = 0x007e4944, 0x00809f68, 0x007f09a8
TYPE_HEAP, OBJECT_HEAP, MAX_WATCHERS = 0x1000000, 0x100000, 50
# The game's numbers: every mission's [Smoke Manager], gamesys.fit's [Smoke].
SMOKE_TYPES, SMOKES_PER_TYPE, SPHERE_HEAP_SIZE, TOTAL_SPHERE_COUNT, SHAPE_SIZE = 2, 100, 50000, 2000, 850000

# The screen, the palette, the draw list (test_appearance_render.py's).
WIDTH, HEIGHT = 640, 480
WINDOW_AT, BEFORE = 0x80101000, 0x100000
ELEMENTS_AT, ELEMENTS_SIZE = 0x50000000, 0x1000000
POOL_SIZE, MAX_ELEMENTS, MAX_GROUPS = 0x400000, 60000, 4096
HAZE, FADE_TABLES, PALETTE_AT = 4, 12, 0x58000000
VFX_ELEMENT, POLY_ELEMENT, DEBRIS_VTABLE = 0x007806dc, 0x007806d8, 0x0077d1f8

EXPL, LIGHT, DEBRIS, SMOKE = 0, 1, 2, 3
NAN_RNG = random.Random(372)  # (NaN draws on their own: the rounds' sequence kept)
NAMES = {EXPL: 'explosion', LIGHT: 'light', DEBRIS: 'debris', SMOKE: 'smoke'}
PACKET_KIND = {EXPL: 4, LIGHT: 0x17, DEBRIS: 9, SMOKE: 7}
SIZES = {EXPL: 0x9c, LIGHT: 0x90, DEBRIS: 0xd0, SMOKE: 0xb4}
FUNCTIONS = {
    EXPL: {0: 0x00660150, 1: 0x00660230, 2: 0x0065fd60, 3: 0x0065fe10, 4: 0x0065f850, 5: 0x0065f820,
           6: 0x0065f860, 7: 0x0065f870, 23: 0x0065f880},
    LIGHT: {0: 0x006748e0, 1: 0x00674950, 2: 0x00674830, 4: 0x006746a0, 5: 0x00674680, 6: 0x006746b0,
            23: 0x006746c0},
    DEBRIS: {0: 0x00659fa0, 1: 0x0065a220, 2: 0x00659ef0, 4: 0x00659d10, 5: 0x00659bc0, 10: 0x0065a1b0,
             11: 0x0065a370, 12: 0x00659bd0, 13: 0x00659c10, 14: 0x00659c40, 15: 0x00659ca0, 23: 0x00659d00},
    SMOKE: {0: 0x00693e80, 1: 0x00694110, 2: None, 4: 0x006936f0, 5: 0x006936e0, 16: 0x00693bb0, 17: 0x00693bd0,
            18: 0x00693c00, 19: 0x00694680, 20: 0x006949f0, 21: 0x00694a00, 22: 0x00694a40, 23: 0x00693700},
}
HANDLE_COLLISION = {EXPL: 0x0065fa20, LIGHT: 0x00674810, DEBRIS: 0x00659ed0, SMOKE: 0x00693b30}
HANDLE_DESTRUCTION = {EXPL: 0x0065fd50, LIGHT: 0x00674820, DEBRIS: 0x00659ee0, SMOKE: 0x00693b40}
DELETING_DTOR = {EXPL: 0x0065f890, LIGHT: 0x006746d0, DEBRIS: 0x00659d20, SMOKE: 0x00693710}
ANSWERS = (0, 2, 4, 6, 8, 9, 18)  # the functions whose answer is compared (6's a float)
# The image's pointers: BigGameObject's (probe_go_get's order), then each class's (probe_fx_get's).
POINTERS = {0x14: 0, 0x3c: 1, 0x40: 2, 0x44: 3, 0x4c: 4, 0x6c: 5, 0x10: 6}
CLASS_POINTERS = {EXPL: {0x84: 7, 0x98: 8}, LIGHT: {0x84: 7}, DEBRIS: {0x88: 7},
                  SMOKE: {0x94: 8, 0xa4: 9, 0x9c: 10, 0xa0: 11}}
FLOATS = (0x18, 0x1c, 0x20, 0x38, 0x48, 0x50, 0x54, 0x58, 0x64, 0x68, 0x7c)
CLASS_FLOATS = {EXPL: (0x8c, 0x90), LIGHT: (), DEBRIS: (0x94,) + tuple(range(0xa0, 0xd0, 4)), SMOKE: ()}
PADDING = (0x5d, 0x5e, 0x5f)
APPEARANCE_AT = {EXPL: 0x84, LIGHT: 0x84, DEBRIS: 0x88}

I32, U32, U64, F, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_uint64, ctypes.c_float, ctypes.c_void_p, \
    ctypes.c_char_p
PU64, PI32, PU32, PF, PU8 = ctypes.POINTER(U64), ctypes.POINTER(I32), ctypes.POINTER(U32), ctypes.POINTER(F), \
    ctypes.c_char_p
SIGNATURES = {
    'probe_fx_kind': ([P], I32), 'probe_fx_block': ([P], U32), 'probe_fx_get': ([P, S, PU64], None),
    'probe_fx_set': ([P, S], None), 'probe_fx_spheres': ([P, S, I32], I32), 'probe_fx_set_spheres': ([P, S], None),
    'probe_fx_call': ([P, I32, PU64, PU64], I32),
    'probe_fx_create_explosion': ([I32, F, F, F, F, F], None), 'probe_fx_delete': ([P], None),
    'probe_fx_total_smokes': ([], U32), 'probe_fx_world': ([PF, PI32], None), 'probe_fx_seed': ([], U32),
    'probe_fx_unhook': ([], None), 'probe_fx_camera': ([S], None), 'probe_fx_list': ([PU32, I32], I32),
    'probe_fx_smoke_init': ([P, I32, I32], I32), 'probe_fx_smoke_fields': ([PU32], None),
    'probe_fx_smoke_heap': ([I32], P), 'probe_fx_smoke_destroy': ([], None),
    'probe_fx_get_spheres': ([I32, PI32], U32), 'probe_fx_free_spheres': ([U32, I32], None),
    'probe_fx_crater_init': ([I32, U32, S], I32), 'probe_fx_crater_fields': ([PU32], None),
    'probe_fx_crater_heap': ([I32], P), 'probe_fx_crater_add': ([I32, F, F, F, I32], I32),
    'probe_fx_crater_render': ([], None), 'probe_fx_crater_update': ([], I32),
    'probe_fx_crater_get': ([I32, PU32], None), 'probe_fx_crater_destroy': ([], None),
    'probe_art_unstart': ([], None), 'probe_art_start': ([S, I32, I32, I32], I32), 'probe_art_create': ([I32], P),
    'probe_art_next_id': ([], U32), 'probe_art_set_next_id': ([U32], None), 'probe_art_first_list': ([PU64], None),
    'probe_art_set_type': ([P, P], None), 'probe_art_block_list': ([S], P), 'probe_art_list_add': ([P, P], None),
    'probe_ot_block': ([P], U32), 'probe_heapmanager_fields': ([P, PU32], None),
    'probe_ar_setup': ([I32, I32, I32], None), 'probe_ar_world': ([F, I32, I32], None),
    'probe_ar_eye': ([PU8], None), 'probe_ar_frame': ([], None), 'probe_ar_palette': ([I32, I32, PU8], None),
    'probe_fit_new': ([], P), 'probe_fit_delete': ([P], None), 'probe_fit_open': ([P, S, I32], I32),
    'probe_fit_close': ([P], None), 'probe_ter_reveal_all': ([], None),
    'probe_ter_mark': ([I32, F, F, F, F, F, I32], None),
}


def close(a, c, rel=1e-5):
    return a == c or (math.isnan(a) and math.isnan(c)) or abs(a - c) <= rel * max(1.0, abs(a))


def fl(word):
    return struct.unpack('<f', struct.pack('<I', word & 0xffffffff))[0]


class Effects(ObjectTypes):
    def __init__(self, rng):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        for name in ('probe_vfx_window', 'probe_vfx_pane'):
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = VFX_SIGNATURES[name]
        o, p = self.o, self.probe
        self.rng = rng
        self.o2p, self.p2o = {0: 0}, {0: 0}
        self.kind = {}            # each object's class, by its original address
        self.light_of = {}        # an explosion's light (original's addresses), and back
        self.lit_by = {}
        self.on_block_lists = set()
        self.counts = {}
        # The screen, the temp buffer, UnitX, the home team, the palette's fade tables (test_appearance_render.py's).
        o.uc.mem_map(WINDOW_AT - 0x1000 - BEFORE, BEFORE + ((WIDTH * (HEIGHT + 2) + 0x2000 + 0xfff) & ~0xfff))
        self.pbuf = ctypes.create_string_buffer(WIDTH * HEIGHT)
        owindow, opane = o.alloc(20), o.alloc(20)
        o.write(owindow, struct.pack('<IiiII', WINDOW_AT, WIDTH - 1, HEIGHT - 1, 0, 0))
        o.write(opane, struct.pack('<Iiiii', owindow, 0, 0, WIDTH - 1, HEIGHT - 1))
        p.probe_vfx_window(0, self.pbuf, WIDTH - 1, HEIGHT - 1)
        p.probe_vfx_pane(0, 0, 0, 0, WIDTH - 1, HEIGHT - 1)
        o.u32(GLOBAL_PANE, opane)
        o.u32(TEMP_BUFFER, o.alloc(0x1fa40))
        o.write(UNIT_X, struct.pack('<12f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0))
        self.team = o.alloc(0x20)
        o.write(self.team, bytes(0x20))
        o.u32(HOME_TEAM, self.team)
        tables = bytes(rng.randrange(256) for _ in range(FADE_TABLES * 0x100))
        o.uc.mem_map(PALETTE_AT, 0x10000)
        self.fade_at = PALETTE_AT + 0x100
        o.write(self.fade_at, tables)
        o.write(PALETTE_AT + 0x7c, struct.pack('<i', HAZE))
        o.write(PALETTE_AT + 0x90, struct.pack('<iI', FADE_TABLES, self.fade_at))
        o.u32(GAME_PALETTE, PALETTE_AT)
        p.probe_ar_palette(HAZE, FADE_TABLES, tables)
        # The draw list: groups and elements recorded, the elements in a region emptied each frame.
        o.uc.mem_map(ELEMENTS_AT, ELEMENTS_SIZE)
        self.groups, self.next_element = [(0, 1, [])], ELEMENTS_AT

        def element_new(o):
            at = self.next_element
            self.next_element += (o.arg(0) + 7) & ~7
            if self.next_element > ELEMENTS_AT + ELEMENTS_SIZE:
                raise Fail('the elements\' region is full (test bug)')
            return at

        def add(o):
            self.groups[-1][2].append(o.arg(0))
            return 0

        def open_group(o):
            # The group open till now sorted as ElementGroup::sort sorts it, then the next opened.
            _, sortable, made = self.groups[-1]
            if sortable and len(made) > 1:
                depth = lambda e: struct.unpack('<f', self.o.read(e + 4, 4))[0]
                for i in range(len(made)):
                    for j in range(i, len(made)):
                        if depth(made[i]) < depth(made[j]):
                            made[i], made[j] = made[j], made[i]
            self.groups.append((o.arg(0), o.arg(1), []))
            return 0
        o.stub_function(ELEMENT_NEW, element_new)
        o.stub_function(LIST_ADD, add, 4)
        o.stub_function(OPEN_GROUP_AT, open_group, 8)
        o.u32(ELEMENT_LIST, o.alloc(0x40))
        p.probe_ar_setup(POOL_SIZE, MAX_ELEMENTS, MAX_GROUPS)
        # Camera 1: the eye, when it is there; the sound, counted; the clock; the collision system (its fields 0).
        o.u32(CAMERA_LIST, 0x0e000200)
        self.camera_there = True
        o.stub_function(FIND_CAMERA, lambda o: self.orig_eye if s32(o.arg(0)) == 1 and self.camera_there else 0, 4)
        self.sounds = 0

        def play_sample(o):
            self.sounds += 1
            return 0
        o.stub_function(PLAY_SAMPLE, play_sample, 0x14)
        o.u32(SOUND_SYSTEM, o.alloc(0x40))
        self.tick = 0
        o.stub_import(GET_TICK_COUNT, lambda o: self.tick, 0)
        collisions = o.alloc(0x24)
        o.write(collisions, bytes(0x24))
        o.u32(COLLISION_SYSTEM, collisions)
        self.mplayer = o.alloc(0x1500)  # (a MultiPlayer: the chunk list ends at +0x143c + 4 * 0x400)
        o.write(self.mplayer, bytes(0x1500))
        p.probe_heap_next_address(self.next_reserve)
        self.places, self.spots = [], 0  # (set_eye's: where the camera looks, and room for projectTerrain's answer)

    # Pointers: each original address beside the port's.
    def pair(self, orig, port):
        self.o2p[orig], self.p2o[port] = port, orig

    def to_orig(self, port, what):
        if port not in self.p2o:
            raise Fail(f'{what}: the port names {port:#x}, nothing of the test\'s')
        return self.p2o[port]

    # The world.
    def world(self, mp=None):
        o, p, r = self.o, self.probe, self.rng
        length = f32(r.choice((0.0, 0.016, 0.05, 0.05, 0.1, 0.25, 0.6, r.uniform(0, 0.3))))
        wupm = f32(r.choice((1.0, 5.0, r.uniform(0.5, 8))))
        mp = r.random() < 0.1 if mp is None else mp
        self.turn = r.randrange(1, 1 << 20)
        self.tick = r.choice((self.tick + r.randrange(0, 3000), self.tick + r.randrange(0, 40), r.randrange(0, 1 << 31)))
        self.tick &= 0xffffffff
        seed, paused = r.randrange(0, 1 << 31), int(r.random() < 0.1)
        p.probe_fx_world((F * 2)(length, wupm), (I32 * 6)(self.turn, seed, s32(self.tick), int(mp), 0, paused))
        o.write(FRAME_LENGTH, struct.pack('<f', length))
        o.write(WUPM, struct.pack('<f', wupm))
        o.u32(TURN, self.turn)
        o.u32(RAND_SEED, seed)
        o.u32(GAME_PAUSED, paused)
        o.u32(MPLAYER, self.mplayer if mp else 0)
        o.u32(self.mplayer + 0x2e8, 0)
        p.probe_nc_player(int(mp))
        home, grid = r.randrange(0, 3), 0
        o.u32(self.team + 8, home)
        o.u32(DRAW_GRID, grid)
        p.probe_ar_world(length, home, grid)
        self.set_eye()

    def set_eye(self):
        r, w = self.rng, bytearray(0x100)
        angle = r.choice((30.0, 45.0, r.uniform(0, 360)))
        for off, v in ((0x0c, math.sin(math.radians(angle))), (0x10, math.cos(math.radians(angle))),
                       (0x14, WIDTH), (0x18, HEIGHT), (0x1c, WIDTH / 2), (0x20, HEIGHT / 2),
                       (0xbc, r.uniform(-3000, 3000)), (0xc0, r.uniform(-3000, 3000)), (0xc4, r.uniform(-50, 200))):
            struct.pack_into('<f', w, off, v)
        # The camera's spot: mostly about an object's, so that it is on the screen (onScreen's projection).
        places = self.places or [a + 0x18 for a in self.kind]
        if places and r.random() < 0.85:
            x, y, z = struct.unpack('<3f', self.o.read(r.choice(places), 12))
            struct.pack_into('<3f', w, 0xbc, f32(x + r.uniform(-300, 300)), f32(y + r.uniform(-300, 300)),
                             f32(z + r.uniform(-50, 200)))
        # Where the camera looks on the map's picture: near the objects, mostly.
        for off in (0x24, 0x2c, 0x34, 0x3c):
            x, y = self.screen_spot(off in (0x2c, 0x3c))
            struct.pack_into('<2f', w, off, f32(x), f32(y))
        if r.random() < 0.1:
            struct.pack_into('<2f', w, 0x14, r.uniform(-10, 900), r.uniform(-10, 700))
        struct.pack_into('<i', w, 0xd0, 1)
        struct.pack_into('<i', w, 0xd8, int(r.random() < 0.92))
        struct.pack_into('<i', w, 0xe0, r.choice((1, 100, 1, 100, 50)))
        self.camera_there = r.random() < 0.95
        self.o.write(self.orig_eye, bytes(w))
        self.o.u32(EYE, self.orig_eye)
        self.probe.probe_ar_eye(bytes(w))
        self.probe.probe_fx_camera(bytes(w))
        if not self.camera_there:  # (the port's: its camera not active is the same answer, none)
            struct.pack_into('<i', w, 0xd8, 0)
            self.probe.probe_fx_camera(bytes(w))

    def screen_spot(self, half):
        """A place on the map's picture (at full size, or half) about an object's (where Terrain::projectTerrain puts
        it, give or take a screen), or anywhere."""
        o, r = self.o, self.rng
        # (the places' positions: the craters' in their part, else the objects')
        places = self.places or [a + 0x18 for a in self.kind]
        if places and r.random() < 0.8:
            if not self.spots:
                self.spots = o.alloc(0x10)
            self.call(TER_PROJECT, ecx=o.r32(LAND), args=(r.choice(places), self.spots, self.spots + 8))
            sx, sy = struct.unpack('<2f', o.read(self.spots + (8 if half else 0), 8))
        else:
            sx, sy = r.uniform(-3 * self.half(), 3 * self.half()), r.uniform(-3 * self.half(), 3 * self.half())
        return sx + r.uniform(-WIDTH / 2, WIDTH / 2), sy + r.uniform(-HEIGHT / 2, HEIGHT / 2)

    # The objects.
    def add_object(self, addr, port, what):
        kind = self.probe.probe_fx_kind(port)
        if kind not in NAMES:
            raise Fail(f'{what}: the port made no effect ({kind})')
        self.pair(addr, port)
        self.kind[addr] = kind
        if kind == EXPL:
            light = self.o.r32(addr + 0x98)
            img, ptrs = self.port_image(addr)
            if bool(light) != bool(ptrs[8]):
                raise Fail(f'{what}: its light: original {light:#x}, port {ptrs[8]:#x}')
            if light:
                self.add_object(light, ptrs[8], f'{what}: its light')
                self.light_of[addr], self.lit_by[light] = light, addr
        return kind

    def port_image(self, addr):
        img, ptrs = ctypes.create_string_buffer(0xe0), (U64 * 12)()
        self.probe.probe_fx_get(self.o2p[addr], img, ptrs)
        return img.raw, list(ptrs)

    def compare_object(self, addr, what, unset=()):
        o = self.o
        kind = self.kind[addr]
        size = SIZES[kind]
        orig = o.read(addr, size)
        img, ptrs = self.port_image(addr)
        pointers = {**POINTERS, **CLASS_POINTERS[kind]}
        floats = FLOATS + CLASS_FLOATS[kind]
        for off in range(4, size, 4):
            a = struct.unpack_from('<I', orig, off)[0]
            if off in pointers:
                k = pointers[off]
                c = ptrs[k]
                if k == 0:
                    c = self.probe.probe_ot_block(c) if c else 0
                elif k in (10, 11):
                    # The owner's position and velocity: their own (plain new) on both sides, compared by value.
                    if bool(a) != bool(c):
                        raise Fail(f'{what}: +{off:#x}: original {a:#x}, port {c:#x}')
                    if a:
                        vo = struct.unpack('<3f', o.read(a, 12))
                        vc = struct.unpack_from('<3f', img, 0xb4 if k == 10 else 0xc0)
                        if not all(close(x, y) for x, y in zip(vo, vc)):
                            raise Fail(f'{what}: +{off:#x}\'s vector: original {vo}, port {vc}')
                    continue
                elif k not in (7, 9):
                    c = self.to_orig(c, f'{what}: +{off:#x}')
                if a != c:
                    raise Fail(f'{what}: +{off:#x} (a pointer): original {a:#x}, port {c:#x}')
                continue
            c = struct.unpack_from('<I', img, off)[0]
            if off in unset:
                continue
            if off in floats:
                if not close(fl(a), fl(c)):
                    raise Fail(f'{what}: +{off:#x}: original {fl(a)!r}, port {fl(c)!r}')
                continue
            for b in range(4):
                if off + b not in PADDING and orig[off + b] != img[off + b]:
                    raise Fail(f'{what}: +{off + b:#x}: original {orig[off:off + 4].hex()}, port '
                               f'{img[off:off + 4].hex()}')
        if kind == SMOKE:
            self.compare_spheres(addr, what)
        if kind == EXPL and o.r32(addr + 0x98):
            self.compare_object(o.r32(addr + 0x98), f'{what}: its light')

    def compare_spheres(self, addr, what):
        o = self.o
        n, at = s32(o.r32(addr + 0xac)), o.r32(addr + 0xa4)
        if not at or n <= 0:
            return
        orig = o.read(at, 0x38 * n)
        buf = ctypes.create_string_buffer(0x38 * n)
        got = self.probe.probe_fx_spheres(self.o2p[addr], buf, 0x38 * n)
        self.check(f'{what}: its puffs\' bytes', 0x38 * n, got)
        port = buf.raw
        for k in range(n):
            for off in range(0, 0x38, 4):
                a = struct.unpack_from('<I', orig, 0x38 * k + off)[0]
                c = struct.unpack_from('<I', port, 0x38 * k + off)[0]
                if off in (0, 0x1c, 0x28, 0x2c, 0x34):
                    ok = a == c
                else:
                    ok = close(fl(a), fl(c))
                if not ok:
                    raise Fail(f'{what}: puff {k} +{off:#x}: original {a:#x} ({fl(a)!r}), port {c:#x} ({fl(c)!r})')

    def set_object(self, addr, image):
        """Fields from `image` (the original's layout) on both sides; the pointers left as they are."""
        kind = self.kind[addr]
        size = SIZES[kind]
        orig = bytearray(self.o.read(addr, size))
        pointers = {**POINTERS, **CLASS_POINTERS[kind]}
        for off in range(4, size, 4):
            if off not in pointers:
                orig[off:off + 4] = image[off:off + 4]
        self.o.write(addr, orig)
        self.probe.probe_fx_set(self.o2p[addr], bytes(orig) + bytes(0xe0 - size))

    def random_image(self, addr):
        """An object's fields at random (the original's layout), as play leaves them, its pointers aside."""
        r, o = self.rng, self.o
        kind = self.kind[addr]
        img = bytearray(o.read(addr, SIZES[kind]))
        h = self.half()
        if r.random() < 0.5:
            struct.pack_into('<3f', img, 0x18, f32(r.uniform(-h * 1.05, h * 1.05)), f32(r.uniform(-h * 1.05, h * 1.05)),
                             f32(r.choice((0.0, r.uniform(-20, 200)))))
        struct.pack_into('<i', img, 0x24, r.choice((0, 1)))
        struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 2)))
        struct.pack_into('<i', img, 0x74, r.choice((self.turn, self.turn, self.turn - 1, 0)))
        if kind == EXPL:
            struct.pack_into('<ifff', img, 0x88, r.choice((0, 0, 1)), f32(r.choice((0.0, r.uniform(0, 1), 0.49))),
                             f32(r.uniform(0, 20)), 0)
            struct.pack_into('<i', img, 0x94, r.choice((0, 0, 1)))
            if r.random() < 0.3:
                struct.pack_into('<f', img, 0x38, f32(r.choice((0.0, r.uniform(0, 300)))))  # (its extent)
        elif kind == LIGHT:
            struct.pack_into('<ii', img, 0x88, r.choice((0, 0, 1)), r.choice((0, 0, 0, 1)))
        elif kind == DEBRIS:
            struct.pack_into('<i', img, 0x84, r.choice((0, 0, 1)))
            struct.pack_into('<iif', img, 0x8c, r.choice((0, 1)), r.choice((0, 1)), f32(r.uniform(-60, 0)))
            struct.pack_into('<ii', img, 0x98, r.choice((0, 0, 1)), r.choice((0, 0, 0, 1)))
            if r.random() < 0.5:
                struct.pack_into('<3f', img, 0xa0, f32(r.uniform(-40, 40)), f32(r.uniform(-40, 40)),
                                 f32(r.choice((0.0, r.uniform(-5, 5)))))
        else:
            n = max(s32(o.r32(addr + 0xac)), 1)
            ends = (self.tick + r.randrange(0, 20000), self.tick - r.randrange(0, 2000), r.randrange(0, 1 << 32))
            struct.pack_into('<iIIi', img, 0x84, r.choice((0, 0, 0, 1)), r.choice(ends) & 0xffffffff,
                             (self.tick + r.randrange(-500, 500)) & 0xffffffff, r.randrange(0, n))
            struct.pack_into('<I', img, 0x98, r.randrange(0, 4))
            struct.pack_into('<i', img, 0xb0, r.choice((-200, -200, 0, r.randrange(-1000, 1000))))
        return bytes(img)

    def random_spheres(self, addr):
        """A smoke's puffs at random: live, landed, aging, on frames near their last."""
        o, r = self.o, self.rng
        n, at = s32(o.r32(addr + 0xac)), o.r32(addr + 0xa4)
        if not at or n <= 0:
            return
        data = bytearray(o.read(at, 0x38 * n))
        h = self.half()
        for k in range(n):
            if r.random() < 0.5:
                continue
            b = 0x38 * k
            struct.pack_into('<3f', data, b + 4, f32(r.uniform(-h, h)), f32(r.uniform(-h, h)), f32(r.uniform(-10, 150)))
            struct.pack_into('<3f', data, b + 0x10, f32(r.uniform(-30, 30)), f32(r.uniform(-30, 30)),
                             f32(r.uniform(-5, 30)))
            struct.pack_into('<i', data, b + 0x1c, r.choice((0, 1, 1)))
            struct.pack_into('<iif', data, b + 0x28, r.randrange(0, 12), r.randrange(0, 12), f32(r.uniform(0, 3)))
            struct.pack_into('<i', data, b + 0x34, r.choice((0, 0, 1)))
        o.write(at, bytes(data))
        self.probe.probe_fx_set_spheres(self.o2p[addr], bytes(data))

    # The heaps, less the original's objects (and their appearances: the port's beside their blocks).
    def heap_memory(self, what, oh, ph, masks=()):
        if oh == self.sys_orig and self.gamemap:
            # The map's objects there (terrain.py's compare_system_heap): its open packet files, its ScenarioMap.
            r32 = self.o.r32
            tt, mbm = r32(TERRAIN_TILES), r32(MAP_BLOCKS)
            files = ([r32(tt + 0x10), r32(tt + 0x14)] if tt else []) + ([r32(mbm + 0x30)] if mbm else [])
            masks = list(masks) + [(f, 0x6c) for f in files if f] + [(self.gamemap, 0x978)]
        super().heap_memory(what, oh, ph, masks)

    def compare_heaps(self, what):
        o, p = self.o, self.probe
        alive = list(self.kind)
        appearances = [o.r32(a + APPEARANCE_AT[self.kind[a]]) for a in alive if self.kind[a] in APPEARANCE_AT]
        extra = [(0, 0, 0, b, 0) for b in appearances + self.left_appearances if b]
        self.users_made += extra
        try:
            self.compare_all_heaps(what)
        finally:
            del self.users_made[len(self.users_made) - len(extra):]
        th, oh = o.r32(TYPE_CACHE), o.r32(OBJECT_CACHE)
        self.compare_user_heap(f'{what}: the types\' heap', th, p.probe_otm_type_heap())
        self.heap_memory(f'{what}: the types\' heap', th, p.probe_otm_type_heap(),
                         self.taken(th, self.object_blocks()) + self.free_blocks(th))
        plain = [a for a in alive if self.kind[a] != SMOKE] + self.left_objects
        self.compare_user_heap(f'{what}: the objects\' heap', oh, p.probe_otm_object_heap())
        self.heap_memory(f'{what}: the objects\' heap', oh, p.probe_otm_object_heap(),
                         self.taken(oh, plain) + self.free_blocks(oh))
        if self.smoke_manager:
            sh, ph = o.r32(self.smoke_manager + 0x18), o.r32(self.smoke_manager + 0x1c)
            if sh:
                smokes = [a for a in alive if self.kind[a] == SMOKE]
                self.compare_user_heap(f'{what}: the smokes\' heap', sh, p.probe_fx_smoke_heap(0))
                self.heap_memory(f'{what}: the smokes\' heap', sh, p.probe_fx_smoke_heap(0),
                                 self.taken(sh, smokes + self.left_smokes) + self.free_blocks(sh))
            if ph:
                self.compare_user_heap(f'{what}: the puffs\' heap', ph, p.probe_fx_smoke_heap(1))
                self.heap_memory(f'{what}: the puffs\' heap', ph, p.probe_fx_smoke_heap(1), self.free_blocks(ph))
        self.compare_smoke_manager(what)

    def compare_smoke_manager(self, what):
        o = self.o
        if not self.smoke_manager:
            return
        m = self.smoke_manager
        out = (U32 * 10)()
        self.probe.probe_fx_smoke_fields(out)
        heap = lambda h: o.r32(h + 4) if h else 0
        orig = [o.r32(m + 4 * k) for k in range(6)] + [heap(o.r32(m + 0x18)), heap(o.r32(m + 0x1c)),
                                                          o.r32(m + 0x20), o.r32(TOTAL_SMOKES)]
        self.check(f'{what}: the smoke manager (counts, heaps, puffs left, totalSmokes)',
                   [hex(v) for v in orig], [hex(v) for v in out])

    # The draw list.
    def reset_list(self):
        self.groups[:] = [(0, 1, [])]
        self.next_element = ELEMENTS_AT
        self.probe.probe_ar_frame()

    def compare_draw_list(self, what):
        o = self.o
        room = 8 + 3 * MAX_GROUPS + 18 * 4096
        out = (U32 * room)()
        n = self.probe.probe_fx_list(out, room)
        port, k = list(out)[:n], 1
        self.check(f'{what}: the draw list\'s groups', len(self.groups), port[0])
        elements = []
        for depth, sortable, made in self.groups:
            got = port[k:k + 3]
            self.check(f'{what}: a group (depth, sortable, count)', [depth & 0xffffffff, sortable, len(made)],
                       [int(fl(got[0])) & 0xffffffff, got[1], got[2]])
            k += 3
            elements += made
        self.check(f'{what}: the elements', len(elements), port[k])
        k += 1
        for i, e in enumerate(elements):
            if o.r32(e) == POLY_ELEMENT and port[k] == 6:
                self.compare_polygon(f'{what}: element {i}', e, port[k + 1:k + 3 + 0xbc // 4])
                k += 3 + 0xbc // 4
                continue
            if o.r32(e) != VFX_ELEMENT or port[k] != 4:
                raise Fail(f'{what}: element {i}: original\'s vtable {o.r32(e):#x}, port\'s kind {port[k]}')
            place = port[k + 1:k + 3]
            orig = list(struct.unpack('<14I', o.read(e + 4, 56)))
            got = port[k + 3:k + 17]
            k += 17
            if place[0] == 0xff or orig[2] != place[1]:
                raise Fail(f'{what}: element {i}: its shape: original {orig[2]:#x}, port heap {place[0]} '
                           f'{place[1]:#x}')
            orig[2] = 0
            t = orig[7]
            orig[7] = t - self.fade_at + 1 if self.fade_at <= t < self.fade_at + FADE_TABLES * 0x100 else \
                0xffffffff if t else 0
            name = struct.pack('<2I', *got[10:12])
            cut = lambda b: b[:b.index(0) + 1].ljust(8, b'\0') if 0 in b else b
            if name.startswith((b'smoke1\0', b'smoke2\0', b'armweap\0', b'actor1\0', b'actor2\0')):
                arm = name.startswith(b'armweap\0')
                for w in (orig, got):
                    b = struct.pack('<4I', *w[10:14])
                    w[10:14] = list(struct.unpack('<4I', cut(b[:8]) + (cut(b[8:]) if arm else bytes(8))))
            else:
                # No name written (a crater's): the element region's old bytes on both sides.
                orig[10:14] = got[10:14] = [0, 0, 0, 0]
            if orig != got:
                raise Fail(f'{what}: element {i}: original {[hex(w) for w in orig]}, port {[hex(w) for w in got]}')
        self.counts['elements'] = self.counts.get('elements', 0) + len(elements)
        return len(elements)

    def compare_polygon(self, what, e, got):
        """A polygon element (+4 its depth, +8 active, +0xc its data): the vertices it draws, the flags, the texture
        (its address in systemHeap), the texture's size and whether it has a table."""
        o = self.o
        orig = list(struct.unpack('<49I', o.read(e + 4, 0xc4)))
        orig[2 + 0xb8 // 4] = int(orig[2 + 0xb8 // 4] != 0)
        n = s32(orig[2])
        if not 0 <= n <= 6:
            raise Fail(f'{what}: a polygon of {n} vertices')
        # (a vertex's u, v and w only with a texture or table, the bar's color and fill only with a bar: the draw
        # reads nothing else, and the original's shots leave them as their stack held them)
        mapped = orig[2 + 0xac // 4] or orig[2 + 0xb8 // 4]
        bar = orig[2 + 0xa0 // 4]
        keep = list(range(3)) + [3 + 6 * v + j for v in range(n) for j in range(6) if j < 3 or mapped] + \
            [2 + off // 4 for off in range(0x94, 0xbc, 4) if bar or off not in (0xa4, 0xa8)]
        a, c = [orig[j] for j in keep], [got[j] for j in keep]
        if a != c:
            j = next(j for j in keep if orig[j] != got[j])
            raise Fail(f'{what}: a polygon\'s word {j} (+{4 * j + 4:#x}): original {orig[j]:#x}, port {got[j]:#x}; '
                       f'original {[hex(w) for w in a]}, port {[hex(w) for w in c]}')

    def assert_hit(self, o):
        """The original's Assert (terrain.py's stub): reported as the port's are, with the Fatal reports, and the
        game goes on."""
        if o.arg(0) == 0:
            self.orig_fatals.append(o.arg(1))
        return 0

    def compare_craters(self, what):
        o = self.o
        m = self.crater
        out = (U32 * 11)()
        self.probe.probe_fx_crater_fields(out)
        heap = lambda h: o.r32(h + 4) if h else 0
        orig = [heap(o.r32(m)), heap(o.r32(m + 4)), o.r32(m + 8), o.r32(m + 0xc), int(o.r32(m + 0x10) != 0)] + \
            [o.r32(m + 4 * k) for k in range(5, 11)]
        self.check(f'{what}: the crater manager', [hex(v) for v in orig], [hex(v) for v in out])
        ch, sh = o.r32(m), o.r32(m + 4)
        if ch:
            self.heap_memory(f'{what}: the craters\' heap', ch, self.probe.probe_fx_crater_heap(0))
        if sh:
            self.compare_user_heap(f'{what}: the crater shapes\' heap', sh, self.probe.probe_fx_crater_heap(1))
            self.heap_memory(f'{what}: the crater shapes\' heap', sh, self.probe.probe_fx_crater_heap(1),
                             self.free_blocks(sh))
            # The rest of the heap's last page, where the table's last entries go (CraterManager::slack).
            end = o.r32(sh + 4) + o.r32(sh + 0xc)
            room = ((end + 0xfff) & ~0xfff) - end
            buf = (ctypes.c_uint8 * 0x1000)()
            n = self.probe.probe_fx_crater_slack(buf, 0x1000)
            self.check(f'{what}: the crater shapes\' page past the heap', (room, bytes(o.read(end, room)).hex()),
                       (n, bytes(buf[:n]).hex()))

    # Calls on both sides.
    def create(self, ident, what, unset=()):
        o, p = self.o, self.probe
        o.u32(NEXT_ID, self.rng.randrange(0, 1 << 20))
        p.probe_art_set_next_id(o.r32(NEXT_ID))
        before = self.blocks_before()
        try:
            a = self.call(CREATE_OBJECT, args=(ident & 0xffffffff,))
        except GameEnded:
            a = None
        if a == 0:
            self.blocks_left(before)
        c = p.probe_art_create(ident) or 0
        if a is None:
            self.compare_fatals(what, first=True)
            raise Fail(f'{what}: Fatal on both sides')
        self.compare_fatals(what)
        self.check(f'{what}: the object\'s block', hex(a), hex(p.probe_fx_block(c) if c else 0))
        if a:
            self.add_object(a, c, what)
            self.compare_object(a, what, unset)
        self.check(f'{what}: NextIdNumber', o.r32(NEXT_ID), p.probe_art_next_id())
        return a

    def blocks_before(self):
        """The objects' and smokes' heaps' blocks in use, before a createObject."""
        o = self.o
        heaps = [o.r32(OBJECT_CACHE)] + ([o.r32(self.smoke_manager + 0x18)] if self.smoke_manager else [])
        return [(h, self.in_use(h)) for h in heaps]

    def blocks_left(self, before):
        """createObject's init failed: its block stays in the heap, holding what the original wrote (the port's
        object let go beside it), and a debris's appearance, made before the check that failed, stays in its
        heap."""
        o = self.o
        for k, (h, was) in enumerate(before):
            for b in sorted(self.in_use(h) - was):
                (self.left_objects if k == 0 else self.left_smokes).append(b)
                if o.r32(b) == DEBRIS_VTABLE and o.r32(b + 0x88):
                    self.left_appearances.append(o.r32(b + 0x88))
                self.counts['failed inits'] = self.counts.get('failed inits', 0) + 1

    def in_use(self, heap):
        """The blocks in use in the original's `heap` (their addresses, as malloc gave them)."""
        r32 = self.o.r32
        at, end, out = r32(heap + 0x1c), r32(heap + 0x20), set()
        while at < end:
            size = r32(at)
            if size & ~1 == 0:
                break
            if size & 1:
                out.add(at + 8)
            at += size & ~1
        return out

    def listed(self):
        """The objects on a list (objectList's first, the blocks'): never deleted (the lists would name them)."""
        o, out = self.o, set(self.on_block_lists)
        at = o.r32(o.r32(o.r32(OBJECT_LIST)) + 0xc)
        while at and at not in out:
            out.add(at)
            at = o.r32(at + 0x10)
        return out

    def forget(self, addr):
        self.kind.pop(addr, None)
        light = self.light_of.pop(addr, None)
        if light:
            self.lit_by.pop(light, None)
            self.forget(light)

    def delete(self, addr):
        """One deleted (its destroy, its block given back); a smoke whose owner it was told first."""
        o, p = self.o, self.probe
        gone = {addr} | ({self.light_of[addr]} if addr in self.light_of else set())
        for s in [s for s in self.kind if self.kind[s] == SMOKE and o.r32(s + 0x94) in gone]:
            self.call(FUNCTIONS[SMOKE][20], ecx=s, args=(0,))
            p.probe_fx_call(self.o2p[s], 20, (U64 * 9)(), (U64 * 9)())
        self.call(DELETING_DTOR[self.kind[addr]], ecx=addr, args=(1,))
        p.probe_fx_delete(self.o2p[addr])
        self.forget(addr)
        self.compare_fatals(f'delete {addr:#x}')

    def call_fn(self, addr, fn, words, orig_args):
        """fn on both: (the original's answer, the port's words)."""
        o, p = self.o, self.probe
        kind = self.kind[addr]
        res = (U64 * 9)()
        a = None
        try:
            if fn == 8:
                a = self.call(HANDLE_COLLISION[kind], ecx=o.r32(addr + 0x14), args=orig_args)
            elif fn == 9:
                a = self.call(HANDLE_DESTRUCTION[kind], ecx=o.r32(addr + 0x14), args=(addr, 0))
            elif fn == 2 and kind == SMOKE:
                a = self.call(o.r32(o.r32(addr) + 0x4c), ecx=addr)
            else:
                a = self.call(FUNCTIONS[kind][fn], ecx=addr, args=orig_args)
                if fn == 6:  # (a float, on the FPU's stack)
                    a = bits(float(o.st0()))
        except GameEnded:
            pass
        p.probe_fx_call(self.o2p[addr], fn, (U64 * 9)(*words), res)
        return a, list(res)


    def start(self):
        """The world every test on it starts from: the sprite manager and the appearances, Achilles loaded,
        startObjects (objectList's first list's head and tail paired), SmokeManager::init from the missions' block.
        Returns the packets' kinds."""
        o, p, t = self.o, self.probe, self
        p.probe_set_heaps(None, None)
        kinds = packet_kinds(p)
        p.probe_set_heaps(t.sys_port, None)
        t.smoke_manager = 0
        t.left_appearances, t.left_objects, t.left_smokes = [], [], []
        if t.init_manager(SHAPE_HEAP, DATA_HEAP) != 0 or t.init_list(LIST_HEAP) != 0:
            raise Fail('the sprite manager or the appearance list failed on both sides')
        if t.load('Achilles') != 0:
            raise Fail('Achilles: the map did not load')
        t.world(mp=False)
        # startObjects with nothing made yet: the type manager, objectList and the watchers.
        for a in (OBJECT_TYPE_MANAGER, OBJECT_LIST, WATCHERS):
            o.u32(a, 0)
        p.probe_art_unstart()
        a = s32(t.call(START_OBJECTS, args=(t.cstr('object2'), TYPE_HEAP, OBJECT_HEAP, MAX_WATCHERS)))
        t.check('startObjects', a, p.probe_art_start(b'object2', TYPE_HEAP, OBJECT_HEAP, MAX_WATCHERS))
        if a != 0:
            raise Fail(f'startObjects failed on both sides ({a:#x})')
        t.otm = o.r32(OBJECT_TYPE_MANAGER)
        out = (U64 * 2)()
        p.probe_art_first_list(out)
        first = o.r32(o.r32(OBJECT_LIST))
        t.pair(o.r32(first + 0xc), out[0])
        t.pair(o.r32(first + 0x10), out[1])

        # SmokeManager::init: a FIT file with the missions' block, the scenario's totals.
        (t.folder / 'smoke.fit').write_bytes(('\r\n'.join(
            ['FITini', '[Smoke Manager]', f'l NumSmokeTypes={SMOKE_TYPES}', f'l MaxSmokesPerType={SMOKES_PER_TYPE}',
             f'ul SmokeSphereHeapSize={SPHERE_HEAP_SIZE}', 'FITend']) + '\r\n').encode())
        t.smoke_manager = o.alloc(0x24)
        o.write(t.smoke_manager, bytes(0x24))
        o.u32(SMOKE_MANAGER, t.smoke_manager)
        o.u32(TOTAL_SPHERES, TOTAL_SPHERE_COUNT)
        o.u32(TOTAL_SHAPE_SIZE, SHAPE_SIZE)
        f = t.call(FILE_NEW, args=(0x60,))
        t.call(FIT_CTOR, ecx=f)
        pf = p.probe_fit_new()
        t.check('smoke.fit: open', s32(t.call(FIT_OPEN, ecx=f, args=(t.cstr('smoke.fit'), 1, 50))),
                p.probe_fit_open(pf, b'smoke.fit', 1))
        a = s32(t.call(SMOKE_INIT, ecx=t.smoke_manager, args=(f,)))
        t.check('SmokeManager::init', hex(a & 0xffffffff), hex(p.probe_fx_smoke_init(pf, TOTAL_SPHERE_COUNT,
                                                                                     SHAPE_SIZE) & 0xffffffff))
        t.call(FIT_CLOSE, ecx=f)
        t.call(FILE_DELETE, args=(f,))
        p.probe_fit_close(pf)
        p.probe_fit_delete(pf)
        t.compare_fatals('SmokeManager::init')
        t.compare_heaps('SmokeManager::init')
        return kinds


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    start = time.time()
    rng = random.Random(7601)
    t = Effects(rng)
    o, p = t.o, t.probe
    t.smoke_manager = 0
    t.left_appearances, t.left_objects, t.left_smokes = [], [], []
    counts = t.counts
    out = (U64 * 2)()
    try:
        kinds = t.start()
        # (less the packets whose types stop the game: objtypes.py's)
        idents = {k: sorted(i for i in kinds if kinds[i] == PACKET_KIND[k] and i not in FATAL_PACKETS) for k in NAMES}

        # createObject: every packet of the four kinds twice (its type loaded, then found).
        made = []
        for ident in [i for k in NAMES for i in idents[k]] * 2:
            t.world(mp=False)
            a = t.create(ident, f'createObject({ident})')
            if a:
                made.append(a)
                counts['created'] = counts.get('created', 0) + 1
        t.compare_heaps('after createObject')
        for k in NAMES:
            if not any(t.kind[a] == k for a in made):
                raise Fail(f'createObject made no {NAMES[k]}')

        # Block lists for handleStaticCollision: a few blocks', with objects of their own (not on the first list).
        side = o.r32(0x00809f10)
        for _ in range(8):
            block = rng.randrange(0, side * side)
            name = f'{rng.choice("TR")}Blk{block}'
            node = o.alloc(0x18)
            t.call(QUEUE_NODE_CTOR, ecx=node, args=(t.cstr(name),))
            t.call(QUEUE_ADD_LIST, ecx=o.r32(OBJECT_LIST), args=(node,))
            pn = p.probe_art_block_list(name.encode())
            for _ in range(rng.randrange(1, 4)):
                k = rng.choice((EXPL, LIGHT, DEBRIS, SMOKE, EXPL))
                a = t.create(rng.choice(idents[k]), f'block list {name}\'s object')
                if a:
                    t.call(QUEUE_ADD_NODE, ecx=node, args=(a,))
                    p.probe_art_list_add(pn, t.o2p[a])
                    t.on_block_lists.add(a)
            t.compare_fatals(f'block list {name}')
        # Turret and gate types, for handleCollision's buildings.
        buildings = []
        for kind in (0x15, 0x16):
            got = t.ot_load(min(i for i in kinds if kinds[i] == kind), 1)
            if got:
                buildings.append(got)

        # The random calls.
        for r in range(rounds):
            mp = t.world()
            what = f'round {r}'
            roll = rng.random()
            alive = list(t.kind)
            if roll < 0.04:
                # CreateExplosion: a type (or none), a place, damage and radius; on objectList's first list.
                kind = rng.choice(idents[EXPL] + [-1])
                x, y, z = f32(rng.uniform(-t.half(), t.half())), f32(rng.uniform(-t.half(), t.half())), \
                    f32(rng.uniform(0, 50))
                damage, radius = f32(rng.uniform(0, 50)), f32(rng.choice((0.0, rng.uniform(0, 200))))
                if NAN_RNG.random() < 0.1:  # (the C3 radius test, MC1-372)
                    radius = float('nan')
                pos = o.alloc(12)
                o.write(pos, struct.pack('<3f', x, y, z))
                tail = o.r32(o.r32(o.r32(OBJECT_LIST)) + 0x10)
                o.u32(NEXT_ID, rng.randrange(0, 1 << 20))
                p.probe_art_set_next_id(o.r32(NEXT_ID))
                before = t.blocks_before()
                t.call(CREATE_EXPLOSION, args=(kind & 0xffffffff, pos, bits(damage), bits(radius)))
                p.probe_fx_create_explosion(kind, x, y, z, damage, radius)
                t.compare_fatals(f'{what}: CreateExplosion')
                p.probe_art_first_list(out)
                new = o.r32(o.r32(o.r32(OBJECT_LIST)) + 0x10)
                if new == tail:
                    t.blocks_left(before)
                if new != tail:
                    t.add_object(new, out[1], f'{what}: CreateExplosion')
                    t.compare_object(new, f'{what}: CreateExplosion({kind})')
                elif out[1] != t.o2p.get(tail, out[1]):
                    raise Fail(f'{what}: CreateExplosion({kind}): the port added one, the original none')
                t.check(f'{what}: NextIdNumber', o.r32(NEXT_ID), p.probe_art_next_id())
                counts['CreateExplosion'] = counts.get('CreateExplosion', 0) + 1
                continue
            if roll < 0.10 or len(alive) < 8:
                k = rng.choice((EXPL, LIGHT, DEBRIS, SMOKE, SMOKE))
                t.create(rng.choice(idents[k]), f'{what}: createObject')
                counts['created'] = counts.get('created', 0) + 1
                continue
            if roll < 0.13 and len(alive) > 24:
                listed = t.listed()
                pick = [a for a in alive if a not in listed and a not in t.lit_by]
                if pick:
                    t.delete(rng.choice(pick))
                    counts['delete'] = counts.get('delete', 0) + 1
                    continue
            if roll < 0.15:
                # A render pass: every object rendered into one list (Camera::render's), compared.
                t.reset_list()
                for a in list(t.kind):
                    t.call_fn(a, 1, [0] * 9, ())
                    t.compare_fatals(f'{what}: render pass')
                n = t.compare_draw_list(f'{what}: render pass')
                counts['render passes'] = counts.get('render passes', 0) + 1
                counts['drawn'] = counts.get('drawn', 0) + n
                continue
            addr = rng.choice(alive)
            kind = t.kind[addr]
            if rng.random() < 0.4:
                t.set_object(addr, t.random_image(addr))
            if kind == SMOKE and rng.random() < 0.3:
                t.random_spheres(addr)
            fns = [f for f in FUNCTIONS[kind] if f != 5] + [8, 9, 0, 0, 0, 0, 1, 1]
            if kind == EXPL:
                fns += [3, 3, 3]
            if kind == SMOKE:
                fns += [19, 19, 18, 21, 22, 20]
            fn = rng.choice(fns)
            words, orig_args = [0] * 9, ()
            saved = None
            if fn == 7:
                v = f32(rng.choice((0.0, rng.uniform(0, 300))))
                words[0], orig_args = bits(v), (bits(v),)
            elif fn == 8:
                collider = rng.choice(list(t.kind))
                if rng.random() < 0.4:
                    # A mover's class on it, or a turret's or gate's type and class.
                    cls = rng.choice((2, 3, 4, 8, 0x1e, 0x1f) if buildings else (2, 3, 4, 8))
                    saved = (collider, o.r32(collider + 4), o.r32(collider + 0x14), t.port_image(collider)[1][0])
                    o.u32(collider + 4, cls)
                    if cls in (0x1e, 0x1f):
                        tb, tp = buildings[cls - 0x1e] if len(buildings) == 2 else buildings[0]
                        o.u32(collider + 0x14, tb)
                        p.probe_art_set_type(t.o2p[collider], tp)
                    t.set_object(collider, o.read(collider, SIZES[t.kind[collider]]))
                words[0], orig_args = t.o2p[collider], (addr, collider)
            elif fn == 10:
                angle = f32(rng.uniform(-360, 360))
                at = o.alloc(4)
                o.write(at, struct.pack('<f', angle))
                words[0], orig_args = bits(angle), (at,)
            elif fn == 11:
                index = rng.choice((-1, -1, 0, 1, 2, 3))
                words[0], orig_args = index & 0xffffffff, (index & 0xffffffff,)
            elif fn in (12, 14):
                at = o.alloc(0x24)
                o.write(at, bytes(0x24))
                orig_args = (at,)
            elif fn in (13, 21, 22):
                v = [f32(rng.uniform(-60, 60)) for _ in range(3)]
                if fn == 21:
                    v = [f32(rng.uniform(-t.half(), t.half())), f32(rng.uniform(-t.half(), t.half())),
                         f32(rng.uniform(0, 80))]
                words[:3] = [bits(x) for x in v]
                if fn == 13:
                    at = o.alloc(12)
                    o.write(at, struct.pack('<3f', *v))
                    orig_args = (at,)
                else:
                    orig_args = tuple(bits(x) for x in v)
            elif fn == 15:
                v = [f32(rng.uniform(-1, 1)) for _ in range(9)]
                at = o.alloc(0x24)
                o.write(at, struct.pack('<9f', *v))
                words[:9], orig_args = [bits(x) for x in v], (at,)
            elif fn == 18:
                n = s32(o.r32(addr + 0xac))
                index = rng.choice((0, rng.randrange(0, max(n, 1)), n, n + 3))
                words[0], orig_args = index & 0xffffffff, (index & 0xffffffff,)
            elif fn == 20:
                owner = rng.choice([0] + [a for a in t.kind if t.kind[a] != SMOKE])
                words[0], orig_args = t.o2p[owner], (owner,)
            if fn == 1:
                t.reset_list()
            a, res = t.call_fn(addr, fn, words, orig_args)
            name = f'{what}: {NAMES[kind]} {addr:#x} fn {fn}'
            t.compare_fatals(name)
            if saved:
                collider, cls, typ, ptyp = saved
                o.u32(collider + 0x14, typ)
                p.probe_art_set_type(t.o2p[collider], ptyp)
                img = bytearray(o.read(collider, SIZES[t.kind[collider]]))
                struct.pack_into('<I', img, 4, cls)
                t.set_object(collider, img)
            if fn in ANSWERS:
                if fn == 6:
                    if not close(fl(a), fl(res[0])):
                        raise Fail(f'{name}: the answer: original {fl(a)!r}, port {fl(res[0])!r}')
                else:
                    t.check(f'{name}: the answer', s32(a), s32(res[0]))
            if fn == 23:
                t.check(f'{name}: the appearance', hex(a), hex(res[0]))
            if fn == 10:
                got = struct.unpack('<f', o.read(orig_args[0], 4))[0]
                if not close(got, fl(res[0])):
                    raise Fail(f'{name}: the angle: original {got!r}, port {fl(res[0])!r}')
            if fn in (12, 14):
                n = 3 if fn == 12 else 9
                got = struct.unpack(f'<{n}f', o.read(orig_args[0], 4 * n))
                if not all(close(x, fl(y)) for x, y in zip(got, res)):
                    raise Fail(f'{name}: original {got}, port {[fl(w) for w in res[:n]]}')
            if fn == 1:
                counts['drawn'] = counts.get('drawn', 0) + t.compare_draw_list(name)
            t.compare_object(addr, name)
            if fn == 8:
                t.compare_object(orig_args[1], f'{name}: the collider')
            t.check(f'{name}: the random seed', o.r32(RAND_SEED), p.probe_fx_seed())
            counts[fn] = counts.get(fn, 0) + 1
            if r % 500 == 499:
                t.compare_heaps(f'after {what}')
        t.compare_heaps('after the rounds')

        # The craters: the game's two files (footprints first, as the mission's), places seen and not.
        for count, name in ((100, 'feet'), (10, 'crater')):
            t.crater = o.alloc(0x2c)
            o.write(t.crater, bytes(0x2c))
            o.u32(CRATER_MANAGER, t.crater)
            a = s32(t.call(CRATER_INIT, ecx=t.crater, args=(count, 0x10000, t.cstr(name))))
            t.check(f'CraterManager::init({name})', hex(a & 0xffffffff),
                    hex(p.probe_fx_crater_init(count, 0x10000, name.encode()) & 0xffffffff))
            t.compare_craters(f'CraterManager::init({name})')
            shapes = s32(o.r32(t.crater + 0x20))
            t.places = []
            for k in range(-1, shapes + 2):
                got = (U32 * 2)()
                a = t.call(CRATER_GET, ecx=t.crater, args=(k & 0xffffffff,))
                p.probe_fx_crater_get(k, got)
                t.check(f'{name}: getCrater({k})', hex(a), hex(got[1]))
            for step in range(300):
                t.world(mp=False)
                if step == 150:
                    t.call(REVEAL_ALL)
                    p.probe_ter_reveal_all()
                if rng.random() < 0.1:
                    x, y = rng.uniform(-t.half(), t.half()), rng.uniform(-t.half(), t.half())
                    facing, at = o.alloc(12), o.alloc(12)
                    o.write(at, struct.pack('<3f', x, y, 0))
                    o.write(facing, bytes(12))
                    rng_m, who = rng.uniform(0, 1500), rng.choice((1, 1, 0, 2))
                    t.call(TER_MARK_SEEN, ecx=t.land, args=(at, facing, bits(360.0), bits(f32(rng_m)), who))
                    p.probe_ter_mark(0, f32(x), f32(y), 0.0, 360.0, f32(rng_m), who)
                # (a type from halfShapes on, zoomed out, draws an entry past the file's: the original's element
                # reads through the null or stray shape and faults; the port draws nothing. docs/effects.md)
                typ = rng.randrange(-1, max(s32(o.r32(t.crater + 0x24)), 1))
                if rng.random() < 0.5 and t.kind:
                    x, y, z = struct.unpack('<3f', o.read(rng.choice(list(t.kind)) + 0x18, 12))
                else:
                    x, y, z = f32(rng.uniform(-t.half() * 1.1, t.half() * 1.1)), \
                        f32(rng.uniform(-t.half() * 1.1, t.half() * 1.1)), 0.0
                frame = rng.randrange(0, 32)
                at = o.alloc(12)
                o.write(at, struct.pack('<3f', x, y, z))
                t.places = (t.places + [at])[-30:]
                a = s32(t.call(CRATER_ADD, ecx=t.crater, args=(typ & 0xffffffff, at, frame)))
                t.check(f'{name}: addCrater', a, p.probe_fx_crater_add(typ, x, y, z, frame))
                if step % 10 == 9:
                    t.reset_list()
                    t.call(CRATER_RENDER, ecx=t.crater)
                    p.probe_fx_crater_render()
                    counts['craters drawn'] = counts.get('craters drawn', 0) + \
                        t.compare_draw_list(f'{name}: render after {step}')
                    t.check(f'{name}: update', s32(t.call(CRATER_UPDATE, ecx=t.crater)), p.probe_fx_crater_update())
                    t.compare_craters(f'{name}: after {step}')
            t.places = []
            t.call(CRATER_DESTROY, ecx=t.crater)
            p.probe_fx_crater_destroy()
            t.compare_craters(f'{name}: destroy')
            t.compare_heaps(f'{name}: destroy')

        # Every object deleted (destroy, then the block given back), the heaps again; init() last on some.
        listed = t.listed()
        for a in list(t.kind):
            if a not in t.kind or a in listed or a in t.lit_by:
                continue
            if t.kind[a] in (EXPL, LIGHT) and rng.random() < 0.3:
                # init() lets go of its appearance (and an explosion's light) without deleting them: left.
                t.left_appearances.append(o.r32(a + 0x84))
                if t.kind[a] == EXPL and o.r32(a + 0x98):
                    light = o.r32(a + 0x98)
                    t.left_appearances.append(o.r32(light + 0x84))
                    t.left_objects.append(light)
                    t.forget(light)
                    t.light_of.pop(a, None)
                t.call_fn(a, 5, [0] * 9, ())
                t.compare_object(a, f'init() on {a:#x}')
            t.delete(a)
        t.compare_heaps('after deleting')
        t.call(SMOKE_DESTROY, ecx=t.smoke_manager)
        p.probe_fx_smoke_destroy()
        t.compare_smoke_manager('SmokeManager::destroy')
        p.probe_fx_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e} (after {counts})')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), after {counts}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: SmokeManager::init and createObject of {sum(len(v) for v in idents.values())} effect packets '
                 f'as the original; {rounds} rounds ({fns}); {t.sounds} sounds asked for; {time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
