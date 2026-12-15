"""The artillery strikes and the camera drone (docs/objects.md, "Artillery and the camera drone"), against the
original x86: startObjects with no type manager yet, createObject of every artillery and camera drone packet, then
their functions called at random in a world stood in for.

    .venv/bin/python tests/differential/test_artlry.py [rounds]

First startObjects (objectTypeManager, objectList and the watchers all made by it), then createObject for every
packet of OBJECT2.PAK of kind 12 (artillery) and 19 (camera drone), each twice, and -1: compared the object's block in
objectCache, every byte of the original's object (its pointers by what they name), NextIdNumber, the Fatal reports,
the contact manager's fields and records (contacts.py: the real one on both sides, made after startObjects in
objectCache), and every heap byte for byte (systemHeap, the sprite manager's, the
appearances', the types' and the objects', less the original's objects: the port's live beside their blocks).

Then `rounds` random calls on those objects, on fresh ones now and then (a strike called in by CallArtillery, a drone
made by createObject): update, handleEvent, handleStaticCollision (mines on a map's cells, the blocks' lists of
objects), kill, init, setJustCreated, setSensorData, recalcBounds, handleCollision (a drone, a strike, a mover, a
turret or a gate hit), handleWeaponHit, handleDestruction (the drone's, and the base ObjectType's on either: its type's
explosion where the object is), findNextTargetTile, getFrame, CallArtillery and
ArtilleryChunk's build, pack, unpack and equalTo. The world each call reaches is random (the frame's length, the clock,
the map's mines, multiplayer and the server, the commanders' teams and strikes left, the teams' alignments, the
drones launched) and stood in for on both sides: what each call asks of it compared in order (the interface's
buttons, the multiplayer chunks, the map's cells' positions, the object map). The teams (the Inner Sphere's and the
Clans'), the sensor manager and its sensors, the six commanders (sides.py) and the contacts are the real ones, as
are the explosions (CreateExplosion, ObjectType::createExplosion) and the collision system (detectStaticCollision, a
fresh one, its fields 0), on both sides. The explosions are strikes and drones: each type's explosion and
MineExplosion are drawn at random from -1 and the artillery and drone packets (the explosions themselves are
test_effects.py's), so what they make is an object this test compares; it is placed, its radius and damage set and
put on the first list as an explosion would be. After each: the answer, both objects' every byte (and every
block-list object's after handleStaticCollision), the live sensors' bytes and the sensor manager's, the two teams'
bytes, the commanders', the map's cells, the random seed,
everything new on the first list (strikes called in, drones launched, explosions), BadGuy, objectList's first list.
Last every object deleted and the heaps compared again.

Not compared: onScreen and render (the terrain's projection and the screen: the original read two uninitialized
stack vectors with no terrain, docs/fixes.md), update's sound (soundSystem is none here), the 1000th drone's Fatal,
and the hang handleStaticCollision falls into on a block-list object with no type (the bug-fix switch's, checked on
the port alone, as is CallArtillery for a commander with no team: the original reads through it).
"""
import ctypes
import math
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UC_HOOK_CODE, UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP  # noqa: E402

from contacts import Contacts  # noqa: E402
from fastfiles import s32  # noqa: E402
from objtypes import (OBJECT_CACHE, OBJECT_TYPE_MANAGER, TYPE_CACHE, DATA_HEAP, LIST_HEAP, SHAPE_HEAP,  # noqa: E402
                      GameEnded, ObjectTypes, packet_kinds)
from original import finish  # noqa: E402
from sides import (Sensors, commander_blocks, compare_commander, compare_team_bytes, new_commander,  # noqa: E402
                   new_team, set_alignment, set_commander, set_commanders, set_teams, table_slack, MAX_COMMANDERS,
                   MAX_SENSORS)
import netchunks  # noqa: E402
import sides  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402

START_OBJECTS, CREATE_OBJECT = 0x0068df00, 0x0068dea0
CALL_ARTILLERY = 0x0064dda0
CHUNK_BUILD, CHUNK_PACK, CHUNK_UNPACK, CHUNK_EQUAL = 0x0064e000, 0x0064e050, 0x0064e080, 0x0064e0c0
QUEUE_NODE_CTOR, QUEUE_ADD_LIST, QUEUE_ADD_NODE = 0x0068e220, 0x0068e260, 0x00674550
# The stand-ins' functions.
MAP_CELL_POS, COLLISION_SYSTEM, DETECT_STATIC, CHECK_EXTENTS = 0x006b93f0, 0x007dd05c, 0x006577e0, 0x00657d50
MAP_ADD, MAP_UPDATE, MINE_CHUNK, ART_CHUNK = 0x006bb4d0, 0x006bb5f0, 0x00605d10, 0x00605c80
MARK_SEEN, MAP_REMOVE = 0x0073c600, 0x006bb900
CONTACTS = 1000  # the contact manager's records
# The globals.
NEXT_ID, OBJECT_LIST, WATCHERS = 0x007928dc, 0x007e3718, 0x007e3740
FRAME_LENGTH, SCENARIO_TIME, TURN, WUPM, MPWU = 0x00794730, 0x007f09c4, 0x007f09c0, 0x007a1c1c, 0x007a1c20
MPLAYER, THE_INTERFACE = 0x007a9e2c, 0x007ab1dc
COLLISION_SYSTEM, OBJECT_MAP, SCENARIO = 0x007dd05c, 0x00807fe0, 0x00809404
NUM_DRONES, BAD_GUY = 0x007dd018, 0x007de668
UNIT_X, GAME_MAP, SOUND_SYSTEM, LAND, RAND_SEED = 0x007d8f30, 0x00807fd8, 0x00809454, 0x00809f64, 0x007a7074
MINE_EXPLOSION, MINE_DAMAGE, MINE_RANGE = 0x00808c98, 0x00808c8c, 0x00808bc0
VERTICES_BLOCK_SIDE, BLOCKS_MAP_SIDE, METERS_PER_VERTEX, ONE_OVER_MPV = 0x00809f0c, 0x00809f10, 0x00809f2c, 0x00809f30
ONE_OVER_VBS, VERTICES_MAP_SIDE, MPV_DIV_CELL, METERS_MAP_SIDE = 0x00809f34, 0x00809f38, 0x00809f3c, 0x00809f40
VMS_DIV_TWO, MMS_DIV_TWO, METERS_PER_CELL = 0x00807ffc, 0x00808000, 0x00808014
TILE_COL_TO_WORLD, TILE_ROW_TO_WORLD, MAX_MAP_TILES = 0x00803058, 0x008035b8, 240
# The heaps startObjects is given: every type at once, and room for the objects the rounds make.
TYPE_HEAP, OBJECT_HEAP, MAX_WATCHERS = 0x1000000, 0x100000, 50

