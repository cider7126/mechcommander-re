"""Turrets, part 1 (docs/turrets.md, MC1-184): a turret made, placed, seen, drawn, burned and hit against the original
x86 on test_terrobjs.py's world (test_trains.py's: Achilles, the fires, the TBlk lists, the map's cells).

    .venv/bin/python tests/differential/test_turrets.py [rounds]

createObject for every Turret packet (OBJECT2.PAK kind 0x15), twice; each placed (setTerrainPosition: a block and a
vertex of the map), mostly given its first update (where it stands; its appearance's first frame), mostly put on its
block's TBlk list. Compared after each: the turret's block, every byte of the original's turret (its fire and target by
what they name; its appearance's and its name's blocks), its appearance's bytes (its haze table as there or not), its
name's text, the type's extent radius, NextIdNumber.

Then `rounds` random rounds: new turrets; the turrets' fields drawn at random (side, status, damage, the facing, what
they have seen, where they stand, the target: a light standing as a unit, in range or out); update (the target let go
when out of reach, the turn toward it, the appearance's combat mode, the weapon's gate), render, isVisible, kill,
handleEvent, getBlockAndVertexNumber, handleWeaponHit, killFireObject, setTerrainPosition, lightOnFire,
getAppearance, isRevealed, enemyRevealed, setAlignment, init(), isBuilding, getPositionFromHS, the type's
handleCollision (MC1-353: a light standing as each class, its side, status and place drawn, the turret's side, +0x118
and target drawn, now and then a network server or client; every block reached); the type's DmgLevel,
BlownEffectId (none, a fire, a light), explosion and the fire and center offsets drawn; render passes (the draw list
compared). After each: the answer, every turret's and fire's bytes, the hooks' log (isWeaponReady, fireWeapon and the
weapon fire chunks: part 2's, stood in for on both sides), what was put on objectList's first list, the random seed; the
heaps every 200 rounds and at the end.

Not asked here: a turret that hasn't seen its side (update's markSeen needs the terrain object: the test sets both
sides seen), a turret with a smoke (nothing makes one yet), the awake == 0 branch of update (getAwake answers 1 for
a turret). Not asked (the original's crashes, the port's FIX (A)s: tests/test_turrets_bounds.cpp): no map or a
vertex off it, no appearance, no type of appearances, a target with no position.
"""
import ctypes
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UC_HOOK_CODE, UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP  # noqa: E402

import netchunks  # noqa: E402
import test_effects as fx  # noqa: E402
from appearance import EYE  # noqa: E402
from fastfiles import s32  # noqa: E402
from objtypes import GameEnded  # noqa: E402
from original import finish  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402
from test_effects import OBJECT_CACHE, I32, P, U32, U64, close, fl  # noqa: E402
from test_terrobjs import FIRE, LIGHT, QUEUE_ADD_NODE, TerrObjs, terrobj_world  # noqa: E402

TURRET = 15
fx.NAMES.update({TURRET: 'turret'})
fx.SIZES.update({TURRET: 0x168})
fx.APPEARANCE_AT.update({TURRET: 0x88})
fx.DELETING_DTOR.update({TURRET: 0x0069db20})
PACKET_KIND = {TURRET: 0x15, FIRE: 5}
FUNCTIONS = {0: 0x0069e080, 1: 0x006a0cd0, 2: 0x0069e010, 3: 0x0069dae0, 5: 0x006a09c0, 6: 0x0069db00,
             7: 0x006a15c0, 8: 0x0069da70, 9: 0x0069da80, 10: 0x006a0a20, 11: 0x0069dad0, 14: 0x006a0b10,
             15: 0x006a0bf0, 19: 0x006a09a0, 26: 0x0069da60, 29: 0x0069daf0, 30: 0x0069edc0,
             31: 0x0069de70}
