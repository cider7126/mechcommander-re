"""The trains (docs/trains.md): train cars, their trains and the train manager, against the original x86 on
test_shots.py's world (test_effects.py's: Achilles, the smoke manager, the crater file; the mines' explosion).

    .venv/bin/python tests/differential/test_trains.py [rounds]

createObject for every TrainCar packet of OBJECT2.PAK (kind 0x14), twice; each car given a place on the object map
(a tile in the map, never a bridge's) and put on a train. The manager made on both sides (its operator new and
init), trains made by CreateTrain, cars added by AddCar.

Then `rounds` random rounds in a world drawn at random (test_effects.py's, and the trains' own: drawExtents, the
mission's sensor shapes or none, MineDamage, the multiplayer server, the home team's number and id, each car's
contact type for it): new trains and cars; the cars' functions with their fields drawn at random (update, render,
onScreen, kill, getFrame, setFrame, handleStaticCollision, handleWeaponHit, relativePosition, relFacingTo,
isRevealed, setPartId, derail, mineCheck, GetMaxAccel/Decel/Speed, the type's handleCollision and handleDestruction,
getAppearance); the trains' (AddCar, RemoveCar on its own train or another, RecalcInfo, Update, GetTotalTonnage,
destroy) and the manager's (CreateTrain, RemoveTrain, UpdateTrains); render passes (the draw list compared, the
extents' ellipses and the fires' sensor shapes with it). The cells under the cars are mined, flooded (0x2b) and
given the mined overlays (0x38, 0x3a) at random. After each: the answer, every car's bytes (its name by its text,
its train by its block), the manager's slots, every train reachable (its fields, its cars' places in order), the
map's cells, what was put on objectList's first list, the hooks' log (the network's hit and mine chunks), the contact
manager's fields and records (contacts.py: the real one on both sides, made after startObjects), the random seed; the heaps every 200 rounds. About every 40 trains the mission ends: TrainManager::destroy, every car
deleted, the heaps compared, a new manager.

Stood in for on the original's side: the network's chunks (logged), stopDigitalSample (counted), LoadStringA (test_cloadstring.py's). Train::operator new and
delete and the manager's free are watched, so that RemoveCar on a train freed (the port's FIX (A), docs/trains.md)
answers -1 there too. Never asked, the original's crashes (docs/fixes.md): a car with no train or no place on the
object map derailed, a bridge cell with no bridge on it, the manager full (64) when a car splits off, RemoveTrain at
a count of 0 or 64, RemoveCar(car, 1) from outside (the car keeps its freed train), a car with no TBlk list, the
contact type 2 with no mission. A split train's direction (its heap block's old bytes in the original, 0 in the
port) is settled as the port's.
"""
import ctypes
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UC_HOOK_CODE, UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP  # noqa: E402

import netchunks  # noqa: E402
import test_effects as fx  # noqa: E402
from contacts import Contacts  # noqa: E402
from fastfiles import s32  # noqa: E402
from objtypes import FATAL_PACKETS, OBJECT_CACHE  # noqa: E402
from original import exe_path, finish  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402
from test_cloadstring import LOADSTRINGA, table as string_table  # noqa: E402
from test_effects import (EXPL, LIGHT, OBJECT_LIST, QUEUE_ADD_LIST, QUEUE_ADD_NODE, QUEUE_NODE_CTOR, RAND_SEED,  # noqa: E402
                          I32, F, P, S, U32, U64, PU32, close, fl)
from test_shots import GAME_MAP, MINE_DAMAGE, MINE_EXPLOSION, MINE_RANGE, Shots  # noqa: E402

TRAIN = 7
fx.NAMES[TRAIN] = 'train car'
fx.SIZES[TRAIN] = 0xd4
fx.APPEARANCE_AT[TRAIN] = 0x88
fx.DELETING_DTOR[TRAIN] = 0x0069a310
PACKET_KIND = 0x14
NAN_RNG = random.Random(373)  # (NaN draws on their own: the rounds' sequence kept)
FUNCTIONS = {0: 0x0069ad10, 1: 0x0069af10, 2: 0x0069ac60, 4: 0x0069a300, 14: 0x0069a230, 15: 0x0069a290,
             30: 0x0069a830, 31: 0x0069b300, 32: 0x0069be10, 33: 0x0069bc50, 34: 0x0069ab70, 35: 0x0069ab50,
             36: 0x0069b3e0, 37: 0x0069baa0, 41: 0x0069a2f0}
MAX_ACCEL, MAX_DECEL, MAX_SPEED = 0x0069c310, 0x0069c320, 0x0069c330
TYPE_COLLISION, TYPE_DESTRUCTION = 0x0069a580, 0x0069a7f0
TRAIN_NEW_RET, TRAIN_DELETE, MANAGER_FREE = 0x006991c2, 0x006991d0, 0x0069c41e
ADD_CAR, REMOVE_CAR, RECALC, UPDATE, TONNAGE = 0x00699c20, 0x00699ea0, 0x00699fc0, 0x00699250, 0x0069a0a0
MANAGER_NEW, MANAGER_DELETE, MANAGER_INIT, MANAGER_DESTROY = 0x0069c3a0, 0x0069c3c0, 0x0069c3e0, 0x0069c400
CREATE_TRAIN, REMOVE_TRAIN, UPDATE_TRAINS, TRAIN_DESTROY = 0x0069c440, 0x0069c480, 0x0069c4e0, 0x00699230
TRAIN_MANAGER, SCENARIO, DRAW_EXTENTS, MINE_HIT = 0x007e4958, 0x00809404, 0x007dd020, 0x00808fd8
MINE_CHUNK = 0x00605d10


def packs_car(part):
    """Whether a hit chunk holds this car's id: its train number a byte, not 0x80 (the camera drone's), its car number 0 to 99."""
    train, car = divmod(part - 0x7d000, 100)
    return 0 <= train < 0x100 and train != 0x80

CONTACTS = 1000  # the contact manager's records
STOP_SAMPLE, SET_FLAG, ELLIPSE_ELEMENT, MAP_REMOVE = 0x0073abd0, 0x00644780, 0x007806cc, 0x006bb900
VISIBLE_BITS, CLAN_VISIBLE_BITS, BLOCKS_SIDE = 0x00809ef8, 0x00809f00, 0x00809f10
DIRECTIONS = (45, -45, 135, -135)
# The car's pointers past BigGameObject's (probe_tr_get's order): its name's block, its appearance's, its train's.
CAR_POINTERS = {0x84: 7, 0x88: 8, 0xd0: 9}
CAR_FLOATS = tuple(range(0x8c, 0xb4, 4)) + (0xc4, 0xc8)
UNSET = (0xc8,)  # the last hit's angle: left by createInstance as the block held it

