"""The ground vehicles, part 6 (docs/vehicles.md, MC1-123): a vehicle's hits, critical damage and crew injuries
against the original x86: relFacingTo, relViewFacingTo, weaponLocked, calcAttackChance, calcHitLocation,
hitInventoryItem, destroyBodyLocation, injureBodyLocation, calcCriticalHitV, pilotingCheck and handleWeaponHit.

    .venv/bin/python tests/differential/test_gvhits.py [worlds [steps]]

test_gvnet.py's world (the real map, real pilots, vehicles with a type, an appearance and a control), each round one
function on a vehicle whose armor, structure, inventory and words are drawn: shots from every side and angle (the
attacker standing as a mover or as another class, or none), at each location, with parts and damage of every kind, in
and out of a network game. The random seed, the answers, the shot after, the vehicle and the pilots, the network's hit
chunk and the type's handleDestruction (logged) are compared. A crew injury is real on both sides (MechWarrior::injure,
MC1-133), and so the vehicle's disable it calls (createObject makes no smoke on either side). Mover::calcAttackChance is real on both sides. calcHitLocation is also called with EDI drawn (the original ignores it: relFacingTo's second word is a stack slot). A hit location outside the five is not drawn (the original goes on through the armor table after its Fatal; the
port's FIX (A) answers after it: the bounds test).
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UC_HOOK_CODE, UcError  # noqa: E402
from original import difficulty, finish  # noqa: E402
from terrain import GAME_MAP, Fail, f32  # noqa: E402
from test_effects import I32, P, U64  # noqa: E402
from test_gvnet import GVNet  # noqa: E402
import netchunks  # noqa: E402
from test_gvmove import F32P  # noqa: E402
from test_wchunk import FILE_CTOR, FILE_DELETE, FILE_DTOR, FILE_NEW, FILE_WRITE_STRING  # noqa: E402
from test_refit import TMAP_GLOBAL, VEHICLE  # noqa: E402
from fastfiles import s32  # noqa: E402

F = ctypes.c_float
SIGNATURES = {
    'probe_gh_hooks': ([], None), 'probe_gh_network': ([I32, I32], None), 'probe_gh_disables': ([I32], None), 'probe_gh_table': ([I32], None),
    'probe_gh_items': ([P, I32, ctypes.POINTER(ctypes.c_uint32)], None),
    'probe_gh_words': ([P, ctypes.POINTER(ctypes.c_uint32)], None), 'probe_gh_unhook': ([], None), 'probe_gh_seed': ([], ctypes.c_uint32),
    'probe_gh_log': ([ctypes.POINTER(U64), I32], I32),
    'probe_gh_env': ([F, ctypes.c_uint32, I32], None),
    'probe_el_fire_world': ([I32, ctypes.POINTER(ctypes.c_int32), ctypes.POINTER(ctypes.c_float), ctypes.c_float, ctypes.POINTER(ctypes.c_float), ctypes.c_float], None),
    'probe_gh_set': ([P, I32, I32, F, F, I32], None),
    'probe_gh_log_type': ([P], P), 'probe_gh_restore_type': ([P, P], None),
    'probe_gh_call': ([P, I32, P, F32P, ctypes.POINTER(I32)], F),
    'probe_gh_hit': ([P, P, I32, F, I32, F, I32, ctypes.POINTER(ctypes.c_uint32)], I32),
    'probe_gh_collision_world': ([P, P, ctypes.POINTER(ctypes.c_float)], None),
}
RAND_SEED, SCENARIO_TIME, CANT_TOUCH, NUM_COMPONENTS = 0x007a7074, 0x007f09c4, 0x007ab0f0, 0x007dd050
DIFFICULTY, PLAYER_SKILLS, ENEMY_SKILLS = 0x007a5510, 0x00808fd0, 0x00808c9c
WEAPON_RANGE, MAX_STATIONARY, FIRE_MODIFIERS = 0x00791888, 0x007e3704, 0x00790cb8
FUNCTIONS = {0: 0x0066f730, 1: 0x0066a2e0, 2: 0x006700a0, 3: 0x0066f790, 4: 0x0066f7e0, 5: 0x006700d0, 6: 0x0066f8e0,
             7: 0x0066f900, 8: 0x0066fad0, 9: 0x0066f910, 10: 0x0066b8a0, 11: 0x00669860}
NAMES = ('relFacingTo', 'relViewFacingTo', 'weaponLocked', 'calcAttackChance', 'calcHitLocation', 'handleWeaponHit',
         'hitInventoryItem', 'destroyBodyLocation', 'injureBodyLocation', 'calcCriticalHitV', 'pilotingCheck',
         'handleCollision')
# The basic blocks the rounds must reach in the original: each function's start, a jump's target and the instruction
# after a conditional jump.
BLOCKS = {
    'relFacingTo': (0x66f730, 0x66f753, 0x66f759, 0x66f766, 0x66f771, 0x66f77e, 0x66f784),
    'relViewFacingTo': (0x66a2e0,), 'weaponLocked': (0x6700a0,),
    'calcAttackChance': (0x66f790, 0x66f7a3, 0x66f7b1, 0x66f7d4),
    'calcHitLocation': (0x66f7e0, 0x66f7f2, 0x66f7fc, 0x66f81b, 0x66f828, 0x66f835, 0x66f857, 0x66f864, 0x66f871,
                        0x66f87d, 0x66f88a, 0x66f897, 0x66f8a6, 0x66f8b3, 0x66f8c0, 0x66f8cd, 0x66f8cf),
    'hitInventoryItem': (0x66f8e0,), 'destroyBodyLocation': (0x66f900,),
    'calcCriticalHitV': (0x66f910, 0x66f923, 0x66f92f, 0x66f93e, 0x66f94b, 0x66f955, 0x66f95d, 0x66f969, 0x66f97c,
                         0x66f988, 0x66f9a3, 0x66f9ec, 0x66fa14, 0x66fa1f, 0x66fa4f, 0x66fa58, 0x66fa77, 0x66fa7d,
                         0x66fa8c, 0x66fa97, 0x66fa9d),
    'injureBodyLocation': (0x66fad0, 0x66faf0, 0x66fb00, 0x66fb24, 0x66fb30, 0x66fb3d, 0x66fb47),
    'handleWeaponHit': (0x6700d0, 0x6700e9, 0x6700f2, 0x670105, 0x670110, 0x670117, 0x670126, 0x67013a, 0x67014c,
                        0x670225, 0x67023e, 0x67024b, 0x670268, 0x67027a, 0x670284, 0x67028a, 0x6702a9, 0x6702bf,
                        0x6702d7, 0x6702eb, 0x6702f9, 0x6702ff, 0x670307, 0x67030c, 0x670311, 0x670316, 0x670328,
                        0x67032e, 0x670336, 0x67033c, 0x670341, 0x670347, 0x67034f, 0x670357, 0x67035b, 0x67035e,
                        0x670360, 0x670362, 0x670368, 0x67036d, 0x670388),
    'pilotingCheck': (0x66b8a0,),
    'handleCollision': (0x669860, 0x66987d, 0x66988b, 0x6698a4, 0x6698b3, 0x6698c4, 0x6698df, 0x66991b, 0x669a21,
                        0x669a30, 0x669a58, 0x669a5b, 0x669a61, 0x669a6f, 0x669a77, 0x669aa7, 0x669aaf, 0x669abd,
                        0x669ad8, 0x669b1a, 0x669c3b, 0x669cad, 0x669cbe, 0x669cd9, 0x669d5b, 0x669d63, 0x669ed0,
                        0x669ee1, 0x669efc, 0x669f84, 0x669f95, 0x669fa6, 0x66a0cc, 0x66a0ce, 0x66a0e2),
}
# Blocks the rounds do not reach, each with why (the check-in lists them as not checked).
NOT_REACHED = {0x669a61: 'a class-4 collider is an Elemental, read at +0x8cc; this world has none '
                         '(tests/test_gvhits_bounds.cpp, vehicle_rammed_by_an_elemental)'}
COVER = {a: f'{name} {a:#x}' for name, addresses in BLOCKS.items() for a in addresses}
# The vehicle's slots these functions call through (the world's vtable has the ones the earlier parts set).
SLOT_FUNCTIONS = {0xe8: 0x0066f730, 0xec: 0x0066a2e0, 0x268: 0x0066b710, 0x2d8: 0x0068c270, 0x320: 0x0066fad0,
                  0x290: 0x006700a0, 0x300: 0x0066f790, 0x50: 0x0066f7e0, 0x5c: 0x006700d0, 0x308: 0x0066f8e0,
                  0x318: 0x0066f900, 0x374: 0x0066f910, 0x36c: 0x0066b8a0,
                  0x30c: 0x0066d830}  # (disable: the real injure disables the vehicle)
VEHICLE_CLASSES = (2, 3, 4, 8)
OTHER_CLASSES = (1, 5, 0x10, 0x15, 0x1e)
COLLIDER_CLASSES = (2, 3, 0x10, 0x1b, 0x15, 0x1d, 5)  # (handleCollision's switch, and one it ignores)
GV_COLLISION = 0x007de50c  # gvObjectCollisionThreshold, gvTonnageCollisionThreshold, gvTreeDeflection
PLAY_SAMPLE = 0x0073a6f0
RAM_ORDER = (0x94c + 0x18, 0x94c + 0xfc, 0x94c + 0x11c)  # (the pilot's tactical order: its code, state, target)


def bits(v):
    return struct.unpack('<I', struct.pack('<f', v))[0]


class GVHits(GVNet):
    def __init__(self):
        super().__init__()
        o = self.o
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        vt = self.vtables[VEHICLE]
        for slot, fn in SLOT_FUNCTIONS.items():
            o.u32(vt + slot, fn)
        self.hits_off = False
        self.hlog = []
        self.hit_rounds = {}
        self.shot_cell = o.alloc(0x40)
        self.reached_h = {}
        self.path = []

        def hit(uc, address, size, name):
            self.reached_h[name] = self.reached_h.get(name, 0) + 1
            self.path.append(hex(address))
        for address, name in COVER.items():
            o.uc.hook_add(UC_HOOK_CODE, hit, name, begin=address, end=address)
        self.disables = 0

        def destruction(o):
            self.hlog.append((13, o.arg(0), o.arg(1)))
            if self.disables:
                o.u32(o.arg(0) + 0x30, self.disables)
            return 1
        o.stub_function(o.r32(self.type_vt + 0x14), destruction, 8)
        made = o.stubs[0x0068dea0][0]  # (createObject: none for the smoke a disabled vehicle makes)
        o.stub_function(0x0068dea0, lambda o: 0 if o.arg(0) == 0x1c2 else made(o))
        self.samples = 0
        self.collision_counts = {}

        def sample(o):
            self.samples += 1
            return 0
        o.stub_function(PLAY_SAMPLE, sample, 20)
        self.probe.probe_gh_hooks()
        difficulty(o, self.probe, 1, (100, 100), (100, 100))  # applyDifficultyWeapon on both sides

    # What the vehicle's parts hold, drawn on both sides.
    def part_counts(self, m):
        o = self.o
        nbody = struct.unpack('<b', o.read(m + 0xfc, 1))[0]
        return (nbody, o.read(m + 0x110, 1)[0], o.r32(m + 0xf8), o.r32(m + 0x10c), o.r32(m + 0x114),
                sum(o.read(m + 0x118, 3)))

    def draw_float(self, rng, wide=100.0):
        return f32(rng.choice((0.0, 0.5, 1.0, 3.0, 10.0, 25.0, rng.uniform(0, wide), rng.uniform(0, wide),
                               rng.uniform(-wide, wide), float('nan'), 1e30, 1e-30)))

    def draw_plates(self, rng, m, count):
        o, p = self.o, self.probe
        nbody, narm, body, armor, inv, items = self.part_counts(m)
        for i in range(count):
            cur = f32(rng.choice((0.0, 0.0, 2.0, 5.0, 20.0, rng.uniform(0, 60), float('nan'))))
            o.write(armor + 8 * i, struct.pack('<f', cur))
            p.probe_gh_set(self.ports[m], 0, i, cur, 0.0, 0)
        for i in range(nbody):
            cur = f32(rng.choice((0.0, 1.0, 5.0, 10.0, rng.uniform(0, 30), rng.uniform(0, 30), 1e-3)))
            mx = rng.choice((0, 1, 5, 10, 20, 30, 255))
            state = rng.choice((0, 1, 2))
            o.write(body + 0x14 * i + 0xc, struct.pack('<f', cur))
            o.write(body + 0x14 * i + 0x11, bytes([mx, state]))
            p.probe_gh_set(self.ports[m], 1, i, cur, float(state), mx)

    def draw_words(self, rng, m):
        o, p = self.o, self.probe
        a4, a8, sweep = rng.choice((0, 1)), rng.choice((0, 1)), rng.choice((0, 1, 2))
        speed = f32(rng.choice((0.0, 5.0, 10.0, 11.0, 15.5, 30.0, -4.0, float('nan'))))
        o.u32(m + 0x8a4, a4)
        o.u32(m + 0x8a8, a8)
        o.u32(m + 0x8d0, sweep)
        o.write(m + 0x178, struct.pack('<f', speed))
        p.probe_gh_set(self.ports[m], 2, a8, speed, float(sweep), a4)

    def draw_item(self, rng, m, index):
        """An inventory item with a valid part and a drawn ready time, health and breakage."""
        o, p = self.o, self.probe
        inv = o.r32(m + 0x114)
        master = rng.randrange(max(1, min(s32(o.r32(NUM_COMPONENTS)), 64)))
        ready = f32(rng.choice((0.0, 5.0, 1000.0, rng.uniform(0, 500), float('nan'))))
        health, broken = rng.choice((0, 1, 50, 255)), rng.choice((0, 1))
        o.write(inv + 0x1c * index, bytes([master, health]))
        o.u32(inv + 0x1c * index + 4, broken)
        o.write(inv + 0x1c * index + 0x10, struct.pack('<f', ready))
        p.probe_gh_set(self.ports[m], 4, index, 0.0, 0.0, master)
        p.probe_gh_set(self.ports[m], 3, index, ready, float(broken), health)

    def environment(self, rng):
        o = self.o
        t = f32(rng.choice((0.0, 10.0, 200.0, rng.uniform(0, 1000))))
        seed = rng.getrandbits(32)
        cant = rng.choice((0, 0, 0, 1))
        o.write(SCENARIO_TIME, struct.pack('<f', t))
        o.u32(RAND_SEED, seed)
        o.u32(CANT_TOUCH, cant)
        self.probe.probe_gh_env(t, seed, cant)
        # Mover::calcAttackChance's world, real on both sides.
        diff = rng.choice((0, 1, 2))
        skills = [rng.randrange(0, 150) for _ in range(4)]
        ranges = [f32(rng.uniform(0, 300)) for _ in range(3)]
        ranges[1] = f32(ranges[0] + rng.uniform(0, 400))
        stationary = f32(rng.choice((0.0, 1.0, 5.0)))
        mods = [f32(rng.uniform(-100, 100)) for _ in range(30)]
        o.u32(DIFFICULTY, diff)
        o.write(PLAYER_SKILLS, struct.pack('<2i', *skills[:2]))
        o.write(ENEMY_SKILLS, struct.pack('<2i', *skills[2:]))
        o.write(WEAPON_RANGE, struct.pack('<3f', *ranges))
        o.write(MAX_STATIONARY, struct.pack('<f', stationary))
        o.write(FIRE_MODIFIERS, struct.pack('<30f', *mods))
        length = f32(rng.choice((0.016, 0.05, 0.25)))
        o.write(0x00794730, struct.pack('<f', length))
        self.probe.probe_el_fire_world(diff, (I32 * 4)(*skills), (F * 3)(*ranges), stationary, (F * 30)(*mods), length)

    def attacker(self, rng, m):
        """None, or another unit standing as a mover class or as another, with a drawn part id."""
        o = self.o
        choices = [a for a in self.mine if a != m]
        a = rng.choice(choices + [0, 0]) if choices else 0
        saved = None
        if a:
            cls = rng.choice(VEHICLE_CLASSES + OTHER_CLASSES + VEHICLE_CLASSES)
            if not o.r32(a + 0x124):  # (the original's alarm on a mover with no crew reads through 0: FIX (A), the bounds test)
                cls = rng.choice(OTHER_CLASSES)
            saved = o.r32(a + 4)
            self.mover_set(a, [(4, struct.pack('<i', cls)), (0xc, struct.pack('<i', rng.choice((0, 7, 0x1234, 0xfffff))))])
        return a, saved

    def host_to_orig(self):
        names = {c: a for a, c in self.o2p.items() if c}
        names.update({self.ports[a]: a for a in self.mine})  # (this world's objects first: a freed one's address comes again)
        return names

    def compare_hlog(self, what):
        out = (U64 * 256)()
        n = self.probe.probe_gh_log(out, 256)
        p2o = self.host_to_orig()
        port, i = [], 0
        while i < n:
            kind = out[i]
            size = {30: 4, 13: 3}[kind]
            entry = [int(x) for x in out[i:i + size]]
            if kind == 30:
                entry[1] = p2o.get(entry[1], entry[1])
            else:
                entry[1] = p2o.get(entry[1], entry[1])
                entry[2] = p2o.get(entry[2], entry[2])
            port.append(tuple(entry))
            i += size
        orig, self.hlog = [tuple(x & 0xffffffff if isinstance(x, int) else x for x in e) for e in self.hlog], []
        orig = [tuple(e) for e in orig]
        port = [tuple(x & 0xffffffff for x in e) for e in port]
        self.check(f'{what}: the network, injury and destruction calls', orig, port)
        self.check(f'{what}: the hit chunks sent', *self.sent)
        self.sent = ((0, []), (0, []))

    def draw_collision(self, rng, m, pilot):
        """handleCollision(m, b): b another vehicle standing as each class the switch takes (or another); both pilots'
        sides and ram orders; m's collision-free object and time (NaN among them); the thresholds, m's type's tonnage
        class and maxVelocity (0 and NaN: no turn), b's type's extent radius."""
        o, p = self.o, self.probe
        others = [a for a in self.mine if a != m and self.kinds[a] == VEHICLE]
        if not others:
            return None
        b = rng.choice(others)
        mine = o.r32(m + 0x124)
        theirs = o.r32(b + 0x124)
        if rng.random() < 0.7:
            choices = [x for x in self.pilots if x != mine]
            if choices:
                theirs = rng.choice(choices)
                self.mover_set(b, ptrs=[(0x124, theirs, self.o2p[theirs])])
        classes = COLLIDER_CLASSES if mine and theirs else COLLIDER_CLASSES[2:]  # (no pilot: FIX (A), the bounds test)
        cls = rng.choice(classes)
        saved = o.r32(b + 4)
        self.mover_set(b, [(4, struct.pack('<i', cls))])
        for who, other, pl in ((m, b, mine), (b, m, theirs)):
            if not pl:
                continue
            if rng.random() < 0.8:
                self.pilot_write(pl, 0x68, bytes([rng.choice((0, 1))]))
            if rng.random() < 0.6:
                self.pilot_write(pl, RAM_ORDER[0], struct.pack('<i', rng.choice((0x10, 0x10, 2))))
                self.pilot_write(pl, RAM_ORDER[1], struct.pack('<i', rng.choice((2, 2, 1))))
                t = rng.choice((other, other, 0))
                self.pilot_write_pointer(pl, RAM_ORDER[2], t, self.ports[t] if t else None)
        clock = struct.unpack('<f', o.read(SCENARIO_TIME, 4))[0]
        free_from = rng.choice((b, b, 0, rng.choice(others)))
        free = f32(rng.choice((clock - 1.0, clock + 1.0, clock, 0.0, float('nan'))))
        self.mover_set(m, [(0x50, struct.pack('<f', free))],
                       ptrs=[(0x4c, free_from, self.ports[free_from] if free_from else 0)])
        values = [f32(rng.choice((0.0, 5.0, 30.0, rng.uniform(0, 60)))),
                  f32(rng.choice((0.0, 30.0, 50.0, 100.0, rng.uniform(0, 100)))),
                  f32(rng.choice((0.0, 15.0, rng.uniform(0, 45)))),
                  # (no 0: threshold / 0 turns by infinity, where Unicorn's fsin keeps infinity and the x87's
                  # answer, and the port's, is NaN)
                  f32(rng.choice((1.0, 20.0, 35.0, 60.0, 100.0, rng.uniform(1, 100), float('nan')))),
                  f32(rng.choice((0.0, 0.0, 10.0, 25.0, -3.0, float('nan')))),
                  f32(rng.choice((0.0, 5.0, 30.0, 60.0, rng.uniform(0, 80))))]
        o.write(GV_COLLISION, struct.pack('<3f', *values[:3]))
        t, tb = o.r32(m + 0x14), o.r32(b + 0x14)
        o.write(t + 0x3c, struct.pack('<f', values[3]))
        o.write(o.r32(t + 0x5c) + 0x14, struct.pack('<f', values[4]))
        o.write(tb + 0x20, struct.pack('<f', values[5]))
        p.probe_gh_collision_world(self.ports[m], self.ports[b], (F * 6)(*values))
        if os.environ.get('GVHITS_TRACE'):
            print('collision', hex(m), hex(b), f'class {cls:#x}', 'free', free_from == b, free, 'world', values, flush=True)
        key = f'class {cls:#x}'
        self.collision_counts[key] = self.collision_counts.get(key, 0) + 1
        return b, saved

    def hit_step(self, rng, w):
        prep = self.prepare(rng, w)
        if prep is None:
            return
        m, pilot = prep
        o, p = self.o, self.probe
        nbody, narm, body, armor, inv, items = self.part_counts(m)
        fn = rng.choice((0, 1, 2, 3, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 6, 7, 8, 8, 9, 9, 9, 9, 9, 10) + (11,) * 12)
        locations = min(5, nbody, narm)
        if fn == 5 and (not (body and armor and inv) or locations < 1 or not o.r32(m + 0x14)):
            return
        if fn == 11 and (not (body and armor and inv) or locations < 5):  # (the ram's shot lands on any of five)
            return
        if fn == 8 and (not body or nbody < 1):
            return
        if fn == 9 and (not inv or items < 1):
            return
        what = f'{w} {NAMES[fn]}'
        self.disables = rng.choice((0, 1, 1, 2))
        self.hlog = []
        self.probe.probe_gh_log((U64 * 256)(), 256)  # (what the setting up did is not the call's)
        self.rounds[fn] = self.rounds.get(fn, 0) + 1
        c = self.ports[m]
        p = self.probe
        self.environment(rng)
        rating = rng.choice((0, 30, 400, 0x7fffffff))
        self.mover_set(m, [(0x938, struct.pack('<i', rating))])
        p.probe_gh_set(self.ports[m], 5, 0, 0.0, 0.0, rating)
        self.draw_words(rng, m)  # (calcCV's own sum is the vehicles' part 3)
        S = self.shot_cell
        args = ()
        att, att_saved = 0, None
        f = (ctypes.c_float * 5)(*[f32(rng.uniform(-300, 300)) for _ in range(3)], f32(rng.choice((0.0, 50.0, 250.0))), 0.5)
        ints = (ctypes.c_int32 * 9)()
        x, y, z = struct.unpack('<3f', o.read(m + 0x18, 12))
        if fn in (0, 1, 2, 4, 5, 9):
            self.set_tail(m, 1, struct.pack('<f', f32(rng.choice((0.0, rng.uniform(-180, 180), 90.0)))))
        if fn in (0, 1, 2):
            if rng.random() < 0.2:
                f[0], f[1], f[2] = x, y, z
            else:
                f[0], f[1], f[2] = f32(x + rng.uniform(-300, 300)), f32(y + rng.uniform(-300, 300)), f32(z + rng.uniform(-30, 30))
            ints[0] = rng.choice((4, 4, 0, -1, 7)) if fn == 0 else rng.randrange(0, 5)
            args = (bits(f[0]), bits(f[1]), bits(f[2]), ints[0] & 0xffffffff) if fn == 0 else \
                (bits(f[0]), bits(f[1]), bits(f[2])) if fn == 1 else \
                (ints[0], bits(f[0]), bits(f[1]), bits(f[2]))
        if fn == 3:
            lo, count = o.read(m + 0x118, 2)
            ints[0] = rng.choice((lo, lo + count - 1, lo - 1, lo + count, rng.randrange(0, 256)))
            ints[1] = -1  # (no target: the original reads its class through 0 when an aim is given; the bounds test)
            args = (0, ints[1], bits(f[3]), ints[0] & 0xffffffff, bits(f[4]), S, S + 0x10)
        if fn in (4, 5):
            att, att_saved = self.attacker(rng, m)
        if fn == 11:
            drawn = self.draw_collision(rng, m, pilot)
            if drawn is None:
                return
            att, att_saved = drawn
            args = (m, att)
            samples_before = self.samples
            self.mover_set(m, [(0x1dc, struct.pack('<i', 0))])  # (a hit chunk names the vehicle by roster index)
        if fn == 4:
            ints[0], ints[1], ints[2] = rng.randrange(0, 4), rng.randrange(0, 4), rng.randrange(0, 4)
            ints[1] = rng.choice((0, 1, 2, 3))
            ints[3] = rng.choice((0, 1, 4, 4, 100, rng.randrange(1 << 31)))  # (EDI drawn: the original ignores it, relFacingTo reads a stack slot)
            from unicorn.x86_const import UC_X86_REG_EDI
            o.uc.reg_write(UC_X86_REG_EDI, ints[3])
            args = (att, ints[0], ints[1], ints[2])
        if fn == 6:
            ints[0], ints[1] = rng.randrange(0, 4), rng.randrange(0, 3)
            args = (ints[0], ints[1])
        if fn == 7:
            ints[0] = rng.randrange(0, 5)
            args = (ints[0],)
        if fn == 8:
            self.draw_plates(rng, m, 0)
            ints[0] = rng.randrange(0, nbody)
            damage = self.draw_float(rng, 40.0)
            f[3] = damage
            args = (ints[0], bits(damage))
            self.draw_plates(rng, m, 0)
        if fn in (5, 8):
            self.draw_plates(rng, m, min(narm, 5) if fn == 5 else 0)
        forced = fn == 9 and rng.random() < 0.7
        if forced:
            k = rng.randrange(11)
            o.write(0x0078fd60, struct.pack('<11i', *[100 if i == k else 0 for i in range(11)]))
            p.probe_gh_table(k)
        if fn == 9:
            args = (S,)
            o.u32(S, 0)
            ints[0] = 0
            self.draw_words(rng, m)
            self.draw_item(rng, m, o.read(m + 0x118, 1)[0] if o.read(m + 0x118, 1)[0] < items else 0)
            # (its engine item's index: a valid item or none)
            target = rng.randrange(items)  # (0xff: the original writes 7 KB past the inventory: FIX (A), the bounds test)
            o.write(m + 0x135, bytes([target]))
            self.mover_set(m, [(0x135, bytes([target]))])
            if target != 0xff:
                self.draw_item(rng, m, target)
            numOther = o.read(m + 0x118, 1)[0]
            if numOther >= items:  # (the weapon whose recycle a critical hit starts must be in the inventory)
                self.mover_set(m, [(0x118, bytes([0]))])
                numOther = 0
            self.draw_item(rng, m, numOther)
        if fn == 5:
            self.draw_words(rng, m)
        shot = None
        if fn == 5:
            loc = rng.randrange(0, locations)
            part = rng.choice((-4, -1, -2, -7, 0, 5, 100, 399))
            damage = f32(rng.choice((0.0, 1.0, 2.5, 10.0, 30.0, rng.uniform(0, 80), rng.uniform(0, 80), -3.0,
                                     float('nan'), 255.0)))  # (past 255 init's Assert: the shots' own test)
            if armor and rng.random() < 0.3:  # (as much as the plate holds, and a little over and under)
                cur = struct.unpack('<f', o.read(armor + 8 * loc, 4))[0]
                if cur == cur and 0 < cur < 255:
                    damage = f32(cur + rng.choice((0.0, 0.0, 1.0, -1.0)))
            angle = f32(rng.uniform(-180, 180))
            # (a chunk packs quarter points, 0 to 255, and a roster index inside the game's roster: unpack asserts)
            chunk = int(damage == damage and 0 <= damage <= 255 and damage * 4 == int(damage * 4) and rng.random() < 0.6)
            if chunk:
                self.mover_set(m, [(0x1dc, struct.pack('<i', 0))])
            shot = (att, part, damage, loc, angle, chunk)
            o.write(S, struct.pack('<iiflf', att, part, damage, loc, angle))
            args = (S, chunk)
        if os.environ.get('GVHITS_TRACE'):
            print('round', what, 'vehicle', hex(m), 'shot', shot, 'armor', [struct.unpack('<f', o.read(armor + 8 * i, 4))[0] for i in range(min(narm, 5))] if armor else None, 'body', [(struct.unpack('<f', o.read(body + 0x14 * i + 0xc, 4))[0], o.read(body + 0x14 * i + 0x11, 2).hex()) for i in range(max(nbody, 0))] if body else None, flush=True)
        out = (ctypes.c_uint32 * 4)()
        self.path = []
        self.fatals_logged()
        old_type = None

        def both():
            on, server, _ = self.network
            p.probe_gh_network(on, server)
            p.probe_gh_disables(self.disables)
            if fn == 5:
                old = self.o2p[o.r32(m + 0x14)]
            chunk_now = shot[5] if on and fn == 5 else 0  # (a hit is sent only in a network game: the original calls MPlayer)
            ret = self.call(FUNCTIONS[fn], ecx=o.r32(m + 0x14) if fn == 11 else m,
                            args=(S, chunk_now) if fn == 5 else args) & 0xffffffff
            fret = self.st0() if fn in (0, 1, 2, 3) else 0.0
            if fn == 5:
                old = p.probe_gh_log_type(c)
                try:
                    pret = p.probe_gh_hit(c, self.ports.get(att, None) if att else None, shot[1], F(shot[2]), shot[3],
                                          F(shot[4]), chunk_now, out)
                finally:
                    p.probe_gh_restore_type(c, old)
                pf = 0.0
            else:
                pf = p.probe_gh_call(c, fn, self.ports[att] if att else None, f, ints)
                pret = ints[8]
            return ret, fret, pret, pf
        net = None if fn in (9,) else None
        try:
            sends = fn == 5 and shot[5]
            ret, fret, pret, pf = self.with_net(rng, both, True if sends or (fn == 9 and rng.random() < 0.5) else None,
                                                roster_min=1 if sends or fn == 11 else 0)
        except UcError as e:
            from unicorn.x86_const import UC_X86_REG_EIP
            raise Fail(f'{what}: the original stopped ({e}) at {o.uc.reg_read(UC_X86_REG_EIP):#x}; vehicle {m:#x}, attacker {att:#x}, disables {self.disables}')
        finally:
            self.fatals_ended()
            if forced:
                o.write(0x0078fd60, struct.pack('<11i', 63, 1, 1, 1, 1, 1, 1, 6, 8, 11, 6))
                p.probe_gh_table(-1)
            if att_saved is not None:
                self.mover_set(att, [(4, struct.pack('<i', att_saved))])
        if fn in (0, 1, 2, 3):
            self.close(f'{what}: the answer', fret, pf, rel=1e-6)
        elif fn in (4, 5, 8, 9, 11):
            self.check(f'{what}: the answer', s32(ret), pret)
        if fn == 11 and self.samples != samples_before:
            self.collision_counts['sample'] = self.collision_counts.get('sample', 0) + 1
        if fn == 9:
            self.check(f'{what}: the critical hit', s32(o.r32(S)), ints[0])
        if fn == 5:
            orig = struct.unpack('<iiflf', o.read(S, 20))
            self.check(f'{what}: the shot after', (orig[1], bits(orig[2]), orig[3], bits(orig[4])),
                       (s32(out[0]), out[1], s32(out[2]), out[3]))
        if os.environ.get('GVHITS_TRACE'):
            print('   path', ' '.join(self.path), 'log', self.hlog, flush=True)
        self.check(f'{what}: the random seed', o.r32(RAND_SEED), p.probe_gh_seed())
        self.compare_hlog(what)
        words = (ctypes.c_uint32 * 3)()
        p.probe_gh_words(c, words)
        if inv and items:
            seen = (ctypes.c_uint32 * (3 * items))()
            p.probe_gh_items(c, items, seen)
            theirs = tuple(v for i in range(items) for v in (o.r32(inv + 0x1c * i + 0x10), o.r32(inv + 0x1c * i + 4), o.read(inv + 0x1c * i + 1, 1)[0]))
            self.check(f'{what}: the items\' ready time, breakage and health', theirs, tuple(seen))
        self.check(f'{what}: the vehicle\'s words', tuple(o.r32(m + off) for off in (0x8a4, 0x8a8, 0x8d0)), tuple(words))
        self.compare_everything(what)

    def step(self, rng, what):
        self.hit_step(rng, what)


def main():
    worlds = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    steps = int(sys.argv[2]) if len(sys.argv) > 2 else 50
    rng = random.Random(12006)
    t = GVHits()
    name = 'Achilles'
    try:
        if t.load(name) != 0:
            raise Fail(f'{name}: the map did not load')
        t.dump_stubs()
        gm = t.o.r32(GAME_MAP)
        t.gm, t.height, t.width = gm, s32(t.o.r32(gm + 4)), s32(t.o.r32(gm + 8))
        t.anywhere, _ = t.points(rng, 40)
        t.map_name = name
        t.make_move_map(rng)
        for _ in range(worlds):
            t.world(rng, steps)
        t.drop_move_map()
        for a in (FILE_NEW, FILE_CTOR, FILE_WRITE_STRING, FILE_DTOR, FILE_DELETE):
            t.o.stubs.pop(a, None)
        t.o.u32(TMAP_GLOBAL, 0)
        t.unload(name)
        t.probe.probe_mo_unhook()
        t.probe.probe_tm_unhook()
        t.probe.probe_gn_unhook()
        t.probe.probe_gh_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    missed = [n for a, n in COVER.items() if n not in t.reached_h and a not in NOT_REACHED]
    rounds = ', '.join(f'{NAMES[k]} {v}' for k, v in sorted(t.rounds.items()))
    blocks = ', '.join(f'{n} {sum(1 for a in addresses if COVER[a] in t.reached_h)}/{len(addresses)}'
                       for n, addresses in BLOCKS.items())
    finish(not missed, f'{"ok" if not missed else "NOT REACHED " + str(missed)}: {worlds} worlds of {steps} rounds '
                       f'({rounds}); handleCollision {dict(sorted(t.collision_counts.items()))}; blocks reached {blocks}: '
                       'as the original')


if __name__ == '__main__':
    main()
