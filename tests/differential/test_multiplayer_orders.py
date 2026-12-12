"""The orders and the units' states in a network mission (MC1-277, N10), against the original x86.

    .venv/bin/python tests/differential/test_multiplayer_orders.py [games] [seed]

Each game makes a SessionManager and a MultiPlayer on both sides (test_multiplayer.py's harness), runs the three
inits, then sets up 24 movers with their pilots, 16 turrets, 4 other objects and 6 commanders with 4 groups each, and
makes random calls: the roster adders (players 6 to 10 writing over the turret roster, as the original's rows from +0xc4 do), processReceiveList, sendPlayerOrder, sendPlayerMoverGroup, sendPlayerArtillery,
the mover, turret, weapon fire and critical hit senders, updateClients, compareTacOrderId, the eight handlers on random
bodies, and the application callback on their kinds. After each: the DirectPlay calls with the messages' bytes, the
calls logged in order, the manager, MultiPlayer's words and rosters, the movers (their chunks, their pilots' order ids
and queues), the turrets.

Real on both sides: the movers' and turrets' chunk lists, TacticalOrder's pack and unpack, setId, the pilots' queues
(clearTacOrderQueue, peekQueuedTacOrder, removeQueuedTacOrder, updateClientOrderQueue), SortMoverList with the CRT's
qsort, ArtilleryChunk, Commander::getGroup and the groups' getId and getMovers. Logged on both sides (the port through
its seams): the movers' virtual calls (getPosition answers, buildMoveChunk, buildStatusChunk, handleMoveChunk,
handleStatusChunk, handleTacticalOrder), the terrain's elevation, CalcJumpGoals, MoverGroup::handleTacticalOrder,
CallArtillery, Commander::setGroup, sendWorldStateUpdate and sendWeaponHitUpdate (test_multiplayer_world.py runs them). ObjectQueue::findObjectFromPart
answers the movers by part id. An order to a point (0x11) is only sent: its unpack asks the terrain, with no map
here (TacticalOrder's own tests cover it). Left out, guarded in the port (docs/fixes.md, tests/test_multiplayer_bounds.cpp): a
roster gap, a mover with no pilot, a commander or group named but missing, a roster index past the 24 movers in the
fire and critical hit handlers, a jump to no target.
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
import test_multiplayer as mt  # noqa: E402
import test_session_players as sp  # noqa: E402
import test_sessionmanager as sm  # noqa: E402
from fastfiles import scratch  # noqa: E402
from original import finish  # noqa: E402

U8, U32, I32, P, F = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_float
PU8, PU32 = ctypes.POINTER(U8), ctypes.POINTER(U32)
same = ll.same
END = 0xffffffff

ADD_LOCAL, ADD_ROSTER, ADD_PLAYER, RECEIVE = 0x605960, 0x6059c0, 0x605a20, 0x6065e0
SEND_ORDER, SEND_GROUP, SEND_ARTILLERY, SEND_MOVER, SEND_TURRET = 0x607220, 0x607550, 0x6076b0, 0x607840, 0x607a30
SEND_MOVER_FIRE, SEND_TURRET_FIRE, SEND_CRITS, UPDATE_CLIENTS, COMPARE_ID = (0x607c00, 0x607d90, 0x607f70, 0x608510,
                                                                            0x6a2a10)
HANDLERS = (0x6025b0, 0x603040, 0x6031a0, 0x603270, 0x603440, 0x603590, 0x603650, 0x603730)  # probe_mp10_call's 20 on
ORDER, GROUP, ARTILLERY, MOVER_UPDATE, TURRET_UPDATE, MOVER_FIRE, TURRET_FIRE, CRITS = HANDLERS
KINDS = dict(zip(HANDLERS, range(0x16, 0x1e)))
# logged
SEND_WORLD, SEND_HITS, ELEVATION, CALC_JUMP, CALL_ARTILLERY, SET_GROUP, FIND_PART = (0x608270, 0x608160, 0x73c340,
                                                                                     0x667a60, 0x64dda0, 0x658470,
                                                                                     0x68e720)
# real, through the fakes' tables
COMMANDER_GET_GROUP, GROUP_GET_ID, GROUP_GET_MOVERS = 0x7368a0, 0x6583e0, 0x667940
# globals
SIDE_HALF, PER_CELL, SCENARIO_TIME, COMMANDERS, TAC_QUEUE, LAND = (0x808000, 0x809f3c, 0x7f09c4, 0x7dd090, 0x7e4960,
                                                                   0x809f64)
MOVER_WORDS, TURRET_WORDS, ROSTER_WORDS = 444, 21, 175
MOVER_CLASSES = (2, 3, 4, 8)

SIGNATURES = {
    'probe_mp9_fill': ([P, PU8, U32], None), 'probe_mp10_setup': ([], None),
    'probe_mp10_globals': ([F, F, F, F], None), 'probe_mp10_mover': ([I32, PU32, PU32], None),
    'probe_mp10_turret': ([I32, PU32, PU32], None), 'probe_mp10_thing': ([I32, I32, I32], None),
    'probe_mp10_roster': ([P, PU32, PU32], None), 'probe_mp10_commander': ([I32, I32, PU32], None),
    'probe_mp10_call': ([P, I32, PU32, PU8, PU32], I32),
}


def bits(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


def s8(v):
    return ctypes.c_int8(v & 0xff).value


class Orders(mt.Net):
    def __init__(self, real=()):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        for at in HANDLERS:
            o.stub_when[at] = lambda o_: False  # N10's own code runs
        log = self.logged0
        self.labels = {0: 0}
        for at in (SEND_WORLD, SEND_HITS):
            if at not in real:  # (test_multiplayer_world.py runs them)
                o.stub_function(at, lambda o_, at=at: log([at, o_.arg(0)]), 4)
        o.stub_function(CALC_JUMP, self.calc_jump)
        o.stub_function(CALL_ARTILLERY, lambda o_: log([CALL_ARTILLERY] + [o_.arg(k) for k in range(7)]))
        o.stub_function(SET_GROUP, self.set_group, 16)
        o.stub_function(FIND_PART, lambda o_: self.by_part.get(o_.arg(0), 0), 4)
        self.float_slot = o.alloc(4)
        self.elevation = 0.0

        def elevation(o_, arg):
            log([ELEVATION] + list(struct.unpack('<2I', o_.read(arg(0), 8))))
            return bits(self.elevation)
        at = self.float_code(elevation, 4)
        o.write(ELEVATION, b'\xe9' + struct.pack('<i', at - (ELEVATION + 5)))
        o.uc.ctl_remove_cache(ELEVATION, ELEVATION + 5)
        o.u32(LAND, o.alloc(0x40))
        # the movers, their pilots, the turrets, the other objects
        self.movers, self.pilots, self.turrets, self.things = [], [], [], []
        self.positions, self.move_data, self.status_data, self.has_pilot, self.awake = {}, {}, {}, {}, {}
        mover_table = o.alloc(0x300)
        slots = {0x6c: (self.get_position, 4), 0x110: (self.get_pilot, 0), 0x1e8: (self.tac_order, 0x140),
                 0x250: (lambda o_: o_.ecx + 0x1e0, 0), 0x254: (self.build_status, 0), 0x258: (self.handle_status, 8),
                 0x25c: (lambda o_: o_.ecx + 0x210, 0), 0x260: (self.build_move, 0), 0x264: (self.handle_move, 4),
                 0x2d4: (lambda o_: 0, 4)}
        for slot, (fn, pops) in slots.items():
            code = o.code(b'\xc3')
            o.stub_function(code, fn, pops)
            o.u32(mover_table + slot, code)
        for i in range(24):
            mover, pilot = o.alloc(0x800), o.alloc(0x2000)
            o.u32(mover, mover_table)
            o.u32(pilot + 0xd84, TAC_QUEUE + 0x18 * 16 * i)
            self.movers.append(mover)
            self.pilots.append(pilot)
            self.labels[mover], self.labels[pilot] = 100 + i, 500 + i
        turret_table = o.alloc(0x200)
        code = o.code(b'\xc3')
        o.stub_function(code, lambda o_: self.awake[o_.ecx], 0)
        o.u32(turret_table + 0x128, code)
        for j in range(16):
            turret = o.alloc(0x200)
            o.u32(turret, turret_table)  # (class 0: WeaponFireChunk::unpack asks no weapon of it)
            o.u32(turret + 0xc, 0x80250 + j)
            self.turrets.append(turret)
            self.labels[turret] = 200 + j
        for k in range(4):
            thing = o.alloc(0x40)
            self.things.append(thing)
            self.labels[thing] = 300 + k
        # the commanders and their groups
        commander_table, group_table = o.alloc(0x40), o.alloc(0x40)
        o.u32(commander_table + 0x18, COMMANDER_GET_GROUP)
        o.u32(group_table + 8, GROUP_GET_ID)
        o.u32(group_table + 0x30, GROUP_GET_MOVERS)
        code = o.code(b'\xc3')
        o.stub_function(code, self.group_order, 0x144)
        o.u32(group_table + 0x34, code)
        self.commanders, self.groups = [], []
        for c in range(6):
            commander = o.alloc(0x100)
            o.u32(commander, commander_table)
            self.commanders.append(commander)
            self.labels[commander] = 600 + c
            row = []
            for g in range(4):
                group = o.alloc(0x50)
                o.u32(group, group_table)
                row.append(group)
                self.labels[group] = 400 + 4 * c + g
            self.groups.append(row)
        self.objects = {v: k for k, v in self.labels.items()}
        self.turret_set = set(self.turrets)
        self.by_part = {}

    def float_code(self, fn, pops):
        """Code answering a float (test_abl_game.py's): a Python stub leaves its bits in a slot, then fld."""
        o = self.o
        cell = o.alloc(4)

        def run(o_):
            o_.u32(self.float_slot, fn(o_, lambda n: o_.arg(n + 1)))
        o.stub_import(cell, run, 0)
        code = b'\xb8' + struct.pack('<I', o.r32(cell)) + b'\xff\xd0' + b'\xd9\x05' + struct.pack('<I', self.float_slot)
        code += (b'\xc2' + struct.pack('<H', pops)) if pops else b'\xc3'
        return o.code(code)

    def label(self, a):
        return self.labels.get(a, 999)

    def summary(self, a):
        o = self.o
        r = o.r32
        return [r(a + 0x18), r(a + 0x14), r(a + 0x10), r(a + 0x24), r(a + 0x28), r(a + 0x2c), o.read(a + 0xd8, 1)[0],
                r(a + 0xec), r(a + 0x124), r(a + 0x12c), o.read(a + 0x129, 1)[0], r(a + 0x130), r(a + 0x134),
                self.label(r(a + 0x11c))]

    # ---- the stand-ins
    def get_position(self, o):
        o.write(o.arg(0), struct.pack('<3I', *self.positions[o.ecx]))
        return o.arg(0)

    def get_pilot(self, o):
        i = self.movers.index(o.ecx)
        return self.pilots[i] if self.has_pilot[o.ecx] else 0

    def tac_order(self, o):
        args = self.stack_args(o)
        self.logged0([0x1e8, self.label(o.ecx)] + self.summary(args) + [o.arg(78), o.arg(79)])
        return 0

    def group_order(self, o):
        args = self.stack_args(o)
        goals = o.arg(79)
        where = list(struct.unpack('<3I', o.read(goals, 12))) if goals else [END]
        self.logged0([0x667f40, self.label(o.ecx)] + self.summary(args) + [o.arg(78)] + where + [o.arg(80)])
        return 0

    def stack_args(self, o):
        from unicorn.x86_const import UC_X86_REG_ESP
        return o.uc.reg_read(UC_X86_REG_ESP) + 4

    def build_status(self, o):
        self.logged0([0x254, self.label(o.ecx)])
        o.u32(o.ecx + 0x1e0 + 0x28, self.status_data[o.ecx])
        return 0

    def build_move(self, o):
        self.logged0([0x260, self.label(o.ecx)])
        o.u32(o.ecx + 0x210 + 0x54, self.move_data[o.ecx])
        return 0

    def handle_status(self, o):
        self.logged0([0x258, self.label(o.ecx), o.arg(0), o.arg(1)])
        return 0

    def handle_move(self, o):
        self.logged0([0x264, self.label(o.ecx), o.arg(0)])
        return 0

    def calc_jump(self, o):
        count, goals = o.arg(3), o.arg(4)
        self.logged0([CALC_JUMP, o.arg(0), o.arg(1), o.arg(2), count, self.label(o.arg(5))])
        for i in range(count):
            o.write(goals + 12 * i, struct.pack('<3f', i + 1, 2 * i, -i))
        return count

    def set_group(self, o):
        count, movers = o.arg(1), o.arg(2)
        self.logged0([SET_GROUP, self.label(o.ecx), o.arg(0), count] +
                     [self.label(o.r32(movers + 4 * i)) for i in range(count)] + [o.arg(3)])
        return 0


# ---- the world's state, both sides
def words_at(o, a, n):
    return list(struct.unpack(f'<{n}I', o.read(a, 4 * n)))


def mover_words(t, i):
    o, m, w = t.o, t.movers[i], t.pilots[i]
    r = o.r32
    out = [r(m + 0x1d8), r(m + 0x1dc), r(m + 0x18c)] + list(t.positions[m]) + [t.move_data[m], t.status_data[m]]
    out += [r(m + 4), r(m + 0xc), r(m + 0x268), r(m + 0x26c), r(m + 0x670), r(m + 0x674), r(m + 0x778), r(m + 0x77c)]
    out += [int(t.has_pilot[m]), r(w + 0x94c), r(w + 0xd88), r(w + 0xd8c), o.read(w + 0xd80, 1)[0], r(w + 0xd7c)]
    out += words_at(o, m + 0x270, 256) + words_at(o, m + 0x678, 64) + words_at(o, m + 0x780, 4)
    out += words_at(o, TAC_QUEUE + 0x180 * i, 96) + [r(m + 0x264), r(m + 0x208)]
    return out


def set_mover(t, i, w):
    o, m, pl = t.o, t.movers[i], t.pilots[i]
    o.u32(m + 0x1d8, w[0])
    o.u32(m + 0x1dc, w[1])
    o.u32(m + 0x18c, w[2])
    t.positions[m] = tuple(w[3:6])
    t.move_data[m], t.status_data[m] = w[6], w[7]
    o.u32(m + 4, w[8])
    o.u32(m + 0xc, w[9])
    for k, at in enumerate((0x268, 0x26c, 0x670, 0x674, 0x778, 0x77c)):
        o.u32(m + at, w[10 + k])
    t.has_pilot[m] = bool(w[16])
    o.u32(pl + 0x94c, w[17])
    o.u32(pl + 0xd88, w[18])
    o.u32(pl + 0xd8c, w[19])
    o.write(pl + 0xd80, bytes([w[20] & 0xff]))
    o.u32(pl + 0xd7c, w[21])
    o.write(m + 0x270, struct.pack('<256I', *w[22:278]))
    o.write(m + 0x678, struct.pack('<64I', *w[278:342]))
    o.write(m + 0x780, struct.pack('<4I', *w[342:346]))
    o.write(TAC_QUEUE + 0x180 * i, struct.pack('<96I', *w[346:442]))
    o.u32(m + 0x264, w[442])
    o.u32(m + 0x208, w[443])
    t.by_part = {o.r32(x + 0xc): x for x in t.movers}
    t.p.probe_mp10_mover(i, (U32 * MOVER_WORDS)(*[v & 0xffffffff for v in w]), None)


def random_mover(t, r, i):
    w = [r.choice([-1, r.randrange(12)]), r.choice([-1, r.randrange(24)]), r.randrange(-1, 24)]
    w += [bits(r.uniform(-900, 900)) for _ in range(2)] + [bits(r.uniform(0, 50))]
    w += [r.getrandbits(32), r.getrandbits(32), r.choice(MOVER_CLASSES), 0x80000 + 7 * i + r.randrange(3)]
    w += [r.randrange(0, 9), r.randrange(0, 9), r.randrange(0, 9), r.randrange(0, 9), r.randrange(0, 4),
          r.randrange(0, 4)]
    w += [1, r.randrange(256), r.randrange(1, 256), r.randrange(256), r.randrange(0, 6), r.randrange(2)]
    w += [r.getrandbits(32) for _ in range(256)] + [r.getrandbits(32) for _ in range(64)]
    w += [r.getrandbits(32) for _ in range(4)]
    for q in range(16):
        code = r.choice([2, 2, 3, 6, 7, 0xb])  # (place codes and no target: unpack looks nothing up)
        w += [r.randrange(256)] + [bits(r.uniform(-500, 500)) for _ in range(3)]
        w += [code | r.randrange(1 << 27) << 5, r.randrange(1 << 9) | 0 << 9 | r.randrange(1 << 20) << 11]
    w += [r.getrandbits(32), r.getrandbits(32)]
    return w


def turret_words(t, j):
    o, a = t.o, t.turrets[j]
    return ([t.awake[a], o.r32(a + 0x11c), t.label(o.r32(a + 0x104)), o.r32(a + 0x120), o.r32(a + 0x124)] +
            words_at(o, a + 0x128, 16))


def set_turret(t, j, w):
    o, a = t.o, t.turrets[j]
    t.awake[a] = w[0]
    o.u32(a + 0x11c, w[1])
    o.u32(a + 0x104, t.objects.get(w[2], 0))
    o.u32(a + 0x120, w[3])
    o.u32(a + 0x124, w[4])
    o.write(a + 0x128, struct.pack('<16I', *w[5:21]))
    t.p.probe_mp10_turret(j, (U32 * TURRET_WORDS)(*w), None)


def random_target(r):
    return r.choice([0, 0] + [100 + r.randrange(24) for _ in range(4)] + [300 + r.randrange(4)])


def random_turret(t, r, j):
    return ([r.randrange(2), j if r.random() < 0.8 else r.randrange(64), random_target(r), r.randrange(0, 9),
             r.randrange(0, 9)] + [r.getrandbits(32) for _ in range(16)])


def roster_words(t, mp):
    o = t.o
    out = [t.label(o.r32(mp + 0x64 + 4 * i)) for i in range(24)]
    out += [t.label(o.r32(mp + 0xc4 + 4 * i)) for i in range(72)]
    out += [t.label(o.r32(mp + 0x1e4 + 4 * i)) for i in range(64)]
    out += [t.label(o.r32(mp + 0x34 + 4 * i)) for i in range(12)]
    return out + [o.r32(mp + 0x2c), o.r32(mp + 0x30), o.r32(mp + 0x28)]


def set_roster(t, mp, pm, w):
    o = t.o
    for i in range(24):
        o.u32(mp + 0x64 + 4 * i, t.objects.get(w[i], 0))
    for i in range(72):
        o.u32(mp + 0xc4 + 4 * i, t.objects.get(w[24 + i], 0))
    for i in range(64):
        o.u32(mp + 0x1e4 + 4 * i, t.objects.get(w[96 + i], 0))
    for i in range(12):
        o.u32(mp + 0x34 + 4 * i, t.objects.get(w[160 + i], 0))
    o.u32(mp + 0x2c, w[172])
    o.u32(mp + 0x30, w[173])
    o.u32(mp + 0x28, w[174])
    t.p.probe_mp10_roster(pm, (U32 * ROSTER_WORDS)(*w), None)


def random_roster(t, r):
    """A whole roster: its movers (no gaps), the commanders' rows, the turrets (no gaps), the local movers."""
    n = r.randrange(0, 25)
    movers = r.sample(range(24), n)
    w = [100 + i for i in movers] + [0] * (24 - n)
    for c in range(6):
        row = [100 + r.randrange(24) if r.random() < 0.6 else 0 for _ in range(12)]
        w += row
    nt = r.randrange(0, 17)
    w += [200 + j for j in r.sample(range(16), nt)] + [0] * (64 - nt)
    nl = r.randrange(0, 13)
    w += [100 + i for i in r.sample(range(24), nl)] + [0] * (12 - nl)
    return w + [n, nt, nl]


def set_commanders(t, r):
    o = t.o
    for c in range(6):
        present = int(r.random() < 0.85)
        o.u32(COMMANDERS + 4 * c, t.commanders[c] if present else 0)
        words = []
        for g in range(4):
            group = t.groups[c][g]
            on = int(r.random() < 0.7)
            n = r.randrange(0, 13)
            members = [100 + r.randrange(24) for _ in range(n)] + [0] * (12 - n)
            point = r.choice(members[:n]) if n else 0
            x = [on, r.randrange(-1, 8), n] + members + [point]
            o.u32(t.commanders[c] + 0xc + 4 * g, group if on else 0)
            o.u32(group + 4, x[1] & 0xffffffff)
            o.u32(group + 8, n)
            for i in range(12):
                o.u32(group + 0xc + 4 * i, t.objects.get(members[i], 0))
            o.u32(group + 0x3c, t.objects.get(point, 0))
            words += [v & 0xffffffff for v in x]
        t.p.probe_mp10_commander(c, present, (U32 * 64)(*words))


def commander_present(t, c):
    return 0 <= c < 6 and t.o.r32(COMMANDERS + 4 * c) != 0


def group_present(t, c, g):
    return commander_present(t, c) and t.o.r32(t.commanders[c] + 0xc + 4 * g) != 0


def group_members(t, c, g):
    o, group = t.o, t.groups[c][g]
    return [o.r32(group + 0xc + 4 * i) for i in range(o.r32(group + 8))]


def set_globals(t, r):
    o = t.o
    side, cell = r.choice([1200.0, 2560.0]), r.choice([42.666668, 25.6])
    t.elevation = r.choice([0.0, 12.5, -3.25])
    time = r.choice([0.0, 1.5, 7.0, 30.0])
    o.write(SIDE_HALF, struct.pack('<f', side))
    o.write(PER_CELL, struct.pack('<f', cell))
    o.write(SCENARIO_TIME, struct.pack('<f', time))
    t.p.probe_mp10_globals(side, cell, t.elevation, time)


def check_world(t, what, mp, pm):
    out = (U32 * MOVER_WORDS)()
    for i in range(24):
        t.p.probe_mp10_mover(i, None, out)
        orig, port = mover_words(t, i), list(out)
        if orig != port:
            at = next(k for k, (x, y) in enumerate(zip(orig, port)) if x != y)
            same(f'{what} mover {i} at word {at}', orig[at:at + 4], port[at:at + 4])
    out = (U32 * TURRET_WORDS)()
    for j in range(16):
        t.p.probe_mp10_turret(j, None, out)
        same(f'{what} turret {j}', turret_words(t, j), list(out))
    out = (U32 * ROSTER_WORDS)()
    t.p.probe_mp10_roster(pm, None, out)
    same(what + ' rosters', roster_words(t, mp), list(out))


def call10(t, op, addr, args, mp, pm, a_=(), data=b'', ecx=True):
    t.ops[('n10', op)] = t.ops.get(('n10', op), 0) + 1
    buf = (U8 * max(len(data), 1))(*data)
    words = (U32 * 48)(*[v & 0xffffffff for v in a_])
    out = (U32 * 4)()
    port = t.p.probe_mp10_call(pm, op, words, buf, out)
    orig = t.o.call(addr, ecx=mp if ecx else 0, stack_args=tuple(v & 0xffffffff for v in args))
    return orig & 0xffffffff, port & 0xffffffff, list(out[:3])


# ---- the calls
def roster_ok(t, mp, pilots=True):
    """The roster's first numMovers places all movers (with pilots): the original reads through a gap."""
    o = t.o
    n = o.r32(mp + 0x2c)
    return n <= 24 and all(o.r32(mp + 0x64 + 4 * i) and (not pilots or t.has_pilot[o.r32(mp + 0x64 + 4 * i)])
                           for i in range(n))


def turrets_ok(t, mp):
    o = t.o
    n = o.r32(mp + 0x30)
    return n <= 64 and all(o.r32(mp + 0x1e4 + 4 * i) in t.turret_set for i in range(n))  # (no mover put there)


def send_order(t, r, mp, pm, ws):
    o = t.o
    code = r.choice([2, 3, 4, 5, 6, 7, 0xa, 0xb, 0x10, 0x11, 0x13])
    target = random_target(r) if code not in (3, 5, 0x10) else 100 + r.randrange(24)
    if code == 0xa and target == 0 and r.random() < 0.5:
        target = 300 + r.randrange(4)
    jump = int(r.random() < 0.3)
    parts = [o.r32(m + 0xc) for m in r.sample(t.movers, r.randrange(0, 6))] + r.sample([5, 0x1234], r.randrange(2))
    groups = []
    for c in range(6):
        for g in range(4):
            if group_present(t, c, g) and r.random() < 0.08:
                groups.append((c, g))
    groups = groups[:4]
    if not jump:  # (each part's and member's pilot: the original reads through none)
        found = [t.by_part[p] for p in parts if p in t.by_part]
        members = [m for c, g in groups for m in group_members(t, c, g)]
        if not all(m and t.has_pilot[m] for m in found + members):
            return
    order = [code, r.randrange(3), r.randrange(2)] + [bits(r.uniform(-900, 900)) for _ in range(2)]
    order += [bits(r.uniform(0, 40)), target, r.randrange(2), r.randrange(2), r.randrange(2), r.randrange(2),
              r.randrange(2), r.randrange(2), r.randrange(-4, 4), r.randrange(4), r.randrange(4), r.randrange(-2, 14),
              r.randrange(1 << 12), r.choice([0xf, r.randrange(12)]), r.randrange(-1, 24)]
    sort = r.choice([0, 0, 1, -1])
    a = [r.choice([0, 7]), sort, len(parts), len(groups), jump, 0, 0, 0] + order
    a += parts + [0] * (12 - len(parts)) + [400 + 4 * c + g for c, g in groups] + [0] * (4 - len(groups))
    # the original's order (0x138 bytes), the parts and the groups
    mem = o.alloc(0x140)
    o.write(mem, bytes(0x138))
    for off, v in ((0x18, order[0]), (0x14, order[1]), (0x10, order[2]), (0x24, order[3]), (0x28, order[4]),
                   (0x2c, order[5]), (0x11c, t.objects.get(target, 0)), (0xec, order[8]), (0xf0, order[9]),
                   (0xe8, order[10]), (0x10c, order[11]), (0x108, order[12]), (0x100, order[13]),
                   (0xfc, order[14]), (0xf8, order[15]), (0x104, order[16]), (0x12c, order[17]), (0x124, order[19])):
        o.u32(mem + off, v & 0xffffffff)
    o.write(mem + 0xd8, bytes([order[7]]))
    o.write(mem + 0x129, bytes([order[18]]))
    parts_at, groups_at = o.alloc(48), o.alloc(16)
    o.write(parts_at, struct.pack(f'<{len(parts)}I', *parts) if parts else b'')
    o.write(groups_at, struct.pack(f'<{len(groups)}I', *[t.groups[c][g] for c, g in groups]) if groups else b'')
    res = call10(t, 4, SEND_ORDER, (a[0], mem, sort, len(parts), parts_at, len(groups), groups_at, jump), mp, pm, a_=a)
    same(ws + ' sendPlayerOrder', res[0], res[1])
    same(ws + ' sendPlayerOrder the order after', [o.r32(mem + 0x12c), o.r32(mem + 0x130), o.r32(mem + 0x134)], res[2])
    t.count('sendPlayerOrder')


def order_body(t, r, mp):
    """handleAppPlayerOrder's message: a commander (its groups named only when there), the flags, the way point,
    pack's two words with targets of type 0 (the roster) and a jump's target there."""
    o = t.o
    c = r.randrange(6)
    flags = r.randrange(0x40)
    for g in range(4):
        if not group_present(t, c, g):
            flags &= ~(2 << g)
    code = r.choice([2, 3, 4, 4, 4, 5, 5, 6, 7, 0xa, 0xb, 0x10, 0x10, 0x10])  # (not 0x11: unpack asks the terrain, no map here)
    w130 = code | r.randrange(1 << 27) << 5
    index = r.randrange(32)
    if code in (3, 5, 0xa, 0x10):  # (docs/pilots.md, "Packing an order": the target's type 0 from bit 9, its index)
        w134 = r.randrange(1 << 9) | index << 11
    else:
        w134 = r.randrange(1 << 9) | r.randrange(1 << 20) << 9
    body = bytearray(bytes(r.randrange(256) for _ in range(0x1a)))
    body[0:8] = struct.pack('<HHHH', 0x1016, 0, 0, 0)
    body[8], body[9] = c, flags
    body[0xa:0x12] = struct.pack('<2f', r.uniform(-900, 900), r.uniform(-900, 900))
    body[0x12:0x1a] = struct.pack('<2I', w130, w134 & 0xffffffff)
    # a jump to a target (code 5, or 0x10 with attack kind 1) needs it: the original calls through none
    attack_kind = (w130 >> 26) & 3
    if code == 5 or (code == 0x10 and attack_kind == 1):
        slot = o.r32(mp + 0x64 + 4 * index) if index < 24 else o.r32(mp + 0xc4 + 4 * (index - 24))
        if not slot:
            return None
    return bytes(body)


def fire_body(t, r, mp, kind):
    o = t.o
    n = o.r32(mp + 0x2c)
    body = bytearray(0x400)
    body[0:2] = struct.pack('<H', 0x1000 | KINDS[kind])
    if kind == MOVER_FIRE:
        first = r.randrange(0, max(n, 1))
        count = r.randrange(0, max(n - first, 0) + 1)
        body[8], body[9] = first, count
        words = 0
        for i in range(count):
            k = r.randrange(0, 5)
            body[10 + i] = k
            words += k
        body[0x22:0x22 + 4 * words] = bytes(r.randrange(256) for _ in range(4 * words))
    elif kind == TURRET_FIRE:
        nt = o.r32(mp + 0x30)
        count = r.randrange(0, min(nt, 8) + 1) if nt else 0
        body[8] = count
        words = 0
        for i in range(count):
            k = r.randrange(0, 4)
            body[9 + i] = k | r.randrange(nt) << 2
            words += k
        body[9 + count:9 + count + 4 * words] = bytes(r.randrange(256) for _ in range(4 * words))
    else:
        first = r.randrange(0, max(n, 1))
        count = r.randrange(0, max(n - first, 0) + 1)
        body[8], body[9] = first, count
        total = 0
        for i in range(count):
            crits, radio = r.choice([0, 0, 1, 3, 8]), r.choice([0, 0, 1, 2, 7])
            body[10 + i], body[0x22 + i] = crits, radio
            total += crits + radio
        body[0x3a:0x3a + total] = bytes(r.randrange(256) for _ in range(total))
    return bytes(body)


def handler_body(t, r, mp, kind):
    o = t.o
    if kind == ORDER:
        return order_body(t, r, mp)
    if kind in (MOVER_FIRE, TURRET_FIRE, CRITS):
        return fire_body(t, r, mp, kind)
    body = bytearray(bytes(r.randrange(256) for _ in range(0x200)))
    body[0:2] = struct.pack('<H', 0x1000 | KINDS[kind])
    if kind == GROUP:
        c = r.randrange(6)
        body[8], body[9] = c, r.randrange(-1, 8) & 0xff
        point = r.randrange(16 if c < 5 else 12)
        body[10:12] = struct.pack('<H', r.randrange(1 << 12) << 4 | point)
    elif kind == ARTILLERY:
        body[8:0x10] = struct.pack('<2f', r.uniform(-900, 900), r.uniform(-900, 900))
    elif kind in (MOVER_UPDATE, TURRET_UPDATE):
        now = o.r32(mp + (0x41c if kind == MOVER_UPDATE else 0x428)) & 0xffff
        body[2:4] = struct.pack('<H', r.choice([now, now, now + 1, now + 5, now - 1, 0]) & 0xffff)
    return bytes(body)


def handler_ok(t, mp, kind, body):
    """What the original would read through none (the port's guards)."""
    o = t.o
    server = o.r32(mp + 0x2e8) != 0
    if kind == GROUP:
        return commander_present(t, body[8])
    if kind == MOVER_UPDATE:
        return server or roster_ok(t, mp)
    if kind == TURRET_UPDATE:
        return server or turrets_ok(t, mp)
    if kind in (MOVER_FIRE, CRITS):
        n = o.r32(mp + 0x2c)
        if server:
            return True
        if not (n <= 24 and roster_ok(t, mp, pilots=False) and body[8] + body[9] <= n):
            return False
        movers = [o.r32(mp + 0x64 + 4 * (body[8] + i)) for i in range(body[9])]
        return all(o.r32(x + 0x26c) < 0x60 and o.r32(x + 0x674) < 0x60 for x in movers)  # (lists 1 not full)
    if kind == TURRET_FIRE:
        if server:
            return True
        turrets = [o.r32(mp + 0x1e4 + 4 * (body[9 + i] >> 2)) for i in range(body[8])]
        return turrets_ok(t, mp) and all(x in t.turret_set and o.r32(x + 0x124) < 4 for x in turrets)  # (list 1's 8)
    return True


def game(t, r, number):
    o, p = t.o, t.p
    p.probe_sm6_fresh_heap()
    a, m = sm.make(t, r, 100 + number)
    what = f'game {number}'
    for i in range(6):
        o.u32(sp.NEW_PLAYER_NUMBERS + 4 * i, 0)
    for at in (sp.SESSION_LOCKED, sp.DISABLED_CALLER_ID, sp.REMOVING, sp.FROM_LOBBY):
        o.u32(at, 0)
    p.probe_sm6_globals(1, (U32 * 10)(*([0] * 10)))
    mid = t.fill_queue(a, m, 100000 * (number + 1), 200)
    sm.add_connections(t, a, m, 1000 * number)
    clock = r.randrange(1 << 31)
    t.set_counter(clock)
    t.set_ms(clock // 1000)
    mt.setup_players(t, r, a, m, what, number)
    o.u32(a + 0xb0, r.choice([1, 2, 8, 0x10]))
    p.probe_sm6_set(m, 0, o.r32(a + 0xb0))
    t.check6(what + ' made', a, m)
    mp, pm = mt.make_mp(t, a, m)
    mt.set_world(t, mt.random_world(t, r))
    mt.call(t, 0, mt.INIT0, (), mp, pm)
    same(what + ' init(a, b, c)', *mt.call(t, 1, mt.INIT3, (0x7d000, 0x100, 0x64), mp, pm))
    mt.check(t, what + ' inits', a, m, mp, pm)
    fill = bytes(r.randrange(256) for _ in range(0x1400))
    if o.r32(mp + 8):
        o.write(o.r32(mp + 8), fill)
    p.probe_mp9_fill(pm, (U8 * len(fill))(*fill), len(fill))
    for i in range(24):
        set_mover(t, i, random_mover(t, r, i))
    for j in range(16):
        set_turret(t, j, random_turret(t, r, j))
    for k in range(4):
        cls, part = r.choice([(0x1d, 0x7d000 + r.randrange(2000)), (0x1e, 0x1000 + r.randrange(9000)), (9, 0x2000)])
        o.u32(t.things[k] + 4, cls)
        o.u32(t.things[k] + 0xc, part)
        p.probe_mp10_thing(k, cls, part)
    set_roster(t, mp, pm, random_roster(t, r))
    set_commanders(t, r)
    set_globals(t, r)
    check_world(t, what + ' set', mp, pm)
    for step in range(r.randrange(40, 90)):
        ws = f'{what} step {step}'
        if o.r32(o.r32(a + 0x44) + 4) < 60:
            mid = t.fill_queue(a, m, mid, 100)
        t.set_dp(r.choice([0, 0, 0, 0x88770082]), r.choice([0x4000, 9]))
        t.set_enum_player(None)
        t.set_send_result(r.choice([0, 0, 0x88770096]))
        players = sp.players_of(t, a)
        ids = [x['id'] for x in players]
        w = mt.avoid_dialog(t, mt.random_world(t, r))
        if r.random() < 0.85 and w[17] == END:
            w[17] = 0
        w[6] = 0 if r.random() < 0.85 else w[6]
        mt.set_world(t, w)
        set_globals(t, r)
        if r.random() < 0.3:
            for _ in range(r.randrange(1, 4)):
                off = r.choice([0x2e8, 0x2f4, 0x3d0, 0x41c, 0x428, 0x414, 0x420, 0x430])
                if off in (0x414, 0x420, 0x430):
                    v = bits(r.choice([0.0, 1.0, 6.5, 29.0, 100.0]))
                elif off in (0x41c, 0x428):
                    v = r.choice([0, 1, 5, 0xffff])
                elif off == 0x2f4:
                    v = r.randrange(6)
                else:
                    v = r.randrange(2)
                mt.set_word(t, mp, pm, off, v)
        if r.random() < 0.15:
            set_roster(t, mp, pm, random_roster(t, r))
        if r.random() < 0.1:
            set_commanders(t, r)
        if r.random() < 0.15:
            for i in r.sample(range(24), 4):
                set_mover(t, i, random_mover(t, r, i))
            for j in r.sample(range(16), 3):
                set_turret(t, j, random_turret(t, r, j))
        if r.random() < 0.3:
            ided = int(r.random() < 0.8)
            o.u32(a + 0x138, ided)
            p.probe_sm6_set(m, 2, ided)
        k = r.randrange(30)
        n, nt, nl = o.r32(mp + 0x2c), o.r32(mp + 0x30), o.r32(mp + 0x28)
        i = r.randrange(24)
        if k == 0 and nl < 12:
            call10(t, 0, ADD_LOCAL, (t.movers[i],), mp, pm, a_=[100 + i])
        elif k == 1 and n < 24:
            call10(t, 1, ADD_ROSTER, (t.movers[i],), mp, pm, a_=[100 + i])
        elif k == 2:
            c = r.randrange(11)  # (6 to 10: the rows over the turret roster, +0x1e4)
            call10(t, 2, ADD_PLAYER, (c, t.movers[i]), mp, pm, a_=[c, 100 + i])
        elif k == 3:
            same(ws + ' processReceiveList', *call10(t, 3, RECEIVE, (), mp, pm)[:2])
        elif k in (4, 5, 6):
            send_order(t, r, mp, pm, ws)
        elif k == 7:
            count = r.randrange(0, 13)
            movers = [r.randrange(24) for _ in range(count)]
            point = r.randrange(-1, count + 2)
            arr = o.alloc(48)
            o.write(arr, b''.join(struct.pack('<I', t.movers[x]) for x in movers))
            group = r.randrange(-1, 8)
            a_ = [0, group, count, point, 0, 0, 0, 0] + [100 + x for x in movers] + [0] * (12 - count)
            call10(t, 5, SEND_GROUP, (o.r32(mp + 0xc), group, count, arr, point), mp, pm, a_=a_)
            t.count('sendPlayerMoverGroup')
        elif k == 8:
            kind, secs = r.randrange(8), r.randrange(-1, 63)
            where = [bits(r.uniform(-1100, 1100)), bits(r.uniform(-1100, 1100)), bits(r.uniform(0, 30))]
            call10(t, 6, SEND_ARTILLERY, (0, kind) + tuple(where) + (secs,), mp, pm, a_=[0, kind] + where + [secs])
            t.count('sendPlayerArtillery')
        elif k == 9 and roster_ok(t, mp):
            call10(t, 7, SEND_MOVER, (0,), mp, pm)
            t.count('sendMoverUpdate')
        elif k == 10 and turrets_ok(t, mp):
            call10(t, 8, SEND_TURRET, (0,), mp, pm)
            t.count('sendTurretUpdate')
        elif k == 11 and roster_ok(t, mp, pilots=False):
            call10(t, 9, SEND_MOVER_FIRE, (0,), mp, pm)
            t.count('sendMoverWeaponFireUpdate')
        elif k == 12 and turrets_ok(t, mp):
            call10(t, 10, SEND_TURRET_FIRE, (0,), mp, pm)
            t.count('sendTurretWeaponFireUpdate')
        elif k == 13 and roster_ok(t, mp, pilots=False):
            call10(t, 11, SEND_CRITS, (0,), mp, pm)
            t.count('sendMoverCriticalHitUpdate')
        elif k == 14 and roster_ok(t, mp) and turrets_ok(t, mp):
            call10(t, 12, UPDATE_CLIENTS, (), mp, pm)
            t.count('updateClients')
        elif k == 15:
            x, y = r.randrange(-2, 260), r.randrange(-2, 260)
            same(ws + ' compareTacOrderId', *call10(t, 13, COMPARE_ID, (x, y), mp, pm, a_=[x, y], ecx=False)[:2])
        elif k <= 26:
            kind = r.choice(HANDLERS + (ORDER, ORDER, ORDER))  # (the orders reach the most)
            body = handler_body(t, r, mp, kind)
            if body is None or not handler_ok(t, mp, kind, body):
                continue
            body_at = o.alloc(len(body))
            o.write(body_at, body)
            frm = r.choice(ids)
            call10(t, 20 + HANDLERS.index(kind), kind, (frm, body_at), mp, pm, a_=[frm], data=body, ecx=False)
            t.count(f'handler {kind:#x}')
        else:  # through the application callback
            kind = r.choice(HANDLERS + (ORDER, ORDER, ORDER))  # (the orders reach the most)
            body = handler_body(t, r, mp, kind)
            if body is None or not handler_ok(t, mp, kind, body):
                continue
            mid += 1
            ma, pm_msg = t.message(mid, r.choice(ids), body, size=max(len(body), 0x200))
            mt.call(t, 28, mt.APP_CB, (ma, 0), mp, pm, msg=(ma, pm_msg), ecx=False)
            t.count(f'application message {KINDS[kind]:#x}')
        mt.check(t, ws, a, m, mp, pm)
        check_world(t, ws, mp, pm)
    for c in range(6):
        o.u32(COMMANDERS + 4 * c, 0)
        p.probe_mp10_commander(c, 0, (U32 * 64)())
    set_roster(t, mp, pm, [0] * 172 + [0, 0, 0])
    mt.set_world(t, mt.random_world(t, r))
    mt.call(t, 22, mt.DESTROY, (), mp, pm)
    mt.check(t, what + ' destroy', a, m, mp, pm, manager=False)
    p.probe_mp_delete(pm)
    o.u32(mt.MPLAYER, 0)


def main():
    t = Orders()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 16
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 277)
    os.chdir(scratch('test_multiplayer_orders'))
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    t.p.probe_mp_setup()
    t.p.probe_mp10_setup()
    sp.sm.read_guids(t)
    for number in range(games):
        game(t, r, number)
    t.p.probe_sm_hooks_clear()
    if len(sys.argv) > 3:
        print('calls', sorted(t.ops.items(), key=str), t.results)
    finish(True, f'ok: {ll.checks} checks in {games} games ({len(t.ops)} kinds of call, '
                 f'{sum(v for k, v in t.results.items() if k.startswith("handler"))} handler calls), '
                 'against the original')


if __name__ == '__main__':
    main()
