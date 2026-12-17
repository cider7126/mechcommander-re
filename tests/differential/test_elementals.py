"""The elementals, part 1 (docs/elementals.md, MC1-109): an Elemental made from its type and profile as the game
makes one, and the functions a building's marines need, against the original x86. On test_buildings.py's world
(OBJECT2.PAK's types, the sides, the sensor manager), with real pilots (warrior.py) and the game's parts table
(compbas.csv, read from MISC.FST as test_cmponent.py reads it).

    .venv/bin/python tests/differential/test_elementals.py [rounds [seed]]

First loadElementalGameSystem on FIT files of the test's (both figures, one missing, a block missing). Then elementals
made with createObject from every ElementalType packet (653, "Hicks", the buildings' marines, among them), each
given a control (setControl, its kinds and its failures) and a profile through init(FitIniFile): the disc's three
(Pem00001, the marines', PE000001 and PE000003) and profiles of the test's (any parts of the table as the other
items, weapons and ammo; anti-missile systems, sensors and ECMs; amounts as a long, a byte, -1 or missing; entries
missing, a wrong FileType). Each made with a pilot of its own (made and init'd on both sides), its unit.

Then `rounds` random calls on a random elemental, its fields drawn first (health, speed, jumping, the jump point,
the carrier, the icon name's bytes calcCV reads, its weapons broken or not, its ammo totals, its pilot's gunnery):
calcCV, handleWeaponHit (no shot, no damage, no hit location; a marine's death, a jumper's), getVitalInfo,
calcAttackChance, isJumping, getJumpRange, canJump, isMarine, inTransport, canFireWeapons, getThrottle,
getPositionFromHS, getBodyState, calcHitLocation, hitInventoryItem, updatePathLock, init(), Mover's
calcWeaponEffectiveness, calcAmmoTotals, calcLongestRangeWeapon, getWeaponShots and isWeaponIndex; ElementalType's
handleCollision (MC1-343: the collider any live object, an elemental standing in for a mech, a vehicle, a building, a
tree building, a tree and class 0x1d; the pilots' sides and ram orders, the thresholds and the clock drawn) and
handleDestruction (off the map's edge or not; also reached through a death in handleWeaponHit). After each: the
answer, the elemental's 0x8d8 bytes (pointers by what they name, floats within a tolerance), its inventory, its
control and orders, its appearance, its pilot, the logs, the Fatal reports; the heaps every 100 rounds and at the
end, after every elemental is deleted (its destructor).

Stood in for on both sides, logged and compared in order: InterfaceObject::RemoveMech
(43). The collision's sample is counted on the original's side (the port's world has no sound system). Never asked (the original's crashes; tests/test_elementals_bounds.cpp):
a hit on an elemental with no pilot, getThrottle with no control, getVitalInfo with no interface name (a profile that
failed before its Name).
"""
import ctypes
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UcError  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP  # noqa: E402

import test_buildings as tb  # noqa: E402
import test_effects as fx  # noqa: E402
from fastfiles import FAST_FILES, FF_INIT, MAX_FAST_FILES, archives, s32  # noqa: E402
from original import finish  # noqa: E402
from packfiles import FIT_CLOSE, FIT_CTOR, FIT_OPEN  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402
from test_effects import F, I32, P, U32, U64, close, fl  # noqa: E402

from test_move import FILE_DELETE, FILE_NEW  # noqa: E402
from test_terrobjs import terrobj_world  # noqa: E402
from warrior import Pilots  # noqa: E402

MASTER_LIST = 0x007dd054  # MasterComponentList

ELEMENTAL = 13
SIZE = 0x8d8
fx.NAMES[ELEMENTAL] = 'elemental'
fx.SIZES[ELEMENTAL] = SIZE
fx.DELETING_DTOR[ELEMENTAL] = 0x0065bc40
PACKET_KIND = {**tb.PACKET_KIND, ELEMENTAL: 0xe}

# The functions by number (probe_el_call's).
FUNCTIONS = {0: 0x0065bcb0, 1: 0x0065bd10, 2: 0x0065c0b0, 3: 0x0065bf00, 4: 0x0065c9c0, 5: 0x0065e600,
             6: 0x0065f720, 7: 0x0065e590, 8: 0x0065caf0, 9: 0x0065cb20, 10: 0x0065bc10, 11: 0x0065bc30,
             12: 0x0065bc00, 13: 0x0065bbf0, 14: 0x0065bbe0, 15: 0x0065da20, 16: 0x0065e580, 17: 0x0065e5e0,
             18: 0x0065e5f0, 19: 0x0065bbd0, 20: 0x0068b820, 21: 0x0068ba50, 22: 0x0068bf70, 23: 0x0068b760,
             24: 0x0068c160, 60: 0x0065ac00, 61: 0x0065b3b0}
NAMES = {0: 'init()', 4: 'calcCV', 5: 'handleWeaponHit', 6: 'getVitalInfo', 7: 'calcAttackChance', 8: 'isJumping',
         9: 'getJumpRange', 10: 'canJump', 11: 'isMarine', 12: 'inTransport', 13: 'canFireWeapons',
         14: 'getThrottle', 15: 'getPositionFromHS', 16: 'getBodyState', 17: 'calcHitLocation',
         18: 'hitInventoryItem', 19: 'updatePathLock', 20: 'calcWeaponEffectiveness', 21: 'calcAmmoTotals',
         22: 'calcLongestRangeWeapon', 23: 'getWeaponShots', 24: 'isWeaponIndex', 60: 'handleCollision',
         61: 'handleDestruction'}
LOAD_GAME_SYSTEM = 0x0065a8b0
DAMAGE_ON_IMPACT, NO_JUMP_RANGE = 0x007dd0c8, 0x0078f100
REMOVE_MECH, PLAY_SAMPLE, SOUND_SYSTEM = 0x006d05f0, 0x0073a6f0, 0x00809454
COLLISION_GLOBALS = 0x007de650  # objectCollisionThreshold, tonnageCollisionThreshold, treeDeflection
COLLIDER_CLASSES = (2, 3, 0x10, 0x1b, 0x15, 0x1d)
DIFFICULTY, PLAYER_SKILLS, ENEMY_SKILLS = 0x007a5510, 0x00808fd0, 0x00808c9c
WEAPON_RANGE, MAX_STATIONARY, FIRE_MODIFIERS = 0x00791888, 0x007e3704, 0x00790cb8
CREATE_RETURN = 0x0065b4be  # createInstance, just past its operator new
INIT_LIST, COMPONENT_LIST, CLAN_AMS, IS_AMS = 0x00656810, 0x007dd054, 0x0078ebc0, 0x0078ebc4
PLAYER_CONTROL_VT, AI_CONTROL_VT, CONTROL_DATA_VT = 0x0077db70, 0x0077db80, 0x0077db5c
GUNNERY, PILOT_VEHICLE, PILOT_SKILLS = 0x24, 0x64, 0x21
NUM_RANGE_RATINGS = 31
PROFILES = ('data\\missions\\profiles\\Pem00001.fit', 'data\\missions\\profiles\\PE000001.FIT',
            'data\\missions\\profiles\\PE000003.fit')
# An inventory item's bytes init(FitIniFile) leaves, by its kind (0 other, 1 weapon, 2 ammo).
ITEM_UNSET = {0: (2, 3, 8, 9, 0xa, 0xb, 0x15, 0x16, 0x17), 1: (2, 3, 9, 0xa, 0xb, 0x15), 2: (2, 3, 8, 9, 0x15, 0x16,
                                                                                            0x17)}
