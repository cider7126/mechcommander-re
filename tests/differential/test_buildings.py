"""The buildings (docs/buildings.md): buildings and tree buildings (towers, bays, small buildings drawn as trees)
against the original x86 on test_terrobjs.py's world (test_trains.py's: Achilles, the fires, the TBlk lists).

    python tests/differential/test_buildings.py [rounds]

The sides are the real ones on both sides (sides.py): the Inner Sphere, the Clans and the allies in TeamTable (the
home team test_effects.py's stand-in, paired), the sensor manager with its 65 sensors. createObject for every
Building (kind 1) and TreeBuilding (kind 0x12) packet of OBJECT2.PAK, twice, each placed (setTerrainPosition), most
updated at once, most put on their block's TBlk list; before each, its type's SensorRange and TeamID drawn at random
(so that init makes a sensor for a side, or none).

Then `rounds` random rounds in a world drawn at random (test_terrobjs.py's, and the mission's clock): new buildings;
each class's functions with the fields drawn at random (update, render, isVisible, kill, handleEvent,
getBlockAndVertexNumber, handleWeaponHit, killFireObject, setTerrainPosition, lightOnFire, getAppearance, the type's
handleCollision and handleDestruction, isRevealed, setDamage, isCaptureable, setAlignment, setSensorData, isPrison,
get/setCommanderId, init(); a tree building's getFrame, setFrame, getRefitPoints, burnRefitPoints); the types'
DmgLevel, BlownEffectId (none, a fire, a light), effects and burning drawn at random; fires reaching the buildings
(FireType::handleCollision with one, a fire's handleStaticCollision on its block's list, the fires' update and
finish); render passes (the draw list compared: the buildings, their tiles, the tree buildings' shadows, the sensor
blips); buildings deleted (none with a fire). After each: the answer, every building's bytes (the original's layout),
its appearance's, every fire's, the teams' bytes, the sensor manager and every sensor, the logs (the network's chunks;
the marines, the alarm and the salvage), what was put on objectList's first list, the random seed; the heaps every
200 rounds and at the end, every building deleted.

No sound plays (the port has none; the original's playDigitalSample answers -1, as with sound off), so a building's
sound handle stays -1. Stood in for on both sides, logged and compared in order: Building::createBuildingMarines and
TreeBuilding::createBuildingMarines (MC1-91), MechWarrior::triggerAlarm, TacticalMap::RemoveSalvage. Never asked (the
original's crashes): a building deleted while its fire burns (the fire keeps it as its owner), more sensors than the
manager has (Fatal), Building::init() on a building with a sensor (the sensor lost for good).
"""
import ctypes
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP  # noqa: E402

import sides  # noqa: E402
import netchunks  # noqa: E402
import test_effects as fx  # noqa: E402
from appearance import EYE  # noqa: E402
from fastfiles import s32  # noqa: E402
from objtypes import GameEnded  # noqa: E402
from original import finish  # noqa: E402
from sides import MAX_SENSORS, Sensors, compare_team_bytes, new_team, set_teams, table_slack  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402
from test_effects import OBJECT_CACHE, I32, F, P, U32, U64, close, fl  # noqa: E402
from test_terrobjs import FIRE, LIGHT, QUEUE_ADD_NODE, TerrObjs, terrobj_world  # noqa: E402