# Each class: its size, its functions by the probe's number (the original's address), its pointers' offsets (the
# probe's order) and its floats.
ART, DRONE = 0, 1
SIZES = {ART: 0xd8, DRONE: 0xc4}
FUNCTIONS = {
    ART: {0: 0x0064ff90, 1: 0x006507d0, 2: 0x0064f900, 3: 0x0064eec0, 4: 0x0064fe10, 5: 0x0064fec0, 6: 0x00650750,
          7: 0x00650610, 13: 0x00650ad0},
    DRONE: {0: 0x006513a0, 1: 0x00651640, 3: 0x00650d10, 4: 0x00650cc0, 8: 0x00651790, 9: 0x006516f0,
            10: 0x00650d20, 13: 0x006512d0},
}
HANDLE_COLLISION, HANDLE_DESTRUCTION = 0x0064f5b0, 0x00650e90
BASE_HANDLE_DESTRUCTION = 0x0068f6b0  # ObjectType::handleDestruction: its explosion where the object is
GET_BLOCK_VERTEX = 0x00664580  # GameObject::getBlockAndVertexNumber (artillery's)
DELETING_DTOR = {ART: 0x0064eed0, DRONE: 0x00650d80}
POINTERS = {0x14: 0, 0x3c: 1, 0x40: 2, 0x44: 3, 0x4c: 4, 0x6c: 5, 0x10: 6}
CLASS_POINTERS = {ART: {0xb4: 7, 0xd4: 8}, DRONE: {0xc0: 9}}
FLOATS = (0x18, 0x1c, 0x20, 0x38, 0x48, 0x50, 0x54, 0x58, 0x64, 0x68, 0x7c)
CLASS_FLOATS = {ART: (0x8c, 0x94, 0x98, 0x9c, 0xa0, 0xa4, 0xa8, 0xac, 0xb0, 0xb8),
                DRONE: (0x90,) + tuple(range(0x98, 0xc0, 4))}
# The bytes neither side writes: the flags' byte's three after it, the drone's two after its step.
PADDING = {ART: (0x5d, 0x5e, 0x5f), DRONE: (0x5d, 0x5e, 0x5f, 0x86, 0x87)}
# The fields the original's createInstance leaves as the block had them (each written before it is read: the bounds
# by recalcBounds, sensorActive by setJustCreated, the time string by render): skipped at creation, then the
# original's copied to the port's.
UNSET = {ART: tuple(range(0x94, 0xa4)) + tuple(range(0xc0, 0xcc)), DRONE: ()}
# Each logged call's words that are pointers (by kind).
LOG_POINTERS = {9: (1,), 13: (1,), 14: (1,), 19: (1,)}

# The map: 6 blocks of 20 vertices a side, 128 meters a vertex.
BLOCKS, VBS = 6, 20
VERTICES = BLOCKS * VBS
MPV = 128.0
HALF = VERTICES * MPV / 2

I32, U32, U64, F, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_uint64, ctypes.c_float, ctypes.c_void_p, \
    ctypes.c_char_p
PU64, PI32, PU32, PF = ctypes.POINTER(U64), ctypes.POINTER(I32), ctypes.POINTER(U32), ctypes.POINTER(F)
SIGNATURES = {
    'probe_art_unstart': ([], None), 'probe_art_start': ([S, I32, I32, I32], I32), 'probe_art_create': ([I32], P),
    'probe_art_next_id': ([], U32), 'probe_art_set_next_id': ([U32], None), 'probe_art_block': ([P], U32),
    'probe_art_kind': ([P], I32), 'probe_art_get': ([P, S, PU64], None), 'probe_art_set': ([P, S], None),
    'probe_art_set_list_next': ([P, P], None), 'probe_art_set_obj_position': ([P, I32, I32], None),
    'probe_art_call': ([P, I32, PU64, PU64], I32),
    'probe_art_call_artillery': ([I32, I32, F, F, F, I32, I32], None), 'probe_art_first_list': ([PU64], None),
    'probe_art_chunk': ([I32, I32, F, F, F, I32, U32, PI32], None), 'probe_art_hooks': ([], None),
    'probe_art_unhook': ([], None), 'probe_art_log': ([PU64, I32], I32),
    'probe_art_world': ([PF, PI32], None),
    'probe_art_seed': ([], U32), 'probe_art_drones': ([], I32), 'probe_art_bad_guy': ([], P),
    'probe_art_set_bad_guy': ([P], None), 'probe_art_map': ([I32, I32, PU32], None),
    'probe_art_map_get': ([PU32], None), 'probe_art_no_map': ([], None), 'probe_art_bug_fixes': ([I32], None),
    'probe_art_camera': ([F, F], P), 'probe_art_set_type': ([P, P], None),
    'probe_art_delete': ([P], None), 'probe_art_block_list': ([S], P), 'probe_art_list_add': ([P, P], None),
    'probe_ot_block': ([P], U32), 'probe_art_set_explosion': ([P, I32, F], None),
    'probe_art_first_list_all': ([PU64, I32], I32), 'probe_art_type_radius': ([P], F), 'probe_art_counting_type': ([F], P),
}


def close(a, c, rel=1e-5):
    return a == c or (math.isnan(a) and math.isnan(c)) or abs(a - c) <= rel * max(1.0, abs(a))


def fl(word):
    return struct.unpack('<f', struct.pack('<I', word & 0xffffffff))[0]