ANSWERS = (0, 2, 3, 5, 7, 14, 15, 29, 31)
MPLAYER = 0x007a9e2c
# TurretType::handleCollision's basic blocks (each start, jump target and the instruction after a conditional jump).
COLLISION_BLOCKS = (0x69de70, 0x69de7f, 0x69de89, 0x69de94, 0x69deab, 0x69dedc, 0x69df06, 0x69df0a, 0x69df13,
                    0x69df1f, 0x69df24, 0x69df2d, 0x69df3f, 0x69df79, 0x69df8d, 0x69df9b, 0x69dfa9, 0x69dfe3,
                    0x69dfe9)
# The image's pointers past BigGameObject's (probe_tu_get's order): its fire, its target, its smoke.
CLASS_POINTERS = {0xcc: 7, 0x104: 8, 0x114: 9}
BLOCKS = (0x88, 0xf4)  # the appearance's, the name's (compared as words, left unset)
CLASS_FLOATS = (0xbc, 0xc0, 0xc4, 0xd8, 0x10c)
# Left by createInstance as objectCache's block held them (the port's: 0). +0xf0 the port takes from the block (MC1-426):
# the fill on a fresh block, as the original; a reused one held the earlier object's word in the original (MC1-427).
UNSET = (0x8c, 0x90) + tuple(range(0xa4, 0xc8, 4)) + (0xf0, 0x110) + tuple(range(0x128, 0x168, 4))
GV_SIZE, PU_SIZE = 0x98, 0x78
TYPE_FIELDS = dict(explosion=0x14, dmg=0x30, blown=0x38, edmg=0x50, erad=0x54, fox=0x70, foy=0x74, cx=0x78, cy=0x7c)

U64P = ctypes.POINTER(U64)
SIGNATURES = {
    'probe_tu_kind': ([P], I32), 'probe_tu_get': ([P, ctypes.c_char_p, U64P], None),
    'probe_tu_set': ([P, ctypes.c_char_p], None), 'probe_tu_set_target': ([P, P], None),
    'probe_tu_call': ([P, I32, U64P, U64P], I32), 'probe_tu_network': ([I32, I32], None), 'probe_tu_type_field': ([P, I32, U32], I32),
    'probe_tu_appearance': ([P], P), 'probe_tu_haze': ([P], I32), 'probe_tu_name': ([P], ctypes.c_char_p),
    'probe_gt_clear_elements': ([], None),
    'probe_ar_block_put': ([P, I32, I32], None),
}


