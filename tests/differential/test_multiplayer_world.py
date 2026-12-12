"""The hits and the world's state in a network mission (MC1-278, N11), against the original x86.

    .venv/bin/python tests/differential/test_multiplayer_world.py [games] [seed]

test_multiplayer_orders.py's games (a SessionManager and a MultiPlayer on both sides, 24 movers with their pilots,
16 turrets, 4 other objects, 6 commanders), with N11's calls: the world state adders (addMissionScriptMessageChunk,
addArtilleryChunk, addMineChunk, addLightOnFireChunk, addPilotKillStat, through WorldStateChunk's builders, pack,
unpack and equalTo), grabWorldStateChunks, grabWeaponHitChunks, sendWeaponHitUpdate, sendWorldStateUpdate,
updateClients, the two handlers on bodies of packed chunks, and the application callback on their kinds. After each:
the DirectPlay calls with the messages' bytes, the calls logged in order, the asserts, MultiPlayer's words, both chunk
lists, the ten tallies, the map's tiles a mine reached, the pilots' kill tallies, N10's world.

Real on both sides: WorldStateChunk, WeaponHitChunk::unpack, worldCoordToMapCell, mapCellToWorldPos (its tables
empty), MechWarrior::onHomeTeam. Logged on both sides (the port through its seams): the units' handleWeaponHit, the
four lightOnFire, CreateExplosion, Scenario::handleMultiplayMessage, MechWarrior::radioMessage, DoRefit, the
terrain's elevation, CallArtillery. ObjectQueue::findObjectFromPart answers the movers and the other objects by part
id. DebugMissionScriptMessages is left out (the original's writes its file; the port's text is
tests/test_abl_bounds.cpp's). Left out, guarded in the port (docs/fixes.md, tests/test_multiplayer_bounds.cpp): a hit
on a target not found, a kill on a unit with no pilot or of class 7, a mine past the map, a chunk past the list's
0x400, a chunk type past the ten tallies; a row or column past the 720 cells (mapCellToWorldPos's guard); a target
type 3 (WeaponHitChunk's own tests).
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
import test_multiplayer_orders as mo  # noqa: E402
import test_session_players as sp  # noqa: E402
import test_sessionmanager as sm  # noqa: E402
from fastfiles import scratch  # noqa: E402
from original import finish  # noqa: E402

U8, U32, I32, P, F = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_float
PU8, PU32 = ctypes.POINTER(U8), ctypes.POINTER(U32)
same = ll.same
bits = mo.bits

ADD_SCRIPT, ADD_ARTILLERY, ADD_MINE, ADD_FIRE, ADD_KILL = 0x605c10, 0x605c80, 0x605d10, 0x605d90, 0x605e70
GRAB_WORLD, GRAB_HITS, SEND_HITS, SEND_WORLD, UPDATE_CLIENTS = 0x605ef0, 0x606100, 0x608160, 0x608270, 0x608510
HIT_HANDLER, WORLD_HANDLER = 0x6038a0, 0x603b20
# logged
EXPLOSION, MP_MESSAGE, RADIO, REFIT, DEBUG_SCRIPT = 0x660430, 0x738100, 0x6a2280, 0x6c7a40, 0x636370
FIRES = {0x10: 0x652500, 0x15: 0x69d1a0, 0x18: 0x654d30, 0x1b: 0x695d20}
# globals
GAME_MAP, MINE_EXPLOSION, MINE_DAMAGE, MINE_RANGE, PER_METER = 0x807fd8, 0x808c98, 0x808c8c, 0x808bc0, 0x7a1c1c
HOME_TEAM, SCRIPT_MESSAGES, TALLY = 0x7e4944, 0x7d86ec, 0x7a9e34
LIST_WORDS = 0x80d
MAP_H = MAP_W = 240

SIGNATURES = {
    'probe_mp11_setup': ([], None), 'probe_mp11_unhook': ([], None),
    'probe_mp11_globals': ([I32, I32, I32, F, F, F, I32], None), 'probe_mp11_cell': ([I32], U32),
    'probe_mp11_pilot': ([I32, I32, PU32], None), 'probe_mp11_thing_type': ([I32, I32], None),
    'probe_mp11_lists': ([P, PU32, PU32], None), 'probe_mp11_call': ([P, I32, PU32, PU8, PU32], I32),
}


class World(mo.Orders):
    def __init__(self):
        super().__init__(real=(SEND_WORLD, SEND_HITS))
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        log = self.logged0
        for at in (HIT_HANDLER, WORLD_HANDLER):
            o.stub_when[at] = lambda o_: False  # N11's own code runs
        o.stub_function(EXPLOSION, lambda o_: log([EXPLOSION, o_.arg(0)] + list(struct.unpack('<3I', o_.read(
            o_.arg(1), 12))) + [o_.arg(2), o_.arg(3)]))
        for cls, at in FIRES.items():
            o.stub_function(at, lambda o_, at=at: log([at, self.label(o_.ecx), o_.arg(0)]), 4)
        o.stub_function(MP_MESSAGE, lambda o_: log([MP_MESSAGE, o_.arg(0), o_.arg(1)]), 8)
        o.stub_function(RADIO, lambda o_: log([RADIO, self.label(o_.ecx), o_.arg(0), o_.arg(1)]), 8)

        def refit(o_):
            log([REFIT, self.label(o_.arg(0)), o_.arg(1), o_.r32(o_.arg(2)), o_.arg(3)])
            return 0
        o.stub_function(REFIT, refit)
        o.stub_function(DEBUG_SCRIPT, lambda o_: None)

        def hit(o_):
            shot = o_.arg(0)
            w = struct.unpack('<5I', o_.read(shot, 20))
            log([0x5c, self.label(o_.ecx), self.label(w[0]), w[1], w[2], w[3], w[4], o_.arg(1)])
            return 0
        hit_code = o.code(b'\xc3')
        o.stub_function(hit_code, hit, 8)
        o.u32(o.r32(self.movers[0]) + 0x5c, hit_code)
        thing_table = o.alloc(0x100)
        o.u32(thing_table + 0x5c, hit_code)
        typed_code = o.code(b'\xc3')
        o.stub_function(typed_code, lambda o_: self.typed[o_.ecx], 0)
        o.u32(thing_table + 0x10, typed_code)
        self.typed = {}
        for k, thing in enumerate(self.things):
            o.u32(thing, thing_table)
            self.typed[thing] = 0
        self.map = o.alloc(MAP_H * MAP_W * 8)
        scenario_map = o.alloc(0x980)
        o.u32(scenario_map, self.map)
        o.u32(scenario_map + 4, MAP_H)
        o.u32(scenario_map + 8, MAP_W)
        o.u32(GAME_MAP, scenario_map)
        self.teams = (o.alloc(16), o.alloc(16))
        o.u32(HOME_TEAM, self.teams[0])
        self.cells = set()

    def parts(self):
        """findObjectFromPart's answers: the movers' (set_mover's), then the other objects'."""
        o = self.o
        self.by_part = {o.r32(x + 0xc): x for x in self.movers}
        for thing in self.things:
            self.by_part.setdefault(o.r32(thing + 0xc), thing)


# ---- the state, both sides
def lists_words(t, mp):
    o = t.o
    out = [o.r32(mp + 0x438)] + mo.words_at(o, mp + 0x43c, 0x400) + [o.r32(mp + 0x143c)]
    out += mo.words_at(o, mp + 0x1440, 0x400) + mo.words_at(o, TALLY, 10) + [o.r32(SCRIPT_MESSAGES)]
    return out


def set_lists(t, mp, pm, w):
    o = t.o
    o.u32(mp + 0x438, w[0])
    o.write(mp + 0x43c, struct.pack('<1024I', *w[1:0x401]))
    o.u32(mp + 0x143c, w[0x401])
    o.write(mp + 0x1440, struct.pack('<1024I', *w[0x402:0x802]))
    o.write(TALLY, struct.pack('<10I', *w[0x802:0x80c]))
    t.p.probe_mp11_lists(pm, (U32 * LIST_WORDS)(*w), None)


def random_lists(t, r):
    nh = r.choice([0, 0, r.randrange(1, 10), r.randrange(100, 300), r.randrange(0x300, 0x401)])
    nw = r.choice([0, 0, r.randrange(1, 10), r.randrange(100, 300), r.randrange(0x300, 0x3f0)])
    return ([nh] + [r.getrandbits(32) for _ in range(0x400)] + [nw] + [r.getrandbits(32) for _ in range(0x400)] +
            [r.randrange(50) for _ in range(10)] + [0])


def pilot_kills(t, i):
    return mo.words_at(t.o, t.pilots[i] + 0xb0, 14)[0::2]


def set_pilot(t, i, home):
    """Mover i's pilot on the home team or not (its kill tallies, 0 at the start, are compared as they grow)."""
    t.o.u32(t.pilots[i] + 0x60, t.teams[0 if home else 1])
    t.p.probe_mp11_pilot(i, int(home), None)


def set_globals(t, r):
    o = t.o
    explosion, damage, rng, per = r.choice([-1, 3, 7]), r.choice([0.0, 12.5, 40.0]), r.choice([1.0, 7.5]), \
        r.choice([1.0, 4.2666669])
    o.u32(MINE_EXPLOSION, explosion & 0xffffffff)
    o.write(MINE_DAMAGE, struct.pack('<f', damage))
    o.write(MINE_RANGE, struct.pack('<f', rng))
    o.write(PER_METER, struct.pack('<f', per))
    o.u32(SCRIPT_MESSAGES, 0)
    t.p.probe_mp11_globals(MAP_H, MAP_W, explosion, damage, rng, per, 0)


def check_state(t, what, mp, pm):
    out = (U32 * LIST_WORDS)()
    t.p.probe_mp11_lists(pm, None, out)
    orig, port = lists_words(t, mp), list(out)
    if orig != port:
        at = next(k for k, (x, y) in enumerate(zip(orig, port)) if x != y)
        same(f'{what} lists at word {at:#x}', orig[at:at + 4], port[at:at + 4])
    for c in sorted(t.cells):
        same(f'{what} map tile {c}', t.o.r32(t.map + 8 * c + 4), t.p.probe_mp11_cell(c))
    kills = (U32 * 7)()
    for i in range(24):
        t.p.probe_mp11_pilot(i, -1, kills)
        same(f'{what} pilot {i} kills', pilot_kills(t, i), list(kills))


def call11(t, op, addr, args, mp, pm, a_=(), data=b'', ecx=True, out_words=0):
    t.ops[('n11', op)] = t.ops.get(('n11', op), 0) + 1
    buf = (U8 * max(len(data), 1))(*data)
    words = (U32 * 16)(*[v & 0xffffffff for v in a_])
    out = (U32 * max(out_words, 1))()
    port = t.p.probe_mp11_call(pm, op, words, buf, out)
    orig = t.o.call(addr, ecx=mp if ecx else 0, stack_args=tuple(v & 0xffffffff for v in args))
    return orig & 0xffffffff, port & 0xffffffff, list(out[:out_words])


# ---- the bodies
def roster_slot(t, mp, index):
    """MPlayer +0x64 + 4 * index: the roster, then the commanders' rows from +0xc4."""
    return t.o.r32(mp + 0x64 + 4 * index)


def hit_word(t, r, mp):
    """A packed hit the handler can take (None: none it could aim at)."""
    o = t.o
    damage = r.randrange(1 << 10)
    kind = r.choice([0, 0, 0, 1, 2])
    if kind == 0:
        slots = [i for i in range(32) if roster_slot(t, mp, i)]
        if not slots:
            return None
        i = r.choice(slots)
        refit = int(r.random() < 0.25)
        return (damage << 2 | i << 12 | r.randrange(8) << 17 | r.randrange(14) << 20 | r.randrange(4) << 24 |
                refit << 26)
    if kind == 1:
        parts = [o.r32(x + 0xc) for x in t.things if 0x1000 <= o.r32(x + 0xc) < 0x1000 + 0xc80 * 256]
        if not parts:
            return None
        n = r.choice(parts) - 0x1000
        item, bv = n % 8, n // 8
        block, vertex = bv // 400, bv % 400
        return 1 | damage << 2 | item << 12 | vertex << 15 | block << 24
    parts = [o.r32(x + 0xc) for x in t.things if 0x802c8 <= o.r32(x + 0xc) < 0x802c8 + 256]
    if not parts:
        return None
    car = r.choice(parts) - 0x802c8
    return 2 | damage << 2 | car << 12 | 0x80 << 20 | r.randrange(4) << 28


def world_word(t, r, mp):
    o = t.o
    kind = r.choice([0, 0, 1, 2, 3, 7, 8, 9, 9, 10])
    if kind == 0:
        row, col = r.randrange(3 * MAP_H), r.randrange(3 * MAP_W)
        t.cells.add(row // 3 * MAP_W + col // 3)
        return 0 | col << 4 | row << 14 | r.randrange(8) << 24 | r.randrange(2) << 27 | r.getrandbits(4) << 28
    if kind == 1:
        part = r.choice([o.r32(x + 0xc) for x in t.things] + [0x1000 + 8 * r.randrange(400)])
        n = part - 0x1000
        if not 0 <= n < 0xc80 * 256:
            return None
        item, bv = n % 8, n // 8
        return 1 | item << 4 | bv % 400 << 7 | bv // 400 << 16 | r.randrange(64) << 24
    if 2 <= kind <= 7:
        row, col = r.randrange(720), r.randrange(720)
        return kind | col << 4 | row << 14 | r.randrange(32) << 24 | r.randrange(8) << 29
    if kind == 8:
        return 8 | r.randrange(256) << 4 | r.randrange(1 << 16) << 12
    if kind == 9:
        index, cls = r.randrange(32), r.randrange(7)
        v = roster_slot(t, mp, index)
        if v and not t.has_pilot.get(v, False):
            return None
        return 9 | cls << 4 | index << 7
    return kind | r.getrandbits(28) << 4


def hit_body(t, r, mp):
    words = [w for w in (hit_word(t, r, mp) for _ in range(r.randrange(0, 30))) if w is not None]
    body = bytearray(9 + 4 * len(words))
    body[0:2] = struct.pack('<H', 0x101e)
    body[2:8] = bytes(r.randrange(256) for _ in range(6))
    body[8] = len(words)
    for k, w in enumerate(words):
        body[9 + 4 * k:13 + 4 * k] = struct.pack('<I', w)
    return bytes(body)


def world_body(t, r, mp):
    words = [w for w in (world_word(t, r, mp) for _ in range(r.randrange(0, 30))) if w is not None]
    body = bytearray(10 + 4 * len(words))
    body[0:2] = struct.pack('<H', 0x101f)
    body[2:8] = bytes(r.randrange(256) for _ in range(6))
    body[8] = len(words)
    body[9] = r.randrange(256)
    for k, w in enumerate(words):
        body[10 + 4 * k:14 + 4 * k] = struct.pack('<I', w)
    return bytes(body)


def adder(t, r, mp, pm, ws):
    o = t.o
    k = r.randrange(5)
    if k == 0:
        code = r.choice([r.randrange(256)] * 4 + [-1, 256])
        param = r.choice([r.randrange(-32000, 32001)] * 4 + [-32001, 32001])
        res = call11(t, 0, ADD_SCRIPT, (code, param), mp, pm, a_=[code, param])
    elif k == 1:
        c, kind, secs = r.randrange(-1, 7), r.randrange(-1, 9), r.randrange(-2, 32)
        where = [bits(r.uniform(-1100, 1100)), bits(r.uniform(-1100, 1100)), bits(r.uniform(0, 30))]
        res = call11(t, 1, ADD_ARTILLERY, (c, kind) + tuple(where) + (secs,), mp, pm, a_=[c, kind] + where + [secs])
    elif k == 2:
        args = (r.randrange(-2, 1100), r.randrange(-2, 1100), r.randrange(-1, 4), r.randrange(-1, 5), r.randrange(-1, 4))
        res = call11(t, 2, ADD_MINE, args, mp, pm, a_=list(args))
    elif k == 3:
        j = r.randrange(5)
        target = t.things[j] if j < 4 else 0
        secs = r.choice([r.randrange(64), r.randrange(-1, 300)])
        res = call11(t, 3, ADD_FIRE, (target, secs), mp, pm, a_=[300 + j if j < 4 else 0, secs])
    else:
        i, cls = r.randrange(24), r.randrange(-1, 9)
        res = call11(t, 4, ADD_KILL, (t.movers[i], cls), mp, pm, a_=[100 + i, cls])
    same(f'{ws} adder {k}', *res[:2])
    t.count(f'adder {k}')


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
        mo.set_mover(t, i, mo.random_mover(t, r, i))
        set_pilot(t, i, r.random() < 0.5)
    for j in range(16):
        mo.set_turret(t, j, mo.random_turret(t, r, j))
    for k in range(4):
        cls, part = r.choice([(0x10, 0x1000 + r.randrange(9000)), (0x15, 0x1000 + r.randrange(9000)),
                              (0x18, 0x1000 + r.randrange(9000)), (0x1b, 0x1000 + r.randrange(9000)),
                              (0x1e, 0x1000 + r.randrange(9000)), (0x1d, 0x802c8 + r.randrange(256))])
        o.u32(t.things[k] + 4, cls)
        o.u32(t.things[k] + 0xc, part)
        p.probe_mp10_thing(k, cls, part)
        t.typed[t.things[k]] = int(r.random() < 0.85)
        p.probe_mp11_thing_type(k, t.typed[t.things[k]])
    t.parts()
    mo.set_roster(t, mp, pm, mo.random_roster(t, r))
    mo.set_commanders(t, r)
    mo.set_globals(t, r)
    set_globals(t, r)
    t.cells = set()
    mo.check_world(t, what + ' set', mp, pm)
    check_state(t, what + ' set', mp, pm)
    for step in range(r.randrange(40, 90)):
        ws = f'{what} step {step}'
        if o.r32(o.r32(a + 0x44) + 4) < 60:
            mid = t.fill_queue(a, m, mid, 100)
        t.set_dp(r.choice([0, 0, 0, 0x88770082]), r.choice([0x4000, 9]))
        t.set_enum_player(None)
        t.set_send_result(r.choice([0, 0, 0x88770096]))
        ids = [x['id'] for x in sp.players_of(t, a)]
        w = mt.avoid_dialog(t, mt.random_world(t, r))
        if r.random() < 0.85 and w[17] == mo.END:
            w[17] = 0
        w[6] = 0 if r.random() < 0.85 else w[6]
        mt.set_world(t, w)
        mo.set_globals(t, r)
        if r.random() < 0.3:
            for _ in range(r.randrange(1, 4)):
                off = r.choice([0x2e8, 0x2e8, 0x3d0, 0x430])
                v = bits(r.choice([0.0, 1.0, 6.5, 29.0, 100.0])) if off == 0x430 else r.randrange(2)
                mt.set_word(t, mp, pm, off, v)
        if r.random() < 0.15:
            mo.set_roster(t, mp, pm, mo.random_roster(t, r))
        if r.random() < 0.1:
            mo.set_commanders(t, r)
        if r.random() < 0.1:
            set_lists(t, mp, pm, random_lists(t, r))
        k = r.randrange(20)
        if k < 6:
            if o.r32(mp + 0x143c) < 0x400:
                adder(t, r, mp, pm, ws)
        elif k == 6:
            buf = o.alloc(0x1000)
            orig, port, words = call11(t, 5, GRAB_WORLD, (buf,), mp, pm, out_words=0x400)
            same(ws + ' grabWorldStateChunks', orig, port)
            same(ws + ' grabWorldStateChunks words', mo.words_at(o, buf, orig), words[:orig])
            t.count('grabWorldStateChunks')
        elif k == 7:
            n = r.choice([0, 1, 5, 0x7d, 0x200])
            buf = o.alloc(4 * max(n, 1))
            before = min(o.r32(mp + 0x438), n)
            orig, port, words = call11(t, 6, GRAB_HITS, (buf, n), mp, pm, a_=[n], out_words=max(n, 1))
            same(ws + ' grabWeaponHitChunks words', mo.words_at(o, buf, before), words[:before])
            t.count('grabWeaponHitChunks')
        elif k == 8:
            same(ws + ' sendWeaponHitUpdate', *call11(t, 7, SEND_HITS, (0,), mp, pm)[:2])
            t.count('sendWeaponHitUpdate')
        elif k == 9:
            same(ws + ' sendWorldStateUpdate', *call11(t, 8, SEND_WORLD, (0,), mp, pm)[:2])
            t.count('sendWorldStateUpdate')
        elif k == 10 and mo.roster_ok(t, mp) and mo.turrets_ok(t, mp):
            call11(t, 11, UPDATE_CLIENTS, (), mp, pm)
            t.count('updateClients')
        elif k <= 17:
            hits = r.random() < 0.5
            body = hit_body(t, r, mp) if hits else world_body(t, r, mp)
            body_at = o.alloc(len(body))
            o.write(body_at, body)
            frm = r.choice(ids)
            if r.random() < 0.7:
                call11(t, 9 if hits else 10, HIT_HANDLER if hits else WORLD_HANDLER, (frm, body_at), mp, pm,
                       a_=[frm], data=body, ecx=False)
                t.count('handler ' + ('hits' if hits else 'world'))
            else:
                mid += 1
                ma, pm_msg = t.message(mid, frm, body, size=max(len(body), 0x200))
                mt.call(t, 28, mt.APP_CB, (ma, 0), mp, pm, msg=(ma, pm_msg), ecx=False)
                t.count('handler message ' + ('0x1e' if hits else '0x1f'))
        mt.check(t, ws, a, m, mp, pm)
        mo.check_world(t, ws, mp, pm)
        check_state(t, ws, mp, pm)
    for c in range(6):
        o.u32(mo.COMMANDERS + 4 * c, 0)
        p.probe_mp10_commander(c, 0, (U32 * 64)())
    mo.set_roster(t, mp, pm, [0] * 172 + [0, 0, 0])
    mt.set_world(t, mt.random_world(t, r))
    mt.call(t, 22, mt.DESTROY, (), mp, pm)
    mt.check(t, what + ' destroy', a, m, mp, pm, manager=False)
    p.probe_mp_delete(pm)
    o.u32(mt.MPLAYER, 0)


def main():
    t = World()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 16
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 278)
    os.chdir(scratch('test_multiplayer_world'))
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    t.p.probe_mp_setup()
    t.p.probe_mp10_setup()
    t.p.probe_mp11_setup()
    sp.sm.read_guids(t)
    for number in range(games):
        game(t, r, number)
    t.p.probe_mp11_unhook()
    t.p.probe_sm_hooks_clear()
    if len(sys.argv) > 3:
        print('calls', sorted(t.ops.items(), key=str), t.results)
    finish(True, f'ok: {ll.checks} checks in {games} games ({len(t.ops)} kinds of call, '
                 f'{sum(v for k, v in t.results.items() if k.startswith("handler"))} handler calls), '
                 'against the original')


if __name__ == '__main__':
    main()