class Artillery(ObjectTypes):
    def __init__(self):
        super().__init__()
        for name, (args, res) in {**SIGNATURES, **netchunks.SIGNATURES}.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        self.o2p, self.p2o = {0: 0}, {0: 0}
        self.kind = {}            # each object's class, by its original address
        self.log = []
        self.contacts = None      # the contact manager (after startObjects)
        self.sensors = None       # the sensor manager (sides.py, after startObjects)
        self.commanders = []      # the six commanders (sides.py)
        self.inner = self.clan = 0  # the two teams (sides.py)
        sides.bind(p)
        # The stand-ins on the original's side, each logging as the probe's hooks do.
        o.u32(COLLISION_SYSTEM, 0x0e000100)
        o.u32(OBJECT_MAP, 0x0e000200)
        o.stub_function(ART_CHUNK, lambda o: self.log.append((7,) + tuple(o.arg(k) for k in range(6))), 24)
        netchunks.show_mismatch(o)
        o.stub_function(MINE_CHUNK, lambda o: self.log.append((8,) + tuple(o.arg(k) for k in range(5))), 20)

        def cell_pos(o):
            r, c, cr, cc = (s32(o.arg(k)) for k in range(4))
            self.log.append((10, r & 0xffffffff, c & 0xffffffff, cr & 0xffffffff, cc & 0xffffffff))
            o.write(o.arg(4), struct.pack('<3f', c * 10 + cc, r * 10 + cr, 3.0))
        o.stub_function(MAP_CELL_POS, cell_pos)
        collisions = o.alloc(0x24)
        o.write(collisions, bytes(0x24))
        o.u32(COLLISION_SYSTEM, collisions)
        # (counted on the original's side: the pairs the collision system was given, and those in reach)
        self.detects = [0, 0]

        def counter(k):
            def hook(uc, address, size, user):
                self.detects[k] += 1
            return hook
        o.uc.hook_add(UC_HOOK_CODE, counter(0), begin=DETECT_STATIC, end=DETECT_STATIC)
        o.uc.hook_add(UC_HOOK_CODE, counter(1), begin=CHECK_EXTENTS, end=CHECK_EXTENTS)
        o.stub_function(MAP_ADD, self.map_add, 4)
        o.stub_function(MAP_UPDATE, lambda o: self.log.append((14, o.arg(0), o.arg(1))), 8)

        o.stub_function(MAP_REMOVE, lambda o: self.log.append((19, o.arg(0))), 4)
        o.stub_function(MARK_SEEN, lambda o: self.log.append(
            (18,) + struct.unpack('<3I', o.read(o.arg(0), 12)) + struct.unpack('<3I', o.read(o.arg(1), 12)) +
            (o.arg(2), o.arg(3), o.arg(4) & 0xff)), 20)
        # The interface's four strike buttons (+0x40 each: the first logs, as the port's one refresh), the scenario's
        # sight range.
        panel = o.alloc(0x800)
        o.write(panel, bytes(0x800))
        o.u32(o.r32(THE_INTERFACE) + 0x9c, panel)
        for k in range(4):
            button, vt = o.alloc(0x10), o.alloc(0x50)
            o.u32(button, vt)
            o.stub_import(vt + 0x40, (lambda o: self.log.append((6,))) if k == 0 else (lambda o: 0), 0)
            o.u32(panel + 0x74c + 4 * k, button)
        self.mplayer = o.alloc(netchunks.MPLAYER_SIZE)  # (a MultiPlayer: the hits the objects send are in its chunk list)
        o.write(self.mplayer, bytes(netchunks.MPLAYER_SIZE))
        self.scenario = o.alloc(0x300)
        o.write(self.scenario, bytes(0x300))
        o.u32(SCENARIO, self.scenario)
        o.write(UNIT_X, struct.pack('<12f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0))
        o.u32(SOUND_SYSTEM, 0)
        o.u32(LAND, 0)
        self.map_rows = self.map_cols = 0
        self.on_block_lists = set()
        self.block_lists = []     # (block, its objects), for a strike brought to them
        self.blasts = [-1]        # what an explosion may be: -1 (none), then the strike and drone packets too
        self.gone = set()         # the objects deleted
        self.dead = {}            # each deleted object's port address (BadGuy may name it after)
        self.placed = []          # the objects the object map placed (their position paired after the call)

    def map_add(self, o):
        """GameObjectMap's addObject: logged, and the object placed (its tile from its position, as the probe's)."""
        a = o.arg(0)
        self.log.append((13, a))
        pos = o.r32(a + 0x3c)
        if not pos:
            pos = o.alloc(0x20)
            o.write(pos, bytes(0x20))
            o.u32(a + 0x3c, pos)
            self.placed.append((a, pos))
        x, y = struct.unpack('<ff', o.read(a + 0x18, 8))
        half, mpv = struct.unpack('<f', o.read(MMS_DIV_TWO, 4))[0], struct.unpack('<f', o.read(METERS_PER_VERTEX, 4))[0]
        o.write(pos + 4, struct.pack('<ii', math.floor((half - y) / mpv), math.floor((x + half) / mpv)))

    # Pointers: each original address beside the port's.
    def pair(self, orig, port):
        self.o2p[orig], self.p2o[port] = port, orig

    def to_orig(self, port, what):
        if port not in self.p2o:
            raise Fail(f'{what}: the port names {port:#x}, nothing of the test\'s')
        return self.p2o[port]

    # The sides (sides.py): the two teams (each room for every sensor) and the commanders in systemHeap, made once
    # the heaps are set; the sensor manager in objectCache once startObjects has made it.
    def make_sides(self):
        self.inner = new_team(self, 0, 1, MAX_SENSORS)
        self.clan = new_team(self, 1, -1, MAX_SENSORS)
        set_teams(self, [self.inner, self.clan], self.clan, self.inner, 0, self.inner)
        self.commanders = [new_commander(self, f'commander {c}')[0] for c in range(MAX_COMMANDERS)]
        set_commanders(self, self.commanders, 0)

    def compare_sides(self, what):
        for team, name in ((self.inner, 'the Inner Sphere'), (self.clan, 'the Clans')):
            compare_team_bytes(self, team, f'{what}: {name}')
        for c, a in enumerate(self.commanders):
            compare_commander(self, a, f'{what}: commander {c}', groups=False)
        if self.sensors:
            self.sensors.compare_fields(what)
            for s in self.sensors.sensors:
                owner = self.o.r32(s + 4)
                if owner in self.kind and owner not in self.gone:  # (a dead owner's port block is gone with it)
                    self.sensors.compare(s, what)

    def heap_memory(self, what, oh, ph, masks=()):
        """As the base's, less the sides' blocks: the commanders and their groups and the teams' tables' slack in
        systemHeap."""
        if oh == self.sys_orig:
            masks = list(masks) + [m for a in self.commanders for m in commander_blocks(self, a)] + \
                [m for team in (self.inner, self.clan) if team for m in table_slack(self, team)]
        super().heap_memory(what, oh, ph, masks)

    # The logs.
    def check_chunks(self, what):
        orig, port = netchunks.original_words(self.o, self.mplayer), netchunks.port_words(self.probe)
        if orig != port:
            raise Fail(f'{what}: the hit chunks sent: original {orig}, port {port}')

    def compare_logs(self, what):
        buf = (U64 * 4096)()
        n = self.probe.probe_art_log(buf, 4096)
        if n > 4096:
            raise Fail(f'{what}: the port logged {n} words (test bug)')
        port, k = [], 0
        while k < n:
            size = buf[k]
            words = list(buf[k + 1:k + 1 + size])
            for at in LOG_POINTERS.get(words[0], ()):
                if words[at] not in self.p2o:
                    raise Fail(f'{what}: logged call {words[0]}: the port names {words[at]:#x}, nothing of the '
                               f'test\'s (original\'s calls: {self.log})')
                words[at] = self.p2o[words[at]]
            port.append(tuple(w & 0xffffffff for w in words))
            k += 1 + size
        orig, self.log = self.log, []
        self.check_chunks(what)
        if orig != port:
            for i, (a, c) in enumerate(zip(orig, port)):
                if a != c:
                    raise Fail(f'{what}: call {i} of {len(orig)}/{len(port)}: original {a}, port {c} (all: original {orig}, port {port})')
            raise Fail(f'{what}: the calls: original {len(orig)} {orig[-3:]}, port {len(port)} {port[-3:]}')
        if self.contacts:
            self.contacts.compare(what)
        return len(orig)

    # The objects.
    def add_object(self, addr, port, what):
        kind = self.probe.probe_art_kind(port)
        if kind not in (ART, DRONE):
            raise Fail(f'{what}: the port made no strike or drone ({kind})')
        self.pair(addr, port)
        self.kind[addr] = kind
        self.pair_positions()
        return kind

    def pair_positions(self):
        for a, pos in self.placed:
            if a in self.o2p:
                self.pair(pos, self.port_image(a)[1][1])
        self.placed = [(a, pos) for a, pos in self.placed if a not in self.o2p]

    def port_image(self, addr):
        img, ptrs = ctypes.create_string_buffer(0xd8), (U64 * 10)()
        self.probe.probe_art_get(self.o2p[addr], img, ptrs)
        return img.raw, list(ptrs)

    def compare_object(self, addr, what, unset=()):
        kind = self.kind[addr]
        size = SIZES[kind]
        orig = self.o.read(addr, size)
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
                elif k not in (8, 9):
                    c = self.to_orig(c, f'{what}: +{off:#x}')
                if a != c:
                    raise Fail(f'{what}: +{off:#x} (a pointer): original {a:#x}, port {c:#x}')
                continue
            c = struct.unpack_from('<I', img, off)[0]
            if off in floats and off not in unset:
                if not close(fl(a), fl(c)):
                    raise Fail(f'{what}: +{off:#x}: original {fl(a)!r}, port {fl(c)!r}')
                continue
            for b in range(4):
                if off + b not in PADDING[kind] + unset and orig[off + b] != img[off + b]:
                    raise Fail(f'{what}: +{off + b:#x}: original {orig[off:off + 4].hex()}, port '
                               f'{img[off:off + 4].hex()}')

    def set_object(self, addr, image):
        """Fields from `image` (the original's layout) on both sides; the pointers left as they are."""
        kind = self.kind[addr]
        size = SIZES[kind]
        orig = bytearray(self.o.read(addr, size))
        pointers = {**POINTERS, **CLASS_POINTERS[kind]}
        for off in range(4, size, 4):
            if off not in pointers:
                orig[off:off + 4] = image[off:off + 4]
        if kind == DRONE:  # (a camera drone's chunk holds its id less 0x802c8 in a byte: an id that packs)
            orig[0xc:0x10] = struct.pack('<i', 0x802c8 + (addr >> 4) % 256)
        self.o.write(addr, orig)
        self.probe.probe_art_set(self.o2p[addr], bytes(orig) + bytes(0xd8 - size))

    # The world.
    def world(self, rng, mp=None):
        o, p = self.o, self.probe
        f = [f32(rng.choice((0.0, 0.05, 0.1, rng.uniform(0, 0.5), rng.uniform(0, 3)))),
             f32(rng.uniform(0, 3000)), 2.0, 0.5, MPV, VERTICES * MPV, f32(rng.uniform(0, 100)),
             f32(rng.uniform(0, 300)), f32(rng.uniform(0, 600)), f32(1.0 / VBS), f32(1.0 / MPV), f32(MPV / 3),
             VERTICES / 2.0, HALF]
        mp = rng.random() < 0.25 if mp is None else mp
        server = rng.random() < 0.5
        home = rng.choice((-1, 0, 1, 2, 5))
        i = [rng.randrange(0, 10000), BLOCKS, rng.choice(self.blasts), rng.choice((0, 1, 7, 999)), int(mp),
             int(server), home, rng.choice((-1, 0, 1, 2)), rng.choice((-1, 0, 1, 2)), rng.randrange(0, 1 << 31), VBS,
             VERTICES // 2]
        p.probe_art_world((F * 14)(*f), (I32 * 12)(*i))
        w = o.write
        w(FRAME_LENGTH, struct.pack('<f', f[0]))
        w(SCENARIO_TIME, struct.pack('<f', f[1]))
        w(WUPM, struct.pack('<f', f[2]))
        w(MPWU, struct.pack('<f', f[3]))
        w(METERS_PER_VERTEX, struct.pack('<f', f[4]))
        w(METERS_MAP_SIDE, struct.pack('<f', f[5]))
        w(MINE_DAMAGE, struct.pack('<f', f[6]))
        w(MINE_RANGE, struct.pack('<f', f[7]))
        w(self.scenario + 0x278, struct.pack('<f', f[8]))
        w(ONE_OVER_VBS, struct.pack('<f', f[9]))
        w(ONE_OVER_MPV, struct.pack('<f', f[10]))
        w(MPV_DIV_CELL, struct.pack('<f', f[11]))
        w(METERS_PER_CELL, struct.pack('<f', f[11]))
        w(VMS_DIV_TWO, struct.pack('<f', f[12]))
        w(MMS_DIV_TWO, struct.pack('<f', f[13]))
        w(TILE_COL_TO_WORLD, struct.pack(f'<{MAX_MAP_TILES}f', *(k * f[4] - f[13] for k in range(MAX_MAP_TILES))))
        w(TILE_ROW_TO_WORLD, struct.pack(f'<{MAX_MAP_TILES}f', *(f[13] - k * f[4] for k in range(MAX_MAP_TILES))))
        o.u32(TURN, i[0])
        o.u32(BLOCKS_MAP_SIDE, i[1])
        o.u32(MINE_EXPLOSION, i[2])
        o.u32(NUM_DRONES, i[3])
        o.u32(MPLAYER, self.mplayer if mp else 0)
        o.u32(self.mplayer + 0x2e8, int(server))
        o.u32(self.mplayer + netchunks.CHUNK_COUNT, 0)
        self.probe.probe_nc_player(int(mp))
        set_commanders(self, self.commanders, self.commanders[home] if home >= 0 else 0)
        set_alignment(self, self.clan, i[7])
        set_alignment(self, self.inner, i[8])
        o.u32(RAND_SEED, i[9])
        o.u32(VERTICES_BLOCK_SIDE, i[10])
        o.u32(VERTICES_MAP_SIDE, i[11])
        o.u32(SOUND_SYSTEM, 0)
        o.u32(LAND, 0)
        for a in self.commanders:
            strikes = [rng.choice((0, 0, 1, 2, 5)) for _ in range(4)]
            set_commander(self, a, rng.choice((self.inner, self.clan)), strikes)
        return mp

    def new_map(self, rng):
        """GameMap: VERTICES cells a side, some mined (word1 bits 11-14, as handleStaticCollision reads them)."""
        o = self.o
        rows = cols = VERTICES
        words = []
        for _ in range(rows * cols):
            w = rng.getrandbits(32) & ~0x7800 if rng.random() < 0.3 else 0
            if rng.random() < 0.15:
                w |= rng.choice((0x1000, 0x0800, 0x1800, 0x2000, 0x4000, 0x6000, 0x5000))
            words.append(w)
        self.cells = o.alloc(8 * rows * cols)
        o.write(self.cells, b''.join(struct.pack('<II', 0, w) for w in words))
        gm = o.alloc(0x980)
        o.write(gm, bytes(0x980))
        o.write(gm, struct.pack('<Iii', self.cells, rows, cols))
        o.u32(GAME_MAP, gm)
        self.probe.probe_art_map(rows, cols, (U32 * (rows * cols))(*words))
        self.map_rows, self.map_cols = rows, cols

    def compare_world(self, what):
        o, p = self.o, self.probe
        self.check(f'{what}: the random seed', o.r32(RAND_SEED), p.probe_art_seed())
        self.check(f'{what}: NumCameraDrones', s32(o.r32(NUM_DRONES)), p.probe_art_drones())
        bad, port_bad = o.r32(BAD_GUY), p.probe_art_bad_guy() or 0
        if self.dead.get(bad) != port_bad:  # (a deleted object's: both name the dead pair)
            self.check(f'{what}: BadGuy', hex(bad), hex(self.to_orig(port_bad, f'{what}: BadGuy')))
        self.check(f'{what}: NextIdNumber', o.r32(NEXT_ID), p.probe_art_next_id())
        if self.map_rows:
            n = self.map_rows * self.map_cols
            got = (U32 * n)()
            p.probe_art_map_get(got)
            orig = struct.unpack(f'<{2 * n}I', o.read(self.cells, 8 * n))[1::2]
            if list(orig) != list(got):
                k = next(k for k in range(n) if orig[k] != got[k])
                raise Fail(f'{what}: cell {k}: original {orig[k]:#x}, port {got[k]:#x}')
        self.compare_sides(what)
        out = (U64 * 2)()
        p.probe_art_first_list(out)
        first = o.r32(o.r32(OBJECT_LIST))
        self.check(f'{what}: objectList\'s first list', (hex(o.r32(first + 0xc)), hex(o.r32(first + 0x10))),
                   (hex(self.to_orig(out[0], what)), hex(self.to_orig(out[1], what))))

    # The heaps, less the original's objects (and their appearances: the port's beside their blocks).
    def compare_heaps(self, what, alive):
        drones = [a for a in alive if self.kind[a] == DRONE and self.o.r32(a + 0xc0)]
        self.users_made += [(0, 0, 0, self.o.r32(a + 0xc0), 0) for a in drones]
        try:
            self.compare_type_heaps_less(what, alive)
        finally:
            del self.users_made[len(self.users_made) - len(drones):]

    def compare_type_heaps_less(self, what, alive):
        p = self.probe
        self.compare_all_heaps(what)
        th, oh = self.o.r32(TYPE_CACHE), self.o.r32(OBJECT_CACHE)
        self.compare_user_heap(f'{what}: the types\' heap', th, p.probe_otm_type_heap())
        self.heap_memory(f'{what}: the types\' heap', th, p.probe_otm_type_heap(),
                         self.taken(th, self.object_blocks()) + self.free_blocks(th))
        self.compare_user_heap(f'{what}: the objects\' heap', oh, p.probe_otm_object_heap())
        managers = [self.contacts.orig] if self.contacts else []  # (its fields compared apart)
        sensors = self.sensors.blocks() if self.sensors else []  # (compared apart)
        self.heap_memory(f'{what}: the objects\' heap', oh, p.probe_otm_object_heap(),
                         self.taken(oh, list(alive) + managers) + sensors + self.free_blocks(oh))

    # Calls on both sides.
    def create(self, ident, what):
        o, p = self.o, self.probe
        try:
            a = self.call(CREATE_OBJECT, args=(ident & 0xffffffff,))
        except GameEnded:
            a = None
        c = p.probe_art_create(ident) or 0
        if a is None:
            self.compare_fatals(what, first=True)
            raise Fail(f'{what}: Fatal on both sides')
        self.compare_fatals(what)
        self.check(f'{what}: the object\'s block', hex(a), hex(p.probe_art_block(c) if c else 0))
        if a:
            kind = self.add_object(a, c, what)
            self.compare_object(a, what, UNSET[kind])
            self.set_object(a, self.o.read(a, SIZES[kind]))
        self.compare_logs(what)
        self.check(f'{what}: NextIdNumber', o.r32(NEXT_ID), p.probe_art_next_id())
        return a

    def listed(self):
        """The objects on a list (objectList's first, the blocks'): never deleted (the lists would name them)."""
        o, out = self.o, set(self.on_block_lists)
        at = o.r32(o.r32(o.r32(OBJECT_LIST)) + 0xc)
        while at and at not in out:
            out.add(at)
            at = o.r32(at + 0x10)
        return out

    def port_type(self, addr):
        return self.port_image(addr)[1][0]

    def set_explosions(self, rng, alive):
        """Each live object's type's explosion (its +0x14), drawn from self.blasts, and now and then its extent
        radius (+0x20: how near the collision system's pairs must be), on both sides."""
        done = set()
        for a in alive:
            typ = self.o.r32(a + 0x14)
            if not typ or typ in done:
                continue
            done.add(typ)
            made = rng.choice(self.blasts)
            radius = struct.unpack('<f', self.o.read(typ + 0x20, 4))[0]
            if rng.random() < 0.2:
                radius = f32(rng.choice((0.0, -1.0, rng.uniform(0, 20), rng.uniform(20, 400))))
            self.o.u32(typ + 0x14, made & 0xffffffff)
            self.o.write(typ + 0x20, struct.pack('<f', radius))
            self.probe.probe_art_set_explosion(self.port_type(a), made, radius)

    def new_listed(self, what, alive, counts):
        """What a call put on objectList's first list (a strike called in, a drone launched, explosions), in order on
        both sides: each paired, compared (less the fields createInstance leaves) and taken as the original's."""
        o = self.o
        orig, at = [], o.r32(o.r32(o.r32(OBJECT_LIST)) + 0xc)
        while at:
            orig.append(at)
            at = o.r32(at + 0x10)
        port = (U64 * 4096)()
        n = self.probe.probe_art_first_list_all(port, 4096)
        if n != len(orig):
            raise Fail(f'{what}: the first list: original {len(orig)} objects, port {n}')
        made = []
        for a, c in zip(orig, port):
            if a in self.kind:
                if self.o2p[a] != c:
                    raise Fail(f'{what}: the first list: original {a:#x}, port {c:#x} (paired with {self.o2p[a]:#x})')
                continue
            self.add_object(a, c, f'{what}: new on the first list')
            alive.append(a)
            made.append(a)
            counts['listed new'] = counts.get('listed new', 0) + 1
        for a in made:  # (paired first: each names the next)
            kind = self.kind[a]
            self.compare_object(a, f'{what}: {a:#x} new on the first list', UNSET[kind])
            # An explosion's radius goes to its type (GameObject::setExtentRadius), before set_explosions resets it.
            self.check(f'{what}: {a:#x}\'s type\'s extent radius', o.read(o.r32(a + 0x14) + 0x20, 4),
                       struct.pack('<f', self.probe.probe_art_type_radius(self.port_type(a))))
            self.set_object(a, o.read(a, SIZES[kind]))
        return made

    def delete(self, addr):
        self.call(DELETING_DTOR[self.kind[addr]], ecx=addr, args=(1,))
        self.probe.probe_art_delete(self.o2p[addr])
        # Its block may be given again: its pairing goes (BadGuy may still name it: kept apart).
        del self.kind[addr]
        self.gone.add(addr)
        self.dead[addr] = self.o2p[addr]


NAN = float('nan')  # (the timers' x87 senses: update's NaN branches, MC1-372)
SHIFTED = len(sys.argv) > 2 and sys.argv[2] == 'shifted'
NAN_RNG = random.Random(372)  # (its own draws: the rounds' sequence kept)


def random_image(rng, kind, base):
    """An object's fields at random (the original's layout), as play leaves them, its pointers aside."""
    img = bytearray(base)
    pos = (f32(rng.uniform(-HALF * 1.05, HALF * 1.05)), f32(rng.uniform(-HALF * 1.05, HALF * 1.05)),
           f32(rng.uniform(0, 50)))
    if rng.random() < 0.3:  # on a vertex, or a block's edge
        pos = (f32(MPV * rng.randrange(-VERTICES // 2, VERTICES // 2)), f32(MPV * rng.randrange(-VERTICES // 2,
                                                                                               VERTICES // 2)), 0.0)
    nan_rng = rng if SHIFTED else NAN_RNG  # ("shifted": the NaN draws in the rounds' sequence, which MC1-392 crashed on)
    if kind == DRONE and nan_rng.random() < 0.05:  # (the drone's x87 senses on a NaN position, MC1-372)
        nan_at = nan_rng.randrange(2)
        pos = tuple(NAN if k == nan_at else v for k, v in enumerate(pos))
    struct.pack_into('<3f', img, 0x18, *pos)
    struct.pack_into('<i', img, 0x24, rng.choice((0, 1)))
    struct.pack_into('<iii', img, 0x28, rng.choice((0, 1)), rng.choice((0, 1)), rng.choice((0, 0, 0, 1, 2)))
    struct.pack_into('<i', img, 0x34, rng.choice((-1, 0, 1, 2)))
    if kind == ART:
        struct.pack_into('<iIfi', img, 0x84, rng.choice((0, 0, 1)), rng.randrange(0, 40), f32(rng.uniform(0, 6)),
                         rng.randrange(0, 60))
        struct.pack_into('<ff', img, 0xa4, *(f32(v) for v in (rng.choice((-1.0, rng.uniform(-12, 40), 0.5, 4.5, NAN)),
                                                              rng.uniform(-12, 40))))
        struct.pack_into('<ff', img, 0xac, f32(rng.uniform(0, 600)), f32(rng.choice((0.0, rng.uniform(-2, 60), NAN))))
        struct.pack_into('<fii', img, 0xb8, f32(rng.uniform(0, 3000)), rng.choice((0, 0, 1)), rng.choice((0, 1)))
        struct.pack_into('<ii', img, 0xcc, rng.choice((0, 1)), rng.choice((0, 0, 1)))
    else:
        struct.pack_into('<bb', img, 0x84, rng.choice((-1, 0, 1, 2, 3)), rng.randrange(1, 12))
        struct.pack_into('<iifi', img, 0x88, rng.randrange(-2, VERTICES + 2), rng.randrange(-2, VERTICES + 2),
                         f32(rng.uniform(0, 200)), rng.choice((0, 1, 5, 40, 120)))
    return bytes(img)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    start = time.time()
    rng = random.Random(6301)
    t = Artillery()
    o, p = t.o, t.probe
    p.probe_set_heaps(None, None)
    kinds = packet_kinds(p)
    p.probe_set_heaps(t.sys_port, None)
    arts = sorted(i for i in kinds if kinds[i] == 0xc)
    drones = sorted(i for i in kinds if kinds[i] == 0x13)
    counts = {}
    try:
        if t.init_manager(SHAPE_HEAP, DATA_HEAP) != 0 or t.init_list(LIST_HEAP) != 0:
            raise Fail('the sprite manager or the appearance list failed on both sides')
        p.probe_art_hooks()
        t.make_sides()
        t.world(rng, mp=False)
        # startObjects with nothing made yet: the type manager, objectList and the watchers.
        for a in (OBJECT_TYPE_MANAGER, OBJECT_LIST, WATCHERS):
            o.u32(a, 0)
        p.probe_art_unstart()
        a = s32(t.call(START_OBJECTS, args=(t.cstr('object2'), TYPE_HEAP, OBJECT_HEAP, MAX_WATCHERS)))
        t.check('startObjects', a, p.probe_art_start(b'object2', TYPE_HEAP, OBJECT_HEAP, MAX_WATCHERS))
        if a != 0:
            raise Fail(f'startObjects failed on both sides ({a:#x})')
        t.otm = o.r32(OBJECT_TYPE_MANAGER)
        t.contacts = Contacts(t, CONTACTS, owner_of=lambda a: t.o2p.get(a))
        t.sensors = Sensors(t)
        for i in range(CONTACTS):
            t.pair(*t.contacts.record(i))
        out = (U64 * 2)()
        p.probe_art_first_list(out)
        first = o.r32(o.r32(OBJECT_LIST))
        t.compare_logs('startObjects')
        t.compare_heaps('startObjects', [])
        # createObject: every artillery and drone packet twice (its type loaded, then found), and -1.
        made = []
        for ident in arts + drones + arts + drones + [-1]:
            o.u32(NEXT_ID, rng.randrange(0, 1 << 20))
            p.probe_art_set_next_id(o.r32(NEXT_ID))
            t.world(rng, mp=False)
            a = t.create(ident, f'createObject({ident})')
            if a:
                made.append(a)
                counts['created'] = counts.get('created', 0) + 1
        t.compare_heaps('after createObject', made)
        t.ot_compare_all('after createObject', {})
        if not any(t.kind[a] == ART for a in made) or not any(t.kind[a] == DRONE for a in made):
            raise Fail('createObject made no strike or no drone')

        # The random calls.
        t.new_map(rng)
        alive = list(made)
        # Two turret and gate types, for handleCollision's buildings.
        buildings = []
        for kind in (0x15, 0x16):
            ident = min(i for i in kinds if kinds[i] == kind)
            got = t.ot_load(ident, 1)
            if got:
                buildings.append(got)
        # Block lists for handleStaticCollision: a few blocks', each with an object or two made for it (not on the
        # first list).
        for k in range(6):
            block = rng.randrange(0, BLOCKS * BLOCKS)
            name = f'{rng.choice("TR")}Blk{block}'
            node = o.alloc(0x18)
            t.call(QUEUE_NODE_CTOR, ecx=node, args=(t.cstr(name),))
            t.call(QUEUE_ADD_LIST, ecx=o.r32(OBJECT_LIST), args=(node,))
            pn = p.probe_art_block_list(name.encode())
            listed = []
            t.block_lists.append((block, listed))
            for _ in range(rng.randrange(1, 3)):
                a = t.create(rng.choice(arts + drones * len(arts)), f'block list {name}\'s object')  # (half drones:
                # a strike takes no damage, a drone does)
                if a:
                    t.call(QUEUE_ADD_NODE, ecx=node, args=(a,))
                    p.probe_art_list_add(pn, t.o2p[a])
                    t.on_block_lists.add(a)
                    listed.append(a)
                    alive.append(a)
            t.compare_logs(f'block list {name}')
        cameras = []
        for w, h in ((640, 480), (100, 80), (1, 1)):
            cam = o.alloc(0x100)
            o.write(cam, bytes(0x100))
            o.write(cam + 0x14, struct.pack('<ff', w, h))
            cameras.append((cam, p.probe_art_camera(w, h)))
        args, res = (U64 * 8)(), (U64 * 3)()
        # From here an explosion may be a strike or a drone (none, most of the time: each makes more).
        t.blasts = [-1] * (len(arts) + len(drones)) * 3 + arts + drones
        for r in range(rounds):
            mp = t.world(rng)
            t.set_explosions(rng, alive)
            what = f'round {r}'
            roll = rng.random()
            if roll < 0.04:
                # CallArtillery: a commander's strike, its type and time.
                c, kind = rng.randrange(0, MAX_COMMANDERS), rng.choice((0, 1, 2, 3, 4, 5, 6, 7, 0, 1, 2))
                x, y, z = (f32(rng.uniform(-HALF, HALF)) for _ in range(3))
                when, last = rng.choice((-1, 0, 2, 3, 10, rng.randrange(-5, 100))), rng.choice((0, 1))
                t.call(CALL_ARTILLERY, args=(c, kind, bits(x), bits(y), bits(z), when & 0xffffffff, last))
                p.probe_art_call_artillery(c, kind, x, y, z, when, last)
                t.compare_fatals(f'{what}: CallArtillery')
                t.new_listed(f'{what}: CallArtillery({c}, {kind}, {when})', alive, counts)
                t.compare_logs(f'{what}: CallArtillery({c}, {kind}, {when})')
                t.compare_world(f'{what}: CallArtillery')
                counts['CallArtillery'] = counts.get('CallArtillery', 0) + 1
                continue
            if roll < 0.06:
                # ArtilleryChunk: build, pack, then unpack a word and equalTo both.
                c, kind, secs = rng.randrange(-8, 8), rng.randrange(-8, 8), rng.randrange(-70, 70)
                x, y, z = (f32(rng.uniform(-HALF * 1.1, HALF * 1.1)) for _ in range(3))
                data = rng.getrandbits(32)
                k1, k2, k3 = o.alloc(0x14), o.alloc(0x14), o.alloc(0x14)
                for k in (k1, k2, k3):
                    o.write(k, bytes(0x14))
                t.call(CHUNK_BUILD, ecx=k1, args=(c & 0xffffffff, kind & 0xffffffff, bits(x), bits(y), bits(z),
                                                  secs & 0xffffffff))
                built = struct.unpack('<bxxxiibxxx', o.read(k1, 0x10))
                t.call(CHUNK_PACK, ecx=k1)
                packed = s32(o.r32(k1 + 0x10))
                o.u32(k2 + 0x10, data)
                t.call(CHUNK_UNPACK, ecx=k2)
                unpacked = struct.unpack('<bbxxiib', o.read(k2, 0xd))
                o.write(k3, o.read(k1, 0x14))
                eq = [s32(t.call(CHUNK_EQUAL, ecx=k1, args=(k2,))), s32(t.call(CHUNK_EQUAL, ecx=k1, args=(k3,)))]
                orig = [built[0], struct.unpack('<b', o.read(k1 + 1, 1))[0], built[1], built[2], built[3], packed,
                        unpacked[0], unpacked[1], unpacked[2], unpacked[3], unpacked[4]] + eq
                got = (I32 * 13)()
                p.probe_art_chunk(c, kind, x, y, z, secs, data, got)
                t.check(f'{what}: ArtilleryChunk({c}, {kind}, {x}, {y}, {secs}, {data:#x})', orig, list(got))
                counts['ArtilleryChunk'] = counts.get('ArtilleryChunk', 0) + 1
                continue
            if roll < 0.10 or len(alive) < 4:
                ident = rng.choice(arts + drones)
                a = t.create(ident, f'{what}: createObject({ident})')
                if a:
                    alive.append(a)
                continue
            if roll < 0.12 and len(alive) > 12:
                # One deleted (its destroy, then its block given back).
                a = rng.choice([a for a in alive if a not in t.listed()])
                t.delete(a)
                alive.remove(a)
                t.compare_logs(f'{what}: delete')
                counts['delete'] = counts.get('delete', 0) + 1
                continue
            addr = rng.choice(alive)
            kind = t.kind[addr]
            port = t.o2p[addr]
            if rng.random() < 0.5:
                img = bytearray(random_image(rng, kind, o.read(addr, SIZES[kind])))
                if kind == ART:  # a frame of its shape (update keeps it under the type's FrameCount)
                    frames = o.r32(o.r32(addr + 0x14) + 0x34)
                    struct.pack_into('<I', img, 0x88, struct.unpack_from('<I', img, 0x88)[0] % max(frames, 1))
                    if not o.r32(addr + 0xb4):  # a sensor's watch only with a sensor (play's: docs/fixes.md)
                        struct.pack_into('<i', img, 0xc0, 0)
                        # A sensor type's strike makes its sensor at its first update: not created past it.
                        if o.r32(o.r32(addr + 0x14) + 0x60):
                            struct.pack_into('<i', img, 0x84, 1)
                    else:  # (made once: a second setJustCreated would take a second sensor over the first)
                        struct.pack_into('<i', img, 0x84, 0)
                t.set_object(addr, img)
            if kind == DRONE and (rng.random() < 0.5 or not o.r32(addr + 0x3c)):
                pos = o.r32(addr + 0x3c)
                if not pos:
                    pos = o.alloc(0x20)
                    o.write(pos, bytes(0x20))
                    o.u32(addr + 0x3c, pos)
                row, col = rng.randrange(-2, VERTICES + 2), rng.randrange(-2, VERTICES + 2)
                o.write(pos + 4, struct.pack('<ii', row, col))
                p.probe_art_set_obj_position(port, row, col)
                port_pos = (U64 * 10)()
                p.probe_art_get(port, ctypes.create_string_buffer(0xd8), port_pos)
                t.pair(pos, port_pos[1])
            fns = list(FUNCTIONS[kind]) + ([11] if kind == ART else [12]) + [14]
            fns = [f for f in fns if f != 13] + [0, 0, 0, 0]
            if kind == ART:
                fns += [2, 2, 11, 11]
                if not o.r32(addr + 0xb4):  # setSensorData with no sensor: the original's crash (docs/fixes.md)
                    fns = [f for f in fns if f != 6]
                    # In play a strike ends soon after its impact; here the listed ones live on, keeping their
                    # sensors. Near the manager's 65 none takes a new one (the original Fatals with none left, and
                    # writes through 0 freeing one then): no update or setJustCreated for one still to make it.
                    if o.r32(addr + 0x84) and t.sensors.fields()[0][0] < 6:
                        fns = [f for f in fns if f not in (0, 5)]
            elif not o.r32(addr + 0xc0):  # a hit with no appearance (init() or destroy took it): the original's crash
                fns = [f for f in fns if f != 9]
            fn = rng.choice(fns)
            words, orig_args = [0] * 8, ()
            if kind == ART and fn == 2:
                # A block-list drone with no appearance kept out of reach: its hit is the original's crash (fn 9's).
                for b in t.on_block_lists:
                    if t.kind.get(b) == DRONE and not o.r32(b + 0xc0):
                        img = bytearray(o.read(b, SIZES[DRONE]))
                        struct.pack_into('<3f', img, 0x18, 1e9, 1e9, 0.0)
                        t.set_object(b, img)
            if kind == ART and fn == 2 and t.block_lists and rng.random() < 0.5:
                # Landed by a block's list, its objects brought near (the collision system's pairs in reach).
                block, near = rng.choice(t.block_lists)
                x = ((block % BLOCKS) * VBS + rng.uniform(0, VBS)) * MPV - HALF
                y = HALF - ((block // BLOCKS) * VBS + rng.uniform(0, VBS)) * MPV
                img = bytearray(o.read(addr, SIZES[ART]))
                struct.pack_into('<3fi', img, 0x18, f32(x), f32(y), f32(rng.uniform(0, 50)), 1)
                struct.pack_into('<i', img, 0xbc, rng.choice((0, 1, 1)))
                t.set_object(addr, img)
                for b in near:
                    if b in t.kind and (t.kind[b] != DRONE or o.r32(b + 0xc0)) and rng.random() < 0.7:
                        img = bytearray(o.read(b, SIZES[t.kind[b]]))
                        struct.pack_into('<3f', img, 0x18, *(f32(v + rng.uniform(-30, 30)) for v in (x, y, 0)))
                        t.set_object(b, img)
            if fn == 1:
                ev = o.alloc(0x50)
                o.write(ev, bytes(0x50))
                typ, value = rng.choice((0, 0, 0, 2)), rng.choice((0x1c, 0x1d, 0x1e, 0x1f, 0x1b, 0x20, 0))
                o.write(ev, struct.pack('<iiii', typ, 0, 0, value))
                pev = ctypes.create_string_buffer(0x80)
                struct.pack_into('<iiii', pev, 0, typ, 0, 0, value)
                t.keep = getattr(t, 'keep', []) + [pev]
                words[0], orig_args = ctypes.addressof(pev), (ev,)
            elif fn == 6:
                team = rng.choice((0, t.clan, t.inner))
                tm, rg = (f32(rng.choice((-1.0, 0.0, rng.uniform(0, 60)))) for _ in range(2))
                words[:3] = [t.o2p[team], bits(tm), bits(rg)]
                orig_args = (team, bits(tm), bits(rg))
            elif fn == 7:
                cam = rng.choice(cameras)
                words[0], orig_args = cam[1], (cam[0],)
            elif fn == 9:
                attacker = rng.choice([0] + alive)
                dmg = f32(rng.choice((0.0, -1.0, rng.uniform(0, 30), rng.uniform(0, 200))))
                hit, angle, chunk = rng.randrange(-1, 8), f32(rng.uniform(-180, 180)), int(mp and rng.random() < 0.5)
                if chunk:  # (a chunk's damage is in quarter points, 0 to 255: build asserts otherwise)
                    dmg = f32(max(0.0, min(255.0, round(dmg * 4) / 4)))
                shot = o.alloc(0x14)
                o.write(shot, struct.pack('<Iifif', attacker, 7, dmg, hit, angle))
                words[:6] = [t.o2p[attacker], 7, bits(dmg), hit & 0xffffffff, bits(angle), chunk]
                orig_args = (shot, chunk)
            elif fn == 10:
                frame = o.alloc(0x24)
                orig_args = (frame,)
            elif fn == 11:
                # (not a drone with no appearance: its hit is the original's crash, as fn 9's)
                collider = rng.choice([a for a in alive if t.kind[a] != DRONE or o.r32(a + 0xc0)])
                saved = None
                if rng.random() < 0.3:
                    # A mover's class on a drone or strike (its own vtable: hit location and facing are
                    # BigGameObject's), or a turret's or gate's type and class.
                    cls = rng.choice((2, 3, 4, 8, 0x1e, 0x1f) if buildings else (2, 3, 4, 8))
                    if cls in (0x1e, 0x1f) and collider == addr:
                        # (swapping the receiver itself makes a strike or drone of a turret's or gate's type, which
                        # the game never builds and whose handleCollision reads the Turret's fields past its 0xd8 or
                        # 0xc4 bytes: MC1-392; the original reads whatever lies there, the port a pointer of its own)
                        cls = rng.choice((2, 3, 4, 8))
                    saved = (collider, o.r32(collider + 4), o.r32(collider + 0x14), t.port_type(collider))
                    o.u32(collider + 4, cls)
                    if cls in (0x1e, 0x1f):
                        tb, tp = buildings[cls - 0x1e] if len(buildings) == 2 else buildings[0]
                        o.u32(collider + 0x14, tb)
                        p.probe_art_set_type(t.o2p[collider], tp)
                    img = bytearray(o.read(collider, SIZES[t.kind[collider]]))
                    t.set_object(collider, img)
                words[0] = t.o2p[collider]
                orig_args = (addr, collider)
            # Call both.
            a = None
            before = {b: o.read(b, SIZES[t.kind[b]]) for b in t.on_block_lists if b in t.kind} \
                if kind == ART and fn == 2 else {}
            if kind == DRONE and fn == 4 and o.r32(addr + 0xc0):
                # init() nulls the appearance: left in its heap on both sides (masked: the port's lives beside).
                t.users_made.append((0, 0, 0, o.r32(addr + 0xc0), 0))
            try:
                if fn == 11:
                    a = t.call(HANDLE_COLLISION, ecx=o.r32(addr + 0x14), args=orig_args)
                elif fn == 12:
                    a = t.call(HANDLE_DESTRUCTION, ecx=o.r32(addr + 0x14), args=(addr, 0))
                elif fn == 14:
                    a = t.call(BASE_HANDLE_DESTRUCTION, ecx=o.r32(addr + 0x14), args=(addr, 0))
                else:
                    a = t.call(FUNCTIONS[kind][fn], ecx=addr, args=orig_args)
            except GameEnded:
                pass
            p.probe_art_call(port, fn, (U64 * 8)(*words), res)
            name = f'{what}: {"strike" if kind == ART else "drone"} {addr:#x} fn {fn}'
            t.compare_fatals(name)
            if fn in (0, 1, 3, 7, 9, 11, 12, 14):
                t.check(f'{name}: the answer', s32(a), s32(res[0]))
            if fn == 10:
                got = struct.unpack('<9f', o.read(orig_args[0], 0x24))
                if not all(close(x, y) for x, y in zip((got[0], got[4], got[8]), (fl(res[0]), fl(res[1]),
                                                                                  fl(res[2])))):
                    raise Fail(f'{name}: getFrame: original {got}, port {[fl(w) for w in res]}')
            # What the call put on the first list: a drone the update launched, explosions.
            if t.new_listed(name, alive, counts):
                counts[f'new by fn {fn}'] = counts.get(f'new by fn {fn}', 0) + 1
            if fn == 11 and saved:
                collider, cls, typ, ptyp = saved
                o.u32(collider + 0x14, typ)
                p.probe_art_set_type(t.o2p[collider], ptyp)
                img = bytearray(o.read(collider, SIZES[t.kind[collider]]))
                struct.pack_into('<I', img, 4, cls)
                t.set_object(collider, img)
            t.compare_logs(name)
            t.compare_object(addr, name)
            if fn == 11:
                t.compare_object(orig_args[1], f'{name}: the collider')
            if kind == ART and fn == 2:  # the real detectStaticCollision: what it hit, on the blocks' lists
                for b in sorted(t.on_block_lists):
                    if b in t.kind:
                        t.compare_object(b, f'{name}: block-list object {b:#x}')
                        if b != addr and o.read(b, SIZES[t.kind[b]]) != before.get(b):
                            counts['block-list objects hit'] = counts.get('block-list objects hit', 0) + 1
            t.compare_world(name)
            counts[fn] = counts.get(fn, 0) + 1
            if r % 500 == 499:
                t.compare_heaps(f'after {what}', alive)
        t.compare_heaps('after the rounds', alive)
        # Every object deleted (destroy, then the block given back), the heaps again.
        for a in list(alive):
            if a in t.listed():
                continue
            t.delete(a)
            alive.remove(a)
        t.compare_logs('deleted')
        t.compare_heaps('after deleting', alive)
        # The hang (FIX (bug)): a block-list object with no type, the port's switch on: it steps on. Port only
        # (the original never returns). A strike at impact, its block's list a typeless object then a strike.
        strike = t.create(arts[0], 'the hang\'s strike')
        img = bytearray(o.read(strike, SIZES[ART]))
        struct.pack_into('<3fi', img, 0x18, 0.0, 0.0, 0.0, 1)
        t.set_object(strike, img)
        bv = o.alloc(8)
        t.call(GET_BLOCK_VERTEX, ecx=strike, args=(bv, bv + 4))
        block = s32(o.r32(bv))
        if block < 0:
            raise Fail(f'the hang: the strike on no block ({block}) (test bug)')
        pn = p.probe_art_block_list(f'TBlk{block}'.encode())
        typeless, after = p.probe_art_create(arts[0]), p.probe_art_create(arts[0])
        p.probe_art_set_type(typeless, None)
        p.probe_art_set_type(after, p.probe_art_counting_type(1e9))  # (in reach: its handleCollision logs 12)
        p.probe_art_list_add(pn, typeless)
        p.probe_art_list_add(pn, after)
        p.probe_art_log((U64 * 4096)(), 4096)
        p.probe_art_bug_fixes(1)
        p.probe_art_call(t.o2p[strike], 2, (U64 * 8)(), res)
        p.probe_art_bug_fixes(0)
        buf = (U64 * 4096)()
        n, k, hits = p.probe_art_log(buf, 4096), 0, []
        while k < n:
            if buf[k + 1] == 12:
                hits.append((buf[k + 2], buf[k + 3]))
            k += 1 + buf[k]
        t.check(f'the hang: block {block}\'s list checked past its typeless object',
                [(hex(after), hex(t.o2p[strike]))], [(hex(a), hex(b)) for a, b in hits])
        # A commander with no team (FIX (A)): port only (the original reads through it). Its strike is still called
        # in (a small one taken), past the team's alignment.
        c0 = t.o2p[t.commanders[0]]
        p.probe_tm_cmd_call(c0, 5, (U64 * 16)(0), (U64 * 4)())
        p.probe_tm_cmd_strikes(c0, (I32 * 4)(1, 1, 1, 1))
        p.probe_art_call_artillery(0, 0, 0.0, 0.0, 0.0, 10, 0)
        words, team = (U32 * 39)(), P()
        p.probe_tm_cmd_image(c0, words, ctypes.byref(team))
        t.check('a commander with no team: its strikes left', list(words[0x8c // 4:0x9c // 4]), [0, 1, 1, 1])
        p.probe_art_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        from unicorn.x86_const import UC_X86_REG_ESP
        esp = o.uc.reg_read(UC_X86_REG_ESP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), stack {[hex(o.r32(esp + 4 * k)) for k in range(10)]}, after {counts}')
    counts['detects'], counts['in reach'] = t.detects
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: startObjects and createObject of {len(arts)} artillery and {len(drones)} drone packets '
                 f'as the original; {rounds} rounds ({fns}); the hang stepped past with the bug-fix switch on; '
                 f'{time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
