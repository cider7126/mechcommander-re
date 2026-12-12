"""SessionManager's old connections (MC1-272, N5) against the original x86.

    .venv/bin/python tests/differential/test_session_lobby.py [games] [seed]

Each game (20 by default: SetupLobbyConnection's CreatePlayer keeps 900 messages in the emulator's memory) makes a
manager on both sides (test_session_players.py's), sets the N5 fields (the modem count, the availability checks'
words, oldVersionOfMPlayer, DisabledCallerID, CallerIDChanged) and lists a modem, a TCP/IP and an IPX connection, then
makes random calls: ConnectIPX, EnableDialupNetworking, ConnectModem, ConnectComPort, ModemCallback (with AddModemName),
FindModems, GetModemName, WasLaunchedFromLobby, Dial, CancelDialing, isTCPAvailable, isIPXAvailable, isModemAvailable,
DisableCallerID and ReEnableCallerID. Most games end with SetupLobbyConnection: a lobby's settings (the connection's
flags, the session's description and players, its service provider, the player's name), up to six players already
enumerated, the lobby's and DirectPlay's results. After each: the result, every DirectPlay and lobby call logged (the
compound addresses given, the guaranteed sends with their bytes), the manager (test_session_players.py's state), the
modem names, the N5 fields and globals.

The registry answers "not found" on both sides (the port's win32 layer always does: docs/fixes.md), so the caller id,
dial-up and availability checks run their failure paths. isTCPAvailable answers 1 in the port (FIX (A)): its word is
compared as the original's with that one change. Left out, guarded in the port (docs/fixes.md, tests/test_sessionmanager.cpp):
more than ten modem names, a negative modem index, SetupLobbyConnection joining with no done routine, an unlisted
protocol for SetCurrentConnection.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
import test_linkup_records as lr  # noqa: E402
import test_session_players as sp  # noqa: E402
import test_sessionmanager as sm  # noqa: E402
from original import finish  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32, PI32 = ctypes.POINTER(U8), ctypes.POINTER(U32), ctypes.POINTER(I32)
same = ll.same
END = sp.END

CONNECT_IPX, DIALUP, CONNECT_MODEM, CONNECT_COM = 0x750370, 0x750390, 0x750560, 0x7506d0
MODEM_CB, ADD_MODEM, FIND_MODEMS, GET_MODEM = 0x750890, 0x7508f0, 0x7509d0, 0x750ad0
WAS_LOBBIED, SETUP_LOBBY, DIAL, CANCEL_DIAL = 0x750b60, 0x750c00, 0x751a90, 0x751b50
IS_TCP, IS_IPX, IS_MODEM, DISABLE_CID, REENABLE_CID = 0x755460, 0x755560, 0x755660, 0x74d560, 0x74d6d0
REG_OPEN_KEY = 0x77a000
IID_LOBBY2, IID_DP3 = 0x785ae0, 0x785ba0
OLD_VERSION, CALLER_ID_CHANGED, DISABLED_CALLER_ID = 0x7a3d7c, 0x80a618, 0x80a698
DPERR_BUFFERTOOSMALL, DPERR_NOTLOBBIED = 0x8877001e, 0x8877042e
STORED = 0x188  # the lobby's settings: DPLCONNECTION, DPSESSIONDESC2, DPNAME, the two names of 0x80

SIGNATURES = {
    'probe_sm5_setup': ([], None), 'probe_sm5_enum_others': ([PU32, S, I32], None), 'probe_sm5_dp': ([I32, PU8, U32], None),
    'probe_sm5_lobby': ([PI32, U32, PU32, PU8, S, S], None),
    'probe_sm5_call': ([P, I32, U32, U32, U32, U32, U32, S, S, PU8, S], I32),
    'probe_sm5_state': ([P, PU8, PU32], None), 'probe_sm5_set': ([P, PU32], None),
}


class Lobby(sp.Players):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        for addr in (sp.DISABLE_CID, sp.REENABLE_CID, sp.DIALUP):  # the original's own, as the port's
            o.stub_when[addr] = lambda o: False
        o.stub_import(REG_OPEN_KEY, lambda o: 2, 12)
        self.query_result = 0
        self.address = b''
        self.lobby_results = [DPERR_BUFFERTOOSMALL, 0, 0, 0]
        self.lobby_settings = None
        v = self.dp_vtable
        o.stub_import(v + 0x00, self.dp_query, 12)
        o.stub_import(v + 0x48, self.dp_player_address, 16)
        lv = o.r32(self.lobby)
        o.stub_import(lv + 0x0c, self.lobby_connect, 16)
        o.stub_import(lv + 0x14, self.lobby_enum_address, 20)
        o.stub_import(lv + 0x20, self.lobby_get_settings, 16)
        o.stub_import(lv + 0x30, self.lobby_set_settings, 16)
        self.status = o.code(b'\xc3')
        self.done = o.code(b'\xc3')
        o.stub_function(self.status, lambda o: self.logged([0x51]), 0)
        o.stub_function(self.done, lambda o: self.logged([0x52]), 0)

    def set_enum_others(self, others):
        self.enum_others = others
        ids = (U32 * max(len(others), 1))(*[pid for pid, _ in others])
        self.p.probe_sm5_enum_others(ids, b''.join(name + b'\0' for _, name in others) + b'\0', len(others))

    def dp_enum_players(self, uc, address, size, data):
        """The others, then this machine's player: a routine calling the callback for each, its last result
        returned (stdcall, 20 popped)."""
        o = self.o
        cb = o.arg(2)
        if not (getattr(self, 'enum_others', None) and self.enum_player and cb == sp.ENUM_PLAYERS_CB):
            return super().dp_enum_players(uc, address, size, data)
        self.dp_enum(o, 0x30)
        ctx = o.arg(3)
        code = b''
        for pid, name in self.enum_others + [self.enum_player]:
            dp = o.alloc(16)
            o.write(dp, struct.pack('<4I', 16, 0, self.cstr(name), 0))
            for word in (ctx, 0, dp, 1, pid):
                code += b'\x68' + struct.pack('<I', word)  # push imm32
            code += b'\xb8' + struct.pack('<I', cb) + b'\xff\xd0'  # mov eax, cb; call eax
        code += b'\xc2\x14\x00'  # ret 20
        uc.reg_write(sp.UC_X86_REG_EIP, o.code(code))

    def co_create(self, o):
        if o.arg(3) == IID_LOBBY2:
            o.u32(o.arg(4), self.lobby)
            return 0
        return super().co_create(o)

    def new_dp(self):
        dp = self.o.alloc(4)
        self.o.u32(dp, self.dp_vtable)
        return dp

    def dp_query(self, o):
        self.log += [0x00, int(o.arg(1) == IID_DP3)]
        o.u32(o.arg(2), self.new_dp() if self.query_result == 0 else 0)
        return self.query_result

    def dp_player_address(self, o):
        buf, size = o.arg(2), o.arg(3)
        self.log += [0x48, o.arg(1), int(buf != 0)]
        if not buf:
            o.u32(size, len(self.address))
            return DPERR_BUFFERTOOSMALL
        self.log.append(o.r32(size))
        o.write(buf, self.address)
        return 0

    def lobby_connect(self, o):
        self.log += [0x100c, o.arg(1)]
        result = self.lobby_results[3]
        o.u32(o.arg(2), self.new_dp() if result == 0 else 0)
        return result

    def lobby_enum_address(self, o):
        self.log += [0x1014, int(o.arg(1) == MODEM_CB), o.arg(3), int(o.arg(4) == o.r32(sm.MANAGER))]
        self.log += self.bytes_at(o.arg(2), o.arg(3))
        return 0

    def lobby_get_settings(self, o):
        buf, size = o.arg(2), o.arg(3)
        self.log += [0x1020, o.arg(1), int(buf != 0)]
        if not buf:
            o.u32(size, STORED)
            return self.lobby_results[0]
        self.log.append(int(o.r32(size) == STORED))
        flags, words, guid, session, player = self.lobby_settings
        w = list(words)
        w[12] = buf + 0x88
        o.write(buf, struct.pack('<4I', 0x28, flags, buf + 0x28, buf + 0x78) + guid + struct.pack('<2I', 0, 0))
        o.write(buf + 0x28, struct.pack('<20I', *w))
        o.write(buf + 0x78, struct.pack('<4I', 0x10, 0, buf + 0x108, 0))
        o.write(buf + 0x88, session.ljust(0x80, b'\0'))
        o.write(buf + 0x108, player.ljust(0x80, b'\0'))
        return self.lobby_results[1]

    def lobby_set_settings(self, o):
        c = o.arg(3)
        desc = o.r32(c + 8)
        self.log += [0x1030, o.arg(1), o.arg(2), o.r32(c + 4), o.r32(desc + 4), o.r32(desc + 0x28)]
        return self.lobby_results[2]

    def set_n5_dp(self, query, address):
        self.query_result, self.address = query, address
        self.p.probe_sm5_dp(ctypes.c_int32(query).value, (U8 * max(len(address), 1))(*address), len(address))

    def set_lobby(self, results, flags, words, guid, session, player):
        self.lobby_results = results
        self.lobby_settings = (flags, words, guid, session, player)
        self.p.probe_sm5_lobby((I32 * 4)(*[ctypes.c_int32(x).value for x in results]), flags, (U32 * 20)(*words),
                               (U8 * 16)(*guid), session, player)


def n5_state(t, a):
    o = t.o
    words = [o.r32(a + 0xb9c)] + [o.r32(a + 0xd0 + 4 * i) for i in range(6)]
    words += [o.r32(OLD_VERSION), o.r32(DISABLED_CALLER_ID)] + [o.r32(CALLER_ID_CHANGED + 4 * i) for i in range(6)]
    words.append(o.r32(a + 0x140))
    return o.read(a + 0x144, 0xa00), words


def check5(t, what, a, m):
    t.check6(what, a, m)
    names, words = n5_state(t, a)
    port_names, port_words = (U8 * 0xa00)(), (U32 * 16)()
    t.p.probe_sm5_state(m, port_names, port_words)
    same(what + ' modem names', names, bytes(port_names))
    same(what + ' N5 fields', words, list(port_words))


def set_n5(t, r, a, m):
    o = t.o
    words = [r.randrange(4)] + [r.choice([0, 0, 1]) for _ in range(6)] + [r.randrange(2), r.randrange(2)]
    words += [r.randrange(2) for _ in range(6)]
    o.u32(a + 0xb9c, words[0])
    for i in range(6):
        o.u32(a + 0xd0 + 4 * i, words[1 + i])
        o.u32(CALLER_ID_CHANGED + 4 * i, words[9 + i])
    o.u32(OLD_VERSION, words[7])
    o.u32(DISABLED_CALLER_ID, words[8])
    t.p.probe_sm5_set(m, (U32 * 15)(*words))


def call5(t, a, m, op, orig_addr, orig_args, args=(), text=None, text2=None, data=None, ecx=True, out=None):
    t.ops[op] = t.ops.get(op, 0) + 1
    args = list(args) + [0] * (5 - len(args))
    port_out = ctypes.create_string_buffer(0x100) if out is not None else None
    port = t.p.probe_sm5_call(m, op, *[x & 0xffffffff for x in args], text, text2,
                              (U8 * 16)(*data) if data is not None else None, port_out)
    orig = t.o.call(orig_addr, ecx=a if ecx else 0, stack_args=tuple(orig_args))
    if out is not None:
        return orig, port & 0xffffffff, port_out.raw
    return orig, port & 0xffffffff


def modem_names(r, room):
    names = []
    for _ in range(r.randrange(0, room + 1)):
        names.append(lr.text_bytes(r, r.choice([2, 5, 12, 0x3e, 0x3f, 0x50])))
    if r.random() < 0.3:
        names.append(lr.text_bytes(r, r.choice([0, 1])))  # (a name under two letters ends the list)
    return b''.join(n + b'\0' for n in names)


def compound(r, guids):
    """A compound address of modem names and others, as DirectPlay gives it."""
    b = b''
    count = r.randrange(0, 4)
    for _ in range(count):
        guid = r.choice(guids)
        data = modem_names(r, 3)
        b += guid + struct.pack('<I', len(data)) + data
    return struct.pack('<I', count) + b


def step(t, r, a, m, w, guids):
    o, p = t.o, t.p
    k = r.randrange(16)
    t.set_dp(r.choice([0, 0, 0, 0x88770082]), 0x4000)
    result = r.choice([0, 0, 0x88770082])
    t.init_result = result
    p.probe_sm_init_result(result)
    t.connection = b''
    p.probe_sm5_call(m, 18, 0, 0, 0, 0, 0, None, None, None, None)
    if k == 0:
        # (the recreate path reads a freed buffer in the original: tests/test_dpobject.cpp)
        if o.r32(a + 4 + 8) == 0:  # (no IPX listed: the original gives DirectPlay no buffer, guarded in the port)
            sm.add_connections(t, a, m, r.randrange(1 << 16))
        o.u32(a + 0xb0, 0xffffffff)
        p.probe_sm_set_type(m, -1)
        call5(t, a, m, 0, CONNECT_IPX, ())
    elif k == 1:
        autodial = r.choice([0, 1, r.randrange(1 << 32)])
        orig, port = call5(t, a, m, 1, DIALUP, (autodial,), (autodial,), ecx=False)
        same(w + ' EnableDialupNetworking', orig, port)
    elif k == 2:
        phone = r.choice([b'', b'555-1234', lr.text_bytes(r, 40)])
        modem = r.choice([None, b'', b'x', b'Modem 1', lr.text_bytes(r, 70)])
        orig, port = call5(t, a, m, 2, CONNECT_MODEM, (t.cstr(phone), t.cstr(modem) if modem is not None else 0),
                           text=phone, text2=modem)
        same(w + ' ConnectModem', orig, port)
    elif k == 3:
        com = [r.choice([1, 2, r.randrange(1 << 32)]), r.choice([9600, 57600]), r.randrange(3), r.randrange(5),
               r.randrange(4)]
        orig, port = call5(t, a, m, 3, CONNECT_COM, com, com)
        same(w + ' ConnectComPort', orig, port)
    elif k == 4:
        guid = r.choice(guids)
        room = max(0, 9 - o.r32(a + 0xb9c))  # (past ten: the original writes past its table, guarded in the port)
        names = modem_names(r, min(room, 4))
        if room == 0:
            names = b''
        ctx = r.randrange(2)
        g = o.alloc(16)
        o.write(g, guid)
        data = o.alloc(len(names) + 1)
        o.write(data, names + b'\0')
        port = p.probe_sm5_call(m, 4, len(names), ctx, 0, 0, 0, names + b'\0', None, (U8 * 16)(*guid), None)
        orig = o.call(MODEM_CB, stack_args=(g, len(names), data, a if ctx else 0))
        t.ops[4] = t.ops.get(4, 0) + 1
        same(w + ' ModemCallback', orig, port & 0xffffffff)
    elif k == 5:
        if o.r32(a + 0xac):
            return
        t.set_n5_dp(0, compound(r, guids) if r.random() < 0.8 else b'')
        orig, port = call5(t, a, m, 5, FIND_MODEMS, ())
        same(w + ' FindModems', orig, port)
    elif k == 6:
        for i in range(11):
            orig, port, text = call5(t, a, m, 6, GET_MODEM, (i,), (i,), out=True)
            same(f'{w} GetModemName {i}', [int(orig != 0), o.read(orig, 0x100).split(b'\0')[0] if orig else b''],
                 [port, text.split(b'\0')[0] if port else b''])
    elif k == 7:
        t.lobby_results = [r.choice([DPERR_NOTLOBBIED, DPERR_BUFFERTOOSMALL, 0, 0x80004005]), 0, 0, 0]
        t.set_lobby(t.lobby_results, 0, [0] * 20, bytes(16), b'', b'')
        orig, port = call5(t, a, m, 7, WAS_LOBBIED, ())
        same(w + ' WasLaunchedFromLobby', orig, port)
    elif k == 8:
        if r.random() < 0.5:
            o.u32(a + 0xb0, 8)
            p.probe_sm_set_type(m, 8)
        orig, port = call5(t, a, m, 9, DIAL, ())
        same(w + ' Dial', orig, port)
    elif k == 9:
        call5(t, a, m, 10, CANCEL_DIAL, ())
    elif k == 10:
        asked = o.r32(a + 0xe0)
        orig, port = call5(t, a, m, 11, IS_TCP, ())
        if asked:
            same(w + ' isTCPAvailable', orig, port)
        else:  # FIX (A): the port answers 1, the original 0 with no registry; kept in +0xe4 as the port's
            same(w + ' isTCPAvailable', [orig, port], [0, 1])
            o.u32(a + 0xe4, 1)
    elif k == 11:
        orig, port = call5(t, a, m, 12, IS_IPX, ())
        same(w + ' isIPXAvailable', orig, port)
    elif k == 12:
        if o.r32(a + 0xac):
            return
        t.set_n5_dp(0, compound(r, guids))
        orig, port = call5(t, a, m, 13, IS_MODEM, ())
        same(w + ' isModemAvailable', orig, port)
    elif k == 13:
        call5(t, a, m, 14, DISABLE_CID, (), ecx=False)
    elif k == 14:
        call5(t, a, m, 15, REENABLE_CID, (), ecx=False)
    else:
        set_n5(t, r, a, m)
    port_connection = (U8 * 512)()
    n = p.probe_sm_connection(port_connection)
    same(w + ' connection given', t.connection, bytes(port_connection[:n]))
    check5(t, w, a, m)


def lobby(t, r, a, m, what, guids):
    o, p = t.o, t.p
    players = r.choice([0, 0, 1, 3, 5, 6])
    ids = r.sample(sp.PLAYER_IDS[:8], players)
    for pid in ids:
        name = lr.text_bytes(r, r.choice([0, 3, 12]))
        dp = o.alloc(16)
        o.write(dp, struct.pack('<4I', 16, 0, t.cstr(name), 0))
        orig, port = sp.call(t, a, m, what, 0, sp.ENUM_PLAYERS_CB, (pid, 1, dp, 0, a), pid, 1, 0, 1, name,
                             orig_ecx=False)
        same(what + ' player enumerated', orig, port)
    flags = r.choice([0, 2, 2, 3, 0x10])
    words = sp.pick_session_desc(r, guids)
    words[10] = r.choice([0, 2, 6, 6, 6, 6, 7, 0xffffffff])
    sps = list(sm.SP_GUIDS.values()) + [bytes(r.randrange(256) for _ in range(16))]
    results = [r.choice([DPERR_BUFFERTOOSMALL] * 6 + [0, DPERR_NOTLOBBIED]), 0, 0, r.choice([0] * 7 + [0x88770082])]
    session = lr.text_bytes(r, r.choice([0, 5, 0x3f, 0x50]))
    player = lr.text_bytes(r, r.choice([0, 3, 12, 0x7e]))
    t.set_lobby(results, flags, words, r.choice(sps), session, player)
    t.set_n5_dp(r.choice([0] * 7 + [0x80004002]), b'')
    t.set_dp(r.choice([0] * 7 + [0x88770082]), 0x4000)
    others = r.sample(sp.PLAYER_IDS[:8], r.choice([0, 0, 1, 2, 3, 5, 6]))
    t.set_enum_others([(pid, lr.text_bytes(r, r.choice([0, 3, 12]))) for pid in others])
    t.set_enum_player((0x4000, b'me'))  # (unreported, the server's SendSystemInformation writes through 0)
    status = r.randrange(2)
    done = 1 if not flags & 2 else r.randrange(2)  # (a joiner with no done routine: the original calls 0)
    if o.r32(o.r32(a + 0x44) + 4) < 40:
        t.fill_queue(a, m, 900000 + 1000 * players, 100)
    orig, port = call5(t, a, m, 8, SETUP_LOBBY, (t.status if status else 0, t.done if done else 0), (status, done))
    same(what + ' SetupLobbyConnection', orig, port)
    t.set_enum_others([])
    t.count(hex(orig) if orig else f'0 {"hosted" if o.r32(a + 0x130) else "joined"} with {o.r32(a + 0x2c)}')
    check5(t, what + ' lobby', a, m)
    if not o.r32(a + 0x13c):  # (more than six players allowed: the original returns with no DirectPlay)
        o.u32(a + 0x13c, t.new_dp())
        p.probe_sm5_call(m, 17, 0, 0, 0, 0, 0, None, None, None, None)


def game(t, r, number, guids):
    o, p = t.o, t.p
    p.probe_sm6_fresh_heap()
    a, m = sm.make(t, r, 300 + number)
    what = f'game {number}'
    t.check6(what + ' made', a, m)
    sm.add_connections(t, a, m, 1000 * number)
    t.fill_queue(a, m, 100000 * (number + 1), 300)
    set_n5(t, r, a, m)
    check5(t, what + ' set', a, m)
    for i in range(r.randrange(20, 50)):
        step(t, r, a, m, f'{what} step {i}', guids)
    if not o.r32(a + 0xac):
        lobby(t, r, a, m, what, guids)
    if o.r32(a + 0xc8) and o.r32(a + 0xac):
        sp.call(t, a, m, what + ' leaving', 15, sp.LEAVE, ())
        check5(t, what + ' left', a, m)
    sm.destroy(t, a, m)
    t.check(what + ' gone')
    out = (U32 * 65536)()
    n = t.p.probe_sm6_log(out, 65536)
    same(what + ' gone calls', t.log, list(out[:n]))
    t.log = []


def main():
    t = Lobby()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 272)
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    t.p.probe_sm5_setup()
    sm.read_guids(t)
    guids = [t.o.read(0x785a10, 16)] * 3 + [t.o.read(0x785a30, 16), bytes(range(16))]  # DPAID_Modem, DPAID_Phone
    for number in range(games):
        game(t, r, number, guids)
    t.p.probe_sm_hooks_clear()
    if len(sys.argv) > 3:
        print('calls', sorted(t.ops.items()), 'results', t.results)
    finish(True, f'ok: {ll.checks} checks in {games} games ({len(t.ops)} kinds of call, lobby results '
                 f'{sorted(t.results.items())}), against the original')


if __name__ == '__main__':
    main()
