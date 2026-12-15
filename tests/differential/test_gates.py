"""Gates (docs/gates.md) against the original x86 on test_terrobjs.py's world (test_trains.py's: Achilles, the fires,
the TBlk lists, the map's cells).

    .venv/bin/python tests/differential/test_gates.py [rounds]

createObject for every Gate packet (OBJECT2.PAK kind 0x16), twice; each placed (setTerrainPosition: a block and a
vertex of the map), mostly given its first update (where it stands; its pop-up appearance's first frame), mostly put
on its block's TBlk list. Compared after each: the gate's block, every byte of the original's gate (its fire and the
unit in it by what they name; its appearance's and its name's blocks), its PUAppearance's bytes (its haze table, +0x64,
as there or not), its name's text, the type's extent radius, NextIdNumber.

Then `rounds` random rounds: new gates; the gates' fields drawn at random (side, status, damage, the locks, the open
and shut flags, the unit in it, where it stands); units (lights standing as a mech, a vehicle, an elemental or
anything else: their class, side, status and place about a gate drawn) running into the
gates (the type's handleCollision); the gates' update (openGate: the appearance's combat mode, the map tile's overlay
and nine cells, a unit in a shutting gate blown up), render, isVisible, kill, handleEvent, getBlockAndVertexNumber,
handleWeaponHit, killFireObject, setTerrainPosition, lightOnFire, getAppearance, the type's handleDestruction,
isRevealed, openGate, blowAnyOffendingObject, destroyGate (quiet or not), setAlignment, init(), isBuilding; the type's
DmgLevel, BlownEffectId (none, a fire, a light), explosion, base pixel offset, OpenRadius, LittleExtent and
BlocksLineOfFire drawn; GameEvents' forceGatesClosed set; the gate's map tile's cells and overlay drawn; render passes
(the draw list compared). After each: the answer, every gate's and fire's bytes, the map's cells, the hooks' log,
what was put on objectList's first list, the random seed; the heaps every 200 rounds and at the end.

The units are lights, not movers: on the original's side their vtable's isJumping slot (+0x344) answers 0, and the
port asks isJumping of a mover only, taking anything else as not jumping (its FIX (A)). So the jumping branch isn't
taken here: a jumping mover is test_gates_bounds.cpp's gates_unit_jumping. The sounds the gates start (0x2a opening, 0x2d
closing) are counted on the original's side only (the port's tests have no sound system). Never asked (the original's
crashes, the port's FIX (A)s: tests/test_gates_bounds.cpp): no map or a vertex off it, a gate with no appearance, a
collidee that isn't a gate, no sound system. A BlownEffectId that isn't a fire (a light): lightOnFire's
destroyObject leaves the light and its appearance on both sides (its kill isn't 0xbeaddead); their blocks are left
out of the heaps' compare, as test_effects.py's.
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

import netchunks  # noqa: E402
import test_effects as fx  # noqa: E402
from appearance import EYE  # noqa: E402
from fastfiles import s32  # noqa: E402
from objtypes import GameEnded  # noqa: E402
from original import finish  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402
from test_effects import OBJECT_CACHE, I32, P, U32, U64, close, fl  # noqa: E402
from test_terrobjs import FIRE, LIGHT, QUEUE_ADD_NODE, TerrObjs, terrobj_world  # noqa: E402

GATE = 14
fx.NAMES.update({GATE: 'gate'})
fx.SIZES.update({GATE: 0x100})
fx.APPEARANCE_AT.update({GATE: 0x88})
fx.DELETING_DTOR.update({GATE: 0x006659b0})
PACKET_KIND = {GATE: 0x16, FIRE: 5}
NAN_RNG = random.Random(373)  # (NaN draws on their own: the rounds' sequence kept)
FUNCTIONS = {0: 0x00665d70, 1: 0x00666cf0, 2: 0x00665d00, 3: 0x00665970, 5: 0x00666ac0, 6: 0x00665990,
             7: 0x00667240, 8: 0x006658e0, 9: 0x006658f0, 10: 0x00666b20, 11: 0x00665960, 12: 0x00665be0,
             13: 0x00665cf0, 14: 0x00666c10, 15: 0x00666180, 16: 0x00666060, 17: 0x006672b0, 19: 0x00666ab0,
             26: 0x006658d0, 29: 0x00665980}
TYPE_FUNCTIONS = (12, 13)  # called on the type (ecx), the object first
ANSWERS = (0, 2, 3, 5, 7, 12, 13, 14, 29)
FORCE_GATES_CLOSED = 0x007ab1e8
IS_JUMPING_SLOT = 0x344  # Mover::isJumping in the units' vtable
# The image's pointers past BigGameObject's (probe_gt_get's order): its fire, the unit in it.
CLASS_POINTERS = {0xcc: 7, 0xfc: 8}
BLOCKS = (0x88, 0xf8)  # the appearance's, the name's (compared as words, never set)
CLASS_FLOATS = (0xbc, 0xc0, 0xc4)
# Left by createInstance as objectCache's block held them (the port's: 0).
UNSET = (0x8c, 0x90) + tuple(range(0xa4, 0xc8, 4))
PU_SIZE = 0x78
TYPE_FIELDS = dict(explosion=0x14, dmg=0x30, blown=0x34, basex=0x44, basey=0x48, edmg=0x4c, erad=0x50, open=0x54,
                   little=0x58, blocks=0x60)
GATE_TYPES = {0x284, 0x287, 0x2b2, 0x2b3, 0x403, 0x405, 0x285, 0x286, 0x2b4, 0x2b5, 0x404, 0x406}

U64P = ctypes.POINTER(U64)
SIGNATURES = {
    'probe_gt_kind': ([P], I32), 'probe_gt_get': ([P, ctypes.c_char_p, U64P], None),
    'probe_gt_set': ([P, ctypes.c_char_p], None), 'probe_gt_set_offender': ([P, P], None),
    'probe_gt_call': ([P, I32, U64P, U64P], I32), 'probe_gt_type_field': ([P, I32, U32], I32),
    'probe_gt_appearance': ([P], P), 'probe_gt_haze': ([P], I32), 'probe_gt_force_closed': ([I32], None),
    'probe_gt_name': ([P], ctypes.c_char_p), 'probe_gt_clear_elements': ([], None),
    'probe_ar_block_put': ([P, I32, I32], None),
}


class Gates(TerrObjs):
    def __init__(self, rng):
        super().__init__(rng)
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.gates = []
        self.unit_vtable = None
        self.samples = {}

        # isJumping: a routine in the units' vtable answering 0. The units are lights, not movers: the port asks only a
        # mover (its FIX (A)) and takes any other object as not jumping. A jumping mover is test_gates_bounds.cpp's.
        def is_jumping(o):
            self.counts['isJumping'] = self.counts.get('isJumping', 0) + 1
            return 0
        self.jumping_at = o.code(b'\xcc' * 16)
        o.stub_function(self.jumping_at, is_jumping, 4)

        # The sounds: counted by sample (the port has no sound system; the original's answers -1, as with sound off).
        def play_sample(o):
            self.sounds += 1
            k = f'sample {o.arg(0):#x}'
            self.samples[k] = self.samples.get(k, 0) + 1
            return 0xffffffff
        o.stubs[fx.PLAY_SAMPLE] = (play_sample, 0x14)  # (test_effects.py's stub, its answer changed: one hook)

    def reset_list(self):
        """As the base's, the elements' memory emptied first on both sides (the original's region, the port's pool):
        an element that doesn't name itself (a pop-up's) keeps the bytes before it, which differ between them."""
        used = self.next_element - fx.ELEMENTS_AT
        if used > 0:
            self.o.write(fx.ELEMENTS_AT, bytes(used))
        self.probe.probe_gt_clear_elements()
        super().reset_list()

    # The units: lights whose vtable has isJumping (a copy of theirs with that slot set).
    def make_units(self, colliders):
        o = self.o
        self.units = colliders
        for a in colliders:
            if self.unit_vtable is None:
                self.unit_vtable = o.alloc(0x400)
                o.write(self.unit_vtable, o.read(o.r32(a), 0x400))
                o.u32(self.unit_vtable + IS_JUMPING_SLOT, self.jumping_at)
            o.u32(a, self.unit_vtable)

    # The objects.
    def add_object(self, addr, port, what):
        kind = self.probe.probe_gt_kind(port)
        if kind != GATE:
            return super().add_object(addr, port, what)
        self.pair(addr, port)
        self.kind[addr] = kind
        self.settle_appearances(addr)
        return kind

    def port_image(self, addr):
        if self.kind[addr] != GATE:
            return super().port_image(addr)
        img, ptrs = ctypes.create_string_buffer(0x100), (U64 * 12)()
        self.probe.probe_gt_get(self.o2p[addr], img, ptrs)
        return img.raw, list(ptrs)

    def appearances_of(self, addr):
        if self.kind[addr] != GATE:
            return super().appearances_of(addr)
        return [(self.o.r32(addr + 0x88), self.probe.probe_gt_appearance(self.o2p[addr]) or 0)]

    def settle_appearances(self, addr):
        """A new pop-up's +0x60 (the recolor index nothing writes, docs/appearance.md) put in the port's block as the
        original's holds it; its +0x64 (the haze render writes) none, as the port's."""
        if self.kind[addr] != GATE:
            return super().settle_appearances(addr)
        for block, port in self.appearances_of(addr):
            if block and block not in self.settled_apps:
                self.o.write(block + 0x64, bytes(4))
                if port:
                    self.probe.probe_ar_block_put(port, 0x60, s32(self.o.r32(block + 0x60)))
                self.settled_apps.add(block)

    def compare_appearance(self, addr, block, port, what):
        if self.kind.get(addr) != GATE:
            return super().compare_appearance(addr, block, port, what)
        o = self.o
        if bool(block) != bool(port):
            raise Fail(f'{what}: original {block:#x}, port {port:#x}')
        if not block:
            return
        orig = bytearray(o.read(block, PU_SIZE))
        img = ctypes.create_string_buffer(0x200)
        self.probe.probe_ar_image(port, img)
        got = bytearray(img.raw[:PU_SIZE])
        owner = struct.unpack_from('<I', orig, 0x10)[0]
        if owner != addr:
            raise Fail(f'{what}: its object: {owner:#x}, not {addr:#x}')
        haze = struct.unpack_from('<I', orig, 0x64)[0]
        orig[0:4], orig[0x10:0x14], orig[0x64:0x68] = bytes(4), bytes(4), bytes(4)
        if orig != got:
            k = next(i for i in range(PU_SIZE) if orig[i] != got[i]) & ~3
            raise Fail(f'{what}: +{k:#x}: original {orig[k:k + 4].hex()}, port {got[k:k + 4].hex()} (original '
                       f'{orig.hex()}, port {got.hex()})')
        self.check(f'{what}: its haze table (+0x64)', int(haze != 0), self.probe.probe_gt_haze(self.o2p[addr]))

    def compare_object(self, addr, what, unset=()):
        if self.kind[addr] != GATE:
            return super().compare_object(addr, what, unset)
        o, p = self.o, self.probe
        for i, (block, port) in enumerate(self.appearances_of(addr)):
            self.compare_appearance(addr, block, port, f'{what}: appearance {i}')
        orig = o.read(addr, 0x100)
        img, ptrs = self.port_image(addr)
        pointers = {**fx.POINTERS, **CLASS_POINTERS}
        floats = fx.FLOATS + CLASS_FLOATS
        for off in range(4, 0x100, 4):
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
        name = o.r32(addr + 0xf8)
        if name:
            text = bytes(o.read(name, 256)).split(b'\0')[0]
            self.check(f'{what}: its name', text, p.probe_gt_name(self.o2p[addr]) or b'')
        typ = o.r32(addr + 0x14)
        if typ:
            a, c = o.r32(typ + 0x20), p.probe_to_type_extent(self.o2p[addr])
            if not close(fl(a), fl(c)):
                raise Fail(f'{what}: the type\'s extent radius: original {fl(a)!r}, port {fl(c)!r}')

    def set_object(self, addr, image):
        if self.kind[addr] != GATE:
            return super().set_object(addr, image)
        orig = bytearray(self.o.read(addr, 0x100))
        keep = {**fx.POINTERS, **CLASS_POINTERS}.keys() | set(BLOCKS)
        for off in range(4, 0x100, 4):
            if off not in keep:
                orig[off:off + 4] = image[off:off + 4]
        orig[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr))  # (an id a hit chunk packs)
        self.o.write(addr, orig)
        self.probe.probe_gt_set(self.o2p[addr], bytes(orig))

    def set_offender(self, addr, unit):
        self.o.u32(addr + 0xfc, unit)
        self.probe.probe_gt_set_offender(self.o2p[addr], self.o2p[unit] if unit else None)

    def settle(self, addr):
        if self.kind[addr] != GATE:
            return super().settle(addr)
        orig = bytearray(self.o.read(addr, 0x100))
        img = self.port_image(addr)[0]
        for off in UNSET:
            orig[off:off + 4] = img[off:off + 4]
        orig[0xc:0x10] = struct.pack('<i', netchunks.terrain_part(addr))
        self.o.write(addr, bytes(orig))
        self.probe.probe_gt_set(self.o2p[addr], bytes(orig))

    def random_gate(self, addr):
        """A gate's fields at random, as play and the scripts leave them."""
        r, o = self.rng, self.o
        img = bytearray(o.read(addr, 0x100))
        struct.pack_into('<i', img, 0x24, r.choice((0, 1, 1)))  # field24
        struct.pack_into('<i', img, 0x28, r.choice((0, 0, 1)))  # selected
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 2)))  # status
        if r.random() < 0.3:
            struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 1, 2)))  # alignment
        if r.random() < 0.3:
            level = s32(o.r32(o.r32(addr + 0x14) + 0x30))
            struct.pack_into('<f', img, 0x48, f32(r.choice((0.0, 1.0, level - 0.5, float(level),
                                                            r.uniform(0, level + 10)))))  # damage
        if NAN_RNG.random() < 0.05:  # (handleWeaponHit's 0x41 level test, MC1-373)
            struct.pack_into('<f', img, 0x48, float('nan'))
        struct.pack_into('<2f', img, 0x54, f32(r.uniform(-50, 700)), f32(r.uniform(-50, 500)))  # screenPos
        struct.pack_into('<i', img, 0x60, r.choice((self.turn, self.turn - 1, 0)))  # windowsVisible
        struct.pack_into('<i', img, 0x84, r.choice((0, 0, 0, 0, 1)))  # justCreated
        if r.random() < 0.2:
            struct.pack_into('<ii', img, 0x8c, r.randrange(-40, 40), r.randrange(-40, 40))  # pixel offset
        if r.random() < 0.15:
            block, vertex = self.random_place()
            struct.pack_into('<ii', img, 0x94, vertex, block)
        struct.pack_into('<i', img, 0xc8, r.choice((0, 0, 0, 1)))  # onFire
        if r.random() < 0.3:
            # destroyed, lockedOpen, lockedClosed, wantOpen
            struct.pack_into('<4i', img, 0xd4, r.choice((0, 0, 0, 0, 1)), r.choice((0, 0, 0, 1)),
                             r.choice((0, 0, 0, 1)), r.choice((0, 1)))
        if r.random() < 0.2:
            # open, opening, closed, closing: one of them, or as play never leaves them
            flags = r.choice(((1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1), (0, 0, 0, 0), (1, 0, 1, 0)))
            struct.pack_into('<4i', img, 0xe4, *flags)
        return bytes(img)

    def type_field(self, addr, name, word):
        """A field of the gate's type set on both sides (TYPE_FIELDS' name)."""
        off = TYPE_FIELDS[name]
        self.o.u32(self.o.r32(addr + 0x14) + off, word & 0xffffffff)
        if not self.probe.probe_gt_type_field(self.o2p[addr], off, word & 0xffffffff):
            raise Fail(f'the type field {name} (+{off:#x}): not set in the port (test bug)')

    def random_type(self, addr, fires):
        r = self.rng
        roll = r.random()
        if roll < 0.2:
            self.type_field(addr, 'dmg', r.choice((0, 1, 5, 12, 40, 200, 2000)))
        elif roll < 0.4:
            self.type_field(addr, 'blown', r.choice((-1, -1, r.choice(fires), r.choice(fires),
                                                     r.choice(self.lights))))
        elif roll < 0.5:
            self.type_field(addr, 'explosion', r.choice((-1, r.choice(self.lights))))
        elif roll < 0.6:
            self.type_field(addr, r.choice(('basex', 'basey')), r.choice((0, 0, 5, -12)))
        elif roll < 0.75:
            self.type_field(addr, 'open', bits(f32(r.choice((0.0, 30.0, 80.0, 200.0, r.uniform(0, 300))))))
        elif roll < 0.85:
            self.type_field(addr, 'little', bits(f32(r.choice((0.0, 20.0, 40.0, r.uniform(0, 100))))))
        elif roll < 0.95:
            self.type_field(addr, 'blocks', r.choice((0, 1)))
        else:
            self.type_field(addr, r.choice(('edmg', 'erad')), bits(f32(r.choice((0.0, 10.0, 50.0)))))
        self.counts['types drawn'] = self.counts.get('types drawn', 0) + 1

    # The world about a gate.
    def tile_of(self, addr):
        """Its map tile's index (its vertex's row and column), or -1 off the map."""
        vertex, block = struct.unpack('<ii', self.o.read(addr + 0x94, 8))
        if not (0 <= block < self.total_blocks and 0 <= vertex < self.vbs * self.vbs):
            return -1
        col = (block % self.bms) * self.vbs + vertex % self.vbs
        row = (block // self.bms) * self.vbs + vertex // self.vbs
        return row * self.width + col if row < self.height and col < self.width else -1

    def stir_tile(self, addr):
        """Its tile's cells and overlay at random (the bits a gate leaves alone too)."""
        r = self.rng
        k = self.tile_of(addr)
        if k < 0:
            return
        w0, w1 = self.cell(k)
        w0 = r.randrange(0, 1 << 32) if r.random() < 0.3 else (w0 & 0x3fff) | (r.randrange(0, 1 << 18) << 14)
        if r.random() < 0.5:
            w1 = (w1 & ~0x7f) | r.choice((0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x10, 0x7f))
        self.set_cell(k, w0, w1)

    def force_closed(self, v):
        self.o.u32(FORCE_GATES_CLOSED, v & 0xffffffff)
        self.probe.probe_gt_force_closed(v)

    def random_unit(self, gate):
        """A unit drawn about the gate: its class (a mech, a vehicle, an elemental, or not a unit), side, status and
        place (in the gate, within its open radius, or far)."""
        r, o = self.rng, self.o
        unit = r.choice(self.units)
        img = bytearray(o.read(unit, fx.SIZES[LIGHT]))
        struct.pack_into('<i', img, 4, r.choice((2, 3, 4, 2, 3, 4, 1, 5, 0)))
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 0, 1, 2)))  # status
        struct.pack_into('<i', img, 0x34, r.choice((-1, 0, 1, 2, s32(o.r32(gate + 0x34)))))  # alignment
        x, y, z = struct.unpack('<3f', o.read(gate + 0x18, 12))
        reach = r.choice((15.0, 30.0, 60.0, 150.0, 400.0))
        struct.pack_into('<3f', img, 0x18, f32(x + r.uniform(-reach, reach)), f32(y + r.uniform(-reach, reach)), z)
        self.set_object(unit, bytes(img))
        return unit

    def new_gate(self, what, ident=None, listed=0.7):
        """A gate made, settled, placed and mostly updated, on its block's list at `listed`."""
        r, p = self.rng, self.probe
        ident = ident if ident is not None else r.choice(self.idents[GATE])
        a = self.create(ident, what, unset=UNSET)
        if not a:
            return 0
        self.compare_log(what)
        self.settle(a)
        self.compare_object(a, f'{what}: settled')
        self.gates.append(a)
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
        self.counts['gates made'] = self.counts.get('gates made', 0) + 1
        return a

    # The comparisons.
    def compare_all(self, what, objects=None):
        super().compare_all(what, objects)
        for a in (objects if objects is not None else list(self.kind)):
            if a in self.kind and self.kind[a] == GATE:
                self.compare_object(a, f'{what}: gate {a:#x}')
        self.compare_cells(what)
        self.check(f'{what}: forceGatesClosed', s32(self.o.r32(FORCE_GATES_CLOSED)), self.forced)

    # Calls on both sides.
    def call_fn(self, addr, fn, what, *args):
        """fn on both sides with `args`, compared after: the answer (where it has one) and every object. Returns the
        original's answer."""
        o, p = self.o, self.probe
        if self.kind[addr] != GATE:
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
        elif fn == 12:
            words[0], orig_args = self.o2p[args[0]], (addr, args[0])
        elif fn == 13:
            orig_args = (addr, 0)
        elif fn in (17, 19):
            words[0], orig_args = args[0] & 0xffffffff, (args[0] & 0xffffffff,)
        res = (U64 * 9)()
        fatal = False
        before = self.in_use(o.r32(OBJECT_CACHE)) if fn == 10 else None
        try:
            if fn in TYPE_FUNCTIONS:
                a = self.call(FUNCTIONS[fn], ecx=o.r32(addr + 0x14), args=orig_args)
            else:
                a = self.call(FUNCTIONS[fn], ecx=addr, args=orig_args)
        except GameEnded:
            fatal, a = True, None
        if not p.probe_gt_call(self.o2p[addr], fn, (U64 * 11)(*words), res):
            raise Fail(f'{what}: fn {fn}: not a gate\'s in the probe (test bug)')
        name = f'{what}: gate {addr:#x} fn {fn}'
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
        self.counts[fn] = self.counts.get(fn, 0) + 1
        return a

    def leaked(self, before, what):
        """lightOnFire's object of a BlownEffectId that isn't a fire: destroyObject (its kill not 0xbeaddead) leaves
        it, and its appearance, on both sides (docs/gates.md): their blocks left."""
        o = self.o
        for b in sorted(self.in_use(o.r32(OBJECT_CACHE)) - before):
            if b in self.kind:
                continue
            if o.r32(b + 4) != 0x20:
                raise Fail(f'{what}: an object left at {b:#x} that isn\'t a light (class {o.r32(b + 4):#x}; test bug)')
            self.left_objects.append(b)
            if o.r32(b + 0x84):
                self.left_appearances.append(o.r32(b + 0x84))
            self.counts['lights left'] = self.counts.get('lights left', 0) + 1

    def delete(self, addr):
        """As the base's; a gate off the pieces and the gates (its address may be a new gate's later), its
        appearance's block no longer settled."""
        self.settled_apps -= {block for block, _ in self.appearances_of(addr)}
        super().delete(addr)
        self.pieces = [a for a in self.pieces if a != addr]
        self.gates = [a for a in self.gates if a != addr]

    def deletable(self, a):
        """Not on a list, no fire of its own and owner of none."""
        o = self.o
        return a not in self.listed() and not o.r32(a + 0xcc) and \
            not any(o.r32(f + 0xa0) == a for f in self.fires if f in self.kind)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    start = time.time()
    rng = random.Random(9201)
    t = Gates(rng)
    o, p = t.o, t.probe
    counts = t.counts
    try:
        lights, colliders = terrobj_world(t, rng, PACKET_KIND)
        t.lights = lights
        t.make_units(colliders)
        t.forced = 0
        t.force_closed(0)
        t.compare_all('the units made')
        kinds = {}
        for ident in t.idents[GATE]:
            for again in ('', ' again'):
                t.piece_world()
                a = t.new_gate(f'gate {ident}{again}', ident, listed=0.5)
                if a:
                    num = s32(o.r32(o.r32(a + 0x14) + 0x4))
                    kinds[num in GATE_TYPES] = kinds.get(num in GATE_TYPES, 0) + 1
        counts['gate packets'] = len(t.idents[GATE])
        counts['gates with a tile'] = kinds.get(True, 0)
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
            live = [a for a in t.gates if a in t.kind]
            fires = [a for a in t.fires if a in t.kind]
            roll = rng.random()
            if roll < 0.02 or len(live) < 8:
                t.new_gate(f'{what}: a new gate')
                continue
            if roll < 0.07:
                # A render pass: every gate and fire, the draw list compared.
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
                    t.compare_all(f'{what}: gate {a:#x} deleted')
                    counts['deleted'] = counts.get('deleted', 0) + 1
                continue
            if roll < 0.13:
                t.forced = rng.choice((0, 0, 0, -1, 1))
                t.force_closed(t.forced)
                continue
            if roll < 0.3:
                # A frame of a gate: units running into it, then its update (and a render now and then).
                addr = rng.choice(live)
                for _ in range(rng.choice((0, 1, 1, 2, 3))):
                    t.call_fn(addr, 12, what, t.random_unit(addr))
                t.call_fn(addr, 0, what)
                if rng.random() < 0.5:
                    t.place_vertex(addr)
                    t.reset_list()
                    t.call_fn(addr, 1, what)
                    t.compare_draw_list(f'{what}: gate {addr:#x} render')
                counts['gate frames'] = counts.get('gate frames', 0) + 1
                continue
            if fires and roll < 0.38:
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
                t.set_object(addr, t.random_gate(addr))
            if rng.random() < 0.3:
                t.reveal_about(addr)
            if rng.random() < 0.3:
                t.place_vertex(addr)
            if rng.random() < 0.2:
                t.stir_tile(addr)
            if rng.random() < 0.1:
                t.set_offender(addr, rng.choice((0, rng.choice(t.units))))
            fn = rng.choice(list(FUNCTIONS) + [0, 0, 1, 1, 7, 7, 7, 10, 12, 12, 12, 15, 15, 15, 16, 16, 19])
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
            elif fn == 12:
                args = (t.random_unit(addr),)
            elif fn == 16:
                if rng.random() < 0.7:
                    t.set_offender(addr, t.random_unit(addr))
            elif fn == 17:
                args = (rng.choice((0, 0, 1)),)
            elif fn == 19:
                args = (rng.choice((-1, 0, 1, 2)),)
            if fn == 1:
                t.reset_list()
            t.call_fn(addr, fn, what, *args)
            if fn == 1:
                t.compare_draw_list(f'{what}: gate {addr:#x} render')
            if r % 200 == 199:
                t.compare_heaps(f'after {what}')
        t.compare_heaps('the end')
        # Every fire not on a list let go (the gates it burns told first, killFireObject), then every gate not on one
        # that owns no fire left.
        listed = t.listed()
        for f in dict.fromkeys(f for f in t.fires if f in t.kind and f not in listed):
            for b in [b for b in t.gates if b in t.kind and o.r32(b + 0xcc) == f]:
                t.call_fn(b, 8, f'the end: fire {f:#x}\'s gate')
            t.delete(f)
            t.compare_all(f'{f:#x} deleted')
            counts['deleted'] = counts.get('deleted', 0) + 1
        fires = [f for f in dict.fromkeys(t.fires) if f in t.kind]
        for a in [a for a in t.gates if a in t.kind and a not in listed]:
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
    counts.update(t.samples)
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: {rounds} rounds ({fns}); {t.sounds} sounds; {time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