BUILDING, TBUILD = 11, 12
BUILDINGS = (BUILDING, TBUILD)
fx.NAMES.update({BUILDING: 'building', TBUILD: 'tree building'})
fx.SIZES.update({BUILDING: 0x100, TBUILD: 0x138})
fx.APPEARANCE_AT.update({BUILDING: 0x88, TBUILD: 0x88})
fx.DELETING_DTOR.update({BUILDING: 0x00651c70, TBUILD: 0x006952d0})
PACKET_KIND = {BUILDING: 1, TBUILD: 0x12, FIRE: 5}
NAN_RNG = random.Random(373)  # (NaN draws on their own: the rounds' sequence kept)
FUNCTIONS = {
    BUILDING: {0: 0x006520a0, 1: 0x006526f0, 2: 0x00652020, 3: 0x00651c10, 5: 0x006524a0, 6: 0x00651c50,
               7: 0x006535b0, 8: 0x00651b80, 9: 0x00651b90, 10: 0x00652500, 11: 0x00651c00, 12: 0x00651f90,
               13: 0x00652010, 14: 0x00652610, 17: 0x00652dd0, 18: 0x006525a0, 19: 0x00652440, 20: 0x00652e10,
               23: 0x00651c30, 24: 0x00651c20, 25: 0x00652600, 26: 0x00651b60},
    TBUILD: {0: 0x00695960, 1: 0x00695ef0, 2: 0x00695720, 3: 0x006951f0, 5: 0x00695cc0, 6: 0x00695220,
             7: 0x00696e00, 8: 0x006950b0, 9: 0x006950d0, 10: 0x00695d20, 11: 0x006951e0, 12: 0x00695700,
             13: 0x00695710, 14: 0x00695e10, 15: 0x00695120, 16: 0x00695180, 18: 0x00695900, 19: 0x00695c40,
             20: 0x006966b0, 21: 0x00695240, 22: 0x00695260, 23: 0x00695200, 24: 0x006950c0, 25: 0x00695cb0,
             26: 0x00695090},
}
TYPE_FUNCTIONS = (12, 13)  # called on the type (ecx), the object first
ANSWERS = (0, 2, 3, 5, 7, 12, 13, 14, 18, 22, 23, 24)
MARINES = {BUILDING: 0x00653210, TBUILD: 0x006969c0}
VTABLES = (0x0077cb58, 0x0077f89c)  # Building's, TreeBuilding's
TRIGGER_ALARM, REMOVE_SALVAGE, SCENARIO_TIME = 0x006a72c0, 0x00745be0, 0x007f09c4
# The image's pointers past BigGameObject's (probe_bd_get's order): the fire, the sensor; a tree building's own team
# and its unit refitting.
CLASS_POINTERS = {BUILDING: {0xcc: 7, 0xdc: 8}, TBUILD: {0xcc: 7, 0x10c: 8, 0xd4: 9, 0x134: 10}}
# Blocks named in the image (compared as words, never set): the appearance's, the name's; the prisoners (none).
BLOCKS = {BUILDING: (0x88, 0xec, 0xf0, 0xf4, 0xf8, 0xfc), TBUILD: (0x88, 0x118, 0x11c, 0x120, 0x124, 0x128)}
CLASS_FLOATS = {BUILDING: (0xbc, 0xc0, 0xc4, 0xd0), TBUILD: (0xbc, 0xc0, 0xc4, 0xd0) + tuple(range(0xe4, 0x108, 4))}
# The bytes after a byte field createInstance writes (the tile, the commander's id): the block's old bytes.
PADDING = {BUILDING: {0xd5, 0xd6, 0xd7, 0xe9, 0xea, 0xeb}, TBUILD: {0x115, 0x116, 0x117}}
# Left by createInstance as objectCache's block held them (the port's: 0).
UNSET = {BUILDING: tuple(range(0xa4, 0xc8, 4)), TBUILD: (0x8c, 0x90) + tuple(range(0xa4, 0xc8, 4))}
# The appearances: a building's VFXBuildingAppearance (0x98), a tree building's VFXAppearance (0x84).
APPEARANCE_SIZE = {BUILDING: 0x98, TBUILD: 0x84}
# The types' fields the test draws (BuildingType's, TreeBuildingType's offsets).
TYPE_FIELDS = {BUILDING: dict(dmg=0x30, blown=0x34, normal=0x38, damage=0x3c, range=0x50, team=0x54, burn=0x64,
                              per=0x68, marines=0x78),
               TBUILD: dict(dmg=0x30, blown=0x34, normal=0x38, damage=0x3c, range=0x48, team=0x4c, burn=0x5c,
                            per=0x60, refit=0x74, marines=0x70)}

U64P = ctypes.POINTER(U64)
SIGNATURES = {
    'probe_bd_kind': ([P], I32), 'probe_bd_get': ([P, ctypes.c_char_p, U64P], None),
    'probe_bd_set': ([P, ctypes.c_char_p], None), 'probe_bd_call': ([P, I32, U64P, U64P], I32),
    'probe_bd_type_field': ([P, I32, U32], I32), 'probe_bd_set_refitting': ([P, P], None),
    'probe_bd_name': ([P], ctypes.c_char_p), 'probe_bd_home': ([], P), 'probe_bd_hooks': ([], None),
    'probe_bd_unhook': ([], None), 'probe_bd_log': ([U64P, I32], I32), 'probe_bd_appearance': ([P], P),
    'probe_bd_scenario_time': ([F], None), 'probe_ar_block_put': ([P, I32, I32], None),
}