U64P = ctypes.POINTER(U64)
SIGNATURES = {
    'probe_tr_kind': ([P], I32), 'probe_tr_get': ([P, S, U64P], None), 'probe_tr_set': ([P, S], None),
    'probe_tr_name': ([P, S, I32], I32), 'probe_tr_call': ([P, I32, U64P, U64P], I32),
    'probe_tr_manager_new': ([], P), 'probe_tr_manager_destroy': ([I32], None),
    'probe_tr_manager_get': ([U64P], None), 'probe_tr_train_get': ([P, U64P, I32], I32),
    'probe_tr_train_set': ([P, PU32], None), 'probe_tr_train_call': ([P, I32, P, I32], U64),
    'probe_tr_live': ([P], I32), 'probe_tr_blocks': ([U64P, I32, PU32], None),
    'probe_tr_map_size': ([ctypes.POINTER(I32)], None), 'probe_tr_reveal': ([I32, U32, U32], None),
    'probe_tr_world': ([I32, F, I32, I32, I32, ctypes.POINTER(I32), I32, I32], None),
    'probe_tr_hooks': ([], None), 'probe_tr_unhook': ([], None), 'probe_tr_log': ([U64P, I32], I32),
    'probe_tr_set_contact': ([P, I32, I32], None), 'probe_tr_cells': ([PU32, I32], I32),
    'probe_tr_set_cell': ([I32, U32, U32], None), 'probe_tr_list': ([PU32, I32], I32),
    'probe_art_set_obj_position': ([P, I32, I32], None), 'probe_ag_strings': ([S], I32),
}