# The pointers past BigGameObject's, by offset: how the port's is named (1 to 7 probe_el_block's kinds, 0 paired).
MOVER_POINTERS = {0xc4: 3, 0xf8: 1, 0x10c: 2, 0x114: 1, 0x11c: 2, 0x124: 0, 0x128: 0, 0x12c: 0, 0x130: 0,
                  0x188: 0, 0x1bc: 0, 0x1c4: 4, 0x1c8: 5, 0x1cc: 6, 0x1d4: 0, 0x7cc: 0, 0x894: 0}
TAIL_FLOATS = (0x8a0, 0x8a4, 0x8ac, 0x8b0, 0x8b4)
# The ElementalActor's words nothing writes (test_appearance_render.py's), its block's fill.
ACTOR_UNWRITTEN = (0x68, 0x88)
ACTOR_SIZE = 0xb8

PU64, PI32, PU8 = ctypes.POINTER(U64), ctypes.POINTER(I32), ctypes.POINTER(ctypes.c_uint8)
SIGNATURES = {
    'probe_el_kind': ([P], I32), 'probe_el_block': ([I32, P], U32),
    'probe_el_tail': ([P, ctypes.c_char_p, PU64], None), 'probe_el_set_tail': ([P, ctypes.c_char_p, P], None),
    'probe_el_item': ([P, I32, ctypes.c_char_p], None), 'probe_el_set_item': ([P, I32, ctypes.c_char_p], None),
    'probe_el_set_ammo_word': ([P, I32, I32], None), 'probe_el_fire_world': ([I32, ctypes.POINTER(ctypes.c_int32), ctypes.POINTER(ctypes.c_float), ctypes.c_float, ctypes.POINTER(ctypes.c_float), ctypes.c_float], None), 'probe_el_hooks': ([], None),
    'probe_el_unhook': ([], None), 'probe_el_collision_world': ([F, F, F], None), 'probe_el_log': ([PU64, I32], I32), 'probe_el_call': ([P, I32, PU64, PU64], I32),
    'probe_el_game_system': ([P], I32), 'probe_el_game_globals': ([ctypes.POINTER(ctypes.c_float)], None),
    'probe_mo_layout': ([PI32, PI32, PI32], I32), 'probe_mo_get': ([P, ctypes.c_char_p, PU64], None),
    'probe_mo_set': ([P, ctypes.c_char_p, PU64], None), 'probe_go_log': ([PU64, I32], I32),
    'probe_mc_init_list': ([ctypes.c_char_p, I32, ctypes.c_float, ctypes.c_float], I32),
    'probe_ot_fastfile_slot': ([], None), 'probe_fastfile_init': ([ctypes.c_char_p], I32),
    'probe_fit_new': ([], P), 'probe_fit_delete': ([P], None), 'probe_fit_open': ([P, ctypes.c_char_p, I32], I32),
    'probe_fit_close': ([P], None),
}


def u32(v):
    return v & 0xffffffff