class Buildings(TerrObjs):
    def __init__(self, rng):
        super().__init__(rng)
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        sides.bind(self.probe)
        o = self.o
        self.blog = []          # the original's stand-ins' log of the marines, the alarm and the salvage
        self.buildings = []
        self.sensors = None
        self.teams = []

        def blog(entry, value=0):
            self.blog.append(entry)
            return value
        for addr in MARINES.values():
            o.stub_function(addr, lambda o: blog((40, o.ecx)), 0)
        o.stub_function(TRIGGER_ALARM, lambda o: blog((41, o.ecx, o.arg(0), o.arg(1))), 8)
        o.stub_function(REMOVE_SALVAGE, lambda o: blog((42, o.arg(0), o.arg(1))), 8)

        # The sounds: none plays (the port has no sound system; the original's answers -1, as with sound off).
        def play_sample(o):
            self.sounds += 1
            return 0xffffffff
        o.stubs[fx.PLAY_SAMPLE] = (play_sample, 0x14)  # (test_effects.py's stub, its answer changed: one hook)

    # The sides (sides.py): the three teams in TeamTable, the home team the world's stand-in; the sensor manager.
    def make_sides(self):
        self.inner = new_team(self, 0, 1, MAX_SENSORS)
        self.clan = new_team(self, 1, -1, MAX_SENSORS)
        self.allied = new_team(self, 2, 0, MAX_SENSORS)
        self.teams = [self.inner, self.clan, self.allied]
        home = self.probe.probe_bd_home()
        if not home:
            raise Fail('the port has no home team (test bug)')
        self.pair(self.team, home)
        set_teams(self, self.teams, self.clan, self.inner, self.allied, self.team)
        self.sensors = Sensors(self)

    def compare_sides(self, what):
        for team, name in zip(self.teams, ('the Inner Sphere', 'the Clans', 'the allies')):
            compare_team_bytes(self, team, f'{what}: {name}')
        self.sensors.compare_fields(what)
        for s in self.sensors.sensors:
            owner = self.o.r32(s + 4)
            if owner == 0 or owner in self.kind:
                self.sensors.compare(s, what)

    def free_sensors(self):
        return self.sensors.fields()[0][0]

    # The world past test_terrobjs.py's: the mission's clock.
    def piece_world(self):
        mp = super().piece_world()
        t = f32(self.rng.choice((0.0, 5.0, self.rng.uniform(0, 600))))
        self.o.write(SCENARIO_TIME, struct.pack('<f', t))
        self.probe.probe_bd_scenario_time(t)
        return mp

    # The objects.
    def add_object(self, addr, port, what):
        kind = self.probe.probe_bd_kind(port)
        if kind not in BUILDINGS:
            return super().add_object(addr, port, what)
        self.pair(addr, port)
        self.kind[addr] = kind
        self.settle_appearances(addr)
        return kind

    def port_image(self, addr):
        if self.kind[addr] not in BUILDINGS:
            return super().port_image(addr)
        img, ptrs = ctypes.create_string_buffer(0x140), (U64 * 12)()
        self.probe.probe_bd_get(self.o2p[addr], img, ptrs)
        return img.raw, list(ptrs)

    def appearances_of(self, addr):
        if self.kind[addr] not in BUILDINGS:
            return super().appearances_of(addr)
        return [(self.o.r32(addr + 0x88), self.probe.probe_bd_appearance(self.o2p[addr]) or 0)]

    def settle_appearances(self, addr):
        """As the base's; a building's tile frame (+0x90) too, the block's word till render writes it (before anything
        reads it); and its tile (+0x88) put in the port's block as the original's holds it (render reads it before
        it sets it, the first time)."""
        if self.kind[addr] == BUILDING:
            for block, port in self.appearances_of(addr):
                if block and block not in self.settled_apps:
                    self.o.write(block + 0x90, bytes(4))
                    if port:
                        self.probe.probe_ar_block_put(port, 0x88, s32(self.o.r32(block + 0x88)))
        super().settle_appearances(addr)

    def compare_appearance(self, addr, block, port, what):
        if self.kind.get(addr) not in BUILDINGS:
            return super().compare_appearance(addr, block, port, what)
        o, size = self.o, APPEARANCE_SIZE[self.kind[addr]]
        if bool(block) != bool(port):
            raise Fail(f'{what}: original {block:#x}, port {port:#x}')
        if not block:
            return
        orig = bytearray(o.read(block, size))
        img = ctypes.create_string_buffer(0x200)
        self.probe.probe_ar_image(port, img)
        got = bytearray(img.raw[:size])
        owner = struct.unpack_from('<I', orig, 0x10)[0]
        if owner != addr:
            raise Fail(f'{what}: its object: {owner:#x}, not {addr:#x}')
        orig[0:4], orig[0x10:0x14] = bytes(4), bytes(4)
        orig[0x65:0x68] = bytes(3)
        table = struct.unpack_from('<I', orig, 0x68)[0]
        orig[0x68:0x6c] = struct.pack('<I', int(table != 0))
        if orig != got:
            k = next(i for i in range(size) if orig[i] != got[i]) & ~3
            raise Fail(f'{what}: +{k:#x}: original {orig[k:k + 4].hex()}, port {got[k:k + 4].hex()} (original '
                       f'{orig.hex()}, port {got.hex()})')

    def compare_object(self, addr, what, unset=()):
        kind = self.kind[addr]
        if kind not in BUILDINGS:
            return super().compare_object(addr, what, unset)
        o, p = self.o, self.probe
        for i, (block, port) in enumerate(self.appearances_of(addr)):
            self.compare_appearance(addr, block, port, f'{what}: appearance {i}')
        size = fx.SIZES[kind]
        orig = o.read(addr, size)
        img, ptrs = self.port_image(addr)
        pointers = {**fx.POINTERS, **CLASS_POINTERS[kind]}
        floats = fx.FLOATS + CLASS_FLOATS[kind]
        padding = set(fx.PADDING) | PADDING[kind]
        for off in range(4, size, 4):
            if off in unset:
                continue
            a = struct.unpack_from('<I', orig, off)[0]
            if off in pointers:
                k = pointers[off]
                c = ptrs[k]
                if k == 0:
                    c = p.probe_ot_block(c) if c else 0
                elif c:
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
                if off + b not in padding and orig[off + b] != img[off + b]:
                    raise Fail(f'{what}: +{off + b:#x}: original {orig[off:off + 4].hex()}, port '
                               f'{img[off:off + 4].hex()}')
        name_at = BLOCKS[kind][1]
        name = o.r32(addr + name_at)
        if name:
            text = bytes(o.read(name, 256)).split(b'\0')[0]
            self.check(f'{what}: its name', text, p.probe_bd_name(self.o2p[addr]) or b'')
        typ = o.r32(addr + 0x14)
        if typ:
            a, c = o.r32(typ + 0x20), p.probe_to_type_extent(self.o2p[addr])
            if not close(fl(a), fl(c)):
                raise Fail(f'{what}: the type\'s extent radius: original {fl(a)!r}, port {fl(c)!r}')

    def set_object(self, addr, image):
        kind = self.kind[addr]
        if kind not in BUILDINGS:
            return super().set_object(addr, image)
        size = fx.SIZES[kind]
        orig = bytearray(self.o.read(addr, size))
        keep = {**fx.POINTERS, **CLASS_POINTERS[kind]}.keys() | set(BLOCKS[kind])
        for off in range(4, size, 4):
            if off not in keep:
                orig[off:off + 4] = image[off:off + 4]
        orig[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr))  # (an id a hit chunk packs)
        self.o.write(addr, orig)
        self.probe.probe_bd_set(self.o2p[addr], bytes(orig) + bytes(0x140 - size))

    def settle(self, addr):
        if self.kind[addr] not in BUILDINGS:
            return super().settle(addr)
        orig = bytearray(self.o.read(addr, fx.SIZES[self.kind[addr]]))
        img = self.port_image(addr)[0]
        for off in UNSET[self.kind[addr]]:
            orig[off:off + 4] = img[off:off + 4]
        for off in PADDING[self.kind[addr]]:
            orig[off] = img[off]
        orig[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr))
        self.o.write(addr, bytes(orig))
        self.probe.probe_bd_set(self.o2p[addr], bytes(orig) + bytes(0x140 - len(orig)))

    def random_building(self, addr):
        """A building's fields at random, as play leaves them."""
        r, o = self.rng, self.o
        kind = self.kind[addr]
        img = bytearray(o.read(addr, fx.SIZES[kind]))
        struct.pack_into('<i', img, 0x24, r.choice((0, 1, 1)))  # field24
        struct.pack_into('<i', img, 0x28, r.choice((0, 0, 1)))  # selected
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 2)))  # status
        if r.random() < 0.2:
            struct.pack_into('<f', img, 0x38, f32(r.choice((20.0, 40.0, 60.0, r.uniform(0, 100)))))  # tonnage
        if r.random() < 0.3:
            struct.pack_into('<f', img, 0x48, f32(r.choice((0.0, 1.0, r.uniform(0, 30)))))  # damage
        if NAN_RNG.random() < 0.05:  # (the hit tests' 0x41 level senses, MC1-373)
            struct.pack_into('<f', img, 0x48, float('nan'))
        if r.random() < 0.2:
            struct.pack_into('<f', img, 0x50, f32(r.choice((0.0, r.uniform(0, 600)))))  # collisionFreeTime
        if NAN_RNG.random() < 0.05:  # (handleCollision's C0 free-time test, MC1-373)
            struct.pack_into('<f', img, 0x50, float('nan'))
        struct.pack_into('<2f', img, 0x54, f32(r.uniform(-50, 700)), f32(r.uniform(-50, 500)))  # screenPos
        img[0x5c] = (img[0x5c] & ~8) | (8 if r.random() < 0.15 else 0)  # captured
        struct.pack_into('<i', img, 0x60, r.choice((self.turn, self.turn - 1, self.turn - 3, 0)))  # windowsVisible
        if r.random() < 0.3:
            struct.pack_into('<if', img, 0x78, r.randrange(0, 12), f32(r.choice((0.0, r.uniform(0, 0.1)))))  # blip
        struct.pack_into('<i', img, 0x84, r.choice((0, 0, 0, 0, 1)))  # justCreated
        if r.random() < 0.2:
            struct.pack_into('<ii', img, 0x8c, r.randrange(-40, 40), r.randrange(-40, 40))  # pixel offset
        if r.random() < 0.2:
            block, vertex = self.random_place()
            struct.pack_into('<ii', img, 0x94, vertex, block)
        struct.pack_into('<i', img, 0xc8, r.choice((0, 0, 1)))  # onFire
        if r.random() < 0.3:
            struct.pack_into('<f', img, 0xd0, f32(r.choice((0.0, r.uniform(0, 6)))))  # burnTime
        if kind == BUILDING:
            if r.random() < 0.2:
                img[0xd4] = r.choice((0, 0, 1, 3, 9, 10, 11, 15))  # tile
            struct.pack_into('<i', img, 0xe0, r.choice((0, 0, 1)))  # captureable
            if r.random() < 0.1:
                img[0xe8] = r.choice((0xff, 0, 1, 5))  # commanderId
        else:
            struct.pack_into('<iii', img, 0xd8, r.choice((0, 0, 1)), r.choice((0, 0, 1)), r.choice((0, 1)))
            struct.pack_into('<i', img, 0x110, r.choice((0, 0, 1)))  # captureable
            if r.random() < 0.1:
                img[0x114] = r.choice((0xff, 0, 1, 5))
            if r.random() < 0.2:
                struct.pack_into('<ii', img, 0x12c, r.choice((0, 1)), r.choice((0, 1)))  # canRefit, mechBay
        return bytes(img)

    def type_field(self, addr, name, word):
        """A field of the building's type set on both sides (TYPE_FIELDS' name)."""
        off = TYPE_FIELDS[self.kind[addr]][name]
        self.o.u32(self.o.r32(addr + 0x14) + off, word & 0xffffffff)
        if not self.probe.probe_bd_type_field(self.o2p[addr], off, word & 0xffffffff):
            raise Fail(f'the type field {name} (+{off:#x}): not set in the port (test bug)')

    def random_type(self, addr, fires, lights):
        """Its type's DmgLevel, BlownEffectId (none, a fire, a light), sounds or burning at random."""
        r = self.rng
        roll = r.random()
        if roll < 0.3:
            self.type_field(addr, 'dmg', r.choice((0, 1, 5, 12, 40, 200)))
        elif roll < 0.6:
            self.type_field(addr, 'blown', r.choice((-1, -1, r.choice(fires), r.choice(fires), r.choice(lights))))
        elif roll < 0.75:
            self.type_field(addr, r.choice(('normal', 'damage')), r.choice((-1, 3, 7)))
        elif roll < 0.9:
            self.type_field(addr, 'burn', bits(f32(r.choice((0.0, 0.05, 1.0, 5.0)))))
            self.type_field(addr, 'per', bits(f32(r.choice((0.0, 1.0, 4.0, 30.0)))))
        elif self.kind[addr] == TBUILD:
            self.type_field(addr, 'refit', r.choice((0, 1)))
        self.counts['types drawn'] = self.counts.get('types drawn', 0) + 1

    def blocks_left(self, before):
        """As the base's; a building's init that failed (its appearance not a building's) leaves the appearance it
        made in its heap too."""
        n = len(self.left_objects)
        super().blocks_left(before)
        for b in self.left_objects[n:]:
            if self.o.r32(b) in VTABLES and self.o.r32(b + 0x88):
                self.left_appearances.append(self.o.r32(b + 0x88))

    def sensor_of(self, a):
        return self.o.r32(a + (0xdc if self.kind[a] == BUILDING else 0x10c))

    def free_up(self, what, low=8):
        """Buildings off the lists with a sensor deleted till `low` sensors are free (the data's buildings would take
        all 65)."""
        while self.free_sensors() < low:
            gone = [a for a in self.buildings if a in self.kind and self.sensor_of(a) and self.deletable(a)]
            if not gone:
                return
            self.delete(gone[0])
            self.compare_all(f'{what}: {gone[0]:#x} deleted for its sensor')
            self.counts['deleted for a sensor'] = self.counts.get('deleted for a sensor', 0) + 1

    def new_building(self, kind, what, ident=None, listed=0.7):
        """A building made (its type's sensor and team drawn first, from a live one of the type), settled, placed and
        mostly updated, on its block's list at `listed`."""
        r, p = self.rng, self.probe
        ident = ident if ident is not None else r.choice(self.idents[kind])
        same = [a for a in self.buildings if a in self.kind and self.ident_of.get(a) == ident]
        if same:
            a = same[0]
            plenty = self.free_sensors() > 12
            self.type_field(a, 'range', bits(f32(r.choice((-1.0, -1.0, -1.0, 200.0, 0.0, -0.5) if plenty else
                                                          (-1.0,)))))
            self.type_field(a, 'team', r.choice((-1, -1, 0, 1, 2, -2, -3, -4)))  # (3 and past: the unit test's)
        elif self.free_sensors() < 2:
            return 0  # (its type unknown: it could ask for a sensor)
        a = self.create(ident, what, unset=UNSET[kind])
        if not a:
            return 0
        self.ident_of[a] = ident
        self.compare_log(what)
        self.compare_blog(what)
        self.settle(a)
        self.compare_object(a, f'{what}: settled')
        self.buildings.append(a)
        self.pieces.append(a)  # (test_terrobjs.py's follow_fires: its fire at +0xcc)
        if kind == BUILDING and r.random() < 0.5:
            # Its tile as the object block manager gives it (the record's high four bits).
            img = bytearray(self.o.read(a, fx.SIZES[kind]))
            img[0xd4] = r.choice((0, 1, 2, 3, 5, 9, 10, 10, 11, 15))
            self.set_object(a, bytes(img))
        block, vertex = self.random_place()
        self.call_fn(a, 9, f'{what}: placed', r.randrange(-30, 30), r.randrange(-30, 30), vertex, block)
        if r.random() < 0.7:
            self.call_fn(a, 0, f'{what}: its first update')
        if r.random() < listed:
            node, pn = self.block_lists[block]
            self.call(QUEUE_ADD_NODE, ecx=node, args=(a,))
            p.probe_art_list_add(pn, self.o2p[a])
            self.on_block_lists.add(a)
        self.counts[f'{fx.NAMES[kind]}s made'] = self.counts.get(f'{fx.NAMES[kind]}s made', 0) + 1
        return a

    # The logs and the comparisons.
    def compare_blog(self, what):
        out = (U64 * 4096)()
        n = self.probe.probe_bd_log(out, 4096)
        words, port, k = list(out)[:n], [], 0
        while k < n:
            m = words[k]
            e = words[k + 1:k + 1 + m]
            if e[0] in (40, 42):
                e = [e[0], self.p2o.get(e[1], 0xbad)] + e[2:]
            port.append(tuple(e))
            k += 1 + m
        orig, self.blog = self.blog, []
        for x in orig:
            self.counts[f'log {x[0]}'] = self.counts.get(f'log {x[0]}', 0) + 1
        self.check(f'{what}: the marines\', alarm\'s and salvage\'s log', [tuple(hex(v) for v in x) for x in orig],
                   [tuple(hex(v) for v in x) for x in port])

    def compare_all(self, what, objects=None):
        super().compare_all(what, objects)
        self.compare_blog(what)
        for a in (objects if objects is not None else list(self.kind)):
            if a in self.kind and self.kind[a] in BUILDINGS:
                self.compare_object(a, f'{what}: {fx.NAMES[self.kind[a]]} {a:#x}')
        if self.sensors:
            self.compare_sides(what)

    def heap_memory(self, what, oh, ph, masks=()):
        """As the base's, less the sides' blocks: the teams' tables' slack in systemHeap, the sensor manager and its
        sensors in objectCache (compared apart)."""
        if oh == self.sys_orig:
            masks = list(masks) + [m for team in self.teams for m in table_slack(self, team)]
        elif self.sensors and oh == self.o.r32(OBJECT_CACHE):
            masks = list(masks) + self.sensors.blocks()
        super().heap_memory(what, oh, ph, masks)

    # Calls on both sides.
    def call_fn(self, addr, fn, what, *args):
        """fn on both sides with `args`, compared after: the answer (where it has one) and every object. Returns the
        original's answer."""
        o, p = self.o, self.probe
        kind = self.kind[addr]
        if kind not in BUILDINGS:
            return super().call_fn(addr, fn, what, *args)
        words, orig_args, out = [0] * 11, (), None
        if fn == 2:
            orig_args = (o.r32(EYE),)
        elif fn == 5:
            ev = o.alloc(0x48)
            o.write(ev, struct.pack('<iiii', args[0], 0, 0, args[1]) + bytes(0x38))
            words[:2], orig_args = [args[0] & 0xffffffff, args[1] & 0xffffffff], (ev,)
        elif fn == 6:
            out = o.alloc(8)
            o.write(out, struct.pack('<ii', args[0], args[1]))
            words[:2], orig_args = [args[0] & 0xffffffff, args[1] & 0xffffffff], (out, out + 4)
        elif fn == 7:
            attacker, master, damage, where, angle, given, chunk = args
            block = 0
            if given:
                block = o.alloc(0x14)
                o.write(block, struct.pack('<IIfIf', attacker, master & 0xffffffff, damage, where & 0xffffffff, angle))
            words[:7] = [self.o2p[attacker] if attacker else 0, master & 0xffffffff, bits(damage),
                         where & 0xffffffff, bits(angle), given, chunk]
            orig_args = (block, chunk)
        elif fn == 9:
            v = [f32(x) for x in args]
            at = o.alloc(0x10)
            o.write(at, struct.pack('<4f', *v))
            words[:4], orig_args = [bits(x) for x in v], (at, at + 8)
        elif fn in (10, 17, 22):
            words[0], orig_args = bits(f32(args[0])), (bits(f32(args[0])),)
        elif fn == 12:
            words[0], orig_args = self.o2p[args[0]], (addr, args[0])
        elif fn == 13:
            orig_args = (addr, 0)
        elif fn == 15:
            out = o.alloc(0x24)
            orig_args = (out,)
        elif fn == 16:
            v = [f32(x) for x in args]
            at = o.alloc(0x24)
            o.write(at, struct.pack('<9f', *v))
            words[:9], orig_args = [bits(x) for x in v], (at,)
        elif fn in (19, 25):
            words[0], orig_args = args[0] & 0xffffffff, (args[0] & 0xffffffff,)
        elif fn == 20:
            team, rng_, set_team = args
            words[:3] = [self.o2p[team] if team else 0, bits(f32(rng_)), set_team]
            orig_args = (team, bits(f32(rng_)), set_team)
        res = (U64 * 9)()
        fatal = False
        try:
            if fn in TYPE_FUNCTIONS:
                a = self.call(FUNCTIONS[kind][fn], ecx=o.r32(addr + 0x14), args=orig_args)
            else:
                a = self.call(FUNCTIONS[kind][fn], ecx=addr, args=orig_args)
                if fn == 21:
                    a = bits(float(o.st0()))
        except GameEnded:
            fatal, a = True, None
        if not p.probe_bd_call(self.o2p[addr], fn, (U64 * 11)(*words), res):
            raise Fail(f'{what}: fn {fn}: not a {fx.NAMES[kind]}\'s in the probe (test bug)')
        name = f'{what}: {fx.NAMES[kind]} {addr:#x} fn {fn}'
        if fatal:
            self.fatal_settle(addr, name)
            return None
        self.compare_all(name)  # (first: what differs there tells why an answer does)
        if fn in ANSWERS:
            self.check(f'{name}: the answer', s32(a), s32(res[0]))
        elif fn == 21:
            if not close(fl(a), fl(res[0])):
                raise Fail(f'{name}: original {fl(a)!r}, port {fl(res[0])!r}')
        elif fn == 11:
            self.check(f'{name}: the appearance', hex(a), hex(res[0]))
        elif fn == 6:
            self.check(f'{name}: block and vertex', list(struct.unpack('<ii', o.read(out, 8))),
                       [s32(res[0]), s32(res[1])])
        elif fn == 15:
            got = struct.unpack('<9f', o.read(out, 0x24))
            if not all(close(x, fl(y)) for x, y in zip(got, res)):
                raise Fail(f'{name}: original {got}, port {[fl(w) for w in res[:9]]}')
        self.counts[(kind, fn)] = self.counts.get((kind, fn), 0) + 1
        return a

    def delete(self, addr):
        """As the base's; a building off the pieces (follow_fires reads theirs) and the buildings too, and its
        appearances' blocks no longer settled (a new appearance can take one)."""
        self.settled_apps -= {block for block, _ in self.appearances_of(addr)}
        super().delete(addr)
        self.pieces = [a for a in self.pieces if a != addr]
        self.buildings = [a for a in self.buildings if a != addr]  # (its address may be a new building's later)

    def deletable(self, a):
        """Not on a list, no fire of its own and owner of none."""
        o = self.o
        return a not in self.listed() and not o.r32(a + 0xcc) and \
            not any(o.r32(f + 0xa0) == a for f in self.fires if f in self.kind)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 1500
    start = time.time()
    rng = random.Random(9007)
    t = Buildings(rng)
    o, p = t.o, t.probe
    counts = t.counts
    t.ident_of = {}
    try:
        lights, colliders = terrobj_world(t, rng, PACKET_KIND)
        t.make_sides()
        p.probe_bd_hooks()
        t.compare_all('the sides made')

        # Every packet twice: the first off the lists (its type loaded: the second's drawn from it), buildings with
        # a sensor deleted when few are left.
        for k in BUILDINGS:
            for ident in t.idents[k]:
                t.piece_world()
                t.new_building(k, f'{fx.NAMES[k]} {ident}', ident, listed=0)
                t.piece_world()
                t.new_building(k, f'{fx.NAMES[k]} {ident} again', ident, listed=0.5)
                t.free_up(f'{fx.NAMES[k]} {ident}')
        for ident in t.idents[FIRE]:
            t.piece_world()
            a = t.create(ident, f'fire {ident}', unset=(0x88,))
            if a:
                t.settle(a)
                t.compare_all(f'fire {ident}: made')
        t.compare_heaps('after createObject')

        for r in range(rounds):
            t.piece_world()
            what = f'round {r}'
            live = [a for a in t.buildings if a in t.kind]
            fires = [a for a in t.fires if a in t.kind]
            roll = rng.random()
            if roll < 0.03 or len(live) < 10:
                k = rng.choice(BUILDINGS)
                t.free_up(what)
                t.new_building(k, f'{what}: a new {fx.NAMES[k]}')
                continue
            if roll < 0.08:
                # A render pass: up to 60 buildings and every fire, the draw list compared.
                t.reset_list()
                live = rng.sample(live, min(60, len(live)))
                for a in live:
                    t.place_vertex(a)
                    if rng.random() < 0.5:
                        t.reveal_about(a)
                    t.fire_contact(a)
                for a in live + fires:
                    if t.kind[a] == FIRE:
                        t.fire_contact(a)
                    t.call_fn(a, 1, f'{what}: render pass')
                counts['render passes'] = counts.get('render passes', 0) + 1
                t.compare_draw_list(f'{what}: render pass')
                continue
            if roll < 0.11:
                t.random_type(rng.choice(live), t.idents[FIRE], lights)
                continue
            if roll < 0.12:
                gone = [a for a in live if t.deletable(a)]
                if gone:
                    a = rng.choice(gone)
                    t.delete(a)
                    t.compare_all(f'{what}: building {a:#x} deleted')
                    counts['deleted'] = counts.get('deleted', 0) + 1
                continue
            if fires and roll < 0.3:
                # The fires: one reaching a building (handleCollision), a block's list (handleStaticCollision),
                # their burning (update, render, finishFireNow, addTimeLeftToBurn).
                addr = rng.choice(fires)
                fn = rng.choice((12, 12, 12, 5, 5, 0, 0, 1, 8, 9))
                args = ()
                if fn == 12:
                    args = (rng.choice(live),)
                elif fn == 9:
                    args = (rng.choice((2.0, 15.0, rng.uniform(-3, 8))),)
                if fn == 1:
                    t.reset_list()
                t.call_fn(addr, fn, what, *args)
                if fn == 1:
                    t.compare_draw_list(f'{what}: fire {addr:#x} render')
                continue
            addr = rng.choice(live)
            kind = t.kind[addr]
            if rng.random() < 0.3:
                t.set_object(addr, t.random_building(addr))
            if rng.random() < 0.3:
                t.reveal_about(addr)
            if rng.random() < 0.3:
                t.place_vertex(addr)
            if rng.random() < 0.2:
                t.fire_contact(addr)
            if kind == TBUILD and rng.random() < 0.05:
                unit = rng.choice((0, rng.choice(colliders)))
                o.u32(addr + 0x134, unit)
                p.probe_bd_set_refitting(t.o2p[addr], t.o2p[unit] if unit else None)
            if rng.random() < 0.05:
                # The type's extent: none (-1) for the next first update to measure, or as it was.
                typ = o.r32(addr + 0x14)
                v = f32(rng.choice((-1.0, 0.0, rng.uniform(0, 60))))
                o.write(typ + 0x20, struct.pack('<f', v))
                p.probe_to_set_type_extent(t.o2p[addr], v)
            fn = rng.choice(list(FUNCTIONS[kind]) + [0, 0, 1, 1, 1, 2, 7, 7, 7, 7, 10, 10, 12, 12, 20, 19, 18])
            args = ()
            if fn == 26 and t.sensor_of(addr):
                continue  # (init() on a building with a sensor: the sensor lost)
            if fn == 5:
                args = (rng.choice((0, 0, 0, 2)), rng.choice((0x1c, 0x1d, 0x1e, 0x1f, 0, 0x20)))
            elif fn == 6:
                args = (rng.randrange(-2, 50), rng.randrange(-2, 50))
            elif fn == 7:
                attacker = rng.choice(colliders)
                img = bytearray(o.read(attacker, fx.SIZES[LIGHT]))
                struct.pack_into('<i', img, 4, rng.choice((2, 3, 4, 8, 6, 0x10, 0)))
                t.set_object(attacker, bytes(img))
                damage = f32(rng.choice((0.0, 1.0, 10.0, netchunks.quarter(rng.uniform(0, 40)))))
                args = (attacker, rng.randrange(-2, 60), damage,
                        rng.choice((-1, 0, 3)), f32(rng.uniform(-180, 180)), int(rng.random() < 0.95),
                        netchunks.chunk_flag(rng, o, damage))
            elif fn == 9:
                block, vertex = t.random_place()
                args = (rng.uniform(-40, 40), rng.uniform(-40, 40), vertex + rng.choice((0.0, 0.4, 0.6)), block)
            elif fn == 10:
                args = (rng.choice((15.0, 10.0, 2.0, rng.uniform(-2, 8))),)
            elif fn == 12:
                collider = rng.choice(colliders)
                img = bytearray(o.read(collider, fx.SIZES[LIGHT]))
                struct.pack_into('<i', img, 4, rng.choice((2, 3, 4, 5, 6, 7, 8, 0x10, 0x15, 0)))
                struct.pack_into('<f', img, 0x50, f32(rng.choice((0.0, rng.uniform(0, 600)))))
                t.set_object(collider, bytes(img))
                args = (collider,)
            elif fn == 16:
                args = tuple(rng.uniform(-1, 1) for _ in range(9))
            elif fn == 17:
                args = (rng.choice((0.0, 3.0, 15.0, 16.5, 40.0, rng.uniform(-2, 30))),)
            elif fn == 19:
                args = (rng.choice((-1, 0, 1, 2, 5)),)
            elif fn == 20:
                plenty = t.free_sensors() > 12
                has = t.sensor_of(addr)
                team = rng.choice(t.teams + [0])
                rng_ = rng.choice((-1.0, -2.0, 0.0, 150.0, rng.uniform(0, 400))) if plenty or has else -1.0
                args = (team, rng_, rng.choice((0, 1)))
            elif fn == 22:
                args = (rng.choice((0.0, 1.0, 5.0, 500.0, rng.uniform(0, 30))),)
            elif fn == 25:
                args = (rng.choice((-1, 0, 3, 200)),)
            if fn == 1:
                t.reset_list()
            t.call_fn(addr, fn, what, *args)
            if fn == 1:
                t.compare_draw_list(f'{what}: {fx.NAMES[kind]} {addr:#x} render')
            if r % 200 == 199:
                t.compare_heaps(f'after {what}')
        t.compare_heaps('the end')
        # Every fire not on a list let go (its light with it; the buildings it burns told first, killFireObject, as
        # its end tells them), then every building not on one that owns no fire left.
        listed = t.listed()
        for f in dict.fromkeys(f for f in t.fires if f in t.kind and f not in listed):  # (an address reused: once)
            for b in [b for b in t.buildings if b in t.kind and o.r32(b + 0xcc) == f]:
                t.call_fn(b, 8, f'the end: fire {f:#x}\'s building')
            t.delete(f)
            t.compare_all(f'{f:#x} deleted')
            counts['deleted'] = counts.get('deleted', 0) + 1
        fires = [f for f in dict.fromkeys(t.fires) if f in t.kind]
        for a in [a for a in t.buildings if a in t.kind and a not in listed]:
            if any(o.r32(f + 0xa0) == a for f in fires):
                continue
            t.delete(a)
            t.compare_all(f'{a:#x} deleted')
            counts['deleted'] = counts.get('deleted', 0) + 1
        t.compare_heaps('the end, deleted')
        p.probe_bd_unhook()
        p.probe_to_unhook()
        p.probe_tr_unhook()
        p.probe_fx_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e} (after {counts})')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), after {counts}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: {sum(len(t.idents[k]) for k in BUILDINGS)} building and tree building packets made as the '
                 f'original; {rounds} rounds ({fns}); {t.sounds} sounds; {time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