class Trains(Shots):
    def __init__(self, rng):
        super().__init__(rng)
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.log = []             # the original's stand-ins' log
        self.contacts = None      # the contact manager (after startObjects)
        self.live = set()         # the original's trains not freed (its operator new and delete watched)
        self.made = []            # trains made since last settled (their blocks)
        self.stops = 0
        self.cars = []
        self.positions = {}       # each car's place on the object map (the original's block)
        self.shape_at = []        # the mission's sensor shapes on the original's side
        self.manager = 0
        self.entries_ever = set()  # every car's place on a train seen (one left on a train let go stays taken)

        def log(entry, value=0):
            self.log.append(entry)
            return value
        netchunks.show_mismatch(o)
        o.stub_function(MINE_CHUNK, lambda o: log((8,) + tuple(o.arg(k) for k in range(5))), 20)

        o.stub_function(MAP_REMOVE, lambda o: log((19, o.arg(0))), 4)

        def stop(o):
            self.stops += 1
            return 0
        o.stub_function(STOP_SAMPLE, stop, 4)

        # The trains' blocks as they're made and let go.
        def made(uc, address, size, data):
            a = uc.reg_read(UC_X86_REG_EAX)
            if a:
                self.live.add(a)
                self.made.append(a)

        def freed(uc, address, size, data):
            esp = uc.reg_read(UC_X86_REG_ESP)
            self.live.discard(o.r32(esp + (4 if address == TRAIN_DELETE else 0)))

        def remove_car(uc, address, size, data):
            # RemoveCar on a train freed: -1, as the port's FIX (A) (its derail asks no more).
            if o.ecx not in self.live:
                esp = uc.reg_read(UC_X86_REG_ESP)
                uc.reg_write(UC_X86_REG_EAX, 0xffffffff)
                uc.reg_write(UC_X86_REG_ESP, esp + 12)
                uc.reg_write(UC_X86_REG_EIP, o.r32(esp))
                self.counts['RemoveCar on a freed train'] = self.counts.get('RemoveCar on a freed train', 0) + 1
        o.uc.hook_add(UC_HOOK_CODE, made, begin=TRAIN_NEW_RET, end=TRAIN_NEW_RET)
        o.uc.hook_add(UC_HOOK_CODE, freed, begin=TRAIN_DELETE, end=TRAIN_DELETE)
        o.uc.hook_add(UC_HOOK_CODE, freed, begin=MANAGER_FREE, end=MANAGER_FREE)
        o.uc.hook_add(UC_HOOK_CODE, remove_car, begin=REMOVE_CAR, end=REMOVE_CAR)

        # cLoadString's text: LoadStringA's stand-in on the original's side, the exe's table on the port's.
        strings = string_table(self.folder)

        def load_string(o):
            sid, buf, size = o.arg(1), o.arg(2), o.arg(3)
            text = strings.get(sid & 0xffff, b'') if sid < 0x10000 else b''
            n = min(len(text), max(size - 1, 0))
            if size:
                o.write(buf, text[:n] + b'\0')
            return n
        o.stub_import(LOADSTRINGA, load_string, 16)
        if not self.probe.probe_ag_strings(str(exe_path()).encode()):
            raise Fail('the port could not read the exe\'s strings')

        # The mission's sensor shapes (each a table's header: its version, its frames): +0x260, 4 bytes apart.
        self.scenario = o.alloc(0x300)
        o.write(self.scenario, bytes(0x300))
        self.counts_of = [rng.randrange(1, 9) for _ in range(5)]
        for k in range(5):
            a = o.alloc(16)
            o.write(a, b'1.10' + struct.pack('<i', self.counts_of[k]) + bytes(8))
            o.u32(self.scenario + 0x260 + 4 * k, a)
            self.shape_at.append(a)

    # The world past test_effects.py's.
    def train_world(self):
        o, r, p = self.o, self.rng, self.probe
        self.world()
        mp = int(o.r32(fx.MPLAYER) != 0)
        server = int(r.random() < 0.5)
        o.u32(self.mplayer + 0x2e8, server)
        extents = int(r.random() < 0.5)
        o.u32(DRAW_EXTENTS, extents)
        mine = f32(r.choice((0.0, 5.0, r.uniform(0, 40))))
        o.write(MINE_HIT, struct.pack('<f', mine))
        scenario = int(r.random() < 0.9)
        o.u32(SCENARIO, self.scenario if scenario else 0)
        self.has_scenario = scenario
        if not scenario:
            # (a fire, contact type 2, with no mission's shapes: the original's crash) every car's 2 made 1
            for c in self.cars:
                contact = o.r32(c + 0x44) if c in self.kind else 0
                for team in range(3):
                    if contact and o.read(contact + 8 + team, 1)[0] == 2:
                        o.write(contact + 8 + team, b'\1')
                        p.probe_tr_set_contact(self.o2p[contact], team, 1)
        number = r.randrange(0, 3)
        ident = -1 if r.random() < 0.15 else s32(o.r32(self.team + 8))
        o.u32(self.team + 4, number)
        o.u32(self.team + 8, ident & 0xffffffff)
        p.probe_tr_world(extents, mine, mp, server, scenario, (I32 * 5)(*self.counts_of), number, ident)
        self.number = number
        return mp

    # The objects.
    def add_object(self, addr, port, what):
        if self.probe.probe_tr_kind(port) != TRAIN:
            return super().add_object(addr, port, what)
        self.pair(addr, port)
        self.kind[addr] = TRAIN
        self.set_object(addr, self.o.read(addr, 0xd4))  # (its id one a hit chunk packs)
        self.compare_log(what)
        return TRAIN

    def port_image(self, addr):
        if self.kind[addr] != TRAIN:
            return super().port_image(addr)
        img, ptrs = ctypes.create_string_buffer(0xe0), (U64 * 12)()
        self.probe.probe_tr_get(self.o2p[addr], img, ptrs)
        return img.raw, list(ptrs)

    def compare_object(self, addr, what, unset=()):
        if self.kind[addr] != TRAIN:
            return super().compare_object(addr, what, unset)
        o = self.o
        orig = o.read(addr, 0xd4)
        img, ptrs = self.port_image(addr)
        pointers = {**fx.POINTERS, **CAR_POINTERS}
        floats = fx.FLOATS + CAR_FLOATS
        for off in range(4, 0xd4, 4):
            if off in unset:
                continue
            a = struct.unpack_from('<I', orig, off)[0]
            if off in pointers:
                k = pointers[off]
                c = ptrs[k]
                if k == 0:
                    c = self.probe.probe_ot_block(c) if c else 0
                elif k == 9 and (c == 0xdead or (a and a not in self.live)):
                    # (its train let go: both sides must have let it go; the pointers left as they were)
                    if c != 0xdead or a in self.live:
                        raise Fail(f'{what}: the car\'s train: freed in one side only (original {a:#x}, '
                                   f'{"live" if a in self.live else "freed"}; port {c:#x})')
                    continue
                elif k not in (7, 8, 9):
                    c = self.to_orig(c, f'{what}: +{off:#x}')
                if a != c:
                    raise Fail(f'{what}: +{off:#x} (a pointer): original {a:#x}, port {c:#x}')
                continue
            c = struct.unpack_from('<I', img, off)[0]
            if off in floats:
                if not close(fl(a), fl(c)):
                    raise Fail(f'{what}: +{off:#x}: original {fl(a)!r}, port {fl(c)!r}')
                continue
            for b in range(4):
                if off + b not in fx.PADDING and orig[off + b] != img[off + b]:
                    raise Fail(f'{what}: +{off + b:#x}: original {orig[off:off + 4].hex()}, port '
                               f'{img[off:off + 4].hex()}')
        name = o.r32(addr + 0x84)
        if name:
            buf = ctypes.create_string_buffer(0x100)
            n = self.probe.probe_tr_name(self.o2p[addr], buf, 0x100)
            self.check(f'{what}: its name', self.cstr_at(name), buf.raw[:max(n - 1, 0)].decode('latin-1'))

    def cstr_at(self, a):
        out = bytearray()
        while len(out) < 0x100:
            b = self.o.read(a + len(out), 1)[0]
            if not b:
                break
            out.append(b)
        return out.decode('latin-1')

    def part_of(self, addr):
        ids = self.__dict__.setdefault('part_ids', {})
        return ids.setdefault(addr, len(ids))

    def set_object(self, addr, image):
        if self.kind[addr] != TRAIN:
            image = bytearray(image)
            image[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr, 200))  # (what a bridge a car hits sends; no block of the map's)
            return super().set_object(addr, bytes(image))
        orig = bytearray(self.o.read(addr, 0xd4))
        pointers = {**fx.POINTERS, **CAR_POINTERS}
        for off in range(4, 0xd4, 4):
            if off not in pointers:
                orig[off:off + 4] = image[off:off + 4]
        orig[0xc:0x10] = struct.pack('<i', 0x7d000 + self.part_of(addr) * 8 + 1)  # (a distinct id a hit chunk packs, not one a bridge's hit looks up)
        self.o.write(addr, orig)
        self.probe.probe_tr_set(self.o2p[addr], bytes(orig) + bytes(0xe0 - 0xd4))

    def random_car(self, addr):
        """A car's fields at random, as play leaves them: its place kept on the map's middle."""
        r, o = self.rng, self.o
        img = bytearray(o.read(addr, 0xd4))
        x, y, z = struct.unpack_from('<3f', img, 0x18)
        h = self.half()
        if r.random() < 0.2 or abs(x) > 0.6 * h or abs(y) > 0.6 * h:
            struct.pack_into('<3f', img, 0x18, f32(r.uniform(-0.4 * h, 0.4 * h)), f32(r.uniform(-0.4 * h, 0.4 * h)),
                             f32(r.uniform(0, 30)))
        struct.pack_into('<i', img, 0x24, r.choice((0, 1, 1)))  # field24
        struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 2)))  # alignment
        if r.random() < 0.3:
            struct.pack_into('<f', img, 0x38, f32(r.choice((10.0, 35.0, 50.0, r.uniform(10, 90)))))  # tonnage (a derailed car's hit on a bridge, a tenth of it, is sent in quarter points)
        if r.random() < 0.3:
            struct.pack_into('<f', img, 0x48, f32(r.uniform(-5, 90)))  # damage (its health left)
        struct.pack_into('<2f', img, 0x54, f32(r.uniform(-50, 700)), f32(r.uniform(-50, 500)))  # screenPos
        struct.pack_into('<i', img, 0x60, r.choice((self.turn, self.turn - 1, 0)))  # windowsVisible
        struct.pack_into('<i', img, 0x78, r.randrange(0, 12))  # field78: the fire's frame
        if r.random() < 0.3:
            struct.pack_into('<f', img, 0xb0, f32(r.uniform(-30, 30)))
        if r.random() < 0.3:
            struct.pack_into('<f', img, 0xc4, f32(r.choice((0.0, r.uniform(0, 60)))))
        if NAN_RNG.random() < 0.05:  # (update's derail tests, MC1-373)
            struct.pack_into('<f', img, 0xc4, float('nan'))
        struct.pack_into('<f', img, 0xc8, f32(r.uniform(-180, 180)))
        if NAN_RNG.random() < 0.05:  # (derail's C0 speed and angle tests, MC1-373)
            struct.pack_into('<f', img, NAN_RNG.choice((0xb0, 0xc8)), float('nan'))
        struct.pack_into('<i', img, 0xc0, r.choice((0, 0, 0, 1)))
        struct.pack_into('<i', img, 0xcc, r.choice((-1, -1, -1, r.randrange(0, 40))))
        return bytes(img)

    def settle(self, addr):
        orig = bytearray(self.o.read(addr, 0xd4))
        img = self.port_image(addr)[0]
        for off in UNSET:
            orig[off:off + 4] = img[off:off + 4]
        self.o.write(addr, bytes(orig))

    def place(self, addr):
        """The car's place on the object map: a tile in the map, not a bridge's (the original's derail looks for
        the bridge there, and with none crashes)."""
        o, r = self.o, self.rng
        pos = self.positions.get(addr)
        if not pos:
            pos = o.alloc(0x20)
            o.write(pos, bytes(0x20))
            o.u32(addr + 0x3c, pos)
            self.positions[addr] = pos
        while True:
            row, col = r.randrange(0, self.height), r.randrange(0, self.width)
            if self.cell(row * self.width + col)[1] & 0x7f != 0x3e:
                break
        o.write(pos + 4, struct.pack('<ii', row, col))
        port = self.o2p[addr]
        self.probe.probe_art_set_obj_position(port, row, col)
        self.pair(pos, self.port_image(addr)[1][1])

    def new_car(self, what):
        ident = self.rng.choice(self.idents)
        a = self.create(ident, what, unset=UNSET)
        if not a:
            return 0
        self.compare_log(what)
        self.settle(a)
        self.place(a)
        self.compare_object(a, f'{what}: settled')
        self.cars.append(a)
        self.counts['cars made'] = self.counts.get('cars made', 0) + 1
        return a

    # The cells.
    def cell(self, k):
        return struct.unpack('<2I', self.o.read(self.cells + 8 * k, 8))

    def set_cell(self, k, w0, w1):
        self.o.write(self.cells + 8 * k, struct.pack('<2I', w0, w1))
        self.probe.probe_tr_set_cell(k, w0, w1)

    def compare_cells(self, what):
        n = self.height * self.width
        buf = (U32 * (2 * n))()
        self.check(f'{what}: the map\'s cells', n, self.probe.probe_tr_cells(buf, 2 * n))
        orig = self.o.read(self.cells, 8 * n)
        port = bytes(buf)
        if orig != port:
            k = next(i for i in range(0, 8 * n, 4) if orig[i:i + 4] != port[i:i + 4]) // 4
            raise Fail(f'{what}: cell {k // 2} word{k % 2}: original {struct.unpack_from("<I", orig, 4 * k)[0]:#x}, '
                       f'port {struct.unpack_from("<I", port, 4 * k)[0]:#x}')

    def stir_cells(self, addr):
        """The cells about a car at random: its mines, the mined overlays, water."""
        r = self.rng
        x, y, z = struct.unpack('<3f', self.o.read(addr + 0x18, 12))
        k = self.probe.probe_sh_cell_of(x, y, z)
        if k < 0:
            return
        roll = r.random()
        w0, w1 = self.cell(k)
        if roll < 0.4:
            w1 = (w1 & ~0x7800) | r.choice((0x0800, 0x1000, 0x1800, 0x2000, 0x4000, 0x6000, 0))
        elif roll < 0.5:
            if w1 & 0x7f != 0x3e:
                w1 = (w1 & ~0x7f) | r.choice((0x38, 0x3a))
        elif roll < 0.6:
            w0 = (w0 & ~0x7f) | 0x2b
        self.set_cell(k, w0, w1)
        # The car's own place's tile: water or not (never a bridge).
        pos = self.positions[addr]
        row, col = struct.unpack('<ii', self.o.read(pos + 4, 8))
        j = row * self.width + col
        w0, w1 = self.cell(j)
        if r.random() < 0.1:
            self.set_cell(j, (w0 & ~0x7f) | r.choice((0x2b, 0x2b, 0x10)), w1)

    # The trains.
    def manager_slots(self):
        out = (U64 * 130)()
        self.probe.probe_tr_manager_get(out)
        return list(out)

    def trains_known(self):
        """Every train reachable on both sides: the manager's slots and the cars' trains (block -> port's)."""
        o = self.o
        slots = self.manager_slots()
        known = {}
        m = o.r32(TRAIN_MANAGER)
        for k in range(64):
            a = o.r32(m + 4 * k) if m else 0
            if a or slots[1 + 2 * k]:
                known[a] = slots[1 + 2 * k]
        for c in self.cars:
            if c in self.kind:
                a = o.r32(c + 0xd0)
                ptrs = self.port_image(c)[1]
                if a and a in self.live:
                    known[a] = ptrs[10]
        return known

    def compare_trains(self, what):
        o, p = self.o, self.probe
        m = o.r32(TRAIN_MANAGER)
        slots = self.manager_slots()
        self.check(f'{what}: the manager\'s block', hex(m), hex(slots[0]))
        if m:
            self.check(f'{what}: the manager\'s count', s32(o.r32(m + 0x100)), s32(slots[129]))
            self.check(f'{what}: the manager\'s slots', [hex(o.r32(m + 4 * k)) for k in range(64)],
                       [hex(slots[2 + 2 * k]) for k in range(64)])
        known = self.trains_known()
        ptrs = (U64 * max(len(known), 1))(*known.values())
        blocks = (U32 * max(len(known), 1))()
        p.probe_tr_blocks(ptrs, len(known), blocks)
        for (a, c), b in zip(known.items(), blocks):
            name = f'{what}: train {a:#x}'
            if a not in self.live:
                raise Fail(f'{name}: freed in the original (test bug)')
            self.check(f'{name}: its block', hex(a), hex(b))
            out = (U64 * 600)()
            n = p.probe_tr_train_get(c, out, 600)
            w = list(out)[:n]
            orig = struct.unpack('<2I5fi3f', o.read(a, 0x2c))
            self.check(f'{name}: its head\'s place, count, direction', [hex(orig[0]), orig[1], orig[7]],
                       [hex(w[0]), s32(w[1]), s32(w[7])])
            for k, f in enumerate(orig[2:7] + orig[8:11]):
                g = fl(w[2 + k] if k < 5 else w[3 + k])
                if not close(f, g):
                    raise Fail(f'{name}: field {k} (speed, accel, decel, top, target, x, y, z): original {f!r}, '
                               f'port {g!r}')
            e, k = orig[0], 11
            seen = set()
            while e and e not in seen:
                seen.add(e)
                car, nxt, prv = struct.unpack('<3I', o.read(e, 12))
                self.entries_ever.add(e)
                if k + 4 > n:
                    raise Fail(f'{name}: the original has more cars')
                self.check(f'{name}: a car\'s place (block, car, next, prev)', [hex(e), hex(car), hex(nxt), hex(prv)],
                           [hex(w[k]), hex(self.p2o.get(w[k + 1], 0xbad)), hex(w[k + 2]), hex(w[k + 3])])
                e, k = nxt, k + 4
            if k != n:
                raise Fail(f'{name}: the port has more cars')

    def train_masks(self):
        """systemHeap's blocks the port leaves unwritten (heapObjectNew's): the trains', their cars' places', the
        manager's; and the cars' names (their blocks' slack: their text is compared)."""
        o = self.o
        blocks = list(self.live) + list(self.entries_ever)
        for a in self.live:
            e, seen = o.r32(a), set()
            while e and e not in seen:
                seen.add(e)
                blocks.append(e)
                e = o.r32(e + 4)
        if o.r32(TRAIN_MANAGER):
            blocks.append(o.r32(TRAIN_MANAGER))
        blocks += [o.r32(c + 0x84) for c in self.cars if c in self.kind and o.r32(c + 0x84)]
        return self.taken(self.sys_orig, blocks)

    def heap_memory(self, what, oh, ph, masks=()):
        if oh == self.sys_orig:
            masks = list(masks) + self.train_masks()
        if self.contacts and oh == self.o.r32(OBJECT_CACHE):
            masks = list(masks) + self.taken(oh, [self.contacts.orig])  # (the manager's fields compared apart)
        super().heap_memory(what, oh, ph, masks)

    def settle_trains(self):
        """The trains made since last asked: the direction the original's block held, as the port's (0)."""
        for a in self.made:
            self.counts['trains made by the code'] = self.counts.get('trains made by the code', 0) + 1
            if a in self.live:
                self.o.u32(a + 0x1c, 0)
        self.made.clear()

    def compare_log(self, what):
        out = (U64 * 4096)()
        n = self.probe.probe_tr_log(out, 4096)
        words, port, k = list(out)[:n], [], 0
        while k < n:
            m = words[k]
            port.append(tuple(words[k + 1:k + 1 + m]))
            k += 1 + m
        orig, self.log = self.log, []
        for x in orig:
            self.counts[f'log {x[0]}'] = self.counts.get(f'log {x[0]}', 0) + 1
        got = []
        for e in port:
            if e[0] == 19:
                got.append((e[0], self.p2o.get(e[1], 0xbad)))
            else:
                got.append(e)
        self.check(f'{what}: the hooks\' log', [tuple(hex(v) for v in x) for x in orig],
                   [tuple(hex(v) for v in x) for x in got])
        sent = netchunks.original_words(self.o, self.mplayer)
        self.counts['hit chunks sent'] = self.counts.get('hit chunks sent', 0) + sent[0]
        self.check(f'{what}: the hit chunks sent', sent, netchunks.port_words(self.probe))
        if self.contacts:
            self.contacts.compare(what)

    def compare_all(self, what, cars=None):
        self.compare_fatals(what)
        self.compare_log(what)
        self.follow_list(what)
        for c in (cars if cars is not None else self.cars):
            if c in self.kind:
                self.compare_object(c, f'{what}: car {c:#x}')
        self.compare_trains(what)
        self.compare_cells(what)
        self.check(f'{what}: the random seed', self.o.r32(RAND_SEED), self.probe.probe_fx_seed())

    def compare_draw_list(self, what):
        """The draw list (test_effects.py's), with the extents' ellipses and the mission's sensor shapes."""
        o = self.o
        room = 8 + 3 * fx.MAX_GROUPS + 18 * 4096
        out = (U32 * room)()
        n = self.probe.probe_tr_list(out, room)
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
            vt = o.r32(e)
            if vt == ELLIPSE_ELEMENT and port[k] == 7:
                orig = struct.unpack('<f2f2fi', o.read(e + 4, 4) + o.read(e + 0xc, 0x14))
                got = [fl(port[k + 1]), fl(port[k + 2]), fl(port[k + 3]), fl(port[k + 4]), fl(port[k + 5]),
                       s32(port[k + 6])]
                if not all(close(a, c) for a, c in zip(orig[:5], got[:5])) or orig[5] != got[5]:
                    raise Fail(f'{what}: element {i} (an ellipse): original {orig}, port {got}')
                k += 7
                self.counts['ellipses'] = self.counts.get('ellipses', 0) + 1
                continue
            if vt != fx.VFX_ELEMENT or port[k] != 4:
                raise Fail(f'{what}: element {i}: original\'s vtable {vt:#x}, port\'s kind {port[k]}')
            place = port[k + 1:k + 3]
            orig = list(struct.unpack('<14I', o.read(e + 4, 56)))
            got = port[k + 3:k + 17]
            k += 17
            if place[0] >= 0x10 and place[0] < 0x15:
                if orig[2] != self.shape_at[place[0] - 0x10]:
                    raise Fail(f'{what}: element {i}: original\'s shape {orig[2]:#x}, port\'s sensor shape '
                               f'{place[0] - 0x10}')
                self.counts['fires'] = self.counts.get('fires', 0) + 1
            elif place[0] == 0xff or orig[2] != place[1]:
                raise Fail(f'{what}: element {i}: its shape: original {orig[2]:#x}, port heap {place[0]} '
                           f'{place[1]:#x}')
            orig[2] = 0
            t = orig[7]
            orig[7] = t - self.fade_at + 1 if self.fade_at <= t < self.fade_at + fx.FADE_TABLES * 0x100 else \
                0xffffffff if t else 0
            name = struct.pack('<2I', *got[10:12])
            cut = lambda b: b[:b.index(0) + 1].ljust(8, b'\0') if 0 in b else b
            if name.startswith((b'actor1\0', b'actor2\0', b'gvactor\0')):
                for w in (orig, got):
                    b = struct.pack('<4I', *w[10:14])
                    w[10:14] = list(struct.unpack('<4I', cut(b[:8]) + bytes(8)))
            else:
                orig[10:14] = got[10:14] = [0, 0, 0, 0]
            if orig != got:
                raise Fail(f'{what}: element {i}: original {[hex(w) for w in orig]}, port {[hex(w) for w in got]}')
        self.counts['elements'] = self.counts.get('elements', 0) + len(elements)
        return len(elements)

    # Calls on both sides.
    def car_fn(self, addr, fn, words, orig_args):
        o, p = self.o, self.probe
        res = (U64 * 9)()
        typ = o.r32(addr + 0x14)
        if fn == 38:
            a = []
            for f in (MAX_ACCEL, MAX_DECEL, MAX_SPEED):
                self.call(f, ecx=addr)
                a.append(bits(float(o.st0())))
        elif fn == 39:
            a = self.call(TYPE_COLLISION, ecx=typ, args=orig_args)
        elif fn == 40:
            a = self.call(TYPE_DESTRUCTION, ecx=typ, args=(addr, 0))
        else:
            a = self.call(FUNCTIONS[fn], ecx=addr, args=orig_args)
            if fn == 33:
                a = bits(float(o.st0()))
        p.probe_tr_call(self.o2p[addr], fn, (U64 * 11)(*words), res)
        return a, list(res)

    def train_fn(self, a, fn, car=0, arg=0):
        """A train's (or the manager's) function on both: (the original's answer, the port's)."""
        o, p = self.o, self.probe
        c = self.known.get(a, 0) if a else 0
        m = o.r32(TRAIN_MANAGER)
        if fn == 0:
            r = self.call(CREATE_TRAIN, ecx=m)
        elif fn == 1:
            r = self.call(ADD_CAR, ecx=a, args=(car,))
        elif fn == 2:
            r = self.call(REMOVE_CAR, ecx=a, args=(car, arg))
        elif fn == 3:
            r = self.call(RECALC, ecx=a)
        elif fn == 4:
            r = self.call(UPDATE, ecx=a)
        elif fn == 5:
            self.call(TONNAGE, ecx=a)
            r = bits(float(o.st0()))
        elif fn == 6:
            r = self.call(REMOVE_TRAIN, ecx=m, args=(a,))
        elif fn == 7:
            r = self.call(UPDATE_TRAINS, ecx=m)
        else:
            r = self.call(TRAIN_DESTROY, ecx=a)
        got = p.probe_tr_train_call(c, fn, self.o2p.get(car, 0), arg)
        self.settle_trains()
        return r, got

    def new_train(self, what, cars):
        """CreateTrain, a direction and a target speed, and `cars` new cars added, the first about the middle."""
        o, r = self.o, self.rng
        a, c = self.train_fn(0, 0)
        if not a:
            raise Fail(f'{what}: CreateTrain: none (test bug: the manager full)')
        self.known[a] = c
        h = self.half()
        self.set_train(a, direction=r.choice(DIRECTIONS))
        first = True
        for _ in range(cars):
            car = self.new_car(f'{what}: a car')
            if not car:
                continue
            if first:
                img = bytearray(o.read(car, 0xd4))
                struct.pack_into('<3f', img, 0x18, f32(r.uniform(-0.35 * h, 0.35 * h)),
                                 f32(r.uniform(-0.35 * h, 0.35 * h)), f32(r.uniform(0, 20)))
                if r.random() < 0.7:
                    s, cs = (0.0, 1.0) if r.random() < 0.5 else (1.0, 0.0)
                    if r.random() < 0.5:
                        s, cs = -s, -cs
                    struct.pack_into('<9f', img, 0x8c, cs, s, 0, -s, cs, 0, 0, 0, 1)
                self.set_object(car, bytes(img))
                first = False
            n, got = self.train_fn(a, 1, car)
            self.check(f'{what}: AddCar', s32(n), s32(got))
        self.compare_all(f'{what}: made')
        return a

    def set_train(self, a, direction=None):
        o, r = self.o, self.rng
        w = list(struct.unpack('<5fi', o.read(a + 8, 0x18)))
        if r.random() < 0.5:
            w[0] = f32(r.uniform(-40, 40))
        if r.random() < 0.7:
            w[4] = f32(r.choice((0.0, r.uniform(-50, 50), 45.0, -45.0)))
        if r.random() < 0.2:
            w[1], w[2], w[3] = f32(r.uniform(-2, 6)), f32(r.uniform(-1, 3)), f32(r.uniform(0, 60))
        if NAN_RNG.random() < 0.05:  # (Update's C0 and C3 speed tests, MC1-373)
            w[NAN_RNG.choice((0, 4))] = float('nan')
        w[5] = direction if direction is not None else (r.choice(DIRECTIONS) if r.random() < 0.9 else
                                                        r.randrange(-200, 200))
        o.write(a + 8, struct.pack('<5fi', *w))
        self.probe.probe_tr_train_set(self.known[a], (U32 * 6)(*[bits(v) for v in w[:5]], w[5] & 0xffffffff))

    def end_mission(self, what):
        """TrainManager::destroy and its block let go, every car deleted, a new manager."""
        o, p = self.o, self.probe
        m = o.r32(TRAIN_MANAGER)
        self.call(MANAGER_DESTROY, ecx=m)
        p.probe_tr_manager_destroy(0)
        self.compare_all(f'{what}: TrainManager::destroy')
        for c in list(self.cars):
            if c in self.kind:
                # (its destroy lets go of its name only: its appearance stays taken, on both sides)
                if o.r32(c + 0x88):
                    self.left_appearances.append(o.r32(c + 0x88))
                self.delete(c)
                self.compare_log(f'{what}: car {c:#x} deleted')
        self.cars.clear()
        self.positions.clear()
        self.call(MANAGER_DELETE, args=(m,))
        p.probe_tr_manager_destroy(1)
        o.u32(TRAIN_MANAGER, 0)
        self.known.clear()
        self.compare_heaps(f'{what}: the mission over')
        self.new_manager(what)

    def new_manager(self, what):
        o, p = self.o, self.probe
        m = self.call(MANAGER_NEW, args=(0x104,))
        self.call(MANAGER_INIT, ecx=m)
        o.u32(TRAIN_MANAGER, m)
        p.probe_tr_manager_new()
        self.compare_trains(f'{what}: a new manager')

    def count(self):
        return s32(self.o.r32(self.o.r32(TRAIN_MANAGER) + 0x100))

    def keep_on_map(self):
        """Cars that have run toward the map's edge put back about its middle (the original reads past the map's
        cells there), with their places on the object map."""
        h = self.half()
        for c in self.cars:
            if c not in self.kind:
                continue
            x, y, z = struct.unpack('<3f', self.o.read(c + 0x18, 12))
            if abs(x) > 0.6 * h or abs(y) > 0.6 * h:
                img = bytearray(self.o.read(c, 0xd4))
                struct.pack_into('<3f', img, 0x18, f32(self.rng.uniform(-0.4 * h, 0.4 * h)),
                                 f32(self.rng.uniform(-0.4 * h, 0.4 * h)), z)
                self.set_object(c, bytes(img))
                self.counts['put back'] = self.counts.get('put back', 0) + 1


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    start = time.time()
    rng = random.Random(8101)
    t = Trains(rng)
    o, p = t.o, t.probe
    counts = t.counts
    t.known = {}
    try:
        kinds = t.start()
        t.contacts = Contacts(t, CONTACTS, owner_of=lambda a: t.o2p.get(a))
        for i in range(CONTACTS):
            t.pair(*t.contacts.record(i))
        p.probe_tr_hooks()
        t.idents = sorted(i for i in kinds if kinds[i] == PACKET_KIND and i not in FATAL_PACKETS)
        eidents = {k: sorted(i for i in kinds if kinds[i] == fx.PACKET_KIND[k] and i not in FATAL_PACKETS)
                   for k in (EXPL, LIGHT)}
        if not t.idents:
            raise Fail('no train car packets')
        size = (I32 * 2)()
        p.probe_tr_map_size(size)
        t.height, t.width = size[0], size[1]
        t.cells = o.r32(o.r32(GAME_MAP))
        t.check('the map\'s height and width', [s32(o.r32(o.r32(GAME_MAP) + 4)), s32(o.r32(o.r32(GAME_MAP) + 8))],
                [t.height, t.width])
        # The mines' explosion (test_shots.py's).
        mine = (eidents[EXPL][0], f32(25.0), f32(12.0))
        o.u32(MINE_EXPLOSION, mine[0])
        o.write(MINE_DAMAGE, struct.pack('<f', mine[1]))
        o.write(MINE_RANGE, struct.pack('<f', mine[2]))
        p.probe_sh_mines(*mine)
        out = (U64 * 2)()
        p.probe_art_first_list(out)
        t.list_end = (o.r32(o.r32(o.r32(OBJECT_LIST)) + 0x10), out[1])
        # Spots seen on both visibility maps (isRevealed).
        for which, at in ((0, VISIBLE_BITS), (1, CLAN_VISIBLE_BITS)):
            f = o.r32(at)
            rows, cols = o.r32(f + 4), o.r32(f + 8)
            for _ in range(400):
                row, col = rng.randrange(0, rows), rng.randrange(0, cols)
                t.call(SET_FLAG, ecx=f, args=(row, col))
                p.probe_tr_reveal(which, row, col)
        # A TBlk list for every terrain block (handleStaticCollision's), some with objects: explosions and lights
        # at the classes it looks at.
        side = o.r32(BLOCKS_SIDE)
        t.train_world()
        for block in range(side * side):
            name = f'TBlk{block}'
            node = o.alloc(0x18)
            t.call(QUEUE_NODE_CTOR, ecx=node, args=(t.cstr(name),))
            t.call(QUEUE_ADD_LIST, ecx=o.r32(OBJECT_LIST), args=(node,))
            pn = p.probe_art_block_list(name.encode())
            for _ in range(rng.choice((0, 0, 1, 2))):
                k = rng.choice((EXPL, LIGHT))
                a = t.create(rng.choice(eidents[k]), f'block list {name}\'s object')
                if a:
                    img = bytearray(o.read(a, fx.SIZES[k]))
                    struct.pack_into('<i', img, 4, rng.choice((0x10, 0x15, 0x16, 0x1b, 0x18, 0x18, 0)))
                    h = t.half()
                    struct.pack_into('<3f', img, 0x18, f32(rng.uniform(-0.5 * h, 0.5 * h)),
                                     f32(rng.uniform(-0.5 * h, 0.5 * h)), f32(rng.uniform(0, 10)))
                    t.set_object(a, bytes(img))
                    t.call(QUEUE_ADD_NODE, ecx=node, args=(a,))
                    p.probe_art_list_add(pn, t.o2p[a])
                    t.on_block_lists.add(a)
            t.compare_fatals(f'block list {name}')
        t.compare_log('the block lists')
        # Colliders for handleCollision: explosions and lights standing as mechs, vehicles, buildings and turrets.
        colliders = []
        while len(colliders) < 8:
            k = rng.choice((EXPL, LIGHT))
            a = t.create(rng.choice(eidents[k]), 'a collider')
            if a:
                colliders.append(a)
        t.compare_log('the colliders')

        # The manager; every car packet twice, on trains of up to 4.
        t.new_manager('start')
        made = []
        for ident in t.idents * 2:
            made.append(ident)
        k = 0
        while k < len(made):
            t.train_world()
            n = min(rng.randrange(1, 5), len(made) - k)
            t.new_train(f'train {k}', n)
            k += n
        t.compare_heaps('after createObject')
        missions = 0

        for r in range(rounds):
            mp = t.train_world()
            what = f'round {r}'
            t.keep_on_map()
            if t.count() >= 40:
                t.end_mission(what)
                missions += 1
                counts['missions'] = missions
            live = [c for c in t.cars if c in t.kind]
            t.known = t.trains_known()
            slots = [o.r32(o.r32(TRAIN_MANAGER) + 4 * k) for k in range(max(t.count(), 0))]
            roll = rng.random()
            if roll < 0.04 or len(live) < 6:
                t.new_train(f'{what}: a new train', rng.randrange(1, 6))
                counts['trains made'] = counts.get('trains made', 0) + 1
                continue
            if roll < 0.08:
                t.reset_list()
                for c in live:
                    t.car_fn(c, 1, [0] * 11, ())
                t.compare_all(f'{what}: render pass')
                counts['render passes'] = counts.get('render passes', 0) + 1
                t.compare_draw_list(f'{what}: render pass')
                continue
            if roll < 0.25 and slots:
                # A train's or the manager's function.
                a = rng.choice(slots)
                # (Train::destroy only at the mission's end: its cars keep it, and the original's derail of one
                # reads through the place it can't find.)
                fn = rng.choice((1, 2, 2, 2, 3, 4, 4, 4, 4, 5, 6, 7, 7, 9, 9))
                name = f'{what}: train {a:#x} fn {fn}'
                if fn == 9:
                    t.set_train(a)
                    t.compare_all(name)
                    continue
                if fn == 6 and t.count() < 2:
                    continue
                car, arg = 0, 0
                if fn == 1:
                    car = rng.choice(colliders) if rng.random() < 0.2 else t.new_car(f'{name}: a car')
                    if not car:
                        continue
                elif fn == 2:
                    # RemoveCar(car, 0): a car of this train, or one of another (-1).
                    mine_cars = [c for c in live if o.r32(c + 0xd0) == a]
                    car = rng.choice(mine_cars) if mine_cars and rng.random() < 0.8 else rng.choice(live)
                if fn == 4 or fn == 7:
                    for c in live:
                        if rng.random() < 0.2:
                            t.stir_cells(c)
                res, got = t.train_fn(a, fn, car, arg)
                if fn == 1 or (fn == 2 and a in t.live):
                    # (RemoveCar that freed its train answers the freed block's count in the original, a free-list
                    # link; 0 in the port, FIX (A))
                    t.check(f'{name}: the answer', s32(res), s32(got))
                elif fn == 2:
                    t.check(f'{name}: the answer (its train freed)', 0, s32(got))
                elif fn == 5:
                    if not close(fl(res), fl(got)):
                        raise Fail(f'{name}: GetTotalTonnage: original {fl(res)!r}, port {fl(got)!r}')
                t.compare_all(name)
                counts[f'train fn {fn}'] = counts.get(f'train fn {fn}', 0) + 1
                continue
            addr = rng.choice(live)
            if rng.random() < 0.3:
                t.set_object(addr, t.random_car(addr))
            if rng.random() < 0.3:
                t.stir_cells(addr)
            # Its contact type for the home team (2: a fire, only with a mission's shapes).
            contact = o.r32(addr + 0x44)
            if contact:
                ct = rng.choice((0, 1, 1, 2, 2)) if t.has_scenario else rng.choice((0, 1))
                o.write(contact + 8 + t.number, bytes([ct]))
                p.probe_tr_set_contact(t.o2p[contact], t.number, ct)
            fn = rng.choice(list(FUNCTIONS) + [0, 0, 0, 0, 0, 1, 1, 1, 31, 31, 31, 36, 37, 37, 38, 39, 39, 40])
            words, args = [0] * 11, ()
            if fn == 14:
                args = (o.alloc(0x24),)
            elif fn == 15:
                v = [f32(rng.uniform(-1, 1)) for _ in range(9)]
                at = o.alloc(0x24)
                o.write(at, struct.pack('<9f', *v))
                words[:9], args = [bits(x) for x in v], (at,)
            elif fn == 31:
                attacker = rng.choice(colliders + [0])
                shot = (attacker, rng.randrange(-2, 60), f32(rng.choice((0.0, -1.0, rng.uniform(0, 40)))),
                        rng.choice((-1, 0, 3)), f32(rng.uniform(-180, 180)))
                block = o.alloc(0x14)
                o.write(block, struct.pack('<IifIf', shot[0], shot[1], shot[2], shot[3] & 0xffffffff, shot[4]))
                # (a hit is sent only in a network game, in quarter points: the original's MPlayer is called)
                chunk = rng.choice((0, 1)) and int(bool(o.r32(fx.MPLAYER)) and 0 <= shot[2] <= 255 and shot[2] == netchunks.quarter(shot[2]) and packs_car(o.r32(addr + 0xc)))
                words[:7] = [t.o2p[attacker], shot[1] & 0xffffffff, bits(shot[2]), shot[3] & 0xffffffff,
                             bits(shot[4]), 1, chunk]
                args = (block, chunk)
            elif fn == 32:
                angle, dist, flags = f32(rng.uniform(-360, 360)), f32(rng.uniform(-20, 30)), rng.randrange(0, 4)
                if NAN_RNG.random() < 0.05:  # (the C3 length and step tests, MC1-373)
                    angle, dist = NAN_RNG.choice(((float('nan'), dist), (angle, float('nan'))))
                words[:3] = [bits(angle), bits(dist), flags]
                args = (o.alloc(12), bits(angle), bits(dist), flags)
            elif fn == 33:
                x, y, z = struct.unpack('<3f', o.read(addr + 0x18, 12))
                v = [f32(x + rng.uniform(-300, 300)), f32(y + rng.uniform(-300, 300)), f32(rng.uniform(0, 30))]
                if rng.random() < 0.15:  # (a NaN goal: x87 unordered compares, MC1-180)
                    v[rng.randrange(2)] = float('nan')
                words[:4] = [bits(x) for x in v] + [rng.randrange(-1, 3) & 0xffffffff]
                args = tuple(bits(x) for x in v) + (words[3],)
            elif fn == 35:
                n, c = rng.randrange(-2, 70), rng.randrange(-2, 40)
                words[:2], args = [n & 0xffffffff, c & 0xffffffff], (n & 0xffffffff, c & 0xffffffff)
            elif fn == 36:
                angle = f32(rng.choice((0.0, rng.uniform(-30, 30))))
                words[0], args = bits(angle), (bits(angle),)
            elif fn == 39:
                collider = rng.choice(colliders)
                img = bytearray(o.read(collider, fx.SIZES[t.kind[collider]]))
                struct.pack_into('<i', img, 4, rng.choice((2, 3, 4, 0x10, 0x1b, 0x15, 0)))
                struct.pack_into('<3f', img, 0x18, *[f32(v + rng.uniform(-60, 60)) for v in
                                                     struct.unpack('<3f', o.read(addr + 0x18, 12))])
                t.set_object(collider, bytes(img))
                words[0], args = t.o2p[collider], (addr, collider)
            mined = None
            if fn == 37:
                x, y, z = struct.unpack('<3f', o.read(addr + 0x18, 12))
                mined = p.probe_sh_cell_of(x, y, z)
                if mined >= 0 and rng.random() < 0.6:
                    w0, w1 = t.cell(mined)
                    t.set_cell(mined, w0, (w1 & ~0x7800) | rng.choice((0x0800, 0x1000, 0x2000, 0x4000)))
            if fn == 1:
                t.reset_list()
            before = t.cell(mined) if mined is not None and mined >= 0 else None
            a, res = t.car_fn(addr, fn, words, args)
            if before is not None and t.cell(mined) != before:
                counts['mines gone off'] = counts.get('mines gone off', 0) + 1
            name = f'{what}: car {addr:#x} fn {fn}'
            t.settle_trains()
            if fn in (0, 2, 4, 34, 39, 40):
                t.check(f'{name}: the answer', s32(a), s32(res[0]))
            elif fn == 41:
                t.check(f'{name}: the appearance', hex(a), hex(res[0]))
            elif fn == 33:
                if not close(fl(a), fl(res[0])):
                    raise Fail(f'{name}: original {fl(a)!r}, port {fl(res[0])!r}')
            elif fn == 38:
                if not all(close(fl(x), fl(y)) for x, y in zip(a, res)):
                    raise Fail(f'{name}: original {[fl(x) for x in a]}, port {[fl(y) for y in res[:3]]}')
            elif fn in (14, 32):
                n = 9 if fn == 14 else 3
                got = struct.unpack(f'<{n}f', o.read(args[0], 4 * n))
                if not all(close(x, fl(y)) for x, y in zip(got, res)):
                    raise Fail(f'{name}: original {got}, port {[fl(w) for w in res[:n]]} (given '
                               f'{[fl(w) for w in words[:2]] + words[2:3]}; at '
                               f'{struct.unpack("<3f", o.read(addr + 0x18, 12))}, frame '
                               f'{struct.unpack("<9f", o.read(addr + 0x8c, 36))}, onMap {o.r32(addr + 0xbc)}, '
                               f'wupm {struct.unpack("<f", o.read(fx.WUPM, 4))[0]})')
            t.compare_all(name, cars=live)
            if fn == 1:
                t.compare_draw_list(name)
            if fn == 39:
                t.compare_object(collider, f'{name}: the collider')
            counts[fn] = counts.get(fn, 0) + 1
            if r % 200 == 199:
                t.compare_heaps(f'after {what}')
        t.end_mission('the end')
        p.probe_tr_unhook()
        p.probe_fx_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e} (after {counts})')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), after {counts}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: {len(t.idents)} train car packets made as the original; {rounds} rounds ({fns}); '
                 f'{t.stops} sounds stopped; {time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
