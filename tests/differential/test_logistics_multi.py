"""Logistics in a network game (logistics\\logmulti.cpp, docs/logistics.md, M2): Logistics::initializeMultiplayer
(0x006f05a0) with SetupSlotsForMultiplayer (0x006f0b10), prepareMultiplayerScenario (0x006fe6a0) and destroyMultiplayer
(0x006f0b60) against the original x86, on test_logistics_scenario.py's world (the force lists, the bridge's profile
writers, the drop zones' positions and offsets, the slots' mechs and vehicles).

    python3 -I tests/differential/test_logistics_multi.py [rounds] [seed]

Each round makes the world and a session of two to six players on either side (their ids, numbers and teams, the local
one, the server or not, MPlayer's groups and commander), the three name files (netmechs, netwars, netvhcls) and a network
mission file (its [Campaign] block and the two artillery blocks, a key taken out now and then), then calls on both sides:
initializeMultiplayer (twice: the second does nothing), SetupSlotsForMultiplayer with a few players and places, the drop
slots given units of the force lists (the other players', with their commanders, player-part flags and pilots, and the
local force's slots, a conflict now and then), prepareMultiplayerScenario, and destroyMultiplayer. After each: the
Assert reports, every file under the two sides' folders (the scenario file and the parts' profiles), the Logistics fields
the functions set (the lists and their owners, the drop slots, the slots' flags, the name lists' lines, the purchase
file), MPlayer's checked-in flags, its mission flag and chat callback, the units' commanders, and the logistics heap.

Stood in for on both sides: MultiPlayer::playersOnHomeTeam, playersOnEnemyTeam and numPlayers, SessionManager::
GetPlayers and FIDPPlayer::IsInGroup (stubs on the original; the port's real ones on a session of the same players), and
the session screen (SessionScreen::fillDPIDArray 0x0070fac0, its techbase bytes +0x504 and +0x505: M3). The original's
CRT stream locks are stubbed (one thread), and a color 7 in its scenario file (globalLogPtr's address) is read as the
port's 0 (docs/fixes.md). Not here, since the original then crashes: the local player not among the teammates and an
empty team (tests/test_logmulti_bounds.cpp).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_bridge as tb  # noqa: E402
import test_logistics_scenario as ts  # noqa: E402
from original import child, finish  # noqa: E402
from test_widgets import Fail  # noqa: E402

I32, U32, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_char_p
INIT, SLOTS, DESTROY, PREPARE = 0x006f05a0, 0x006f0b10, 0x006f0b60, 0x006fe6a0
HOME, ENEMY, NUM_PLAYERS, GET_PLAYERS, IS_IN_GROUP, FILL_DPID = 0x006086c0, 0x00608700, 0x006057d0, 0x00751850, 0x0074bbf0, 0x0070fac0
MPLAYER, PROFILE_PATH, LOG_CHAT, APP_CHAT = 0x007a9e2c, 0x007aae88, 0x006fe650, 0x00601df0
GET_FILE_TYPE = 0x0077a164
CRITICAL_SECTIONS = (0x0077a088, 0x0077a08c, 0x0077a0b0, 0x0077a0b4)
SIGS = {
    'probe_lm_net': ([ctypes.POINTER(U32), ctypes.POINTER(I32), ctypes.POINTER(I32), I32, I32, ctypes.POINTER(U32)], None),
    'probe_lm_dpid': ([I32, ctypes.POINTER(U32), I32], None), 'probe_lm_tech': ([I32, I32, S], None),
    'probe_lm_fresh': ([I32], None), 'probe_lm_slot': ([I32] * 7, None), 'probe_lm_unit': ([I32] * 7, None),
    'probe_lm_mpwarriors': ([I32], None), 'probe_lm_places': ([ctypes.POINTER(I32), ctypes.POINTER(I32)], None),
    'probe_lm_call': ([I32, S, S, I32, I32], I32), 'probe_lm_dump': ([ctypes.POINTER(I32), S, I32], I32),
    'probe_lm_commander': ([I32, I32, I32], I32),
}


def f32bits(x):
    return struct.unpack('<i', struct.pack('<f', x))[0]


class Multi(ts.Scenario):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.net = None
        del o.stubs[PREPARE]  # (Scenario's stand-in: here the original's runs)
        for slot in CRITICAL_SECTIONS:  # (the CRT's stream locks: one thread)
            o.stub_import(slot, lambda o_: 0, 4)
        o.stub_import(GET_FILE_TYPE, lambda o_: 1, 4)  # (FILE_TYPE_DISK)
        o.stub_function(HOME, lambda o_: self.team_list(self.net['team']), 0)
        o.stub_function(ENEMY, lambda o_: self.team_list(self.net['enemy']), 0)
        o.stub_function(NUM_PLAYERS, lambda o_: self.net['lan'], 0)
        o.stub_function(GET_PLAYERS, lambda o_: self.net['list'], 4)
        o.stub_function(IS_IN_GROUP, lambda o_: int(self.net['group_of'][o_.ecx] == o_.arg(0)), 4)

        def fill(o_):
            ids = self.net['dpid'][o_.arg(2)]
            for k, v in enumerate(ids[:6]):
                o_.u32(o_.arg(0) + 4 * k, v)
            o_.u32(o_.arg(1), len(ids))
            return 0
        o.stub_function(FILL_DPID, fill, 12)
        self.seen.update(inits=0, prepares=0, destroys=0, players=0, units=0, conflicts=0, taken=0, lonely=0, pointers=0, slots=0, lines=0)

    # --- the session ---
    def team_list(self, group):
        o = self.o
        lst = o.alloc(16)
        o.write(lst, bytes(16))
        o.u32(lst + 8, sum(1 for g in self.net['groups'] if g == group))
        return lst

    def make_net(self, r):
        o, p, lg = self.o, self.probe, self.logistics
        n = r.randrange(2, 7)
        ids = r.sample(range(0x10, 0x7fffffff), n)
        numbers = [r.randrange(0, 6) for _ in range(n)]
        clan = [r.choice((0, 1)) for _ in range(n)]
        if len(set(clan)) == 1:  # (an empty team divides by zero: test_logmulti_bounds)
            clan[r.randrange(n)] ^= 1
        local = r.randrange(n)
        if r.random() < 0.2:  # (one against five: the other team's colors past multiPlayerColors' six)
            n = 6
            ids = r.sample(range(0x10, 0x7fffffff), n)
            numbers = [r.randrange(0, 6) for _ in range(n)]
            local = r.randrange(n)
            side = r.choice((0, 1))
            clan = [side if i == local else 1 - side for i in range(n)]
            self.seen['lonely'] += 1
        is_group, clan_group = r.randrange(1, 1000), r.randrange(1000, 2000)
        mine = clan_group if clan[local] else is_group
        other = is_group if clan[local] else clan_group
        server = r.choice((0, 1))
        commander = r.randrange(0, 6)
        local_team = clan[local] if r.random() < 0.8 else 1 - clan[local]
        lan = n if r.random() < 0.85 else r.randrange(1, 7)
        words = [is_group, clan_group, mine, other, server, commander, local_team, lan]
        p.probe_lm_net((U32 * n)(*ids), (I32 * n)(*numbers), (I32 * n)(*clan), n, local, (U32 * 8)(*words))
        mp = o.alloc(0x500)
        o.write(mp, bytes(0x500))
        sm = o.alloc(0x200)
        o.write(sm, bytes(0x200))
        players = []
        for i in range(n):
            a = o.alloc(0x600)
            o.write(a, bytes(0x600))
            o.u32(a + 0x184, ids[i])
            o.u32(a + 0x5d8, numbers[i])
            players.append(a)
        o.u32(sm + 0xc8, players[local])
        links = [o.alloc(16) for _ in range(n)]
        for i, a in enumerate(links):
            o.u32(a, 0)
            o.u32(a + 4, links[i + 1] if i + 1 < n else 0)
            o.u32(a + 8, players[i])
        lst = o.alloc(16)
        o.u32(lst, links[-1])
        o.u32(lst + 4, links[0])
        o.u32(lst + 8, n)
        o.u32(lst + 0xc, links[0])
        for off, v in ((4, sm), (0x10, is_group), (0x14, clan_group), (0x18, mine), (0x1c, other), (0x2e8, server),
                       (0x2f4, commander), (0x2f8, local_team)):
            o.u32(mp + off, v)
        for k in range(6):
            o.u32(mp + 0x3b4 + 4 * k, 1)
        o.u32(MPLAYER, mp)
        groups = [clan_group if c else is_group for c in clan]
        teammates = [ids[i] for i in range(n) if groups[i] == mine]
        enemies = [ids[i] for i in range(n) if groups[i] == other]
        r.shuffle(teammates)
        r.shuffle(enemies)
        dpid = {1: teammates, 0: enemies}
        for team in (0, 1):
            p.probe_lm_dpid(team, (U32 * 8)(*dpid[team]), len(dpid[team]))
        tech = [r.choice((0, 1, 1, 2)), r.choice((0, 1, 1, 2))]
        ss = o.alloc(0x600)
        o.write(ss, bytes(0x600))
        o.write(ss + 0x504, bytes(tech))
        o.u32(lg + 0x4b8, ss)
        p.probe_lm_tech(tech[0], tech[1], b'port/prof/')
        o.write(PROFILE_PATH, b'orig/prof/\0')
        self.net = {'team': mine, 'enemy': other, 'groups': groups, 'lan': lan, 'list': lst, 'dpid': dpid, 'mp': mp,
                    'group_of': {players[i]: groups[i] for i in range(n)}, 'n': n, 'commander': commander}
        self.seen['players'] += n

    def name_files(self, r):
        for side in ('orig', 'port'):
            (self.dir / side / 'prof').mkdir(parents=True, exist_ok=True)
        for name in ('netmechs', 'netwars', 'netvhcls'):
            lines = [''.join(r.choice('abcxyz019_') for _ in range(r.randrange(0, 46))) for _ in range(r.randrange(0, 9))]
            end = r.choice(('\r\n', '\r\n', ''))
            data = ('\r\n'.join(lines) + end).encode() if lines else b''
            for side in ('orig', 'port'):
                (self.dir / side / 'prof' / f'{name}.rsp').write_bytes(data)
            self.seen['lines'] += len(lines)

    def mission_file(self, r):
        keys = {'Campaign': [('st', 'MapFile', 'map' + str(r.randrange(100))), ('l', 'MaxTonnage', r.choice((0, 100, 455, 1000))),
                             ('l', 'NumDropZones', r.randrange(0, 7)), ('st', 'ISBriefingFile', 'isb'), ('st', 'ClanBriefingFile', 'clb')]}
        for side in ('ISArtillery', 'ClanArtillery'):
            keys[side] = [('l', k, r.choice((0, 1, 5, 12, 31))) for k in ('NumLargeStrikes', 'NumSmallStrikes', 'NumSensorStrikes', 'NumCameraStrikes')]
        taken = None
        if r.random() < 0.15:
            block = r.choice(list(keys))
            taken = (block, r.randrange(len(keys[block])))
            del keys[block][taken[1]]
            self.seen['taken'] += 1
        lines = ['FITini', '[Header]', 'l Version = 3', '[Other]', 'st X = "y"']
        if r.random() < 0.5:
            lines += ['[Parts]', 'ul NumParts = 0']
        for block in ('Campaign', 'ISArtillery', 'ClanArtillery'):
            lines.append(f'[{block}]')
            for kind, key, value in keys[block]:
                lines.append(f'{kind} {key} = "{value}"' if kind == 'st' else f'{kind} {key} = {value}')
        lines.append('FITend')
        data = ('\r\n'.join(lines) + '\r\n').encode()
        for side in ('orig', 'port'):
            (self.dir / side / 'mission' / 'mpscen.fit').write_bytes(data)
        self.taken = taken

    # --- the state ---
    def orig_dump(self):
        o, lg = self.o, self.logistics
        v = [ts.tb.s32(o.r32(lg + 0x18f4)), int(o.r32(lg + 0x18f8) != 0), int(o.r32(lg + 0x1904) != 0), int(o.r32(lg + 0x204) != 0)]
        for i in range(12):
            a = o.r32(lg + 0x1d4 + 4 * i)
            v += [int(a != 0), o.r32(a + 8) if a else 0, ts.tb.s32(o.r32(a + 4)) if a else 0]
        for team in (0x420, 0x450):
            for i in range(12):
                a = o.r32(lg + team + 4 * i)
                v += [int(a != 0), ts.tb.s32(o.r32(a)) if a else 0, ts.tb.s32(o.r32(a + 4)) if a else 0, int(a != 0 and o.r32(a + 8) != 0)]
        v += [ts.tb.s32(o.r32(lg + 0x240 + 4 * i)) for i in range(12)]
        names = ''
        for base in (0x18c4, 0x18d4, 0x18e4):
            v.append(ts.tb.s32(o.r32(lg + base + 8)))
            link = o.r32(lg + base + 0xc)
            while link:
                names += self.ctext(o.r32(link + 8)) + '|'
                link = o.r32(link + 4)
            names += '#'
        names += self.ctext(lg + 0x10)
        mp = self.net['mp']
        v += [ts.tb.s32(o.r32(mp + 0x3b4 + 4 * k)) for k in range(6)]
        v.append(ts.tb.s32(o.r32(mp + 0x3cc)))
        cb = o.r32(mp + 0x408)
        v.append(1 if cb == LOG_CHAT else 2 if cb == APP_CHAT else 0 if cb == 0 else 3)
        return v, names

    def compare_state(self, what):
        out = (I32 * 400)()
        text = ctypes.create_string_buffer(4096)
        n = self.probe.probe_lm_dump(out, text, 4096)
        got = (list(out[:n]), text.value.decode('latin-1'))
        want = self.orig_dump()
        if got != want:
            names = ('ready', 'buffer', 'mission', 'warriors')
            for k, (a, b) in enumerate(zip(want[0], got[0])):
                if a != b:
                    self.fail(f'{what}: word {k} ({names[k] if k < 4 else ""}): original {a}, port {b}')
            self.fail(f'{what}: the names: original {want[1]!r}, port {got[1]!r}')
        self.compare_stop(what)
        self.compare_heap(self.lheap, 'logisticsHeap', what)

    # --- the slots ---
    def fill_slots(self, r):
        o, p, lg = self.o, self.probe, self.logistics
        mh, vh, wh = self.mech_handles, self.vehicle_handles, self.warrior_handles
        lists = {1: [(h, ts.tb.s32(o.r32(self.lists[1][h] + 4))) for h in vh], 2: [(h, ts.tb.s32(o.r32(self.mlists[h] + 4))) for h in mh]}
        warriors = ts.tb.s32(o.r32(self.lists[0][wh[0]] + 4))
        o.u32(lg + 0x204, self.lists[0][wh[0]])
        p.probe_lm_mpwarriors(self.handles[0][wh[0]])
        deployed = [ts.tb.s32(o.r32(lg + 0x2a0 + 4 * k)) for k in range(24)]
        for kind, hs in lists.items():
            for h, count in hs:
                for i in range(count):
                    commander, part = r.randrange(0, 6), r.choice((0, 0, 1, 5))
                    w = r.randrange(-1, warriors + 1) if kind == 2 else -1
                    if kind == 1:
                        a = self.node_at(1, h, i)
                        handle = self.handles[1][h]
                    else:
                        a = self.mech_at(h, i)
                        handle = self.phandles[h]
                        node = self.node_at(0, wh[0], w) if 0 <= w < warriors else (r.choice((0, 0x1234)) if w >= 0 else 0)
                        if node == 0x1234:
                            node = self.node_at(0, wh[1], 0)  # (a pilot of no list: index -1)
                            w = -2
                        o.u32(a + 0x250, node)
                    o.u32(a + 0x88, commander)
                    o.u32(a + 0x84, part)
                    if w == -2:
                        p.probe_lm_unit(kind, handle, i, commander, part, self.handles[0][wh[1]], 0)
                    else:
                        p.probe_lm_unit(kind, handle, i, commander, part, self.handles[0][wh[0]] if w >= 0 else -1, w)
        for team, base in ((0, 0x420), (1, 0x450)):
            for i in range(12):
                slot = o.r32(lg + base + 4 * i)
                if slot == 0:
                    continue
                zone, place = ts.tb.s32(o.r32(slot)), ts.tb.s32(o.r32(slot + 4))
                if r.random() < 0.1:
                    zone, place = r.randrange(0, 3), r.randrange(0, 4)
                kind = r.choice((0, 0, 1, 2))
                local = team == 0 and (deployed[2 * i] >= 0 or deployed[2 * i + 1] >= 0)
                if local and r.random() < 0.9:
                    kind = 0
                elif local:
                    self.seen['conflicts'] += 1
                handle, index, unit = 0, 0, 0
                if kind and lists[kind]:
                    h, count = r.choice(lists[kind])
                    if count:
                        index = r.randrange(count)
                        unit = self.node_at(1, h, index) if kind == 1 else self.mech_at(h, index)
                        handle = self.handles[1][h] if kind == 1 else self.phandles[h]
                        self.seen['units'] += 1
                if not unit:
                    kind = 0
                o.u32(slot, zone)
                o.u32(slot + 4, place)
                o.u32(slot + 8, unit)
                p.probe_lm_slot(team, i, zone, place, kind, handle, index)
        positions = [f32bits(r.choice((0.0, 12.5, -3.25, 1e-7, 3e7, r.uniform(-900, 900)))) for _ in range(12)]
        offsets = [f32bits(r.choice((0.0, 1.5, -7.25, r.uniform(-300, 300)))) for _ in range(72)]
        for i, v in enumerate(positions):
            o.u32(lg + 0x270 + 4 * i, v & 0xffffffff)
        for i, v in enumerate(offsets):
            o.u32(lg + 0x300 + 4 * i, v & 0xffffffff)
        p.probe_lm_places((I32 * 12)(*positions), (I32 * 72)(*offsets))

    def compare_commanders(self, what):
        o = self.o
        for h in self.vehicle_handles:
            for i in range(ts.tb.s32(o.r32(self.lists[1][h] + 4))):
                a, b = ts.tb.s32(o.r32(self.node_at(1, h, i) + 0x88)), self.probe.probe_lm_commander(1, self.handles[1][h], i)
                if a != b:
                    self.fail(f'{what}: vehicle {h}/{i}: commander {a} / {b}')
        for h in self.mech_handles:
            for i in range(ts.tb.s32(o.r32(self.mlists[h] + 4))):
                a, b = ts.tb.s32(o.r32(self.mech_at(h, i) + 0x88)), self.probe.probe_lm_commander(2, self.phandles[h], i)
                if a != b:
                    self.fail(f'{what}: mech {h}/{i}: commander {a} / {b}')

    # --- a round ---
    def call_both(self, op, what, args=(), port=(None, None, 0, 0)):
        o, p, lg = self.o, self.probe, self.logistics
        self.reports = []
        p.probe_ar_fatals(ctypes.create_string_buffer(512))
        address = {0: INIT, 1: DESTROY, 2: PREPARE, 3: SLOTS}[op]
        try:
            want = o.call(address, ecx=lg, stack_args=args, count=400_000_000)
        except Exception as e:  # noqa: BLE001
            from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP
            esp = o.uc.reg_read(UC_X86_REG_ESP)
            near = [hex(w) for w in (o.r32(esp + 4 * k) for k in range(60)) if 0x600000 <= w < 0x780000]
            raise Fail(f'{what}: the original faulted at {o.uc.reg_read(UC_X86_REG_EIP):#x} ({e}), stack {near[:12]}; taken out: {self.taken}')
        got = p.probe_lm_call(op, *port)
        if op == 2:
            for f in tb.tm.KeepFiles.last.handles.values():
                f.flush()
            # (color 7 reads globalLogPtr past multiPlayerColors: the port's 0, FIX (A))
            bridge_file = self.dir / 'orig' / 'temp' / 'mpbridge.fit'
            out = bridge_file.read_bytes()
            pointer = f'l PaintScheme           = {ts.tb.s32(o.r32(0x00808634))}\r\n'.encode()
            self.seen['pointers'] += out.count(pointer)
            bridge_file.write_bytes(out.replace(pointer, b'l PaintScheme           = 0\r\n'))
        if op == 2 and ts.tb.s32(want & 0xffffffff) != got:
            self.fail(f'{what}: returned {want} / {got}')
        self.compare_state(what)

    def run_round(self, r, rnd):
        o, p, lg = self.o, self.probe, self.logistics
        self.prepare_world(r, rnd, False)
        what = f'round {rnd}'
        self.make_net(r)
        self.name_files(r)
        self.mission_file(r)
        for off in list(range(0x1d4, 0x208, 4)) + list(range(0x420, 0x480, 4)) + list(range(0x18c4, 0x18f4, 4)) + [0x18f4, 0x18f8, 0x1904]:
            o.u32(lg + off, 0)
        p.probe_lm_fresh(0)
        self.call_both(0, f'{what}: initializeMultiplayer')
        self.call_both(0, f'{what}: initializeMultiplayer again')
        self.seen['inits'] += 1
        for _ in range(r.randrange(0, 3)):
            players = r.randrange(1, 7)
            local = r.randrange(0, players)
            self.call_both(3, f'{what}: SetupSlotsForMultiplayer({local}, {players})', (local, players), (None, None, local, players))
            self.seen['slots'] += 1
        self.fill_slots(r)
        name, bridge = self.cstr('mpscen'), self.cstr('mpbridge')
        self.call_both(2, f'{what}: prepareMultiplayerScenario', (name, bridge), (b'mpscen', b'mpbridge', 0, 0))
        self.compare_commanders(f'{what}: prepareMultiplayerScenario')
        out = (self.dir / 'orig' / 'temp' / 'mpbridge.fit').read_bytes()
        if b'FITend\r\n\r\n' not in out or b'[Parts]\r\n' not in out:
            self.fail(f'{what}: the original wrote no whole scenario ({len(out)} bytes)')
        self.compare_files(f'{what}: prepareMultiplayerScenario')
        self.seen['prepares'] += 1
        o.u32(lg + 0x204, 0)  # (the warrior list given is the world's own: kept from destroyMultiplayer)
        p.probe_lm_mpwarriors(-1)
        self.call_both(1, f'{what}: destroyMultiplayer')
        self.call_both(1, f'{what}: destroyMultiplayer again')
        self.seen['destroys'] += 1
        self.end_round(what)


def run_chunk(rounds, seed):
    r = random.Random(seed)
    t = Multi()
    try:
        for rnd in range(rounds):
            t.run_round(r, rnd)
    except Fail as e:
        print('FOLDER', t.dir)
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: {s["inits"]} rounds, {s["players"]} players, {s["slots"]} slot set-ups, {s["units"]} units, '
                 f'{s["conflicts"]} conflicts, {s["lonely"]} one-against-five, {s["pointers"]} past the colors, {s["taken"]} taken out, {s["lines"]} name lines, {s["reports"]} reports, {s["files"]} files')


def main():
    if len(sys.argv) > 3 and sys.argv[1] == 'chunk':
        return run_chunk(int(sys.argv[2]), int(sys.argv[3]))
    import re
    import subprocess
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 284
    total, done_rounds, k = {}, 0, 0
    while done_rounds < rounds:
        n = min(10, rounds - done_rounds)
        cmd, env = child(__file__, ['chunk', str(n), str(seed + k)])
        done = subprocess.run(cmd, capture_output=True, text=True, env=env)
        line = next((ln for ln in reversed(done.stdout.splitlines()) if ln.startswith(('OK', 'FAIL'))), '')
        if done.returncode != 0 or not line.startswith('OK'):
            finish(False, f'chunk {k} (seed {seed + k}): {line or done.stderr.strip()[-600:]}')
        for count, name in re.findall(r'(\d+) ([a-z -]+?)(?:,|$)', line[4:]):
            total[name] = total.get(name, 0) + int(count)
        done_rounds += n
        k += 1
    finish(True, f'OK: Logistics\' network set-up against the original ({", ".join(f"{v} {kk}" for kk, v in total.items())})')


if __name__ == '__main__':
    main()