class Elementals(tb.Buildings, Pilots):
    def __init__(self, rng):
        super().__init__(rng)
        self.stops = {}
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        n = 160
        offs, sizes, kinds = (I32 * n)(), (I32 * n)(), (I32 * n)()
        count = p.probe_mo_layout(offs, sizes, kinds)
        self.layout = [(offs[i], sizes[i], kinds[i]) for i in range(count)]
        self.elog = []
        self.elementals, self.pilot_of, self.orders = [], {}, []
        self.profiles = 0
        self.zero_allocs = False  # main's: every malloc zeroed on both sides

        def elog(entry, value=0):
            self.elog.append(entry)
            return value
        # createInstance's fresh block: what the heap held (its fill), where the port's constructor zeroes. Zeroed
        # as BaseObject::operator new returns it, so the fields no init writes match.
        def fresh(uc, address, size, user_data):
            block = uc.reg_read(UC_X86_REG_EAX)
            if block:
                uc.mem_write(block, bytes(SIZE))
                if not self.zero_allocs:  # +0xe4: the port's block's fill (0x0065b4b0 never writes it)
                    uc.mem_write(block + 0xe4, b'\xff' * 4)
        o.uc.hook_add(UC_HOOK_CODE, fresh, begin=CREATE_RETURN, end=CREATE_RETURN)
        o.stub_function(REMOVE_MECH, lambda o: elog((43, o.arg(0))), 4)
        # The collision's sample (counted: the port's world has no sound system; FIX (A), docs/fixes.md).
        self.samples = 0

        def sample(o):
            self.samples += 1
            return u32(-1)
        o.stub_function(PLAY_SAMPLE, sample, 0x14)
        o.u32(SOUND_SYSTEM, o.alloc(0x40))

    def write_pilot_skill(self, addr, value):
        """The pilot's gunnery (+0x24, a byte) on both sides."""
        self.pilot_write(self.pilot_of[addr], 0x24, bytes([value & 0xff]))

    def world(self, mp=None):
        """Never a network game: Mover::init's player name (a string table's) is the mover tests'."""
        return super().world(mp=False)

    # The setup.
    def setup_elementals(self):
        o, p = self.o, self.probe
        self.pilots_setup()
        o.stubs.pop(tb.TRIGGER_ALARM, None)  # (the pilots' own alarms, real on both sides)
        p.probe_el_hooks()
        # MISC.FST (the parts table) and MISSION.FST (the profiles) registered in slots added on both sides.
        for name in ('MISC.FST', 'MISSION.FST'):
            count = o.r32(MAX_FAST_FILES)
            slots = o.alloc(4 * (count + 1))
            old = o.r32(FAST_FILES)
            for i in range(count):
                o.u32(slots + 4 * i, o.r32(old + 4 * i))
            o.u32(slots + 4 * count, 0)
            o.u32(FAST_FILES, slots)
            o.u32(MAX_FAST_FILES, count + 1)
            p.probe_ot_fastfile_slot()
            fst = str(archives()[name])
            a, c = self.call(FF_INIT, args=(self.cstr(fst),)), p.probe_fastfile_init(fst.encode())
            if a != c:
                raise Fail(f'FastFileInit {name}: original {a}, port {c}')
        a = self.call(INIT_LIST, args=(self.cstr('data\\objects\\compbas.csv'), 0xff, bits(1.0), bits(1.0)))
        c = p.probe_mc_init_list(b'data\\objects\\compbas.csv', 0xff, 1.0, 1.0)
        self.check('initMasterComponentListEXCEL', a, c)
        self.parts = o.r32(COMPONENT_LIST)
        self.num_parts = s32(a) if s32(a) > 0 else 0
        self.num_parts = s32(o.r32(0x007dd050))
        by_form = {}
        for i in range(self.num_parts):
            if s32(o.r32(self.parts + 0x84 * i)) == -1:
                continue
            by_form.setdefault(s32(o.r32(self.parts + 0x84 * i + 8)), []).append(i)
        self.by_form = by_form
        self.ams = [v for v in (s32(o.r32(CLAN_AMS)), s32(o.r32(IS_AMS))) if 0 <= v < 0x100]
        self.compare_fatals('the parts table')

    def part(self, ident, off, fmt='<I'):
        return struct.unpack(fmt, bytes(self.o.read(self.parts + 0x84 * ident + off, struct.calcsize(fmt))))[0]

    # FIT files on both sides.
    def open_fit(self, path, what):
        o, p = self.o, self.probe
        f = self.call(FILE_NEW, args=(0x60,))
        self.call(FIT_CTOR, ecx=f)
        pf = p.probe_fit_new()
        self.check(f'{what}: open', s32(self.call(FIT_OPEN, ecx=f, args=(self.cstr(path), 1, 50))),
                   p.probe_fit_open(pf, path.encode('latin-1'), 1))
        return f, pf

    def close_fit(self, f, pf):
        self.call(FIT_CLOSE, ecx=f)
        self.call(FILE_DELETE, args=(f,))
        self.probe.probe_fit_close(pf)
        self.probe.probe_fit_delete(pf)

    def write_fit(self, name, lines):
        (self.folder / name).write_bytes(('\r\n'.join(['FITini'] + lines + ['FITend']) + '\r\n').encode('latin-1'))

    def game_system(self, rng, what, variant):
        damage, nojump = f32(rng.uniform(0, 40)), f32(rng.uniform(0, 300))
        lines = ['[Elemental:Collision]', f'f DamageOnImpact = {damage!r}']
        if variant != 'no Combat':
            lines += ['[Elemental:Combat]']
            if variant != 'no NoJumpRange':
                lines += [f'f NoJumpRange = {nojump!r}']
        self.write_fit('gamesys.fit', lines)
        f, pf = self.open_fit('gamesys.fit', what)
        a = s32(self.call(LOAD_GAME_SYSTEM, args=(f,)))
        c = self.probe.probe_el_game_system(pf)
        self.check(f'{what} ({variant}): its answer', a, c)
        self.counts[f'game system {variant} {a}'] = self.counts.get(f'game system {variant} {a}', 0) + 1
        out = (ctypes.c_float * 2)()
        self.probe.probe_el_game_globals(out)
        self.check(f'{what}: the globals', (fl(self.o.r32(DAMAGE_ON_IMPACT)), fl(self.o.r32(NO_JUMP_RANGE))),
                   (out[0], out[1]))
        self.close_fit(f, pf)
        self.compare_fatals(what)

    # The objects.
    def add_object(self, addr, port, what):
        if self.probe.probe_el_kind(port) != ELEMENTAL:
            return super().add_object(addr, port, what)
        self.pair(addr, port)
        self.kind[addr] = ELEMENTAL
        return ELEMENTAL

    def port_image(self, addr):
        """The elemental in the original's layout, every pointer in the original's terms."""
        if self.kind[addr] != ELEMENTAL:
            return super().port_image(addr)
        p, c = self.probe, self.o2p[addr]
        img, ptrs = ctypes.create_string_buffer(0x8a0), (U64 * 64)()
        p.probe_mo_get(c, img, ptrs)
        out = bytearray(img.raw) + bytearray(SIZE - 0x8a0)
        names = {}
        for off, k in fx.POINTERS.items():
            v = ptrs[k]
            names[off] = (p.probe_ot_block(v) if v else 0) if k == 0 else self.name_port(v, f'+{off:#x}')
        k = 7
        for off, _, kind in self.layout:
            if kind != 2:
                continue
            v = ptrs[k]
            k += 1
            how = MOVER_POINTERS.get(off)
            if how is None:
                raise Fail(f'+{off:#x}: a pointer the test doesn\'t name (test bug)')
            names[off] = p.probe_el_block(how, v) if how else self.name_port(v, f'+{off:#x}')
        for off, v in names.items():
            struct.pack_into('<I', out, off, v)
        tail, car = ctypes.create_string_buffer(0x38), U64()
        p.probe_el_tail(c, tail, ctypes.byref(car))
        out[0x8a0:0x8d8] = tail.raw[:0x38]
        struct.pack_into('<I', out, 0x8d4, self.name_port(car.value, 'the carrier'))
        return bytes(out), None

    def name_port(self, v, what):
        if not v:
            return 0
        if v in self.p2o:
            return self.p2o[v]
        raise Fail(f'{what}: the port names {v:#x}, nothing of the test\'s')

    def covered(self):
        if not hasattr(self, '_covered'):
            cov = set(range(4, 0x84))
            for off, size, _ in self.layout:
                cov.update(range(off, off + size))
            cov.update(range(0x8a0, SIZE))
            self._covered = cov
        return self._covered

    def floats(self):
        if not hasattr(self, '_floats'):
            fs = set(fx.FLOATS) | set(TAIL_FLOATS)
            for off, size, kind in self.layout:
                if kind == 1:
                    fs.update(range(off, off + size, 4))
            self._floats = fs
        return self._floats

    def compare_object(self, addr, what, unset=()):
        if self.kind[addr] != ELEMENTAL:
            return super().compare_object(addr, what, unset)
        o = self.o
        orig = bytes(o.read(addr, SIZE))
        img = self.port_image(addr)[0]
        cov, floats, pad = self.covered(), self.floats(), set(fx.PADDING)
        bad = []
        for off in range(4, SIZE, 4):
            if any(s <= off < s + n for s, n in unset):
                continue
            if off in floats:
                a, c = fl(struct.unpack_from('<I', orig, off)[0]), fl(struct.unpack_from('<I', img, off)[0])
                if not close(a, c):
                    bad.append(f'+{off:#x}: original {a!r}, port {c!r}')
                continue
            if any(b in cov and b not in pad and orig[b] != img[b] for b in range(off, off + 4)):
                bad.append(f'+{off:#x}: original {orig[off:off + 4].hex()}, port {img[off:off + 4].hex()}')
        if bad:
            raise Fail(f'{what}: ' + '; '.join(bad[:16]) + (f' ({len(bad)} words)' if len(bad) > 16 else ''))
        self.compare_parts(addr, what)

    def item_counts(self, addr):
        return self.o.read(addr + 0x118, 3)

    def compare_parts(self, addr, what):
        """Its inventory's items, its control and orders, its appearance."""
        o, p, c = self.o, self.probe, self.o2p[addr]
        inv = o.r32(addr + 0x114)
        if inv:
            for i in range(sum(self.item_counts(addr))):
                buf = ctypes.create_string_buffer(0x1c)
                p.probe_el_item(c, i, buf)
                a = bytes(o.read(inv + 0x1c * i, 0x1c))
                if a != buf.raw[:0x1c]:
                    raise Fail(f'{what}: item {i}: original {a.hex()}, port {buf.raw[:0x1c].hex()}')
        control = o.r32(addr + 0x1c8)
        if control:
            vt = o.r32(control)
            if o.r32(control + 4) != addr:
                raise Fail(f'{what}: its control\'s mover: {o.r32(control + 4):#x}')
            data = o.r32(control + 8)
            if data:
                self.check(f'{what}: its orders\' class', hex(o.r32(data)), hex(CONTROL_DATA_VT))
            self.counts[f'control {vt:#x}'] = self.counts.get(f'control {vt:#x}', 0) + 1
        app = o.r32(addr + 0x1c4)
        if app:
            ptrs = (U64 * 64)()
            img = ctypes.create_string_buffer(0x8a0)
            p.probe_mo_get(c, img, ptrs)
            k, port_app = 7, None
            for off, _, kind in self.layout:
                if kind == 2:
                    if off == 0x1c4:
                        port_app = ptrs[k]
                    k += 1
            a = bytearray(o.read(app, ACTOR_SIZE))
            buf = ctypes.create_string_buffer(0x200)
            p.probe_ar_image(port_app, buf)
            b = bytearray(buf.raw[:ACTOR_SIZE])
            if struct.unpack_from('<I', a, 0x10)[0] != addr:
                raise Fail(f'{what}: its appearance\'s object')
            a[0:4], a[0x10:0x14] = bytes(4), bytes(4)
            for off in ACTOR_UNWRITTEN:
                a[off:off + 4] = b[off:off + 4] = bytes(4)
            if a != b:
                k = next(i for i in range(ACTOR_SIZE) if a[i] != b[i]) & ~3
                raise Fail(f'{what}: its appearance at +{k:#x}: original {a[k:k + 4].hex()}, port {b[k:k + 4].hex()}')

    def settle_items(self, addr, failed, stop=0, master_read=False):
        """init(FitIniFile)'s unwritten item bytes: the port's. When it failed at item stop, the items after it and
        that one's bytes (but its MasterID when read) are the port's too: init never reached them."""
        o, p, c = self.o, self.probe, self.o2p[addr]
        inv = o.r32(addr + 0x114)
        if not inv:
            return
        n_other, n_weapons, n_ammo = self.item_counts(addr)
        for i in range(n_other + n_weapons + n_ammo):
            buf = ctypes.create_string_buffer(0x1c)
            p.probe_el_item(c, i, buf)
            port = buf.raw[:0x1c]
            kind = 0 if i < n_other else 1 if i < n_other + n_weapons else 2
            item = bytearray(o.read(inv + 0x1c * i, 0x1c))
            if failed and i >= stop:
                read = item[0]
                item = bytearray(port)
                if i == stop and master_read:
                    item[0] = read
            for b in ITEM_UNSET[kind]:
                item[b] = port[b]
            o.write(inv + 0x1c * i, bytes(item))

    # Fields on both sides.
    def write_fields(self, addr, changes):
        """Bytes at original offsets (below 0x8a0: through Mover's image; from 0x8a0: the tail) on both sides."""
        o, p, c = self.o, self.probe, self.o2p[addr]
        img, ptrs = ctypes.create_string_buffer(0x8a0), (U64 * 64)()
        p.probe_mo_get(c, img, ptrs)
        body = bytearray(img.raw)
        tail, car = ctypes.create_string_buffer(0x38), U64()
        p.probe_el_tail(c, tail, ctypes.byref(car))
        t = bytearray(tail.raw[:0x38])
        carrier = car.value
        for off, data in changes:
            o.write(addr + off, data)
            if off == 0x8d4:
                carrier = self.o2p.get(struct.unpack('<I', data)[0]) or 0
            elif off >= 0x8a0:
                t[off - 0x8a0:off - 0x8a0 + len(data)] = data
            else:
                body[off:off + len(data)] = data
        p.probe_mo_set(c, bytes(body), ptrs)
        p.probe_el_set_tail(c, bytes(t), carrier or None)

    def heap_memory(self, what, oh, ph, masks=()):
        """As the base's, less the pilots' blocks in systemHeap (their C++ objects; compared field by field)."""
        masks = list(masks) + self.taken(oh, self.part_blocks()) + self.slack(oh)
        if oh == self.sys_orig:
            masks += self.taken(oh, getattr(self, 'pilots_made', []))
        super().heap_memory(what, oh, ph, masks)

    def slack(self, heap):
        """The bytes past what was asked in the elementals' plain blocks (the name, the ammo totals, each weapon's
        range ratings): what the heap's block held before, on each side its own."""
        o, out = self.o, []
        for a in self.elementals:
            if a not in self.kind:
                continue
            blocks = []
            name = o.r32(a + 0xc4)
            if name:
                blocks.append((name, len(bytes(o.read(name, 0x100)).split(b'\0')[0]) + 1))
            totals = o.r32(a + 0x11c)
            if totals:
                blocks.append((totals, 0xc * (o.r32(a + 0x120) & 0xff)))
            inv = o.r32(a + 0x114)
            n_other, n_weapons, _ = self.item_counts(a)
            for i in range(n_other, n_other + n_weapons) if inv else ():
                data = o.r32(inv + 0x1c * i + 0x18)
                if data:
                    blocks.append((data, 8 * NUM_RANGE_RATINGS))
            for b, asked in blocks:
                size = (o.r32(b - 8) & ~1) - 8
                if self.taken(heap, [b]) and size > asked:
                    out.append((b + asked, size - asked))
        return out

    def part_blocks(self):
        """The live elementals' C++ parts (compared field by field): the appearance, the control and its orders,
        the dynamics, the inventory (its items 0x1c bytes in the original, 0x20 in the port); and every orders'
        block made (a control let go leaves its orders, in both)."""
        o, out = self.o, []
        for a in self.elementals:
            if a not in self.kind:
                continue
            control = o.r32(a + 0x1c8)
            out += [o.r32(a + 0x1c4), control, o.r32(control + 8) if control else 0, o.r32(a + 0x1cc),
                    o.r32(a + 0x114)]
        return [b for b in out + self.orders if b]

    # Logs.
    def compare_log(self, what):
        """The pilots' stand-ins' entries (57, 59, 60: the gameobj probe's log) apart from the trains' hooks' log."""
        orig = self.log
        self.log = [e for e in orig if e[0] not in (57, 59, 60)]
        mine = [e for e in orig if e[0] in (57, 59, 60)]
        super().compare_log(what)
        out = (U64 * 4096)()
        n = self.probe.probe_go_log(out, 4096)
        words, port, k = list(out)[:n], [], 0
        while k < n:
            m = words[k]
            e = tuple(words[k + 1:k + 1 + m])
            port.append(self.pilot_entry(e) or e)
            k += 1 + m
        self.check(f'{what}: the pilots\' stand-ins', [tuple(str(v) for v in x) for x in mine],
                   [tuple(str(v) for v in x) for x in port])

    def compare_elog(self, what):
        out = (U64 * 4096)()
        n = self.probe.probe_el_log(out, 4096)
        words, port, k = list(out)[:n], [], 0
        while k < n:
            m = words[k]
            e = list(words[k + 1:k + 1 + m])
            if e[0] == 44:
                e[1], e[2] = self.name_port(e[1], what), self.name_port(e[2], what)
            elif e[0] == 45:
                e[1], e[2], e[3] = self.probe.probe_ot_block(e[1]), self.name_port(e[2], what), \
                    self.name_port(e[3], what)
            port.append(tuple(u32(v) for v in e))
            k += 1 + m
        orig, self.elog = self.elog, []
        for x in orig:
            self.counts[f'log {x[0]}'] = self.counts.get(f'log {x[0]}', 0) + 1
        self.check(f'{what}: the stand-ins\' log', [tuple(hex(v) for v in x) for x in orig],
                   [tuple(hex(v) for v in x) for x in port])

    def compare_elemental(self, addr, what):
        self.compare_fatals(what)
        self.compare_log(what)
        self.compare_elog(what)
        self.compare_blog(what)
        self.compare_object(addr, what)
        pilot = self.pilot_of.get(addr)
        if pilot:
            self.compare_pilot(pilot, f'{what}: its pilot')

    # Calls on both sides.
    def el_call(self, addr, fn, what, *args, words=None):
        """fn on both sides: (the original's answer, the port's, the port's out words)."""
        o, p = self.o, self.probe
        a_words = (U64 * 12)(*(words if words is not None else [u32(x) for x in args]))
        out = (U64 * 8)()
        a = self.call(FUNCTIONS[fn], ecx=addr, args=args)
        c = p.probe_el_call(self.o2p[addr], fn, a_words, out)
        return a, c, list(out)

    def make(self, ident, what, rng):
        a = self.create(ident, what)
        if not a:
            return 0
        self.compare_log(what)
        self.compare_elog(what)
        self.elementals.append(a)
        # Its pilot, its unit.
        pilot = self.make_pilot(f'{what}: its pilot')
        self.pilot_write_pointer(pilot, PILOT_VEHICLE, a, self.o2p[a])
        self.write_pointer(a, 0x124, pilot)
        self.pilot_of[a] = pilot
        # Its control.
        self.set_control(a, rng.choice((1, 2, 2, 2, 3, 5)), rng.choice((3, 3, 3, 3, 2)), what)
        self.compare_elemental(a, f'{what}: setControl')
        self.counts['elementals made'] = self.counts.get('elementals made', 0) + 1
        return a

    def set_control(self, a, kind, data, what):
        """setControl(kind, data) on both sides; its orders' block kept (a control let go leaves its orders)."""
        if kind == 3 and not self.o.r32(a + 0x1c8):
            kind = 2  # (kept, with none: the original writes through 8; FIX (A))
        x, y, _ = self.el_call(a, 3, what, kind, data)
        self.check(f'{what}: setControl({kind}, {data})', s32(x), y)
        key = f'setControl {kind} {data}: {s32(x)}'
        self.counts[key] = self.counts.get(key, 0) + 1
        control = self.o.r32(a + 0x1c8)
        if control and self.o.r32(control + 8) and self.o.r32(control + 8) not in self.orders:
            self.orders.append(self.o.r32(control + 8))

    def write_pointer(self, addr, off, orig):
        """A Mover pointer field (paired object) on both sides."""
        o, p, c = self.o, self.probe, self.o2p[addr]
        img, ptrs = ctypes.create_string_buffer(0x8a0), (U64 * 64)()
        p.probe_mo_get(c, img, ptrs)
        k = 7
        for f, _, kind in self.layout:
            if kind == 2:
                if f == off:
                    ptrs[k] = self.o2p[orig] if orig else 0
                k += 1
        p.probe_mo_set(c, img.raw, ptrs)
        o.u32(addr + off, orig)

    # The profiles.
    def random_profile(self, rng, name):
        """A profile of the test's: (its file name, whether it is whole)."""
        bf = self.by_form
        others_pool = [i for f in (0, 1, 3, 4, 5, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x11, 0x12, 0x13) for i in
                       bf.get(f, [])]
        if self.free_sensors() > 6:
            others_pool += bf.get(2, [])[:4]
        weapons = [i for f in (6, 7, 8, 9) for i in bf.get(f, [])]
        ammo = bf.get(10, [])
        n_other = rng.choice((0, 0, 1, 2, 3, 5))
        n_weapons = rng.choice((0, 1, 1, 2, 3, 4))
        n_ammo = rng.choice((0, 0, 1, 2, 3))
        drop = rng.random() < 0.2
        lines = ['[Header]', 'st FileType = "%s"' % rng.choice(('ElementalProfile',) * 12 + ('ElementalType',)),
                 '[General]', 'ul ID = 7']
        # (always a Name: with none the original copies its stack's leftovers; FIX (A), docs/elementals.md)
        lines.append('st Name = "%s"' % rng.choice(('Hicks', 'Toad', 'E', 'A long elemental name')))
        lines += [f'f CurTonnage = {f32(rng.uniform(0, 30))!r}', f'l CurHealth = {rng.choice((1, 3, 11, 40))}',
                  'st icon = "%s"' % rng.choice(('na.gif', 'elm1.tga', 'x' * 18)),
                  '[Engine]', f'uc MaxMoveSpeed = {rng.choice((0, 3, 6, 12, 17, 18, 26, 30, 200))}',
                  f'f JumpRange = {rng.choice((0.0, 0.0, 30.0, f32(rng.uniform(0, 200))))!r}',
                  '[InventoryInfo]', f'uc NumOther = {n_other}', f'uc NumWeapons = {n_weapons}',
                  f'uc NumAmmo = {n_ammo}']
        items = []
        head = len(lines)
        for i in range(n_other):
            pool = others_pool + (self.ams if rng.random() < 0.2 else [])
            items.append([f'[Item:{i}]', f'uc MasterID = {rng.choice(pool)}'])
        for i in range(n_other, n_other + n_weapons):
            ident = rng.choice(weapons + self.ams)
            items.append([f'[Item:{i}]', f'uc MasterID = {ident}', f'uc FacesForward = {rng.choice((0, 1))}'])
        for i in range(n_other + n_weapons, n_other + n_weapons + n_ammo):
            amount = rng.choice(('l Amount = -1', 'l Amount = 12', 'uc Amount = 7', 'l Amount = 70000',
                                 'l Amount = 0'))
            items.append([f'[Item:{i}]', f'uc MasterID = {rng.choice(ammo)}', amount])
        for item in items:
            lines += item
        # Where init stops if it fails: the first item it doesn't finish, and whether it read that one's MasterID
        # (an item's lines: its block, MasterID, then FacesForward or Amount). Before the items, none is reached.
        self.stops[name] = (0, False)
        if drop:
            k = rng.choice([k for k in range(4, len(lines)) if not lines[k].startswith('st Name')])
            start = head
            for i, item in enumerate(items):
                if start <= k < start + len(item):
                    self.stops[name] = (i, k - start >= 2)
                start += len(item)
            del lines[k]
        self.write_fit(name, lines)
        return name

    def give_profile(self, addr, path, what):
        f, pf = self.open_fit(path, what)
        a, c, _ = self.el_call(addr, 2, what, f, words=[pf])
        self.check(f'{what}: init(FitIniFile)', s32(a), c)
        self.close_fit(f, pf)
        stop, master_read = self.stops.get(path, (0, False))
        if s32(a) != 0 and (stop or master_read):
            self.counts['profiles failed in an item'] = self.counts.get('profiles failed in an item', 0) + 1
        self.settle_items(addr, s32(a) != 0, stop, master_read)
        self.compare_elemental(addr, f'{what}: init(FitIniFile) {s32(a)}')
        key = f'profile {path.split(chr(92))[-1]} {s32(a)}' if path in PROFILES else f'profiles {s32(a)}'
        self.counts[key] = self.counts.get(key, 0) + 1
        return s32(a)

    def delete_elemental(self, addr, what):
        for a in self.elementals:  # (no carrier left naming it: its address is reused)
            if a != addr and a in self.kind and self.o.r32(a + 0x8d4) == addr:
                self.write_fields(a, [(0x8d4, bytes(4))])
        for a in self.kind:  # (nor a collision-free object naming it, +0x4c)
            if a != addr and self.kind[a] == ELEMENTAL and self.o.r32(a + 0x4c) == addr:
                img, ptrs = ctypes.create_string_buffer(0x8a0), (U64 * 64)()
                self.probe.probe_mo_get(self.o2p[a], img, ptrs)
                ptrs[fx.POINTERS[0x4c]] = 0
                self.probe.probe_mo_set(self.o2p[a], img.raw, ptrs)
                self.o.u32(a + 0x4c, 0)
        for a, pl in self.pilot_of.items():  # (nor a ram order's target, +0x94c +0x11c)
            if a != addr and self.o.r32(pl + 0xa68) == addr:
                self.pilot_write_pointer(pl, 0xa68, 0, None)
        pilot = self.pilot_of.pop(addr, None)
        if pilot:
            self.pilot_write_pointer(pilot, PILOT_VEHICLE, 0, None)
        self.delete(addr)
        self.elementals = [a for a in self.elementals if a != addr]
        self.compare_fatals(what)
        self.compare_elog(what)
        if pilot:
            self.delete_pilot(pilot, what)

    # A random call.
    def random_fields(self, rng, addr):
        o = self.o
        ch = []
        r = rng.random
        if r() < 0.4:
            ch.append((0x8c4, struct.pack('<i', rng.choice((1, 2, 5, 11, 40, 0, -3)))))
        if r() < 0.2:
            ch.append((0x8c0, struct.pack('<i', rng.choice((11, 3, 40)))))
        if r() < 0.3:
            ch.append((0x178, struct.pack('<f', rng.choice((0.0, 3.0, 6.0, 6.5, 18.0, 27.0, 999.0, 1000.0,
                                                            f32(rng.uniform(0, 60)), float('nan'))))))
        if r() < 0.2:
            ch.append((0x8cc, struct.pack('<i', rng.choice((0, 1, 1, 7)))))
        if r() < 0.2:
            ch.append((0x8a0, struct.pack('<f', rng.choice((0.0, -1.0, 30.0, f32(rng.uniform(0, 90)))))))
        if r() < 0.3:
            ch.append((0x8a8, struct.pack('<i', rng.choice((0, 0, 1)))))
            ch.append((0x8ac, struct.pack('<3f', *(f32(rng.uniform(-500, 500)) for _ in range(3)))))
        if r() < 0.2:
            ch.append((0x8bc, struct.pack('<i', rng.randrange(-5, 100))))
        if r() < 0.15:
            others = [a for a in self.kind if a != addr]
            ch.append((0x8d4, struct.pack('<I', rng.choice([0, 0] + others[:20]))))
        if r() < 0.2:  # None: UserHeap::init's fill (0x00647d40)
            v = rng.choice((0.0, None, f32(rng.uniform(-100, 100))))
            ch.append((0xe4, b'\xff\xff\xff\xff' if v is None else struct.pack('<f', v)))
        if r() < 0.1:
            ch.append((0x30, struct.pack('<i', rng.choice((0, 0, 1, 2)))))
        if ch:
            self.write_fields(addr, ch)
        inv = o.r32(addr + 0x114)
        n = sum(self.item_counts(addr))
        if inv and n and r() < 0.3:
            i = rng.randrange(n)
            buf = ctypes.create_string_buffer(0x1c)
            self.probe.probe_el_item(self.o2p[addr], i, buf)
            item = bytearray(buf.raw[:0x18])
            struct.pack_into('<i', item, 4, rng.choice((0, 0, 1)))
            if r() < 0.3:
                struct.pack_into('<h', item, 0x16, rng.choice((0, 5, 300, -2)))
            o.write(inv + 0x1c * i, bytes(item))
            self.probe.probe_el_set_item(self.o2p[addr], i, bytes(item))
        totals, k = o.r32(addr + 0x11c), s32(o.r32(addr + 0x120) << 24) >> 24
        if totals and k > 0 and r() < 0.2:
            j = rng.randrange(k)
            v = rng.choice((0, 0, 3, 9999, -1))
            o.u32(totals + 0xc * j + 4, u32(v))
            self.probe.probe_el_set_ammo_word(self.o2p[addr], 3 * j + 1, v)
        pilot = self.pilot_of.get(addr)
        if pilot and r() < 0.2:
            self.pilot_write(pilot, GUNNERY, bytes([rng.choice((0, 50, 70, 99, 0x80, 0xff))]))

    def random_call(self, rng, addr, what):
        o = self.o
        fn = rng.choice((3, 4, 4, 5, 5, 5, 5, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 20, 21, 22,
                         22, 23, 23, 24, 0, 60, 60, 60, 60, 61))
        n = sum(self.item_counts(addr))
        index = rng.choice((-1, 0, 1, 2, n - 1, n, n + 1, rng.randrange(-2, n + 3)))
        name = NAMES.get(fn, str(fn))
        if fn == 21 and not o.r32(addr + 0x114):
            return
        if fn in (20, 22) and not o.r32(addr + 0x114) and self.item_counts(addr)[1]:
            return
        if fn in (23,) and not (0 <= index < n):
            index = max(0, min(index, n - 1))
        if fn in (20, 22, 23) and not o.r32(addr + 0x11c) and o.r32(addr + 0x114):
            # No ammo totals: the original reads them through address 0 for a weapon that takes ammo (0x68b7bc).
            other, weapons, _ = self.item_counts(addr)
            inv = o.r32(addr + 0x114)
            for i in ([index] if fn == 23 else range(other, other + weapons)):
                if 0 <= i < n and o.read(o.r32(MASTER_LIST) + 0x84 * o.read(inv + 0x1c * i, 1)[0] + 0x64, 1)[0]:
                    return
        if fn == 21:
            old = o.r32(addr + 0x11c)  # (a new table each time: the old one kept, as the game would lose it)
        if fn == 3:
            self.set_control(addr, rng.choice((1, 2, 3, 3, 3, 4)), rng.choice((3, 3, 3, 0)), what)
            self.compare_elemental(addr, f'{what}: setControl')
            return
        if fn == 5:
            a = self.random_hit(rng, addr, what)
            return a
        if fn == 60:
            return self.random_collision(rng, addr, what)
        if fn == 61:
            return self.random_destruction(rng, addr, what)
        if fn == 6 and not o.r32(addr + 0xc4):
            return  # (no interface name: the original's strlen reads through null; FIX (A))
        if fn == 6:
            buf = o.alloc(0x800)
            o.write(buf, bytes(0x800))
            pbuf = ctypes.create_string_buffer(0x800)
            given = rng.random() < 0.8
            a = self.call(FUNCTIONS[6], ecx=addr, args=(buf if given else 0,))
            c = self.probe.probe_el_call(self.o2p[addr], 6, (U64 * 12)(ctypes.addressof(pbuf) if given else 0),
                                         (U64 * 8)())
            self.check(f'{what}: getVitalInfo', s32(a), c)
            if given:
                x, y = bytes(o.read(buf, s32(a))), pbuf.raw[:c]
                if x != y:
                    k = next((i for i in range(min(len(x), len(y))) if x[i] != y[i]), min(len(x), len(y))) & ~3
                    raise Fail(f'{what}: getVitalInfo\'s record at +{k:#x}: original {x[k:k + 16].hex()}, port '
                               f'{y[k:k + 16].hex()} ({len(x)} and {len(y)} bytes)')
        elif fn == 7:
            # Mover::calcAttackChance, real on both sides: the difficulty and skills, the range classes, the fire
            # modifiers, how long a target must stand still, the pilot's gunnery, and a target (an object or a place).
            # (The world is drawn from its own generator: the rounds' draws are the earlier tests' stream.)
            target = rng.choice([0] + [x for x in self.kind if x != addr][:20])
            rng.choice((0.0, 55.5, -1.0))
            given_class, given_point = rng.choice((0, 1)), rng.choice((0, 1))
            point = o.alloc(12)
            xyz = [f32(rng.uniform(-300, 300)) for _ in range(3)]
            o.write(point, struct.pack('<3f', *xyz))
            cls = o.alloc(4)
            o.u32(cls, u32(-7))
            rng_, extra = f32(rng.uniform(0, 400)), f32(rng.uniform(-30, 30))
            aim = rng.choice((-1, 0, 3))
            more = random.Random(bits(rng_) ^ bits(extra) ^ index)
            if target == 0:
                aim = -1  # (the original reads the target's class through 0)
            elif more.random() < 0.3:
                aim = more.choice((1, 2, 4, 5, 7, 9, -4))
            diff = more.choice((0, 1, 2))
            skills = [more.randrange(0, 150) for _ in range(4)]
            ranges = [f32(more.uniform(0, 300)) for _ in range(3)]
            ranges[1] = f32(ranges[0] + more.uniform(0, 400))
            stationary = f32(more.choice((0.0, 1.0, 5.0, more.uniform(0, 20))))
            mods = [f32(more.uniform(-100, 100)) for _ in range(30)]
            length = f32(more.choice((0.016, 0.05, 0.25)))
            o.u32(DIFFICULTY, diff)
            o.write(PLAYER_SKILLS, struct.pack('<2i', *skills[:2]))
            o.write(ENEMY_SKILLS, struct.pack('<2i', *skills[2:]))
            o.write(WEAPON_RANGE, struct.pack('<3f', *ranges))
            o.write(MAX_STATIONARY, struct.pack('<f', stationary))
            o.write(FIRE_MODIFIERS, struct.pack('<30f', *mods))
            o.write(0x00794730, struct.pack('<f', length))
            self.probe.probe_el_fire_world(diff, (I32 * 4)(*skills), (F * 3)(*ranges), stationary, (F * 30)(*mods), length)
            self.write_pilot_skill(addr, more.randrange(-5, 20))
            self.call(FUNCTIONS[7], ecx=addr, args=(target, u32(aim), bits(rng_), u32(index), bits(extra),
                                                    cls if given_class else 0, point if given_point else 0))
            a = f32(float(o.st0()))
            out = (U64 * 8)()
            words = [self.o2p.get(target, 0) if target else 0, u32(aim), bits(rng_), u32(index), bits(extra),
                     given_class, given_point] + [bits(v) for v in xyz]
            self.probe.probe_el_call(self.o2p[addr], 7, (U64 * 12)(*words), out)
            if not close(a, fl(out[0])) and not (a != a and fl(out[0]) != fl(out[0])):
                raise Fail(f'{what}: calcAttackChance({index}): original {a!r}, port {fl(out[0])!r}')
            self.check(f'{what}: calcAttackChance({index}) range class', s32(o.r32(cls)) if given_class else -7,
                       s32(out[1]))
        elif fn == 8:
            flag = rng.choice((0, 1))
            v = o.alloc(12)
            o.write(v, struct.pack('<3f', -1.0, -1.0, -1.0))
            a = self.call(FUNCTIONS[8], ecx=addr, args=(v if flag else 0,))
            out = (U64 * 8)()
            c = self.probe.probe_el_call(self.o2p[addr], 8, (U64 * 12)(flag), out)
            self.check(f'{what}: isJumping', (s32(a), bytes(o.read(v, 12)).hex()),
                       (c, struct.pack('<3I', out[0], out[1], out[2]).hex()))
        elif fn == 9:
            f1, f2 = rng.choice((0, 1)), rng.choice((0, 1))
            n1, n2 = o.alloc(4), o.alloc(4)
            o.u32(n1, u32(-7))
            o.u32(n2, u32(-7))
            self.call(FUNCTIONS[9], ecx=addr, args=(n1 if f1 else 0, n2 if f2 else 0))
            a = f32(float(o.st0()))
            out = (U64 * 8)()
            self.probe.probe_el_call(self.o2p[addr], 9, (U64 * 12)(f1, f2), out)
            self.check(f'{what}: getJumpRange', (a, s32(o.r32(n1)), s32(o.r32(n2))),
                       (fl(out[0]), s32(out[1]), s32(out[2])))
        elif fn == 14:
            if not o.r32(addr + 0x1c8) or not o.r32(o.r32(addr + 0x1c8) + 8):
                return
            a, c, _ = self.el_call(addr, 14, what)
            self.check(f'{what}: getThrottle', s32(a), c)
        elif fn == 15:
            v = o.alloc(12)
            hs = rng.randrange(0, 5)
            self.call(FUNCTIONS[15], ecx=addr, args=(v, hs))
            out = (U64 * 8)()
            self.probe.probe_el_call(self.o2p[addr], 15, (U64 * 12)(hs), out)
            self.check(f'{what}: getPositionFromHS', bytes(o.read(v, 12)).hex(),
                       struct.pack('<3I', out[0], out[1], out[2]).hex())
        else:
            args = ()
            if fn in (4, 20):
                args = (rng.choice((0, 1)),)
            elif fn in (23, 24):
                args = (u32(index),)
            elif fn == 17:
                args = (rng.choice([0] + list(self.kind)[:5]), 1, 2, 3)
            elif fn == 18:
                args = (u32(index), 1)
            elif fn == 19:
                args = (rng.choice((0, 1)),)
            words = [self.o2p.get(x, 0) if (fn == 17 and k == 0 and x) else x for k, x in enumerate(args)]
            a, c, _ = self.el_call(addr, fn, what, *args, words=words)
            if fn not in (19, 20, 21, 0):
                self.check(f'{what}: {name}', s32(a), c)
        self.counts[name] = self.counts.get(name, 0) + 1
        self.compare_elemental(addr, f'{what}: {name}')

    def type_of(self, addr):
        """The original's getObjectType (vtable +0x10)."""
        return self.call(self.o.r32(self.o.r32(addr) + 0x10), ecx=addr)

    def random_collision(self, rng, addr, what):
        """ElementalType::handleCollision(addr, collider) on both sides: the collider any live object, an elemental
        among them standing in for each class the switch takes (its class word changed, then put back); its pilot's
        side and ram order drawn, the thresholds drawn, the collision-free object left from earlier calls or now and
        then the collider, with its time drawn."""
        o, p = self.o, self.probe
        # (a test object of another kind whose class word is a mech's or a vehicle's has no pilot: left out)
        others = [x for x in self.kind if x != addr and (self.kind[x] == ELEMENTAL or s32(o.r32(x + 4)) not in (2, 3))]
        if not others:
            return
        collider = rng.choice(others)
        old_class = None
        if self.kind[collider] == ELEMENTAL and rng.random() < 0.8:
            old_class = o.read(collider + 4, 4)
            classes = COLLIDER_CLASSES
            if not (o.r32(collider + 0x124) and o.r32(addr + 0x124)):
                classes = classes[2:]  # (a mech or vehicle with no pilot: the original reads +0x68 through 0; FIX (A))
            self.write_fields(collider, [(4, struct.pack('<i', rng.choice(classes)))])
            for who, other in ((collider, addr), (addr, collider)):
                pilot = self.pilot_of.get(who)
                if pilot and rng.random() < 0.5:
                    self.pilot_write(pilot, 0x68, bytes([rng.choice((1, 0xff))]))
                if pilot and rng.random() < 0.4:
                    self.pilot_write(pilot, 0x94c + 0x18, struct.pack('<i', rng.choice((0x10, 0x10, 2))))
                    self.pilot_write(pilot, 0x94c + 0xfc, struct.pack('<i', rng.choice((2, 2, 1))))
                    target = rng.choice((other, other, 0))
                    self.pilot_write_pointer(pilot, 0x94c + 0x11c, target, self.o2p.get(target, 0) if target else 0)
        values = [f32(rng.choice((0.0, 5.0, 30.0, rng.uniform(0, 60)))), f32(rng.choice((0.0, 3.0, 50.0, 100.0))),
                  f32(rng.choice((0.0, 15.0, rng.uniform(0, 45))))]
        o.write(COLLISION_GLOBALS, struct.pack('<3f', *values))
        p.probe_el_collision_world(*values)
        if rng.random() < 0.3:
            self.piece_world()
        if rng.random() < 0.2:  # (the collision-free time: the clock's either side, or NaN, C0 set on unordered)
            clock = struct.unpack('<f', o.read(0x007f09c4, 4))[0]  # (scenarioTime)
            free = f32(rng.choice((clock - 1.0, clock + 1.0, float('nan'))))
            self.write_fields(addr, [(0x50, struct.pack('<f', free))])
            img, ptrs = ctypes.create_string_buffer(0x8a0), (U64 * 64)()  # (free from this collider: +0x4c)
            p.probe_mo_get(self.o2p[addr], img, ptrs)
            ptrs[fx.POINTERS[0x4c]] = self.o2p[collider]
            p.probe_mo_set(self.o2p[addr], img.raw, ptrs)
            o.u32(addr + 0x4c, collider)
        cls = s32(o.r32(collider + 4))
        before = self.samples
        a = self.call(FUNCTIONS[60], ecx=self.type_of(addr), args=(addr, collider))
        c = p.probe_el_call(self.o2p[addr], 60, (U64 * 12)(self.o2p[collider]), (U64 * 8)())
        self.check(f'{what}: handleCollision (class {cls})', s32(a), c)
        key = f'handleCollision class {cls}' + (' sample' if self.samples != before else '')
        self.counts[key] = self.counts.get(key, 0) + 1
        if old_class is not None:
            self.write_fields(collider, [(4, bytes(old_class))])
        self.compare_elemental(addr, f'{what}: handleCollision (class {cls})')
        if self.kind.get(collider) == ELEMENTAL:
            self.compare_elemental(collider, f'{what}: handleCollision\'s collider')

    def random_destruction(self, rng, addr, what):
        """ElementalType::handleDestruction(addr, collider) on both sides (a pilot always there: with none the
        original tells address 0 after its Fatal; FIX (A))."""
        if not self.pilot_of.get(addr):
            return
        o = self.o
        if rng.random() < 0.3:
            self.write_fields(addr, [(0x79c, struct.pack('<i', rng.choice((0, 1))))])
        others = [x for x in self.kind if x != addr]
        collider = rng.choice([0] + others[:20])
        a = self.call(FUNCTIONS[61], ecx=self.type_of(addr), args=(addr, collider))
        c = self.probe.probe_el_call(self.o2p[addr], 61, (U64 * 12)(self.o2p.get(collider, 0) if collider else 0),
                                     (U64 * 8)())
        self.check(f'{what}: handleDestruction', s32(a), c)
        edge = s32(o.r32(addr + 0x79c)) != 0
        self.counts[f'handleDestruction edge {int(edge)}'] = self.counts.get(f'handleDestruction edge {int(edge)}', 0) + 1
        self.compare_elemental(addr, f'{what}: handleDestruction')

    def random_hit(self, rng, addr, what):
        o = self.o
        if rng.random() < 0.03:
            a, c, _ = self.el_call(addr, 5, what, 0, 0, words=[0])
            self.check(f'{what}: handleWeaponHit(none)', s32(a), c)
            return
        attacker = rng.choice([0, 0] + [x for x in self.kind if x != addr][:20])
        master = rng.choice((-1, -1, 0, 5, 100))
        damage = f32(rng.choice((0.0, -1.0, 0.5, 1.0, 3.0, 10.0, 40.0, f32(rng.uniform(0, 20)))))
        hit = rng.choice((0, 0, 0, 3, -1))
        angle = f32(rng.uniform(-180, 180))
        shot = o.alloc(0x14)
        o.write(shot, struct.pack('<IifIf', attacker, master, damage, u32(hit), angle))
        a = self.call(FUNCTIONS[5], ecx=addr, args=(shot, 0))
        words = [1, self.o2p.get(attacker, 0) if attacker else 0, u32(master), bits(damage), u32(hit), bits(angle)]
        c = self.probe.probe_el_call(self.o2p[addr], 5, (U64 * 12)(*words), (U64 * 8)())
        self.check(f'{what}: handleWeaponHit', s32(a), c)
        if s32(o.r32(addr + 0x8c4)) < 1:
            self.counts['deaths'] = self.counts.get('deaths', 0) + 1
        self.counts['handleWeaponHit'] = self.counts.get('handleWeaponHit', 0) + 1
        self.compare_elemental(addr, f'{what}: handleWeaponHit({damage}, {hit}, {master})')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 1500
    start = time.time()
    rng = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1109)
    t = Elementals(rng)
    o, p = t.o, t.probe
    counts = t.counts
    t.ident_of = {}
    # The original's blocks hold what their last use left, the port's objects keep their fields beside the block:
    # every block malloc hands out is zeroed on both sides (UserHeap::malloc's return, 0x648225).
    p.probe_el_zero_allocs.argtypes, p.probe_el_zero_allocs.restype = [I32], None

    def zero_block(uc, address, size, user):
        block = uc.reg_read(UC_X86_REG_EAX)
        if block:
            n = (o.r32(block - 8) & ~1) - 8
            if 0 < n < 0x1000000:
                uc.mem_write(block, bytes(n))
    for ret in (0x648225,):
        o.uc.hook_add(UC_HOOK_CODE, zero_block, begin=ret, end=ret)
    p.probe_el_zero_allocs(1)
    t.zero_allocs = True
    try:
        terrobj_world(t, rng, PACKET_KIND)
        t.make_sides()
        p.probe_bd_hooks()
        t.setup_elementals()
        t.compare_all('the sides made')
        for k, variant in enumerate(('all', 'no NoJumpRange', 'no Combat', 'all')):
            t.game_system(rng, f'loadElementalGameSystem {k}', variant)

        # Every elemental packet, each with each disc profile; then profiles of the test's.
        made = []
        for ident in t.idents[ELEMENTAL]:
            for path in PROFILES:
                t.piece_world()
                a = t.make(ident, f'elemental {ident}', rng)
                if a:
                    t.give_profile(a, path, f'elemental {ident} {path}')
                    made.append(a)
        t.compare_heaps('the disc\'s profiles')
        for k in range(60):
            t.piece_world()
            a = t.make(rng.choice(t.idents[ELEMENTAL]), f'profile {k}', rng)
            if a:
                name = t.random_profile(rng, f'elm{k}.fit')
                if t.give_profile(a, name, f'profile {k}') != 0 or rng.random() < 0.2:
                    t.delete_elemental(a, f'profile {k}: deleted')
        t.compare_heaps('the test\'s profiles')

        for r in range(rounds):
            live = [a for a in t.elementals if a in t.kind]
            what = f'round {r}'
            if len(live) < 6 or rng.random() < 0.02:
                t.piece_world()
                a = t.make(rng.choice(t.idents[ELEMENTAL]), f'{what}: new', rng)
                if a:
                    path = rng.choice(PROFILES + (t.random_profile(rng, f'r{r}.fit'),) * 2)
                    t.give_profile(a, path, f'{what}: new')
                continue
            if rng.random() < 0.02:
                a = rng.choice(live)
                t.delete_elemental(a, f'{what}: {a:#x} deleted')
                continue
            addr = rng.choice(live)
            if rng.random() < 0.7:
                t.random_fields(rng, addr)
            t.random_call(rng, addr, f'{what}: {addr:#x}')
            if r % 100 == 99:
                t.compare_heaps(f'after {what}')
        t.compare_heaps('the end')
        for a in [a for a in t.elementals if a in t.kind]:
            t.delete_elemental(a, f'the end: {a:#x} deleted')
        t.compare_heaps('the end, deleted')
        p.probe_el_unhook()
        p.probe_bd_unhook()
        p.probe_to_unhook()
        p.probe_tr_unhook()
        p.probe_fx_unhook()
        t.pilots_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e} (after {counts})')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), after {counts}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    finish(True, f'PASS: {len(t.idents[ELEMENTAL])} elemental packets, {rounds} rounds ({fns}); '
                 f'{time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