class Turrets(TerrObjs):
    def __init__(self, rng):
        super().__init__(rng)
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.turrets = []
        self.samples = {}
        self.reached = set()
        for address in COLLISION_BLOCKS:
            o.uc.hook_add(UC_HOOK_CODE, lambda uc, a, s, _: self.reached.add(a), None, begin=address, end=address)

        # The sounds: counted by sample (the port has no sound system; the original's answers -1, as with sound off).
        def play_sample(o):
            self.sounds += 1
            k = f'sample {o.arg(0):#x}'
            self.samples[k] = self.samples.get(k, 0) + 1
            return 0xffffffff
        o.stubs[fx.PLAY_SAMPLE] = (play_sample, 0x14)  # (test_effects.py's stub, its answer changed: one hook)

    def reset_list(self):
        """As the base's, the elements' memory emptied first on both sides (the original's region, the port's pool):
        an element that doesn't name itself keeps the bytes before it, which differ between them."""
        used = self.next_element - fx.ELEMENTS_AT
        if used > 0:
            self.o.write(fx.ELEMENTS_AT, bytes(used))
        self.probe.probe_gt_clear_elements()
        super().reset_list()

    # The objects.
    def add_object(self, addr, port, what):
        kind = self.probe.probe_tu_kind(port)
        if kind != TURRET:
            return super().add_object(addr, port, what)
        self.pair(addr, port)
        self.kind[addr] = kind
        self.settle_appearances(addr)
        return kind

    def port_image(self, addr):
        if self.kind[addr] != TURRET:
            return super().port_image(addr)
        img, ptrs = ctypes.create_string_buffer(0x168), (U64 * 12)()
        self.probe.probe_tu_get(self.o2p[addr], img, ptrs)
        return img.raw, list(ptrs)

    def appearances_of(self, addr):
        if self.kind[addr] != TURRET:
            return super().appearances_of(addr)
        return [(self.o.r32(addr + 0x88), self.probe.probe_tu_appearance(self.o2p[addr]) or 0)]

    def appearance_size(self, addr):
        return GV_SIZE if self.o.r32(addr + 0xe8) else PU_SIZE

    def haze_at(self, addr):
        return 0x84 if self.o.r32(addr + 0xe8) else 0x64

    def settle_appearances(self, addr):
        """A new appearance's bytes nothing writes (docs/appearance.md: a pop-up's +0x60, a ground vehicle's +0x84)
        put in the port's block as the original's holds them; the haze table (render writes it) none, as the port's."""
        if self.kind[addr] != TURRET:
            return super().settle_appearances(addr)
        for block, port in self.appearances_of(addr):
            if block and block not in self.settled_apps:
                if self.o.r32(addr + 0xe8):
                    self.o.write(block + 0x84, bytes(4))
                else:
                    self.o.write(block + 0x64, bytes(4))
                    if port:
                        self.probe.probe_ar_block_put(port, 0x60, s32(self.o.r32(block + 0x60)))
                self.settled_apps.add(block)

    def compare_appearance(self, addr, block, port, what):
        if self.kind.get(addr) != TURRET:
            return super().compare_appearance(addr, block, port, what)
        o = self.o
        if bool(block) != bool(port):
            raise Fail(f'{what}: original {block:#x}, port {port:#x}')
        if not block:
            return
        size, at = self.appearance_size(addr), self.haze_at(addr)
        orig = bytearray(o.read(block, size))
        img = ctypes.create_string_buffer(0x200)
        self.probe.probe_ar_image(port, img)
        got = bytearray(img.raw[:size])
        owner = struct.unpack_from('<I', orig, 0x10)[0]
        if owner != addr:
            raise Fail(f'{what}: its object: {owner:#x}, not {addr:#x}')
        haze = struct.unpack_from('<I', orig, at)[0]
        orig[0:4], orig[0x10:0x14], orig[at:at + 4] = bytes(4), bytes(4), bytes(4)
        got[at:at + 4] = bytes(4)
        if size == GV_SIZE:  # (the bytes a ground vehicle's appearance never writes: test_gvehicles.py's ACTOR_UNWRITTEN)
            for k in (0x54, 0x58, 0x7c):
                orig[k:k + 4], got[k:k + 4] = bytes(4), bytes(4)
        if orig != got:
            k = next(i for i in range(size) if orig[i] != got[i]) & ~3
            raise Fail(f'{what}: +{k:#x}: original {orig[k:k + 4].hex()}, port {got[k:k + 4].hex()} (original '
                       f'{orig.hex()}, port {got.hex()})')
        self.check(f'{what}: its haze table (+{at:#x})', int(haze != 0), self.probe.probe_tu_haze(self.o2p[addr]))

    def compare_object(self, addr, what, unset=()):
        if self.kind[addr] != TURRET:
            return super().compare_object(addr, what, unset)
        o, p = self.o, self.probe
        for i, (block, port) in enumerate(self.appearances_of(addr)):
            self.compare_appearance(addr, block, port, f'{what}: appearance {i}')
        orig = o.read(addr, 0x168)
        img, ptrs = self.port_image(addr)
        pointers = {**fx.POINTERS, **CLASS_POINTERS}
        floats = fx.FLOATS + CLASS_FLOATS
        for off in range(4, 0x168, 4):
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
                if off + b not in fx.PADDING and orig[off + b] != img[off + b]:
                    raise Fail(f'{what}: +{off + b:#x}: original {orig[off:off + 4].hex()}, port '
                               f'{img[off:off + 4].hex()}')
        name = o.r32(addr + 0xf4)
        if name:
            text = bytes(o.read(name, 256)).split(b'\0')[0]
            self.check(f'{what}: its name', text, p.probe_tu_name(self.o2p[addr]) or b'')
        typ = o.r32(addr + 0x14)
        if typ:
            a, c = o.r32(typ + 0x20), p.probe_to_type_extent(self.o2p[addr])
            if not close(fl(a), fl(c)):
                raise Fail(f'{what}: the type\'s extent radius: original {fl(a)!r}, port {fl(c)!r}')

    def set_object(self, addr, image):
        if self.kind[addr] != TURRET:
            return super().set_object(addr, image)
        orig = bytearray(self.o.read(addr, 0x168))
        keep = {**fx.POINTERS, **CLASS_POINTERS}.keys() | set(BLOCKS)
        for off in range(4, 0x168, 4):
            if off not in keep:
                orig[off:off + 4] = image[off:off + 4]
        orig[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr))  # (an id a hit chunk packs)
        self.o.write(addr, orig)
        self.probe.probe_tu_set(self.o2p[addr], bytes(orig))

    def set_target(self, addr, unit):
        self.o.u32(addr + 0x104, unit)
        self.probe.probe_tu_set_target(self.o2p[addr], self.o2p[unit] if unit else None)

    def settle(self, addr):
        if self.kind[addr] != TURRET:
            return super().settle(addr)
        orig = bytearray(self.o.read(addr, 0x168))
        img = self.port_image(addr)[0]
        for off in UNSET:
            orig[off:off + 4] = img[off:off + 4]
        # (what update marks seen for each side: set on both, the terrain object not in this world)
        struct.pack_into('<ii', orig, 0xf8, 1, 1)
        struct.pack_into('<i', orig, 0xf0, 0)  # no weapon ready, so no shot (test_turretfire.py's)
        orig[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr))
        self.o.write(addr, bytes(orig))
        self.probe.probe_tu_set(self.o2p[addr], bytes(orig))

    def random_turret(self, addr):
        """A turret's fields at random, as play leaves them."""
        r, o = self.rng, self.o
        img = bytearray(o.read(addr, 0x168))
        struct.pack_into('<i', img, 0x24, r.choice((0, 1, 1)))  # field24
        struct.pack_into('<i', img, 0x28, r.choice((0, 0, 1)))  # selected
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 2)))  # status
        if r.random() < 0.4:
            struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 1, 2)))  # alignment
        if r.random() < 0.3:
            level = s32(o.r32(o.r32(addr + 0x14) + 0x30))
            struct.pack_into('<f', img, 0x48, f32(r.choice((0.0, 1.0, level - 0.5, float(level),
                                                            r.uniform(0, level + 10)))))  # damage
        struct.pack_into('<2f', img, 0x54, f32(r.uniform(-50, 700)), f32(r.uniform(-50, 500)))  # screenPos
        struct.pack_into('<i', img, 0x60, r.choice((self.turn, self.turn - 1, 0)))  # windowsVisible
        if r.random() < 0.2:
            struct.pack_into('<if', img, 0x78, r.randrange(0, 12), f32(r.choice((0.0, r.uniform(0, 0.1)))))  # blip
        struct.pack_into('<i', img, 0x84, r.choice((0, 0, 0, 0, 1)))  # justCreated
        if r.random() < 0.2:
            struct.pack_into('<ii', img, 0x8c, r.randrange(-40, 40), r.randrange(-40, 40))  # pixel offset
        if r.random() < 0.15:
            block, vertex = self.random_place()
            struct.pack_into('<ii', img, 0x94, vertex, block)
        struct.pack_into('<i', img, 0xc8, r.choice((0, 0, 0, 1)))  # onFire
        struct.pack_into('<i', img, 0xd4, r.choice((0, 0, 0, 0, 1)))  # destroyed
        struct.pack_into('<f', img, 0xd8, f32(r.choice((0.0, r.uniform(-400, 400), r.uniform(-4, 4)))))  # facing
        struct.pack_into('<i', img, 0xe4, r.choice((0, 1)))  # fieldE4
        struct.pack_into('<ii', img, 0xf8, 1, 1)  # sawIS, sawClan
        struct.pack_into('<i', img, 0xf0, 0)  # fieldF0: no weapon ready, so no shot (test_turretfire.py's)
        return bytes(img)

    def type_field(self, addr, name, word):
        """A field of the turret's type set on both sides (TYPE_FIELDS' name)."""
        off = TYPE_FIELDS[name]
        self.o.u32(self.o.r32(addr + 0x14) + off, word & 0xffffffff)
        if not self.probe.probe_tu_type_field(self.o2p[addr], off, word & 0xffffffff):
            raise Fail(f'the type field {name} (+{off:#x}): not set in the port (test bug)')

    def random_type(self, addr, fires):
        r = self.rng
        roll = r.random()
        if roll < 0.25:
            self.type_field(addr, 'dmg', r.choice((0, 1, 5, 12, 40, 200, 2000)))
        elif roll < 0.5:
            self.type_field(addr, 'blown', r.choice((-1, -1, r.choice(fires), r.choice(fires),
                                                     r.choice(self.lights))))
        elif roll < 0.6:
            self.type_field(addr, 'explosion', r.choice((-1, r.choice(self.lights))))
        elif roll < 0.8:
            self.type_field(addr, r.choice(('fox', 'foy', 'cx', 'cy')), r.choice((0, 0, 5, -12, 30)))
        else:
            self.type_field(addr, r.choice(('edmg', 'erad')), bits(f32(r.choice((0.0, 10.0, 50.0)))))
        self.counts['types drawn'] = self.counts.get('types drawn', 0) + 1

    def random_target(self, addr, units):
        """A target drawn: a light standing as a unit, near the turret or far, its class and side drawn."""
        r, o = self.rng, self.o
        unit = r.choice(units)
        img = bytearray(o.read(unit, fx.SIZES[LIGHT]))
        struct.pack_into('<i', img, 4, r.choice((2, 3, 4, 1, 5, 0)))
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 0, 1, 2)))  # status
        x, y, z = struct.unpack('<3f', o.read(addr + 0x18, 12))
        reach = r.choice((15.0, 30.0, 60.0, 150.0, 400.0, 2000.0))
        struct.pack_into('<3f', img, 0x18, f32(x + r.uniform(-reach, reach)), f32(y + r.uniform(-reach, reach)), z)
        self.set_object(unit, bytes(img))
        self.set_target(addr, unit)
        return unit

    def draw_collision(self, addr, units):
        """TurretType::handleCollision(addr, collider)'s world: the collider a light standing as a unit, a building
        (0x1c) or another class, its side, status and place drawn; the turret's side, +0x118 and target (or none) drawn;
        now and then a network game, a server or a client."""
        r, o = self.rng, self.o
        if r.random() < 0.7:
            self.random_target(addr, units)
        else:
            self.set_target(addr, 0)
        img = bytearray(o.read(addr, 0x168))
        struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 2)))
        struct.pack_into('<i', img, 0x118, r.choice((0, 0, 1)))
        self.set_object(addr, bytes(img))
        unit = r.choice([u for u in units if u != o.r32(addr + 0x104)] or units)
        img = bytearray(o.read(unit, fx.SIZES[LIGHT]))
        cls = r.choice((2, 3, 4, 0x1c, 0x1c, 1, 5, 0x1d))
        struct.pack_into('<i', img, 4, cls)
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 1, 2)))  # status
        struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 2, 3)))  # alignment
        x, y, z = struct.unpack('<3f', o.read(addr + 0x18, 12))
        reach = r.choice((15.0, 30.0, 60.0, 150.0, 400.0, 2000.0, 5000.0))
        cx = f32(x + r.uniform(-reach, reach)) if r.random() < 0.9 else float('nan')  # (NaN: nearer, C0 on unordered)
        struct.pack_into('<3f', img, 0x18, cx, f32(y + r.uniform(-reach, reach)), z)
        self.set_object(unit, bytes(img))
        self.network = r.choice((None, None, None, None, 0, 1))
        self.counts[f'collision class {cls:#x}'] = self.counts.get(f'collision class {cls:#x}', 0) + 1
        return unit

    def new_turret(self, what, ident=None, listed=0.7):
        """A turret made, settled, placed and mostly updated, on its block's list at `listed`."""
        r, p = self.rng, self.probe
        ident = ident if ident is not None else r.choice(self.idents[TURRET])
        a = self.create(ident, what, unset=UNSET)
        if not a:
            return 0
        self.compare_log(what)
        self.settle(a)
        self.compare_object(a, f'{what}: settled')
        self.turrets.append(a)
        self.pieces.append(a)  # (test_terrobjs.py's follow_fires: its fire at +0xcc)
        block, vertex = self.random_place()
        self.call_fn(a, 9, f'{what}: placed', r.randrange(-30, 30), r.randrange(-30, 30), vertex, block)
        if r.random() < 0.8:
            self.call_fn(a, 0, f'{what}: its first update')
        if r.random() < listed:
            node, pn = self.block_lists[block]
            self.call(QUEUE_ADD_NODE, ecx=node, args=(a,))
            p.probe_art_list_add(pn, self.o2p[a])
            self.on_block_lists.add(a)
        self.counts['turrets made'] = self.counts.get('turrets made', 0) + 1
        return a

    # The comparisons.
    def compare_all(self, what, objects=None):
        super().compare_all(what, objects)
        for a in (objects if objects is not None else list(self.kind)):
            if a in self.kind and self.kind[a] == TURRET:
                self.compare_object(a, f'{what}: turret {a:#x}')
        self.compare_cells(what)

    # Calls on both sides.
    def call_fn(self, addr, fn, what, *args):
        """fn on both sides with `args`, compared after: the answer (where it has one) and every object. Returns the
        original's answer."""
        o, p = self.o, self.probe
        if self.kind[addr] != TURRET:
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
        elif fn == 10:
            words[0], orig_args = bits(f32(args[0])), (bits(f32(args[0])),)
        elif fn == 19:
            words[0], orig_args = args[0] & 0xffffffff, (args[0] & 0xffffffff,)
        elif fn == 30:
            out = o.alloc(0x10)
            words[0], orig_args = args[0] & 0xffffffff, (out, args[0] & 0xffffffff)
        elif fn == 31:
            words[0], orig_args = self.o2p[args[0]], (addr, args[0])
        res = (U64 * 9)()
        fatal = False
        before = self.in_use(o.r32(OBJECT_CACHE)) if fn in (7, 10) else None
        net = getattr(self, 'network', None) if fn == 31 else None
        saved_mp = o.r32(MPLAYER)
        if net is not None:
            mp = o.alloc(0x300)
            o.write(mp, bytes(0x300))
            o.u32(mp + 0x2e8, net)  # (a server: not 0)
            o.u32(MPLAYER, mp)
            p.probe_tu_network(1, net)
        try:
            a = self.call(FUNCTIONS[fn], ecx=o.r32(addr + 0x14) if fn == 31 else addr, args=orig_args)
        except GameEnded:
            fatal, a = True, None
        finally:
            if net is not None:
                o.u32(MPLAYER, saved_mp)
        try:
            if not p.probe_tu_call(self.o2p[addr], fn, (U64 * 11)(*words), res):
                raise Fail(f'{what}: fn {fn}: not a turret\'s in the probe (test bug)')
        finally:
            if net is not None:
                p.probe_tu_network(0, 0)
        name = f'{what}: turret {addr:#x} fn {fn}'
        if fatal:
            self.fatal_settle(addr, name)
            return None
        self.compare_all(name)  # (first: what differs there tells why an answer does)
        if before is not None:
            self.leaked(before, name)
        if fn in ANSWERS:
            self.check(f'{name}: the answer', s32(a), s32(res[0]))
        elif fn == 11:
            self.check(f'{name}: the appearance', hex(a), hex(res[0]))
        elif fn == 6:
            self.check(f'{name}: block and vertex', list(struct.unpack('<ii', o.read(out, 8))),
                       [s32(res[0]), s32(res[1])])
        elif fn == 30:
            got = struct.unpack('<3f', o.read(out, 12))
            if not all(close(x, fl(y)) for x, y in zip(got, res)):
                raise Fail(f'{name}: original {got}, port {[fl(w) for w in res[:3]]}')
        self.counts[fn] = self.counts.get(fn, 0) + 1
        return a

    def leaked(self, before, what):
        """lightOnFire's or handleWeaponHit's object of a BlownEffectId that isn't a fire: lightOnFire's destroyObject
        (its kill not 0xbeaddead) leaves it, and its appearance, on both sides (docs/turrets.md): their blocks left."""
        o = self.o
        for b in sorted(self.in_use(o.r32(OBJECT_CACHE)) - before):
            if b in self.kind or b in self.listed():
                continue
            if o.r32(b + 4) != 0x20:
                continue
            self.left_objects.append(b)
            if o.r32(b + 0x84):
                self.left_appearances.append(o.r32(b + 0x84))
            self.counts['lights left'] = self.counts.get('lights left', 0) + 1

    def delete(self, addr):
        """As the base's; a turret off the pieces and the turrets (its address may be a new turret's later), its
        appearance's block no longer settled."""
        self.settled_apps -= {block for block, _ in self.appearances_of(addr)}
        super().delete(addr)
        self.pieces = [a for a in self.pieces if a != addr]
        self.turrets = [a for a in self.turrets if a != addr]

    def deletable(self, a):
        """Not on a list, no fire of its own and owner of none."""
        o = self.o
        return a not in self.listed() and not o.r32(a + 0xcc) and \
            not any(o.r32(f + 0xa0) == a for f in self.fires if f in self.kind)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    start = time.time()
    rng = random.Random(9341)
    t = Turrets(rng)
    o, p = t.o, t.probe
    counts = t.counts
    try:
        lights, colliders = terrobj_world(t, rng, PACKET_KIND)
        t.lights = lights
        t.compare_all('the world made')
        for ident in t.idents[TURRET]:
            for again in ('', ' again'):
                t.piece_world()
                t.new_turret(f'turret {ident}{again}', ident, listed=0.5)
        counts['turret packets'] = len(t.idents[TURRET])
        fire_types = t.idents[FIRE]
        for ident in fire_types:
            t.piece_world()
            a = t.create(ident, f'fire {ident}', unset=(0x88,))
            if a:
                t.settle(a)
                t.compare_all(f'fire {ident}: made')
        t.compare_heaps('after createObject')

        for r in range(rounds):
            t.piece_world()
            what = f'round {r}'
            live = [a for a in t.turrets if a in t.kind]
            fires = [a for a in t.fires if a in t.kind]
            roll = rng.random()
            if roll < 0.02 or len(live) < 8:
                t.new_turret(f'{what}: a new turret')
                continue
            if roll < 0.07:
                # A render pass: every turret and fire, the draw list compared.
                t.reset_list()
                for a in live:
                    t.place_vertex(a)
                    if rng.random() < 0.5:
                        t.reveal_about(a)
                for a in live + fires:
                    if t.kind[a] == FIRE:
                        t.fire_contact(a)
                    t.call_fn(a, 1, f'{what}: render pass')
                counts['render passes'] = counts.get('render passes', 0) + 1
                t.compare_draw_list(f'{what}: render pass')
                continue
            if roll < 0.1:
                t.random_type(rng.choice(live), fire_types)
                continue
            if roll < 0.11:
                gone = [a for a in live if t.deletable(a)]
                if gone:
                    a = rng.choice(gone)
                    t.delete(a)
                    t.compare_all(f'{what}: turret {a:#x} deleted')
                    counts['deleted'] = counts.get('deleted', 0) + 1
                continue
            if roll < 0.35:
                # A frame of a turret: a target drawn, the weapon's answer drawn, its update (and a render now and then).
                addr = rng.choice(live)
                if rng.random() < 0.3:
                    t.set_object(addr, t.random_turret(addr))
                t.random_target(addr, colliders) if rng.random() < 0.8 else t.set_target(addr, 0)
                t.call_fn(addr, 0, what)
                if rng.random() < 0.5:
                    t.place_vertex(addr)
                    t.reset_list()
                    t.call_fn(addr, 1, what)
                    t.compare_draw_list(f'{what}: turret {addr:#x} render')
                counts['turret frames'] = counts.get('turret frames', 0) + 1
                continue
            if fires and roll < 0.42:
                addr = rng.choice(fires)
                fn = rng.choice((0, 0, 0, 1, 5, 8, 9))
                args = (rng.choice((2.0, 15.0, rng.uniform(-3, 8))),) if fn == 9 else ()
                if fn == 1:
                    t.fire_contact(addr)
                    t.reset_list()
                t.call_fn(addr, fn, what, *args)
                if fn == 1:
                    t.compare_draw_list(f'{what}: fire {addr:#x} render')
                continue
            addr = rng.choice(live)
            if rng.random() < 0.3:
                t.set_object(addr, t.random_turret(addr))
            if rng.random() < 0.3:
                t.reveal_about(addr)
            if rng.random() < 0.3:
                t.place_vertex(addr)
            fn = rng.choice(list(FUNCTIONS) + [0, 0, 1, 1, 2, 7, 7, 7, 7, 10, 10, 14, 15, 19, 30, 30, 31, 31, 31])
            args = ()
            if fn == 5:
                args = (rng.choice((0, 0, 0, 2)), rng.choice((0x1c, 0x1d, 0x1e, 0x1f, 0, 0x20)))
            elif fn == 6:
                args = (rng.randrange(-2, 50), rng.randrange(-2, 50))
            elif fn == 7:
                attacker = rng.choice(colliders)
                level = s32(o.r32(o.r32(addr + 0x14) + 0x30))
                damage = f32(rng.choice((0.0, 1.0, 10.0, float(level), netchunks.quarter(rng.uniform(0, level + 10)))))
                args = (attacker, rng.randrange(-3, 60), damage,
                        rng.choice((-1, 0, 3)), f32(rng.uniform(-180, 180)), int(rng.random() < 0.95),
                        netchunks.chunk_flag(rng, o, damage))
            elif fn == 9:
                block, vertex = t.random_place()
                args = (rng.uniform(-40, 40), rng.uniform(-40, 40), vertex + rng.choice((0.0, 0.4, 0.6)), block)
            elif fn == 10:
                args = (rng.choice((15.0, 10.0, 2.0, rng.uniform(-2, 8))),)
            elif fn == 19:
                args = (rng.choice((-1, 0, 1, 2)),)
            elif fn == 30:
                args = (rng.choice((-1, 0, 1, 5, 0xffffffff)),)
            elif fn == 31:
                args = (t.draw_collision(addr, colliders),)
            if fn == 1:
                t.reset_list()
            t.call_fn(addr, fn, what, *args)
            if fn == 1:
                t.compare_draw_list(f'{what}: turret {addr:#x} render')
            if r % 200 == 199:
                t.compare_heaps(f'after {what}')
        t.compare_heaps('the end')
        # Every fire not on a list let go (the turrets it burns told first, killFireObject), then every turret not on
        # one that owns no fire left.
        listed = t.listed()
        for f in dict.fromkeys(f for f in t.fires if f in t.kind and f not in listed):
            for b in [b for b in t.turrets if b in t.kind and o.r32(b + 0xcc) == f]:
                t.call_fn(b, 8, f'the end: fire {f:#x}\'s turret')
            t.delete(f)
            t.compare_all(f'{f:#x} deleted')
            counts['deleted'] = counts.get('deleted', 0) + 1
        fires = [f for f in dict.fromkeys(t.fires) if f in t.kind]
        for a in [a for a in t.turrets if a in t.kind and a not in listed]:
            if any(o.r32(f + 0xa0) == a for f in fires):
                continue
            t.delete(a)
            t.compare_all(f'{a:#x} deleted')
            counts['deleted'] = counts.get('deleted', 0) + 1
        t.compare_heaps('the end, deleted')
        p.probe_to_unhook()
        p.probe_tr_unhook()
        p.probe_fx_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e} (after {counts})')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), after {counts}')
    missed = [hex(a) for a in COLLISION_BLOCKS if a not in t.reached]
    if missed:
        finish(False, f'FAIL: handleCollision blocks not reached: {missed} (after {counts})')
    counts.update(t.samples)
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: {rounds} rounds ({fns}); {t.sounds} sounds; {time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
