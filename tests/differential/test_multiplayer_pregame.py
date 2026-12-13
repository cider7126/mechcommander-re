"""The pre-game messages (MC1-276, N9), against the original x86.

    .venv/bin/python tests/differential/test_multiplayer_pregame.py [games] [seed]

Each game makes a SessionManager and a MultiPlayer on both sides (test_multiplayer.py's harness, its players made by
enumeration), runs the three inits, then makes random calls: the senders (sendChat, sendPlayerSetup,
sendPlayerCheckInReceipt, sendStartPlanning, sendReadyForBattle, sendPrepareScenario, sendStartScenario,
sendEndScenario, sendFileInquiry, updateServer, and sendPlayerCheckIn, which reaches the check-in handler), every
handler on a random body, handleAppChat and TestMsgCallback on a message, getCheckSum on files of 0 to 8 bytes, and the
application callback on the pre-game kinds. After each: the DirectPlay calls with the messages' bytes, the stand-ins'
calls in order, the manager, MultiPlayer's words, the pilots' flags, the asserts.

Stood in for on both sides, logged: MPPlayerLights::setPlayerStatus and Logistics::initializeMultiplayer (ported in
MC1-284 and MC1-285, tested in test_logistics_multi.py and tests/test_logmulti_bounds.cpp),
SessionScreen's assignPlayer, setTeam1RP, setTeam2RP, its vtable slot 0x40, setTeamTechBase, fileReport and loadMission
(M3), Logistics::handlePrepareScenarioMessage, and through the port's seams aSystem::RemoveTimer,
SoundSystem::playBettySample, Logistics::setUpSessionScreen, loadCampaign and setUpBriefingScreen; the ABL debugger's
print. In the original, File and the CRT's malloc and free (the port reads real files). Left out, guarded in the port
(docs/fixes.md, tests/test_multiplayer_bounds.cpp): a check-in number outside 0 to 5, a chat from no player, no
Logistics, no scenario, a roster mover with no pilot or past 24, a file shorter than four bytes is compared (the
original's malloc'd bytes past it are 0 here). sendFile (never called: one BroadcastFile, N7's) and
SendAndReceiveTestMessages (an endless loop) are not called.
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

U8, U32, I32, P, S, F = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_float
PU8, PU32 = ctypes.POINTER(U8), ctypes.POINTER(U32)
same = ll.same
END = 0xffffffff

# N9's
SEND_CHAT, SEND_SETUP, SEND_RECEIPT, SEND_PLANNING, SEND_READY = 0x606690, 0x6068b0, 0x6069c0, 0x606a70, 0x606b60
SEND_PREPARE, SEND_START, SEND_END, SEND_INQUIRY, UPDATE_SERVER = 0x606c50, 0x606f70, 0x607150, 0x608450, 0x608610
SEND_CHECK_IN, APP_CHAT, CHECK_SUM, TEST_MSG = 0x6067d0, 0x601df0, 0x603fb0, 0x6105d0
HANDLERS = (0x601ea0, 0x601f90, 0x6020f0, 0x602190, 0x6021b0, 0x602260, 0x6022b0, 0x602330, 0x602380, 0x6023b0,
            0x602590, 0x603f80, 0x604070, 0x604160, 0x6041c0, 0x604200)  # probe_mp9_call's 20 on
CHECK_IN, SETUP, RECEIPT, PLANNING, READY, JOIN_TEAM, RP, TECHBASE, SWITCH, START_SCENARIO, END_SCENARIO, UPDATE, \
    INQUIRY, REPORT, LOAD, START = HANDLERS
KINDS = dict(zip(HANDLERS, (0xf, 0x10, 0x11, 0x13, 0x24, 0x29, 0x2b, 0x2c, 0x2a, 0x14, 0x15, 0x22, 0x25, 0x26, 0x27,
                            0x28)))
# stood in for
LIGHTS_STATUS, ASSIGN, TEAM1_RP, TEAM2_RP, TECH_BASE, FILE_REPORT, LOAD_MISSION = (0x700330, 0x70e6b0, 0x70ec40,
                                                                                   0x70ec80, 0x70fec0, 0x70f040,
                                                                                   0x70f290)
INIT_MP, SESSION_SCREEN, LOAD_CAMPAIGN, BRIEFING_SCREEN = 0x6f05a0, 0x6f4390, 0x6f4de0, 0x6f3dc0
REMOVE_TIMER, BETTY, PRINT = 0x6155f0, 0x73a5d0, 0x61f9f0
FILE_CTOR, FILE_DTOR, FILE_OPEN, FILE_LENGTH, FILE_READ, FILE_CLOSE = (0x645400, 0x645450, 0x645480, 0x646860,
                                                                       0x646010, 0x6459e0)
MALLOC, FREE = 0x75f870, 0x75f8e4
# globals
DEBUGGER, APPLICATION, SOUND_SYSTEM, SCENARIO_TIME, NEXT_UPDATE = 0x7bbdd8, 0x7aae80, 0x809454, 0x7f09c4, 0x7a9e5c
FILES = {b'f0.dat': b'', b'f2.dat': b'\x12\x34', b'f8.dat': bytes(range(0x41, 0x49)), b'f4.dat': b'\xff\xfe\xfd\xfc'}

SIGNATURES = {
    'probe_mp9_setup': ([], None), 'probe_mp9_world': ([I32, I32, F, F], None), 'probe_mp9_next_update': ([], F),
    'probe_mp9_mover': ([P, I32, I32], I32), 'probe_mp9_fill': ([P, PU8, U32], None), 'probe_mp9_call': ([P, I32, U32, U32, S, P, PU8, PU32], I32),
}


def char(v):
    """A char argument: the original pushes the register its byte was read into."""
    return ctypes.c_int8(v & 0xff).value & 0xffffffff


class Pregame(mt.Net):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        for at in mt.HANDLERS + (mt.APP_CHAT, mt.SEND_CHAT, mt.SEND_SETUP, mt.SEND_START):
            if at in HANDLERS or at in (APP_CHAT, SEND_CHAT, SEND_SETUP, SEND_START):
                o.stub_when[at] = lambda o_: False  # N9's own code runs
        self.lights, self.app, self.sound, self.debugger = o.alloc(0x10), o.alloc(0x10), o.alloc(0x10), o.alloc(0x40)
        screen = {s: i for i, s in enumerate(self.screens) if s}
        idx = (lambda a: screen.get(a, 9 if a else 0))
        self.idx = idx
        log = self.logged0
        o.stub_function(LIGHTS_STATUS, lambda o_: log([LIGHTS_STATUS, 1 if o_.ecx == self.lights else 2, o_.arg(0),
                                                      o_.arg(1)]), 8)
        o.stub_function(ASSIGN, lambda o_: log([ASSIGN, idx(o_.ecx), o_.arg(0), char(o_.arg(1)), char(o_.arg(2)),
                                                o_.arg(3)]), 16)
        for at in (TEAM1_RP, TEAM2_RP):
            o.stub_function(at, (lambda k: lambda o_: log([k, idx(o_.ecx), o_.arg(0)]))(at), 4)
        o.stub_function(TECH_BASE, lambda o_: log([TECH_BASE, idx(o_.ecx), char(o_.arg(0)), char(o_.arg(1))]), 8)
        o.stub_function(FILE_REPORT, lambda o_: log([FILE_REPORT, idx(o_.ecx), o_.arg(0), o_.arg(1)]), 8)
        o.stub_function(LOAD_MISSION, lambda o_: log([LOAD_MISSION, idx(o_.ecx)] + self.text_at(o_.arg(0))), 4)
        o.stub_function(INIT_MP, lambda o_: log([INIT_MP, int(o_.ecx == self.logistics)]), 0)
        o.stub_function(SESSION_SCREEN, lambda o_: log([SESSION_SCREEN, int(o_.ecx == self.logistics)]), 0)
        o.stub_function(LOAD_CAMPAIGN, lambda o_: log([LOAD_CAMPAIGN, int(o_.ecx == self.logistics)] +
                                                      self.text_at(o_.arg(0)) + self.text_at(o_.arg(1)) +
                                                      [o_.arg(2), o_.arg(3)]), 16)
        o.stub_function(BRIEFING_SCREEN, lambda o_: log([BRIEFING_SCREEN, int(o_.ecx == self.logistics), o_.arg(0)]), 4)
        o.stub_function(REMOVE_TIMER, lambda o_: log([REMOVE_TIMER, int(o_.ecx == self.app), idx(o_.arg(0)),
                                                     o_.arg(1) & 0xffff]), 8)
        o.stub_function(BETTY, lambda o_: log([BETTY, int(o_.ecx == self.sound), o_.arg(0)]), 4)
        o.stub_function(PRINT, lambda o_: log([PRINT] + self.text_at(o_.arg(0))), 4)
        for s in self.screens[1:]:  # the session screen's vtable slot 0x40
            at = o.code(b'\xc3')
            o.stub_function(at, (lambda k: lambda o_: log([0x40, k]))(idx(s)), 0)
            o.u32(o.r32(s) + 0x40, at)
        o.u32(APPLICATION, self.app)
        o.u32(SOUND_SYSTEM, self.sound)
        # File and the CRT's heap
        self.files = {}
        o.stub_function(FILE_CTOR, lambda o_: o_.ecx, 0)
        o.stub_function(FILE_DTOR, lambda o_: 0, 0)
        o.stub_function(FILE_OPEN, self.file_open, 12)
        o.stub_function(FILE_LENGTH, lambda o_: len(self.files[o_.ecx]), 0)
        o.stub_function(FILE_READ, self.file_read, 8)
        o.stub_function(FILE_CLOSE, lambda o_: self.files.pop(o_.ecx, None) and 0, 0)
        o.stub_function(MALLOC, lambda o_: o.alloc(max(o_.arg(0), 1)))
        o.stub_function(FREE, lambda o_: 0)
        # the roster's movers: vtable slot 0x110 their pilot
        self.movers, self.pilots = [], []
        for i in range(24):
            mover, table, pilot = o.alloc(0x10), o.alloc(0x200), o.alloc(0x40)
            o.u32(mover, table)
            at = o.code(b'\xc3')
            o.stub_function(at, (lambda k: lambda o_: k)(pilot), 0)
            o.u32(table + 0x110, at)
            self.movers.append(mover)
            self.pilots.append(pilot)

    def file_open(self, o):
        name = self.text(o.arg(0)).encode('latin1')
        if name not in FILES:
            return 0xbadf11e
        self.files[o.ecx] = FILES[name]
        return 0

    def file_read(self, o):
        data = self.files[o.ecx][:o.arg(1)]
        o.write(o.arg(0), data)
        return len(data)


def call9(t, op, addr, args, mp, pm, a_=0, b=0, text=None, msg=None, data=b'', ids=(), ecx=True):
    t.ops[('n9', op)] = t.ops.get(('n9', op), 0) + 1
    buf = (U8 * max(len(data), 1))(*data)
    words = (U32 * 8)(*[i & 0xffffffff for i in ids])
    port = t.p.probe_mp9_call(pm, op, a_ & 0xffffffff, b & 0xffffffff, text, msg, buf, words)
    orig = t.o.call(addr, ecx=mp if ecx else 0, stack_args=tuple(args))
    return orig & 0xffffffff, port & 0xffffffff


def set_roster(t, r, mp, pm):
    o = t.o
    n = r.randrange(0, 25)
    mt.set_word(t, mp, pm, 0x2c, n)
    for i in range(24):
        if i < n:
            flag = r.randrange(2)
            o.u32(mp + 0x64 + 4 * i, t.movers[i])
            o.u32(t.pilots[i] + 0x38, flag)
            t.p.probe_mp9_mover(pm, i, flag)
        else:
            o.u32(mp + 0x64 + 4 * i, 0)
            t.p.probe_mp9_mover(pm, i, -1)


def check_pilots(t, what, mp, pm):
    o = t.o
    n = ctypes.c_int32(o.r32(mp + 0x2c)).value
    orig = [o.r32(t.pilots[i] + 0x38) for i in range(max(0, min(n, 24)))]
    port = [t.p.probe_mp9_mover(pm, i, -2) for i in range(max(0, min(n, 24)))]
    same(what + ' pilots\' flags (+0x38)', orig, port)


def set_extra(t, r):
    """The lights at Logistics +0x04, the ABL debugger, the scenario time and the next player update."""
    o = t.o
    lights, debug = r.randrange(2), r.randrange(2)
    time, nxt = r.choice([0.0, 1.5, 7.0]), r.choice([0.0, 1.0, 7.0])
    o.u32(t.logistics + 4, t.lights if lights else 0)
    o.u32(DEBUGGER, t.debugger if debug else 0)
    o.write(SCENARIO_TIME, struct.pack('<f', time))
    o.write(NEXT_UPDATE, struct.pack('<f', nxt))
    t.p.probe_mp9_world(lights, debug, time, nxt)


def body_for(r, kind, ids, players):
    """A message body for handler `kind`: its fields in range where the original would write past its own."""
    body = bytearray(bytes(r.randrange(256) for _ in range(0x60)))
    body[0:8] = struct.pack('<HHHH', KINDS[kind] | 0x1000, 0, 0, 0)
    pick = r.choice(ids + [0])
    if kind in (CHECK_IN, READY):
        body[8] = r.randrange(6)
    elif kind == RECEIPT:
        body[8:12] = struct.pack('<i', r.randrange(6))
    elif kind in (SETUP, JOIN_TEAM, RP, TECHBASE, SWITCH, END_SCENARIO, REPORT):
        body[8:12] = struct.pack('<I', r.choice([pick, 0, 1, 2]))
        body[0xc:0x10] = struct.pack('<I', r.choice([1, 2, 0, 0x101, pick]))
    elif kind in (INQUIRY,):
        name = r.choice(list(FILES) + [b'nope.dat'])
        body[8:8 + len(name) + 1] = name + b'\0'
    elif kind in (LOAD, START):
        name = r.choice([b'mp01', b'Mission', b''])
        body[0xc:0xc + len(name) + 1] = name + b'\0'
    body[0x5f] = 0
    body[0x50] = 0  # (startScenario's text from +0x38 ends)
    return bytes(body)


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
    fill = bytes(r.randrange(256) for _ in range(0x400))
    if o.r32(mp + 8):
        o.write(o.r32(mp + 8), fill)
    p.probe_mp9_fill(pm, (U8 * len(fill))(*fill), len(fill))
    for step in range(r.randrange(40, 90)):
        ws = f'{what} step {step}'
        if o.r32(o.r32(a + 0x44) + 4) < 60:
            mid = t.fill_queue(a, m, mid, 100)
        t.set_dp(r.choice([0, 0, 0, 0x88770082]), r.choice([0x4000, 9]))
        t.set_enum_player(None)
        t.set_send_result(r.choice([0, 0, 0x88770096]))
        players = sp.players_of(t, a)
        ids = [x['id'] for x in players]
        groups = [o.r32(g + 4) for g in mt.items(o, a + 0x34)]
        local = o.r32(a + 0xc8)
        pid = r.choice(ids)
        w = mt.avoid_dialog(t, mt.random_world(t, r))
        if r.random() < 0.8 and w[17] == END:
            w[17] = 0
        mt.set_world(t, w)
        set_extra(t, r)
        if r.random() < 0.4:
            for _ in range(r.randrange(1, 6)):
                off = r.choice([0x0c, 0x10, 0x14, 0x18, 0x1c, 0x2e4, 0x2e8, 0x2ec, 0x2f4, 0x2f8, 0x3cc, 0x3d0] +
                               [0x39c + 4 * i for i in range(6)])
                if off in (0x0c, 0x10, 0x14, 0x18, 0x1c):
                    v = r.choice(groups + [0])
                elif off == 0x2f4:
                    v = r.choice([-1, 0, 3, 5])
                elif off == 0x2f8:
                    v = r.choice([0, 1, 2])
                elif 0x39c <= off < 0x3b4:
                    v = r.choice([0, 0, pid])
                else:
                    v = r.randrange(2)
                mt.set_word(t, mp, pm, off, v)
        if r.random() < 0.3:
            set_roster(t, r, mp, pm)
        if r.random() < 0.3:  # the manager's id given (+0x138): the sends go out, else wait in its pre-id list
            ided = int(r.random() < 0.8)
            o.u32(a + 0x138, ided)
            p.probe_sm6_set(m, 2, ided)
        ok_numbers = mt.numbers_ok(t, a)
        lights = o.r32(t.logistics + 4) != 0  # (handleAppReadyForBattle calls the lights through 0: guarded)
        scenario = o.r32(mt.SCENARIO) != 0
        k = r.randrange(24)
        text = r.choice([b'', b'hello', b'gg all', bytes(r.randrange(0x20, 0x7f) for _ in range(60))])
        if k == 0:
            to = r.choice([0] + groups)
            same(ws + ' sendChat', *call9(t, 0, SEND_CHAT, (to, t.cstr(text)), mp, pm, a_=to, text=text))
        elif k == 1:
            to = r.choice([0, 0, pid])
            words = [r.choice(groups + [0]) for _ in range(5)]
            call9(t, 1, SEND_SETUP, (to,) + tuple(words), mp, pm, a_=to, b=words[0], ids=words[1:])
            t.count('sendPlayerSetup')
        elif k == 2:
            n = r.randrange(-1, 7)
            call9(t, 2, SEND_RECEIPT, (n & 0xffffffff,), mp, pm, a_=n)
        elif k == 3:
            call9(t, 3, SEND_PLANNING, (), mp, pm)
        elif k == 4 and local and ok_numbers and scenario and lights:
            call9(t, 4, SEND_READY, (), mp, pm)
            t.count('sendReadyForBattle')
        elif k == 5:
            call9(t, 5, SEND_PREPARE, (), mp, pm)
        elif k == 6 and local and scenario and len(ids) <= 6:
            ids6 = [r.choice(ids + [0]) for _ in range(6)]
            arr = o.alloc(32)
            o.write(arr, struct.pack('<6I', *ids6))
            call9(t, 6, SEND_START, (arr, t.cstr(text)), mp, pm, text=text, ids=ids6)
            t.count('sendStartScenario')
        elif k == 7:
            res = r.choice([0, 1, -1, 7])
            call9(t, 7, SEND_END, (0, res & 0xffffffff), mp, pm, b=res)
        elif k == 8 and (o.r32(mp + 0xc) in groups + [0] or not o.r32(a + 0x138)):  # (a missing group: N7's guard)
            name = r.choice([b'mp01.mpk', b'x'])
            call9(t, 9, SEND_INQUIRY, (t.cstr(name),), mp, pm, text=name)
        elif k == 9:
            call9(t, 10, UPDATE_SERVER, (), mp, pm)
            same(ws + ' nextPlayerUpdate', struct.unpack('<f', o.read(NEXT_UPDATE, 4))[0], p.probe_mp9_next_update())
        elif k == 10 and local and ok_numbers and scenario and mt.left_ok(t, a, mp):
            call9(t, 13, SEND_CHECK_IN, (), mp, pm)
            t.count('sendPlayerCheckIn')
        elif k == 11:  # handleAppChat and TestMsgCallback on a message from a player
            mid += 1
            ma, pm_msg = t.message(mid, pid, struct.pack('<HHHHB', 0xd, 0, 0, 0, 1) + text + b'\0')
            call9(t, 11, APP_CHAT, (ma, 0), mp, pm, msg=pm_msg, ecx=False)
            call9(t, 14, TEST_MSG, (ma, 0), mp, pm, msg=pm_msg, ecx=False)
            t.count('handleAppChat')
        elif k == 12:
            name = r.choice(list(FILES) + [b'nope.dat'])
            same(ws + ' getCheckSum', *call9(t, 12, CHECK_SUM, (t.cstr(name),), mp, pm, text=name, ecx=False))
        elif k <= 20:  # a handler
            i = r.randrange(len(HANDLERS))
            kind = HANDLERS[i]
            if kind in (CHECK_IN, RECEIPT, READY) and not (ok_numbers and scenario and local):
                continue
            if kind == READY and not lights:
                continue
            if kind == SETUP and not local:
                continue
            if kind == START_SCENARIO and not scenario:
                continue
            body = body_for(r, kind, ids, players)
            frm = r.choice(ids)
            call9(t, 20 + i, kind, (frm, t.cstr(body)), mp, pm, a_=frm, data=body, ecx=False)
            t.count(f'handler {kind:#x}')
        else:  # the application callback on a pre-game kind
            kind = r.choice([0xd, 0x10, 0x13, 0x15, 0x22, 0x26, 0x29, 0x2a, 0x2b, 0x2c])
            if kind == 0xd and not o.r32(mp + 0x408):
                continue
            body = bytearray(body_for(r, HANDLERS[0], ids, players))
            body[0:2] = struct.pack('<H', kind)
            body[8:12] = struct.pack('<I', r.choice(groups + [0, 1, 2]))
            body[0xc:0x10] = struct.pack('<I', r.choice([1, 2, 0]))
            body[9] = 0 if kind == 0xd else body[9]
            if kind == 0x10 and not local:
                continue
            mid += 1
            ma, pm_msg = t.message(mid, pid, bytes(body))
            mt.call(t, 28, mt.APP_CB, (ma, 0), mp, pm, msg=(ma, pm_msg), ecx=False)
            t.count(f'application message {kind:#x}')
        mt.check(t, ws, a, m, mp, pm)
        check_pilots(t, ws, mp, pm)
    mt.set_world(t, mt.random_world(t, r))
    mt.call(t, 22, mt.DESTROY, (), mp, pm)
    mt.check(t, what + ' destroy', a, m, mp, pm, manager=False)
    p.probe_mp_delete(pm)
    o.u32(mt.MPLAYER, 0)


def main():
    t = Pregame()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 24
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 276)
    os.chdir(scratch('test_multiplayer_pregame'))
    for name, data in FILES.items():
        Path(name.decode()).write_bytes(data)
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    t.p.probe_mp_setup()
    t.p.probe_mp9_setup()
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
