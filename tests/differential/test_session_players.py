"""SessionManager's sessions, players and groups (MC1-273, N6) against the original x86.

    .venv/bin/python tests/differential/test_session_players.py [games] [seed]

Each game (12 by default: the original's leaked queue messages fill the emulator's memory past that) makes a manager on both sides (test_sessionmanager.py's), sets LinkUp's globals (the lobby's player
numbers, the locks, launchedFromLobby) and its fields, then makes random calls: the enumeration callbacks (players,
groups, sessions; AddSession's wrong object), the finds (GetPlayer, GetGroup, GetPlayerNumber, FindMatchingSession),
CreatePlayer, HostSession, JoinSession, the system information, LockSession, LeaveSession, the groups (create, add,
remove, data), RemovePlayerWithID and RemovePlayerFromGame, the session list (clear, GetSessions), GetPlayers,
EnumeratePlayers and GetGroups, ProcessSystemMessages (DirectPlay's create, destroy, add to and delete from group,
session description and session lost messages, the system callback), StartGame, SwitchServers, GivePlayerAnID,
AddPlayerOrGroup, PlayerOrGroupLeaving, DeletePlayerOrGroup, GetProfileData, GetStats and the bandwidth. After each:
the result, the manager (its players, groups, sessions, joiners, local player, ids, server, header, player order),
LinkUp's globals, every DirectPlay call and every N5/N7 call (the guaranteed sends with their bytes, the players in
group messages, the caller id, the dial-up) logged, the deletions and the asserts.

Stood in for on both sides: DirectPlay (the vtable's calls logged, a result and the next id given), the N5 and N7
calls, GlobalMemoryStatus (0x7fffffff: memoryTotalPhys), CreateEventA and CloseHandle (the port has no events: the
fields at +0xb4 and +0xb8 are left out). Left out, guarded in the port (docs/fixes.md, tests/test_sessionmanager.cpp):
more than six players for GivePlayerAnID, a player number outside 0 to 5 in AddPlayerOrGroup's message, a server
leaving with no active player in the player order, the system messages that name a missing group. Calls the original
can only crash on are not made: the local player deleted or its list enumerated again while it is held, a player
added or deleted with no current session, a client's stats with its server unknown.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
import test_linkup_records as lr  # noqa: E402
import test_sessionmanager as sm  # noqa: E402
from original import finish  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32 = ctypes.POINTER(U8), ctypes.POINTER(U32)
same = ll.same

ENUM_PLAYERS_CB, ENUM_GROUPS_CB, SESSIONS_CB, ADD_SESSION = 0x74dd00, 0x74dd30, 0x751800, 0x74edc0
GET_GROUP, GET_PLAYER, CREATE_PLAYER, HOST, FIND, JOIN = 0x74f220, 0x74f2c0, 0x74f390, 0x74f660, 0x74f800, 0x74f8a0
SEND_INFO, READY, PROCESS_INFO, LOCK, LEAVE = 0x74f950, 0x74fa50, 0x74fa80, 0x74fac0, 0x74fb50
CREATE_GROUP, ADD_TO_GROUP, REMOVE_WITH_ID, REMOVE_FROM_GAME, REMOVE_FROM_GROUP, SET_GROUP_DATA = (
    0x74fcc0, 0x74fe40, 0x74ff70, 0x74ffb0, 0x7500e0, 0x750200)
CLEAR_SESSIONS, GET_SESSIONS, GET_PLAYERS, ENUM_PLAYERS, GET_GROUPS = 0x751510, 0x751750, 0x751850, 0x7518b0, 0x7519b0
PROCESS_SYSTEM, START, SWITCH, BANDWIDTH, GIVE_ID, ADD_POG = 0x751d90, 0x752f00, 0x753e50, 0x754680, 0x754700, 0x754880
GET_NUMBER, LEAVING, DELETE_POG, PROFILE, OUTPUT_STATS, GET_STATS = (0x754f20, 0x754fc0, 0x7550d0, 0x7569f0, 0x756b80,
                                                                     0x756cf0)
DPERR_NOMESSAGES, DPERR_BUFFERTOOSMALL = 0x887700be, 0x8877001e
DISABLE_CID, REENABLE_CID, DIALUP = 0x74d560, 0x74d6d0, 0x750390
MEMORY_STATUS, CREATE_EVENT, CLOSE_HANDLE = 0x77a098, 0x77a104, 0x77a0a4
ML_ADD = 0x74ce00
PL_ADD_VERIFY = 0x74af50
NEW_PLAYER_NUMBERS, SESSION_LOCKED, DISABLED_CALLER_ID, REMOVING, FROM_LOBBY = (0x80a660, 0x80a694, 0x80a698, 0x80a69c,
                                                                              0x80a850)
END = 0xffffffff

SIGNATURES = {
    'probe_sm6_setup': ([], None), 'probe_sm6_log': ([PU32, I32], I32), 'probe_sm6_dp': ([I32, U32], None),
    'probe_sm6_globals': ([I32, PU32], None), 'probe_sm6_state': ([P, PU32], I32),
    'probe_sm6_set': ([P, I32, U32], None), 'probe_sm6_player_set': ([P, I32, I32, U32], None),
    'probe_sm6_player_verify': ([P, I32, P], None), 'probe_sm6_system_add': ([P, P], None),
    'probe_sm6_create_message': ([P, U32, U32, U32, U32, S, S], None),
    'probe_sm6_enum_player': ([U32, S], None), 'probe_sm6_fresh_heap': ([], None),
    'probe_sm7_send_result': ([I32], None), 'probe_sm7_ms': ([U32], None), 'probe_sm7_inbox': ([U32, PU8, U32], None),
    'probe_sm6_call': ([P, I32, U32, U32, U32, U32, S, PU8, ctypes.c_char_p], I32),
}
SET_FIELDS = {0: 0xb0, 1: 0x130, 2: 0x138, 3: 0xec, 4: 0xe8, 5: 0xc0}
PLAYER_FIELDS = {0: (0x5ec, 4), 1: (0x5e4, 4), 2: (0x5d8, 4), 3: (0x5dc, 4), 4: (0x5d0, 1), 5: (0x5d1, 1)}
PLAYER_IDS = [1, 2, 3, 4, 5, 6, 7, 8, 0x4000]
GROUP_IDS = [100, 101, 102, 103]


class Players(sm.Manager):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.log = []
        self.stats_runs = 0
        self.ops, self.sent, self.results = {}, {}, {}
        self.dp_result = 0
        self.next_id = 0
        v = self.dp_vtable
        o.stub_import(v + 0x0c, lambda o: self.logged([0x0c, o.arg(1), o.arg(2)]), 12)
        o.stub_import(v + 0x10, lambda o: self.logged([0x10]), 4)
        o.stub_import(v + 0x14, self.dp_create_group, 24)
        o.stub_import(v + 0x18, self.dp_create_player, 28)
        o.stub_import(v + 0x1c, lambda o: self.logged([0x1c, o.arg(1), o.arg(2)]), 12)
        o.stub_import(v + 0x2c, lambda o: self.dp_enum(o, 0x2c), 20)
        # EnumPlayers: logged, then (with a player to report) a tail call of the callback with that player, its five
        # arguments in EnumPlayers' five slots (both pop 20).
        self.enum_player = None
        enum_players = o.code(b'\xc3')
        o.u32(v + 0x30, enum_players)
        o.uc.hook_add(UC_HOOK_CODE, self.dp_enum_players, begin=enum_players, end=enum_players)
        o.stub_import(v + 0x34, self.dp_enum_sessions, 24)
        o.stub_import(v + 0x60, self.dp_open, 12)
        o.stub_import(v + 0x6c, self.dp_set_group_data, 20)
        o.stub_import(v + 0x7c, lambda o: self.logged([0x7c, o.r32(o.arg(1) + 4), o.arg(2)]), 12)
        # Send: logged with its bytes; Receive: the test's inbox (MC1-274)
        self.send_result = 0
        self.ms = 0
        self.inbox = []
        o.stub_import(v + 0x68, self.dp_send, 24)
        o.stub_import(v + 0x64, self.dp_receive, 24)
        o.stub_import(sm.TIME_GET_TIME, lambda o: self.ms, 0)
        o.stub_function(DISABLE_CID, lambda o: self.logged([DISABLE_CID]), 0)
        o.stub_function(REENABLE_CID, lambda o: self.logged([REENABLE_CID]), 0)
        o.stub_function(DIALUP, lambda o: self.logged([DIALUP, o.arg(0)]), 0)
        o.stub_import(MEMORY_STATUS, lambda o: (o.u32(o.arg(0) + 8, 0x7fffffff), 0)[1], 4)
        o.stub_import(CREATE_EVENT, lambda o: 0x1234, 16)
        o.stub_import(CLOSE_HANDLE, lambda o: 1, 4)
        self.system_callback = o.code(b'\xc3')  # cdecl: the caller pops
        o.stub_function(self.system_callback, lambda o: self.logged([0x118, o.r32(o.r32(o.arg(0) + 0x18)), o.arg(1)]),
                        0)

    def count(self, what):
        self.results[what] = self.results.get(what, 0) + 1

    def logged(self, words):
        self.log += [w & 0xffffffff for w in words]
        self.sent[words[0] & 0xffffffff] = self.sent.get(words[0] & 0xffffffff, 0) + 1
        return self.dp_result

    def dp_send(self, o):
        self.log += [0x68, o.arg(1), o.arg(2), o.arg(3), o.arg(5)] + self.bytes_at(o.arg(4), o.arg(5))
        self.sent[0x68] = self.sent.get(0x68, 0) + 1
        return self.send_result

    def dp_receive(self, o):
        if not self.inbox:
            return DPERR_NOMESSAGES
        frm, data = self.inbox[0]
        o.u32(o.arg(1), frm)
        room = o.r32(o.arg(5))
        o.u32(o.arg(5), len(data))
        if room < len(data):
            return DPERR_BUFFERTOOSMALL
        o.write(o.arg(4), data)
        self.inbox.pop(0)
        return 0

    def set_send_result(self, result):
        self.send_result = result
        self.p.probe_sm7_send_result(ctypes.c_int32(result & 0xffffffff).value)

    def set_ms(self, ms):
        self.ms = ms & 0xffffffff
        self.p.probe_sm7_ms(self.ms)

    def receive_later(self, frm, data):
        self.inbox.append((frm, bytes(data)))
        self.p.probe_sm7_inbox(frm, (U8 * max(len(data), 1))(*data), len(data))

    def fill_queue(self, a, m, mid, count):
        """count new 0x200-byte messages into the empty queue on both sides; the next message id."""
        for _ in range(count):
            mid += 1
            ma, pm = self.new_msg(mid, 0x200, b'')
            self.o.call(sm.SM_QUEUE_ADD, ecx=a, stack_args=(ma,))
            self.p.probe_sm_queue_add(m, pm)
        return mid

    def bytes_at(self, a, n):
        return list(self.o.read(a, n)) + [END] if a else [END]

    def text_at(self, a):
        return [c for c in self.text(a).encode('latin1')] + [END]

    def guid_at(self, a):
        return list(self.o.read(a, 16)) + [END] if a else [0xfffffffe]

    def dp_create_group(self, o):
        name = o.arg(2)
        self.log += [0x14, o.r32(name), o.r32(name + 4), int(o.arg(3) != 0), o.arg(4), o.arg(5)]
        self.log += self.text_at(o.r32(name + 8)) + [int(o.r32(name + 12) != 0)]
        o.u32(o.arg(1), self.next_id)
        return self.dp_result

    def dp_create_player(self, o):
        name = o.arg(2)
        # (the name's dwFlags the original leaves as the stack had it: the port's 0)
        self.log += [0x18, o.r32(name), 0, int(o.arg(4) != 0), o.arg(5), o.arg(6)]
        self.log += self.text_at(o.r32(name + 8)) + [int(o.r32(name + 12) != 0)]
        o.u32(o.arg(1), self.next_id)
        return self.dp_result

    def dp_enum(self, o, slot):
        cb = o.arg(2)
        kind = 2 if cb == ENUM_GROUPS_CB else 1 if cb == ENUM_PLAYERS_CB else 0
        self.log += [slot, kind, int(o.arg(3) != 0), o.arg(4)] + self.guid_at(o.arg(1))
        return self.dp_result

    def dp_enum_players(self, uc, address, size, data):
        o = self.o
        result = self.dp_enum(o, 0x30)
        esp = uc.reg_read(UC_X86_REG_ESP)
        cb = o.arg(2)
        if self.enum_player and cb == ENUM_PLAYERS_CB:
            pid, name = self.enum_player
            dp = o.alloc(16)
            o.write(dp, struct.pack('<4I', 16, 0, self.cstr(name), 0))
            ctx = o.arg(3)
            o.write(esp + 4, struct.pack('<5I', pid, 1, dp, 0, ctx))
            uc.reg_write(UC_X86_REG_EIP, cb)
            return
        uc.reg_write(UC_X86_REG_EAX, result & 0xffffffff)
        uc.reg_write(UC_X86_REG_EIP, o.r32(esp))
        uc.reg_write(UC_X86_REG_ESP, esp + 24)

    def set_enum_player(self, player):
        self.enum_player = player
        self.p.probe_sm6_enum_player(player[0] if player else 0, player[1] if player else None)

    def dp_enum_sessions(self, o):
        self.events.append(5)
        d = o.arg(1)
        self.log += [0x34, o.r32(d), o.r32(d + 4), o.arg(2), int(o.arg(3) == SESSIONS_CB), int(o.arg(4) != 0), o.arg(5)]
        self.log += self.guid_at(d + 8) + self.guid_at(d + 0x18)
        return self.dp_result

    def dp_open(self, o):
        d = o.arg(1)
        self.log += [0x60, o.arg(2), o.r32(d + 4), o.r32(d + 0x28)] + self.guid_at(d + 8)
        return self.dp_result

    def dp_set_group_data(self, o):
        self.log += [0x6c, o.arg(1), o.arg(3), o.arg(4)] + self.bytes_at(o.arg(2), o.arg(3))
        return self.dp_result

    def set_dp(self, result, next_id):
        self.dp_result, self.next_id = result, next_id
        self.p.probe_sm6_dp(ctypes.c_int32(result & 0xffffffff).value if result & 0x80000000 else result, next_id)

    def check6(self, what, a, m):
        out = (U32 * 65536)()
        n = self.p.probe_sm6_log(out, 65536)
        same(what + ' calls', self.log, list(out[:n]))
        self.log = []
        self.check(what)
        orig, port = n6_state(self, a), port_state(self, m)
        if orig != port:
            at = next((i for i, (x, y) in enumerate(zip(orig, port)) if x != y), min(len(orig), len(port)))
            same(f'{what} manager (at {at} of {len(orig)}, {len(port)})', orig[max(at - 8, 0):at + 8],
                 port[max(at - 8, 0):at + 8])
        g = (U32 * 10)()
        self.p.probe_sm6_globals(0, g)
        o = self.o
        same(what + ' globals', [o.r32(NEW_PLAYER_NUMBERS + 4 * i) for i in range(6)] +
             [o.r32(SESSION_LOCKED), o.r32(DISABLED_CALLER_ID), o.r32(REMOVING), o.r32(FROM_LOBBY)], list(g))


# --- the original's lists
def links(o, lst):
    at = o.r32(lst + 0xc)
    while at:
        yield at
        at = o.r32(at + 4)


def items(o, lst):
    return [o.r32(link + 8) for link in links(o, lst)]


def index_in(o, lst, item):
    if not item:
        return -1
    found = items(o, lst)
    return found.index(item) if item in found else -2


def cstring(o, a, cap):
    b = o.read(a, cap)
    return list(b[:b.index(0)] if 0 in b else b) + [END]


def n6_state(t, a):
    o = t.o
    r32 = o.r32
    out = [r32(a + 0x2c)]
    for p in items(o, a + 0x24):
        out += [r32(p + 0x184), r32(p + 0x188), r32(p + 0x5d8), r32(p + 0x5e4), r32(p + 0x5ec), r32(p + 0x5dc),
                o.read(p + 0x5d0, 1)[0], o.read(p + 0x5d1, 1)[0], r32(p + 0x194), r32(p + 0x5f8)]
        out += [r32(g) for g in items(o, p + 0x5f0)]
        out += cstring(o, p + 4, 0x7f)  # (the last byte is the block's: MC1-269)
    cur = r32(a + 0x28)
    found = list(links(o, a + 0x24))
    out.append((found.index(cur) if cur in found else 0xfffffffe) if cur else END)
    out.append(r32(a + 0x3c))
    for g in items(o, a + 0x34):
        data, size = r32(g + 0x150), r32(g + 0x154)
        out += [r32(g + 4), r32(g + 8), r32(g + 0x14c), size, int(data != 0), r32(g + 0x160)]
        out += [r32(pid) for pid in items(o, g + 0x158)]
        if data:
            out += list(o.read(data, size))
        out += cstring(o, g + 0xc, 0x40)
    out.append(r32(a + 0x1c))
    for s in items(o, a + 0x14):
        words = [r32(s + 4 + 4 * i) for i in range(20)]
        for slot, own in ((12, s + 0x54), (13, s + 0x94)):
            words[slot] = 1 if words[slot] == own else 2 if words[slot] else 0
        out += words + cstring(o, s + 0x54, 0x40)
    out.append(index_in(o, a + 0x14, r32(a + 0xac)) & 0xffffffff)
    out.append(r32(a + 0x84))
    # (+0x7c's players only counted: one deleted from the players stays there, freed, its block reused in the port)
    out.append(index_in(o, a + 0x24, r32(a + 0xc8)) & 0xffffffff)
    queue = lambda off: r32(r32(a + off) + 4) if r32(a + off) else END  # noqa: E731
    out += [r32(a + off) for off in (0xc0, 0xc4, 0x130, 0x134, 0x138, 0xbc, 0xec, 0xb0, 0xe8)]
    out += [int(r32(a + 0x13c) != 0), queue(0x44), queue(0x48)]
    out += [r32(a + 0x90 + 4 * i) for i in range(6)]
    header = r32(a + 0xa8)
    out += list(o.read(header, 12)) if header else [0xffff] * 12
    out += [r32(a + 0xb7c + 4 * i) for i in range(6)]
    return out


def port_state(t, m):
    out = (U32 * 65536)()
    n = t.p.probe_sm6_state(m, out)
    return list(out[:n])


# --- what the original holds, for choosing calls it survives
def players_of(t, a):
    o = t.o
    return [dict(at=p, id=o.r32(p + 0x184), number=ctypes.c_int32(o.r32(p + 0x5d8)).value, active=o.r32(p + 0x5e4))
            for p in items(o, a + 0x24)]


def next_server_found(t, a, leaving):
    o = t.o
    found = players_of(t, a)
    for i in range(6):
        n = ctypes.c_int32(o.r32(a + 0xb7c + 4 * i)).value
        p = next((x for x in found if x['number'] == n), None)
        if p and p['active'] and p['id'] != leaving:
            return True
    return False


def call(t, a, m, what, op, orig_addr, orig_args, a_=0, b=0, c=0, d=0, text=None, data=None, out=None, orig_ecx=True):
    o = t.o
    t.ops[op] = t.ops.get(op, 0) + 1
    port_out = ctypes.create_string_buffer(4096) if out is not None else None
    port = t.p.probe_sm6_call(m, op, a_ & 0xffffffff, b & 0xffffffff, c & 0xffffffff, d & 0xffffffff, text,
                              (U8 * max(len(data or b''), 1))(*(data or b'')) if data is not None else None, port_out)
    orig = o.call(orig_addr, ecx=a if orig_ecx else 0, stack_args=tuple(orig_args))
    if out is not None:
        same(what + ' text', o.read(out, 4096).split(b'\0')[0], port_out.raw.split(b'\0')[0])
    return orig, port & 0xffffffff


def pick_session_desc(r, guids):
    words = [r.randrange(1 << 32) for _ in range(20)]
    words[0] = 0x50
    words[1] = r.choice([0, 0x40, 0x41])
    guid = r.choice(guids)
    words[2:6] = struct.unpack('<4I', guid)
    words[10], words[11] = r.choice([2, 4, 6]), r.randrange(0, 4)
    words[12] = words[13] = 0
    words[14] = words[15] = 0
    return words


def game(t, r, number):
    o, p = t.o, t.p
    p.probe_sm6_fresh_heap()
    a, m = sm.make(t, r, 100 + number)
    what = f'game {number}'
    t.check6(what + ' made', a, m)
    globals_ = [r.choice([0, 0, 1, 3, 5, 0x4000]) for _ in range(6)] + [r.randrange(2), r.randrange(2), 0,
                                                                         r.choice([0, 0, 1])]
    for i in range(6):
        o.u32(NEW_PLAYER_NUMBERS + 4 * i, globals_[i])
    o.u32(SESSION_LOCKED, globals_[6])
    o.u32(DISABLED_CALLER_ID, globals_[7])
    o.u32(REMOVING, 0)
    o.u32(FROM_LOBBY, globals_[9])
    p.probe_sm6_globals(1, (U32 * 10)(*globals_))
    for field, value in ((0, r.choice([1, 1, 2, 8])), (1, r.choice([0, 1])), (2, r.choice([0, 1])),
                         (3, r.choice([0, 0, 7])), (4, r.randrange(3))):
        o.u32(a + SET_FIELDS[field], value)
        p.probe_sm6_set(m, field, value)
    if r.random() < 0.5:
        o.u32(a + 0x118, t.system_callback)
        o.u32(a + 0x11c, 0x55)
        p.probe_sm6_set(m, 6, 0x55)
    guids = [bytes(r.randrange(256) for _ in range(16)) for _ in range(4)]
    creates = 0
    mid = t.fill_queue(a, m, 100000 * (number + 1), 300)
    t.check6(what + ' set', a, m)
    for step in range(r.randrange(80, 160)):
        w = f'{what} step {step}'
        t.set_dp(r.choice([0, 0, 0, 0x88770082]), r.choice([0x4000, 0x4000, 9]))
        # DirectPlay's EnumPlayers reporting this machine's player (the id it gives) or another, or none
        t.set_enum_player(r.choice([None, (t.next_id, b'me'), (t.next_id, b'me'), (r.choice(PLAYER_IDS), b'them')]))
        k = r.randrange(40)
        reports_me = t.enum_player is not None and t.enum_player[0] == t.next_id
        players = players_of(t, a)
        local = o.r32(a + 0xc8)
        session = o.r32(a + 0xac)
        pid = r.choice(PLAYER_IDS)
        name = lr.text_bytes(r, r.choice([0, 3, 12, 0x7e]))  # (longer: the block's last byte, MC1-269)
        if o.r32(o.r32(a + 0x44) + 4) < 40:  # (the sends take messages from the empty queue: the original reads through 0)
            mid = t.fill_queue(a, m, mid, 100)
        if k <= 3:  # a player enumerated
            if pid == o.r32(a + 0xc0) and local or len(players) >= 6:
                continue
            flags, ctx = r.randrange(1 << 32), r.choice([1, 1, 1])
            dp = o.alloc(16)
            o.write(dp, struct.pack('<4I', 16, 0, t.cstr(name), 0))
            orig, port = call(t, a, m, w, 0, ENUM_PLAYERS_CB, (pid, 1, dp, flags, a), pid, 1, flags, ctx, name,
                              orig_ecx=False)
            same(w + ' EnumPlayersCallback', orig, port)
        elif k == 4:  # a group enumerated
            gid = r.choice(GROUP_IDS)
            flags = r.randrange(1 << 32)
            dp = o.alloc(16)
            o.write(dp, struct.pack('<4I', 16, 0, t.cstr(name), 0))
            orig, port = call(t, a, m, w, 1, ENUM_GROUPS_CB, (gid, 0, dp, flags, a), gid, 0, flags, 1, name,
                              orig_ecx=False)
            same(w + ' EnumGroupsCallback', orig, port)
        elif k <= 6:  # a session enumerated (or given AddSession with the wrong object)
            words = pick_session_desc(r, guids)
            sname = lr.text_bytes(r, r.choice([0, 5, 0x3f, 0x50]))
            desc = o.alloc(0x50)
            ow = list(words)
            ow[12] = t.cstr(sname)
            o.write(desc, struct.pack('<20I', *ow))
            timeout = o.alloc(4)
            flags = r.choice([0, 0, 1, 2])
            via = r.choice([1, 1, 1, 0])
            data = struct.pack('<20I', *words)
            if via:
                ctx = r.choice([1, 1, 0])
                orig, port = call(t, a, m, w, 2, SESSIONS_CB, (desc, timeout, flags, a if ctx else 0), flags, 0, ctx,
                                  1, sname, data, orig_ecx=False)
            else:
                orig, port = call(t, a, m, w, 2, ADD_SESSION, (a, desc, timeout, flags, 0x1000), flags, 0, 0, 0,
                                  sname, data, orig_ecx=False)
                same(w + ' message box', t.boxes, ['Wrong object receiving EnumSessions callback'])
                t.boxes = []
            same(w + ' AddSession', orig, port)
        elif k == 7:  # the finds
            orig = index_in(o, a + 0x24, o.call(GET_PLAYER, ecx=a, stack_args=(pid,)))
            same(w + ' GetPlayer', orig, t.p.probe_sm6_call(m, 3, pid, 0, 0, 0, None, None, None))
            gid = r.choice(GROUP_IDS)
            orig = index_in(o, a + 0x34, o.call(GET_GROUP, ecx=a, stack_args=(gid,)))
            same(w + ' GetGroup', orig, t.p.probe_sm6_call(m, 4, gid, 0, 0, 0, None, None, None))
            n = r.randrange(-2, 7)
            orig = index_in(o, a + 0x24, o.call(GET_NUMBER, ecx=a, stack_args=(n & 0xffffffff,)))
            same(w + ' GetPlayerNumber', orig, t.p.probe_sm6_call(m, 5, n & 0xffffffff, 0, 0, 0, None, None, None))
            guid = r.choice(guids)
            g = o.alloc(16)
            o.write(g, guid)
            orig = index_in(o, a + 0x14, o.call(FIND, ecx=a, stack_args=(g,)))
            same(w + ' FindMatchingSession', orig,
                 t.p.probe_sm6_call(m, 6, 0, 0, 0, 0, None, (U8 * 16)(*guid), None))
            same(w + ' ReadyToChooseServer', o.call(READY, ecx=a), t.p.probe_sm6_call(m, 7, 0, 0, 0, 0, None, None,
                                                                                         None))
            same(w + ' GetAverageBandwidth', o.call(BANDWIDTH, ecx=a, stack_args=(0,)),
                 t.p.probe_sm6_call(m, 8, 0, 0, 0, 0, None, None, None) & 0xffffffff)
        elif k == 8 and creates < 2 and o.r32(a + 0xb4) == 0 and not local:  # CreatePlayer
            orig, port = call(t, a, m, w, 9, CREATE_PLAYER, (t.cstr(name),), text=name)
            same(w + ' CreatePlayer', orig, port & 0xffffffff)
            creates += orig == 0
            t.count('CreatePlayer ' + ('made' if orig == 0 else 'failed'))
        elif k == 9 and creates < 2 and o.r32(a + 0xb4) == 0 and not local and o.r32(a + 0x1c) and \
                (t.dp_result or reports_me):  # HostSession (SendSystemInformation writes the local player's)
            i = r.randrange(o.r32(a + 0x1c))
            orig, port = call(t, a, m, w, 10, HOST, (items(o, a + 0x14)[i], t.cstr(name)), i, text=name)
            same(w + ' HostSession', orig, port & 0xffffffff)
            creates += orig == 0
            t.count('HostSession ' + ('made' if orig == 0 else 'failed'))
        elif k == 10 and creates < 2 and o.r32(a + 0xb4) == 0 and not local and \
                (t.dp_result or reports_me or not o.r32(a + 0x130)):  # JoinSession
            guid = r.choice(guids)
            g = o.alloc(16)
            o.write(g, guid)
            orig, port = call(t, a, m, w, 11, JOIN, (g, t.cstr(name)), text=name, data=guid)
            same(w + ' JoinSession', orig, port & 0xffffffff)
            creates += orig == 0
            t.count('JoinSession ' + ('made' if orig == 0 else 'failed'))
        elif k == 11 and (local or not o.r32(a + 0x130)):
            call(t, a, m, w, 12, SEND_INFO, ())
        elif k == 12:
            msg = o.alloc(12)
            value = r.randrange(1 << 32)
            o.write(msg, struct.pack('<III', 0x100b, 0, value))
            call(t, a, m, w, 13, PROCESS_INFO, (msg, pid), pid, value)
        elif k == 13:
            same(w + ' LockSession', *call(t, a, m, w, 14, LOCK, ()))
        elif k == 14 and r.random() < 0.4:
            same(w + ' LeaveSession', *call(t, a, m, w, 15, LEAVE, ()))
        elif k == 15:  # CreateGroup
            data = bytes(r.randrange(256) for _ in range(r.choice([0, 1, 9])))
            flags = r.randrange(4)
            idcell = o.alloc(4)
            o.u32(idcell, 0)
            gname = lr.text_bytes(r, r.choice([0, 4, 0x3f, 0x50]))
            orig, port = call(t, a, m, w, 16, CREATE_GROUP, (idcell, t.cstr(gname), t.cstr(data) if data else 0,
                                                             len(data), flags), 0, len(data), flags, 0, gname, data)
            same(w + ' CreateGroup id', o.r32(idcell), port & 0xffffffff)
        elif k <= 17:  # a player into or out of a group
            gid, who = r.choice(GROUP_IDS), r.choice([0] + PLAYER_IDS)
            if k == 16:
                same(w + ' AddPlayerToGroup', *call(t, a, m, w, 17, ADD_TO_GROUP, (gid, who), gid, who))
            else:
                members = [(o.r32(g + 4), o.r32(pid_at)) for g in items(o, a + 0x34) for pid_at in items(o, g + 0x158)]
                if members and r.random() < 0.7:
                    gid, who = r.choice(members)
                same(w + ' RemovePlayerFromGroup', *call(t, a, m, w, 18, REMOVE_FROM_GROUP, (gid, who), gid, who))
        elif k == 18:
            gid = r.choice(GROUP_IDS)
            data = bytes(r.randrange(256) for _ in range(r.choice([0, 3, 12])))
            flags = r.randrange(4)
            call(t, a, m, w, 19, SET_GROUP_DATA, (gid, t.cstr(data) if data else 0,
                                                                              len(data), flags),
                                            gid, len(data), flags, 0, None, data)
        elif k == 19:
            same(w + ' RemovePlayerWithID', *call(t, a, m, w, 20, REMOVE_WITH_ID, (pid,), pid))
        elif k == 20 and players:
            i = r.randrange(len(players))
            same(w + ' RemovePlayerFromGame', *call(t, a, m, w, 36, REMOVE_FROM_GAME, (players[i]['at'],), i))
        elif k == 21:
            call(t, a, m, w, 21, CLEAR_SESSIONS, ())
        elif k == 22:
            orig, port = call(t, a, m, w, 22, GET_SESSIONS, ())
            same(w + ' GetSessions', 1 if orig == a + 0x14 else 2 if orig else 0, port)
        elif k <= 25 and not local:  # GetPlayers, EnumeratePlayers, GetGroups (none or a session)
            n = o.r32(a + 0x1c)
            i = r.randrange(-1, n) if n else -1
            s = items(o, a + 0x14)[i] if i >= 0 else 0
            if k == 23:
                orig, port = call(t, a, m, w, 23, GET_PLAYERS, (s,), i)
                same(w + ' GetPlayers', int(orig == a + 0x24), port)
            elif k == 24:
                call(t, a, m, w, 24, ENUM_PLAYERS, (s,), i)
            else:
                orig, port = call(t, a, m, w, 25, GET_GROUPS, (s,), i)
                same(w + ' GetGroups', int(orig == a + 0x34), port)
        elif k <= 28:  # system messages, then ProcessSystemMessages
            for _ in range(r.randrange(1, 4)):
                mid += 1
                # (a create, a destroy or the session lost ends the batch: what follows was chosen for the state before)
                if system_message(t, r, a, m, mid, session, local, w) in (False, 3, 5, 0x31):
                    break
            orig, port = call(t, a, m, w, 26, PROCESS_SYSTEM, ())
            same(w + ' ProcessSystemMessages', orig, port & 0xffffffff)
            t.count('session lost' if orig == 0xffffffff else 'processed')
        elif k == 29:
            call(t, a, m, w, 27, START, ())
        elif k == 30:
            call(t, a, m, w, 28, SWITCH, ())
        elif k == 31 and players and len(players) <= 6:
            i = r.randrange(len(players))
            call(t, a, m, w, 29, GIVE_ID, (players[i]['at'],), i)
        elif k == 32 and (len(players) < 6 or r.random() < 0.3):  # AddPlayerOrGroup
            kind = r.choice([1, 1, 0])
            if kind == 1 and (not session or len(players) >= 6):
                continue
            ident = pid if kind == 1 else r.choice(GROUP_IDS)
            if kind == 1 and o.r32(a + 0x130) and any(not 0 <= x['number'] <= 5 and x['number'] != -1
                                                       for x in players):
                continue
            parent, flags = r.choice([0, 100]), r.randrange(4)
            dp = o.alloc(16)
            o.write(dp, struct.pack('<4I', 16, 0, t.cstr(name), 0))
            call(t, a, m, w, 30, ADD_POG, (kind, ident, parent, dp, flags), kind, ident,
                                                parent, flags, name)
        elif k == 33:  # PlayerOrGroupLeaving
            kind = r.choice([1, 1, 0])
            ident = pid if kind == 1 else r.choice(GROUP_IDS)
            found = next((x for x in players if x['id'] == ident), None)
            if kind == 1 and found and ident == o.r32(a + 0xc4) and not next_server_found(t, a, ident):
                continue
            call(t, a, m, w, 31, LEAVING, (kind, ident), kind, ident)
        elif k == 34:  # DeletePlayerOrGroup
            kind = r.choice([1, 1, 0])
            ident = pid if kind == 1 else r.choice(GROUP_IDS)
            found = next((x for x in players if x['id'] == ident), None)
            if kind == 1 and found and (not session or found['at'] == local):
                continue
            call(t, a, m, w, 32, DELETE_POG, (kind, ident), kind, ident)
        elif k == 35:
            text = o.alloc(4096)
            o.write(text, bytes(4096))
            call(t, a, m, w, 33, PROFILE, (text,), out=text)
        elif k == 36:
            if session and not o.r32(a + 0x130) and not any(x['id'] == o.r32(a + 0xc4) for x in players):
                continue
            text = o.alloc(4096)
            o.write(text, bytes(4096))
            orig, port = call(t, a, m, w, 34, GET_STATS, (text,), out=text)
            same(w + ' GetStats', orig, port & 0xffffffff)
        elif k == 37 and players:  # a player's fields
            i = r.randrange(len(players))
            field = r.randrange(6)
            value = [r.choice([0, 50000, 100001, 200000, 0x7fffffff]), r.choice([0, 1]), r.randrange(-1, 6),
                     r.randrange(500), r.randrange(256), r.randrange(256)][field]
            off, size = PLAYER_FIELDS[field]
            o.write(players[i]['at'] + off, struct.pack('<I', value & 0xffffffff)[:size])
            p.probe_sm6_player_set(m, i, field, value & 0xffffffff)
        elif k == 38 and players:  # a message in a player's verify list
            i = r.randrange(len(players))
            mid += 1
            ma, pm = t.new_msg(mid, 0x20, bytes(r.randrange(256) for _ in range(0x20)))
            o.call(PL_ADD_VERIFY, ecx=players[i]['at'], stack_args=(ma,))
            p.probe_sm6_player_verify(m, i, pm)
        elif k == 39:  # the player order
            i = r.randrange(6)
            v = r.randrange(6)
            o.u32(a + 0xb7c + 4 * i, v)
            p.probe_sm6_set(m, 10 + i, v)
        else:
            continue
        t.check6(w, a, m)
    if o.r32(a + 0xc8) and o.r32(a + 0xac):
        call(t, a, m, what + ' leaving', 15, LEAVE, ())
        t.check6(what + ' left', a, m)
    if not o.r32(a + 0xc0) and not o.r32(a + 0xc8):
        output_stats(t, a, m, what)
    sm.destroy(t, a, m)
    t.check(what + ' gone')
    out = (U32 * 65536)()
    n = t.p.probe_sm6_log(out, 65536)
    same(what + ' gone calls', t.log, list(out[:n]))
    t.log = []


def system_message(t, r, a, m, mid, session, local, w):
    """One of DirectPlay's system messages added to the manager's list on both sides; False when none fits."""
    o, p = t.o, t.p
    players = players_of(t, a)
    groups = [o.r32(g + 4) for g in items(o, a + 0x34)]
    kind = r.choice([3, 3, 5, 5, 7, 0x21, 0x104, 0x31, 0x31])
    pid = r.choice(PLAYER_IDS)
    if kind == 3:
        ptype = r.choice([1, 1, 0])
        if ptype == 1 and (not session or len(players) >= 6):
            return False
        if ptype == 1 and o.r32(a + 0x130) and any(not -1 <= x['number'] <= 5 for x in players):
            return False
        ident = pid if ptype == 1 else r.choice(GROUP_IDS)
        name = lr.text_bytes(r, r.choice([0, 4, 0x7e]))
        parent, flags = r.choice([0, 100]), r.randrange(4)
        ma, pm = t.new_msg(mid, 0x200, b'')
        body = struct.pack('<6I', 3, ptype, ident, 0, 0, 0) + struct.pack('<4I', 16, 0, t.cstr(name), 0) + \
            struct.pack('<2I', parent, flags)
        o.write(o.r32(ma + 0x18), body)
        p.probe_sm6_create_message(pm, ptype, ident, parent, flags, name, None)
    else:
        if kind == 5:
            ptype = r.choice([1, 1, 0])
            ident = pid if ptype == 1 else r.choice(GROUP_IDS)
            found = next((x for x in players if x['id'] == ident), None)
            if ptype == 1 and found and (not session or found['at'] == local):
                return False
            if ptype == 1 and found and ident == o.r32(a + 0xc4) and not next_server_found(t, a, ident):
                return False
            body = struct.pack('<3I', 5, ptype, ident)
        elif kind in (7, 0x21):
            if not groups:
                return False
            body = struct.pack('<3I', kind, r.choice(groups), r.choice([pid, pid, 0]))
        elif kind == 0x104:
            body = struct.pack('<3I', 0x104, 0x50, r.randrange(4))
        else:
            body = struct.pack('<I', 0x31)
        ma, pm = t.new_msg(mid, 0x40, body)
    o.call(ML_ADD, ecx=o.r32(a + 0x48), stack_args=(ma,))
    p.probe_sm6_system_add(m, pm)
    return kind


def output_stats(t, a, m, what):
    """OutputSessionManagerStats (never called; preserved) on the manager GetGlobalPointer gives: its players
    enumerated again (GetPlayers with no player of its own)."""
    t.o.call(OUTPUT_STATS)
    t.p.probe_sm6_call(None, 35, 0, 0, 0, 0, None, None, None)
    t.stats_runs += 1
    t.check6(what + ' OutputSessionManagerStats', a, m)


def main():
    t = Players()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 12
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 273)
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    sm.read_guids(t)
    for number in range(games):
        game(t, r, number)
    t.p.probe_sm_hooks_clear()
    if len(sys.argv) > 3:
        print('calls', sorted(t.ops.items()), 'logged', sorted((hex(k), v) for k, v in t.sent.items()), t.results)
    finish(True, f'ok: {ll.checks} checks in {games} games ({t.stats_runs} OutputSessionManagerStats, '
                 f'{len(t.ops)} kinds of call), against the original')


if __name__ == '__main__':
    main()
