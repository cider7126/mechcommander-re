"""MultiPlayer, the game side of a session (MC1-275, N8), against the original x86.

    .venv/bin/python tests/differential/test_multiplayer.py [games] [seed]

Each game makes a SessionManager on both sides (test_session_messages.py's harness: DirectPlay, the clocks and the
LinkUp heap stood in for) and a MultiPlayer over it (the original's block at MPlayer 0x7a9e2c), then makes random
calls: the three inits (the manager made or found, the callbacks, prefs.cfg's frequencies, the Multiplayer block of a
FIT file), numPlayers, setupLobbyGame, connectIPX and connectInternet, createSession and joinSession, sendToHost,
setServer, the players and the teams (playersInSession, playersOnHomeTeam and EnemyTeam, isMyTeammate,
allPlayersCheckedIn), switchServers, playerLeftGame, leaveSession, resetForNewGame, initStartupParameters, the system
callback (a player made, one leaving, one added to a group, the session lost), the application callback on every
kind, handleLocalPlayerRemoved, the file callbacks; a game ends in destroy or LostConnectionDialogExit. After each:
the DirectPlay calls and the stand-ins' calls in order, the manager (test_session_players.py), MultiPlayer's words,
rosters and names, the globals, the asserts.

Stood in for on both sides, logged: the N9 to N11 handlers and sends, Logistics' handlers (M2b), SessionScreen's
someoneCheckedIn, Logistics::destroyMultiplayer, SetupLobbyConnection (N5), cLoadString (the exe's strings, both),
and FitIniFile in the original (the port reads real files with the same keys). Logistics' screens and its dialog run
in the original against stand-ins whose calls are checked against what the port does (the port's own run of them is
tests/test_gui.cpp gui_multiplayer_dialogs); Mission::EndScenario likewise. Left out, guarded in the port
(docs/fixes.md, tests/test_multiplayer_bounds.cpp): a player number outside 0 to 5, a leaving player not found, no
mission or Logistics, more than 24 movers; killTheGame (tests/test_multiplayer_bounds.cpp).
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
import test_linkup_records as lr  # noqa: E402
import test_session_messages as tm  # noqa: E402
import test_session_players as sp  # noqa: E402
import test_sessionmanager as sm  # noqa: E402
from fastfiles import scratch  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP  # noqa: E402
from original import exe_path, finish  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32 = ctypes.POINTER(U8), ctypes.POINTER(U32)
same = ll.same
END = 0xffffffff
items = sp.items

# MultiPlayer and the free functions
INIT0, INIT3, INIT_FREQ, INIT_FIT, NUM_PLAYERS, SETUP_LOBBY = 0x604ec0, 0x604f20, 0x605110, 0x6053f0, 0x6057d0, 0x605810
CONNECT_IPX, CONNECT_INET, CREATE, JOIN, SEND_HOST, SET_SERVER = 0x6061d0, 0x606200, 0x606230, 0x6064a0, 0x606620, 0x606d30
IN_SESSION, HOME, ENEMY, TEAMMATE, ALL_IN, SWITCH, LEFT = 0x608690, 0x6086c0, 0x608700, 0x608740, 0x6087f0, 0x6088f0, 0x608960
LEAVE, RESET, STARTUP, DESTROY = 0x608fc0, 0x608fe0, 0x6091c0, 0x609400
SYS_CREATE, SYS_ADD, APP_NEW_SERVER, LOST_EXIT, LOCAL_REMOVED = 0x601cf0, 0x601d70, 0x601e80, 0x604280, 0x604300
SYS_CB, APP_CB, FILE_SENT, FILE_RECEIVED, MP_DELETE = 0x604560, 0x6046a0, 0x604e20, 0x604e30, 0x604e80
MP_VTABLE = 0x77a3c8
# globals
MPLAYER, NUM_LAN, IS_MP_GAME, BAD_SESSION, PREPARED, LAST_CONNECTION = (0x7a9e2c, 0x7a9e14, 0x7a9e0c, 0x7a9e10,
                                                                      0x7a9e28, 0x7a9dd0)
WHACK, TO_RESULTS, STARTUP_PAK, GLOBAL_LOG, MISSION, SCENARIO, FREQS, SYSTEM_HEAP = (0x808664, 0x80878c, 0x7ab210,
                                                                                    0x808634, 0x8087a8, 0x809404,
                                                                                    0x7a9e18, 0x7aaf8c)
# stood in for
GETCWD, INIT_HEAP, DESTROY_HEAP, LOBBY_CONNECTION, CLOADSTRING = 0x7783ff, 0x74d810, 0x74d8c0, 0x750c00, 0x75aa30
SHOW_STATUS, DESTROY_STATUS, APP_CHAT = 0x601070, 0x601190, 0x601df0
HANDLERS = (0x601ea0, 0x601f90, 0x6020f0, 0x602190, 0x6023b0, 0x602590, 0x6025b0, 0x603040, 0x6031a0, 0x603270,
            0x603440, 0x603590, 0x603650, 0x603730, 0x6038a0, 0x603b20, 0x603f80, 0x6021b0, 0x604070, 0x604160,
            0x6041c0, 0x604200, 0x602260, 0x602380, 0x6022b0, 0x602330)
SEND_CHAT, SEND_SETUP, SEND_START = 0x606690, 0x6068b0, 0x606f70
DEPLOY, REMOVE_FORCE, PREPARE, LOST_PLAYER, CHECKED_IN, DESTROY_MP = (0x6fdbd0, 0x6fde30, 0x6fe670, 0x6fe570, 0x70ef90,
                                                                      0x6f0b60)
SHOW_LOG_SCREEN, END_SCENARIO, KILL = 0x6f1a20, 0x72bc20, 0x758d50
SET_TEXT, SET_TWO, ACTIVATE, SET_EXEC, UP_PICTURE, DOWN_PICTURE = 0x6e0c50, 0x6e0d90, 0x6e0b20, 0x615880, 0x6e4600, 0x6e4870
FIT_CTOR, FIT_DTOR, FIT_OPEN, FIT_CLOSE, FIT_SEEK = 0x649090, 0x6490d0, 0x649ed0, 0x649f50, 0x649f70
FIT_FLOAT, FIT_LONG, FIT_BOOL, FIT_ULONG, FIT_STRING = 0x64a050, 0x64a190, 0x64a2c0, 0x64a640, 0x64aa30
FIT_NOT_FOUND, FIT_NO_BLOCK, NOT_LOBBIED = 0xfada0009, 0xfada0000, 0x8877042e

# MultiPlayer's words compared (probe_mp_state), by the original's offset
WORDS = ([0x0c, 0x10, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30, 0x2e4, 0x2e8, 0x2ec, 0x2f0, 0x2f4, 0x2f8] +
         [0x39c + 4 * i for i in range(12)] + [0x3cc, 0x3d0, 0x3d4] + [0x3d8 + 4 * i for i in range(12)] +
         [0x414, 0x418, 0x41c, 0x420, 0x424, 0x428, 0x42c, 0x430, 0x434, 0x438, 0x143c])
SETTABLE = [w for w in WORDS if w not in (0x418, 0x424, 0x434)]

SIGNATURES = {
    'probe_mp_setup': ([], None), 'probe_mp_lobby_result': ([U32], None), 'probe_mp_new': ([P], P),
    'probe_mp_delete': ([P], None), 'probe_mp_manager': ([P], P), 'probe_mp_set_manager': ([P, P], None),
    'probe_mp_set': ([P, U32, U32], None), 'probe_mp_names': ([P, S, S], None),
    'probe_mp_state': ([P, PU32, PU32, I32], I32), 'probe_mp_world': ([I32, PU32], None),
    'probe_mp_callbacks': ([P], I32), 'probe_mp_call': ([P, I32, U32, U32, S, S, P, PU8], I32),
    'probe_mp_unmake': ([], None), 'probe_load_strings': ([S], I32), 'probe_cloadstring': ([U32, S, I32], I32),
    'probe_sm_connection': ([PU8], I32), 'probe_sm_set_type': ([P, I32], None),
    'probe_mp_enum_sessions': ([PU32, S], None), 'probe_mp_group_step': ([U32], None),
}


class Net(tm.Messages):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        same('strings', self.p.probe_load_strings(str(exe_path()).encode()), 1)
        o = self.o
        self.only = []  # the original's calls into Logistics' screens, its dialog and the mission
        self.lobby_result = 0
        self.fit = {}  # FitIniFile in the original: name -> value (absent: not found)
        self.fit_open = self.fit_block = False
        o.u32(SYSTEM_HEAP, o.alloc(0x40))
        # Logistics, its four screens, its dialog and the dialog's first button
        self.logistics = o.alloc(0x1900)
        self.screens = [0]
        for i in range(3):
            screen, table = o.alloc(0x10), o.alloc(0x200)
            o.u32(screen, table)
            show = o.code(b'\xc3')
            o.stub_function(show, (lambda k: lambda o_: (self.only.extend(['show', k, o_.arg(0)]), 0)[1])(i + 1), 4)
            o.u32(table + 0xfc, show)
            self.screens.append(screen)
        self.dialog, self.button, self.callback = o.alloc(0x500), o.alloc(0x500), o.alloc(0x40)
        table = o.alloc(0x200)
        o.u32(self.button, table)
        for slot, fn in ((0x144, lambda o_: self.callback), (0x40, lambda o_: (self.only.append('draw'), 0)[1])):
            at = o.code(b'\xc3')
            o.stub_function(at, fn, 0)
            o.u32(table + slot, at)
        o.u32(self.dialog + 0x4d8, self.button)
        o.u32(self.logistics + 0x18a8, self.dialog)
        self.mission, self.scenario, self.pak = o.alloc(0x100), o.alloc(0x400), o.alloc(16)
        o.write(self.pak, b'startup.pak\0')
        # the stand-ins
        o.stub_function(GETCWD, self.getcwd)
        o.stub_function(INIT_HEAP, lambda o_: 0)
        o.stub_function(DESTROY_HEAP, lambda o_: 0)
        o.stub_function(MP_DELETE, lambda o_: 0)
        o.stub_function(LOBBY_CONNECTION, self.lobby_connection, 8)
        o.stub_function(CLOADSTRING, self.load_string)
        o.stub_function(APP_CHAT, lambda o_: self.logged0([APP_CHAT, o_.r32(o_.arg(0) + 0xc), int(o_.arg(1) != 0)]))
        for at in HANDLERS:
            o.stub_function(at, (lambda k: lambda o_: self.logged0([k, o_.arg(0), o_.r32(o_.arg(1))]))(at))
        o.stub_function(SEND_CHAT, lambda o_: self.logged0([SEND_CHAT, o_.arg(0)] + self.text_at(o_.arg(1))), 8)
        o.stub_function(SEND_SETUP, lambda o_: self.logged0([SEND_SETUP] + [o_.arg(i) for i in range(6)]), 24)
        o.stub_function(SEND_START, lambda o_: self.logged0([SEND_START, int(o_.arg(0) == o_.ecx + 0x39c)] +
                                                            self.text_at(o_.arg(1))), 8)
        for at in (DEPLOY, REMOVE_FORCE):
            o.stub_function(at, (lambda k: lambda o_: self.logged0([k, o_.arg(0), o_.r32(o_.arg(1))]))(at), 8)
        o.stub_function(PREPARE, lambda o_: self.logged0([PREPARE]), 0)
        o.stub_function(LOST_PLAYER, lambda o_: self.logged0([LOST_PLAYER, o_.arg(0), o_.arg(1)]), 8)
        o.stub_function(CHECKED_IN, lambda o_: self.logged0([CHECKED_IN]), 0)
        o.stub_function(DESTROY_MP, lambda o_: self.logged0([DESTROY_MP]), 0)
        o.stub_function(SHOW_LOG_SCREEN, lambda o_: (self.only.extend(['showLogScreen', o_.arg(0), o_.arg(1)]), 0)[1], 8)
        o.stub_function(END_SCENARIO, lambda o_: (self.only.append('EndScenario'), 0)[1], 0)
        o.stub_function(KILL, lambda o_: same('killTheGame reached', 1, 0))
        o.stub_function(SET_TEXT, lambda o_: (self.only.extend(['setText', self.text(o_.arg(0))]), 0)[1], 4)
        o.stub_function(SET_TWO, lambda o_: (self.only.extend(['setTwoButton', o_.arg(0)]), 0)[1], 4)
        o.stub_function(ACTIVATE, lambda o_: (self.only.append('activate'), 0)[1], 0)
        o.stub_function(SET_EXEC, lambda o_: (self.only.extend(['setExec', o_.arg(0)]), 0)[1], 4)
        o.stub_function(UP_PICTURE, lambda o_: (self.only.extend(['up', self.text(o_.arg(0))]), 0)[1], 4)
        o.stub_function(DOWN_PICTURE, lambda o_: (self.only.extend(['down', self.text(o_.arg(0))]), 0)[1], 4)
        o.stub_function(FIT_CTOR, lambda o_: o_.ecx, 0)
        o.stub_function(FIT_DTOR, lambda o_: 0, 0)
        o.stub_function(FIT_CLOSE, lambda o_: 0, 0)
        o.stub_function(FIT_OPEN, lambda o_: 0 if self.fit_open else 0xfada0001, 12)
        o.stub_function(FIT_SEEK, lambda o_: 0 if self.fit_open and self.fit_block else FIT_NO_BLOCK, 4)
        for at, pack in ((FIT_FLOAT, '<f'), (FIT_LONG, '<i'), (FIT_BOOL, '<i'), (FIT_ULONG, '<I')):
            o.stub_function(at, (lambda k: lambda o_: self.fit_read(o_, k))(pack), 8)
        o.stub_function(FIT_STRING, self.fit_string, 12)
        # CreateGroup: each group its own id (as DirectPlay's)
        self.p.probe_mp_group_step(3)
        create_group = self.dp_create_group
        o.stub_import(self.dp_vtable + 0x14, lambda o_: (create_group(o_), setattr(self, 'next_id', self.next_id + 3),
                                                           self.dp_result)[2], 24)
        # EnumSessions: logged, then each found session through the callback (a thunk making the stdcall calls)
        self.found = []
        enum_sessions = o.code(b'\xc3')
        o.u32(self.dp_vtable + 0x34, enum_sessions)
        o.uc.hook_add(UC_HOOK_CODE, self.enum_sessions, begin=enum_sessions, end=enum_sessions)

    def enum_sessions(self, uc, address, size, data):
        o = self.o
        result = self.dp_enum_sessions(o)
        callback, context = o.arg(3), o.arg(4)
        code = b''
        for words, name in self.found:
            desc = o.alloc(0x50)
            ow = list(words)
            ow[12] = self.cstr(name)
            o.write(desc, struct.pack('<20I', *ow))
            wait = o.alloc(4)
            code += b'\x68' + struct.pack('<I', context) + b'\x6a\x00' + b'\x68' + struct.pack('<I', wait)
            code += b'\x68' + struct.pack('<I', desc) + b'\xb8' + struct.pack('<I', callback) + b'\xff\xd0'
        code += b'\xb8' + struct.pack('<I', result & 0xffffffff) + b'\xc2\x18\x00'
        uc.reg_write(UC_X86_REG_EIP, o.code(code))

    def find_sessions(self, found):
        self.found = found
        self.p.probe_mp_enum_sessions(None, None)
        for words, name in found:
            self.p.probe_mp_enum_sessions((U32 * 20)(*words), name)

    def logged0(self, words):
        self.log += [w & 0xffffffff for w in words]
        return 0

    def getcwd(self, o):
        o.write(o.arg(0), os.getcwd().encode()[:o.arg(1) - 1] + b'\0')
        return o.arg(0)

    def lobby_connection(self, o):
        self.log += [LOBBY_CONNECTION, 1 if o.arg(0) == SHOW_STATUS else 2 if o.arg(0) else 0,
                     1 if o.arg(1) == DESTROY_STATUS else 2 if o.arg(1) else 0]
        return self.lobby_result

    def set_lobby(self, result):
        self.lobby_result = result
        self.p.probe_mp_lobby_result(result)

    def load_string(self, o):
        buf = ctypes.create_string_buffer(0x400)
        n = self.p.probe_cloadstring(o.arg(1), buf, ctypes.c_int32(o.arg(3)).value)
        o.write(o.arg(2), buf.raw[:max(n, 0)] + b'\0')
        return max(n, 0)

    def string(self, n):
        buf = ctypes.create_string_buffer(0x400)
        self.p.probe_cloadstring(n, buf, 0xfe)
        return buf.value.decode('latin1')

    def fit_read(self, o, pack):
        key = self.text(o.arg(0))
        if not self.fit_block or key not in self.fit:
            o.write(o.arg(1), bytes(4))
            return FIT_NOT_FOUND
        o.write(o.arg(1), struct.pack(pack, self.fit[key]))
        return 0

    def fit_string(self, o):
        key = self.text(o.arg(0))
        if not self.fit_block or key not in self.fit:
            return FIT_NOT_FOUND
        o.write(o.arg(1), self.fit[key] + b'\0')
        return 0


def write_fit(t, path, keys, kinds, opened=True, block=True):
    """The port's file (or none) and the original's stand-in, with the same keys."""
    t.fit, t.fit_open, t.fit_block = dict(keys), opened, opened and block
    if not opened:
        if os.path.exists(path):
            os.remove(path)
        return
    lines = ['FITini', '[Multiplayer]' if block else '[Other]']
    for key, value in keys.items():
        kind = kinds[key]
        if kind == 'b':
            lines.append(f'b {key} = {"TRUE" if value else "FALSE"}')
        elif kind == 'st':
            lines.append(f'st {key} = "{value.decode()}"')
        else:
            lines.append(f'{kind} {key} = {value}')
    lines.append('FITend')
    Path(path).write_bytes(('\r\n'.join(lines) + '\r\n').encode())


FREQ_VALUES = [-1.0, 0.0, 0.25, 0.5, 2.5, 5.0, 5.5, 9.0]
FREQ_KEYS = ('MoverUpdateFrequency', 'TurretUpdateFrequency', 'WorldStateUpdateFrequency')


def pick_prefs(t, r):
    keys = {k: r.choice(FREQ_VALUES) for k in FREQ_KEYS if r.random() < 0.6}
    write_fit(t, 'prefs.cfg', keys, {k: 'f' for k in FREQ_KEYS}, opened=r.random() < 0.9, block=r.random() < 0.85)


# --- the original's side
def mp_state(t, mp):
    o = t.o
    out = [int(o.r32(mp + 4) != 0), int(o.r32(mp + 8) != 0)]
    for w in WORDS:
        out.append(o.r32(mp + w) & 0xffff if w in (0x41c, 0x428) else o.r32(mp + w))
    out += [int(o.r32(mp + 0x64 + 4 * i) != 0) for i in range(24)]
    out += [int(o.r32(mp + 0xc4 + 4 * i) != 0) for i in range(72)]
    for at in (0x2fc, 0x34c):
        text = o.read(mp + at, 0x50)
        out += list(text.split(b'\0')[0]) + [END]
    chat = o.r32(mp + 0x408)
    out.append(1 if chat == APP_CHAT else 2 if chat else 0)
    return out


def world_words(t):
    o, lg = t.o, t.logistics
    screen = {s: i for i, s in enumerate(t.screens) if s}
    w = [o.r32(NUM_LAN), o.r32(IS_MP_GAME), o.r32(BAD_SESSION), o.r32(PREPARED), o.r32(LAST_CONNECTION), o.r32(WHACK),
         o.r32(TO_RESULTS), int(o.r32(STARTUP_PAK) != 0), int(o.r32(GLOBAL_LOG) != 0)]
    w += [screen.get(o.r32(lg + off), 9 if o.r32(lg + off) else 0) for off in (0x4b4, 0x4b8, 0x4cc, 0x4d4)]
    w += [o.r32(lg + 0x224), o.r32(lg + 0xc), int(o.r32(MISSION) != 0), o.r32(t.mission + 0x44)]
    w += [o.r32(t.scenario + 0x29c) if o.r32(SCENARIO) else END]
    w += [o.r32(FREQS + 4 * i) for i in range(3)]
    return w


def set_world(t, w, port_w=None):
    o, lg = t.o, t.logistics
    for at, v in zip((NUM_LAN, IS_MP_GAME, BAD_SESSION, PREPARED, LAST_CONNECTION, WHACK, TO_RESULTS), w):
        o.u32(at, v & 0xffffffff)
    o.u32(STARTUP_PAK, t.pak if w[7] else 0)
    o.u32(GLOBAL_LOG, lg if w[8] else 0)
    for off, v in zip((0x4b4, 0x4b8, 0x4cc, 0x4d4), w[9:13]):
        o.u32(lg + off, t.screens[v])
    o.u32(lg + 0x224, w[13] & 0xffffffff)
    o.u32(lg + 0xc, w[14] & 0xffffffff)
    o.u32(MISSION, t.mission if w[15] else 0)
    o.u32(t.mission + 0x44, w[16])
    o.u32(SCENARIO, t.scenario if w[17] != END else 0)
    if w[17] != END:
        o.u32(t.scenario + 0x29c, w[17])
    for i in range(3):
        o.u32(FREQS + 4 * i, w[18 + i])
    t.p.probe_mp_world(1, (U32 * 21)(*[v & 0xffffffff for v in (port_w or w)]))


def port_world(t):
    w = (U32 * 21)()
    t.p.probe_mp_world(0, w)
    return list(w)


def check(t, what, a, m, mp, pm, skip=(), manager=True):
    """After a call: the logs, the manager, MultiPlayer and the globals (skip: world words a call leaves apart)."""
    if manager:
        t.check6(what, a, m)
    else:
        out = (U32 * 65536)()
        n = t.p.probe_sm6_log(out, 65536)
        same(what + ' calls', t.log, list(out[:n]))
        t.log = []
        t.check(what)
    if mp is not None:
        offsets = (U32 * len(WORDS))(*WORDS)
        out = (U32 * 4096)()
        n = t.p.probe_mp_state(pm, out, offsets, len(WORDS))
        orig, port = mp_state(t, mp), list(out[:n])
        if orig != port:
            names = ['manager', 'buffer'] + [hex(w) for w in WORDS]
            at = next(i for i, (x, y) in enumerate(zip(orig + [None], port + [None])) if x != y)
            same(f'{what} MultiPlayer at {names[at] if at < len(names) else at}', orig[at:at + 6], port[at:at + 6])
    orig, port = world_words(t), port_world(t)
    for i in skip:
        orig[i] = port[i] = 0
    same(what + ' globals', orig, port)
    same(what + ' original only', t.only, [])


def call(t, op, addr, args, mp, pm, a_=0, b=0, text=None, text2=None, msg=(0, None), data=None, ecx=True):
    o = t.o
    t.ops[op] = t.ops.get(op, 0) + 1
    buf = (U8 * max(len(data or b''), 1))(*(data or b''))
    port = t.p.probe_mp_call(pm, op, a_ & 0xffffffff, b & 0xffffffff, text, text2, msg[1], buf)
    orig = o.call(addr, ecx=mp if ecx else 0, stack_args=tuple(args))
    return orig, port & 0xffffffff


def removed_world(t, r, w):
    """handleLocalPlayerRemoved: the original reads Logistics and calls the mission, the port has neither (its
    FIX (A) guards); the current screen is the main one on both so what the original sets is already so."""
    w = list(w)
    w[8], w[15] = 1, 1
    w[9] = w[11] = r.choice([1, 2, 3])
    w[13] = 1
    pw = list(w)
    pw[8], pw[15] = 0, 0
    set_world(t, w, pw)
    return (8, 15)


def check_removed(t, what, before_prepared, before_held):
    tail = ['setText', t.string(0x369), 'setTwoButton', 0, 'setExec', LOST_EXIT, 'up', 'bh_okay.tga', 'down',
            'bg_okay.tga', 'draw', 'activate']
    if before_prepared == 0 and before_held == 0:
        head = ['show', t.only[1] if len(t.only) > 1 else 0, 0, 'showLogScreen', 1, 1]
    else:
        head = ['EndScenario']
    same(what + ' the original\'s screens and dialog', t.only, head + tail)
    same(what + ' dialog routine and button', [t.o.r32(t.dialog + 0x4c8), t.o.r32(t.button + 0x4d4)], [0, 0])
    t.only = []
    t.count('handleLocalPlayerRemoved ' + ('in logistics' if head[0] == 'show' else 'in a mission'))


def random_world(t, r):
    w = [r.choice([0, 1, 2, 5]), r.randrange(2), r.randrange(0, 9), r.randrange(2), r.choice([0, 1, 2, 0x10]),
         r.randrange(2), r.choice([0, 0, 0, 1]), r.randrange(2), 1]
    w += [r.choice([1, 2, 3]), r.choice([0, 1, 2]), r.choice([1, 2, 3]), r.choice([0, 2, 3]), r.randrange(9),
          r.choice([-1, 0, 4]), 1, r.randrange(2), r.choice([END, 0, 0, 3])]
    w += [struct.unpack('<I', struct.pack('<f', r.choice(FREQ_VALUES)))[0] for _ in range(3)]
    return w


def avoid_dialog(t, w):
    """playerLeftGame's dialog (the current screen the session or file screen) is tests/test_gui.cpp's."""
    w = list(w)
    if w[9] in (w[10], w[12]):
        w[10] = w[12] = 0
        w[9] = 1 if w[9] != 1 else 2
        if w[9] in (w[10], w[12]):
            w[9] = 3
    return w


def enumerates(t, a):
    """GetPlayers without a local id enumerates through DirectPlay: none yet, both sides would crash."""
    return t.o.r32(a + 0xc0) != 0 or t.o.r32(a + 0x13c) != 0


def left_ok(t, a, mp):
    """playerLeftGame's check-in on a server with no local player reads through 0 in the original (the port's
    guard: sendPlayerCheckIn's FIX (A))."""
    return bool(t.o.r32(a + 0xc8)) or not (t.o.r32(mp + 0x2e8) or t.o.r32(a + 0x130))


def numbers_ok(t, a):
    return all(0 <= x['number'] <= 5 for x in sp.players_of(t, a) if x['active'])


def setup_players(t, r, a, m, what, number):
    o, p = t.o, t.p
    ids = r.sample(sp.PLAYER_IDS, r.randrange(2, 7))
    me = r.choice(ids)
    o.u32(a + 0xc0, me)
    p.probe_sm6_set(m, 5, me)
    for pid in ids:
        dp = o.alloc(16)
        name = f'P{pid}'.encode()
        o.write(dp, struct.pack('<4I', 16, 0, t.cstr(name), 0))
        sp.call(t, a, m, what + ' players', 0, sp.ENUM_PLAYERS_CB, (pid, 1, dp, 0, a), pid, 1, 0, 1, name,
                orig_ecx=False)
    numbers = r.sample(range(6), len(ids))
    for i, x in enumerate(sp.players_of(t, a)):
        n = numbers[i] if r.random() < 0.92 else r.choice([-1, 6])
        o.u32(x['at'] + 0x5d8, n & 0xffffffff)
        p.probe_sm6_player_set(m, i, 2, n & 0xffffffff)
        active = int(r.random() < 0.8)
        o.u32(x['at'] + 0x5e4, active)
        p.probe_sm6_player_set(m, i, 1, active)
    server = r.choice(ids)
    o.u32(a + 0xc4, server)
    p.probe_sm7_set(m, 5, server)
    for gid in r.sample(sp.GROUP_IDS, r.randrange(1, 4)):
        dp = o.alloc(16)
        o.write(dp, struct.pack('<4I', 16, 0, t.cstr(b'g'), 0))
        sp.call(t, a, m, what + ' groups', 1, sp.ENUM_GROUPS_CB, (gid, 0, dp, 0, a), gid, 0, 0, 1, b'g', orig_ecx=False)
        for pid in ids:
            if r.random() < 0.5:
                sp.call(t, a, m, what + ' group players', 17, sp.ADD_TO_GROUP, (gid, pid), gid, pid)
    return ids


def set_lobby_flag(t, on):
    o = t.o
    words = [o.r32(sp.NEW_PLAYER_NUMBERS + 4 * i) for i in range(6)]
    words += [o.r32(sp.SESSION_LOCKED), o.r32(sp.DISABLED_CALLER_ID), o.r32(sp.REMOVING), int(on)]
    o.u32(sp.FROM_LOBBY, int(on))
    t.p.probe_sm6_globals(1, (U32 * 10)(*words))


def make_mp(t, a, m):
    o = t.o
    mp = o.alloc(0x2458)
    o.u32(mp, MP_VTABLE)
    o.u32(mp + 4, a)
    o.u32(MPLAYER, mp)
    pm = t.p.probe_mp_new(m)
    return mp, pm


def set_word(t, mp, pm, offset, value):
    t.o.u32(mp + offset, value & 0xffffffff)
    t.p.probe_mp_set(pm, offset, value & 0xffffffff)


def set_names(t, mp, pm, r):
    names = []
    for at in (0x2fc, 0x34c):
        text = lr.text_bytes(r, r.choice([0, 3, 12]))
        raw = (text + b'\0' + bytes(r.randrange(1, 256) for _ in range(0x50)))[:0x50]
        t.o.write(mp + at, raw)
        names.append(raw)
    t.p.probe_mp_names(pm, names[0], names[1])


def connection_call(t, r, a, m, mp, pm, w, op, addr, args, text=None):
    """connectIPX, connectInternet, init(FitIniFile*)'s connection: from no connection type, as
    test_sessionmanager.py's (the recreate path reads a freed buffer in the original: tests/test_dpobject.cpp)."""
    o = t.o
    if o.r32(a + 4 + 8) == 0:  # (a DirectPlay object made again enumerates none: the list kept, as the game's)
        sm.add_connections(t, a, m, r.randrange(1 << 16))
    before = ctypes.c_int32(o.r32(a + 0xb0)).value
    o.u32(a + 0xb0, 0xffffffff)
    t.p.probe_sm_set_type(m, -1)
    result = r.choice([0, 0, 0x88770082])
    t.init_result = result
    t.p.probe_sm_init_result(result)
    t.connection = b''
    t.p.probe_sm_connection((U8 * 512)())
    orig, port = call(t, op, addr, args, mp, pm, text=text)
    port_connection = (U8 * 512)()
    n = t.p.probe_sm_connection(port_connection)
    same(w + ' connection given', t.connection, bytes(port_connection[:n]))
    if ctypes.c_int32(o.r32(a + 0xb0)).value == -1:
        o.u32(a + 0xb0, before & 0xffffffff)
        t.p.probe_sm_set_type(m, before)
    return orig, port


def game(t, r, number):
    o, p = t.o, t.p
    p.probe_sm6_fresh_heap()
    a, m = sm.make(t, r, 100 + number)
    what = f'game {number}'
    lobby = int(r.random() < 0.25)
    globals_ = [0] * 6 + [0, 0, 0, lobby]
    for i in range(6):
        o.u32(sp.NEW_PLAYER_NUMBERS + 4 * i, 0)
    for at in (sp.SESSION_LOCKED, sp.DISABLED_CALLER_ID, sp.REMOVING):
        o.u32(at, 0)
    o.u32(sp.FROM_LOBBY, lobby)
    p.probe_sm6_globals(1, (U32 * 10)(*globals_))
    mid = t.fill_queue(a, m, 100000 * (number + 1), 200)
    sm.add_connections(t, a, m, 1000 * number)
    clock = r.randrange(1 << 31)
    t.set_counter(clock)
    t.set_ms(clock // 1000)
    mode = r.choice(['players', 'players', 'host', 'host', 'join', 'new'])
    if mode == 'players':
        setup_players(t, r, a, m, what, number)
    o.u32(a + 0xb0, r.choice([1, 2, 8, 0x10]))
    p.probe_sm6_set(m, 0, o.r32(a + 0xb0))
    t.check6(what + ' made', a, m)
    mp, pm = make_mp(t, a, m)
    w = random_world(t, r)
    set_world(t, w)
    # the inits, as userInit makes them
    orig, port = call(t, 0, INIT0, (), mp, pm)
    check(t, what + ' init()', a, m, mp, pm)
    if mode == 'new':  # no manager made yet: init makes one on each side
        o.u32(sm.MADE, 0)
        p.probe_mp_unmake()
    orig, port = call(t, 1, INIT3, (0x7d000, 0x100, 0x64), mp, pm)
    same(what + ' init(a, b, c)', orig, port)
    if mode == 'new':
        a, m = o.r32(mp + 4), p.probe_mp_manager(pm)
        same(what + ' a new manager', [a != 0, bool(m)], [True, True])
        mid = t.fill_queue(a, m, mid, 200)
        sm.add_connections(t, a, m, 1000 * number + 500)
        o.u32(a + 0xb0, r.choice([1, 2, 8, 0x10]))
        p.probe_sm6_set(m, 0, o.r32(a + 0xb0))
        t.count('a manager made by init')
    callbacks = int(o.r32(a + 0x110) == APP_CB) | 2 * int(o.r32(a + 0x118) == SYS_CB) | \
        4 * int(o.r32(a + 0x128) == FILE_RECEIVED) | 8 * int(o.r32(a + 0x114) == 0 and o.r32(a + 0x11c) == 0 and
                                                             o.r32(a + 0x12c) == 0)
    same(what + ' callbacks', callbacks, p.probe_mp_callbacks(m))
    check(t, what + ' init(a, b, c)', a, m, mp, pm)
    if mode == 'host':
        t.set_dp(r.choice([0, 0, 0x88770082]), 0x4000)
        t.set_enum_player((t.next_id, b'me'))
        set_word(t, mp, pm, 0x2f8, r.choice([0, 0, 1, 1, 2]))
        set_word(t, mp, pm, 0x2f4, r.choice([-1, 0, 3]))
        set_names(t, mp, pm, r)
        pick_prefs(t, r)
        name = r.choice([None, b'Game'])
        player = r.choice([None, b'Me'])
        most = r.choice([2, 6])
        orig, port = call(t, 8, CREATE, (t.cstr(name), t.cstr(player), most), mp, pm, a_=most, text=name,
                          text2=player)
        same(what + ' createSession', orig, port)
        t.count('createSession ' + ('made' if orig == 0 else 'failed'))
        check(t, what + ' createSession', a, m, mp, pm)
    elif mode == 'join':
        t.set_dp(0, 0x4000)
        t.set_enum_player(None)
        guids = [bytes(r.randrange(256) for _ in range(16)) for _ in range(3)]
        names = [b'Alpha', b'Beta', b'Game']
        found = []
        for i in range(r.choice([0, 1, 2, 3, 3])):
            words = sp.pick_session_desc(r, guids)
            found.append((words, names[2] if i == 0 else r.choice(names)))
        t.find_sessions(found)
        set_names(t, mp, pm, r)
        t.set_dp(r.choice([0, 0, 0, 0x88770082]), 0x4000)
        t.set_enum_player(r.choice([None, (t.next_id, b'me'), (t.next_id, b'me')]))
        name = r.choice([None, b'Game', b'Game', b'Game', b'Beta', b'Nope'])
        orig, port = call(t, 9, JOIN, (t.cstr(name), t.cstr(b'Me')), mp, pm, text=name, text2=b'Me')
        same(what + ' joinSession', orig, port)
        t.find_sessions([])
        t.count(f'joinSession {ctypes.c_int32(orig).value}')
        check(t, what + ' joinSession', a, m, mp, pm)
    for step in range(r.randrange(40, 90)):
        ws = f'{what} step {step}'
        if o.r32(o.r32(a + 0x44) + 4) < 60:
            mid = t.fill_queue(a, m, mid, 100)
        t.set_dp(r.choice([0, 0, 0, 0x88770082]), r.choice([0x4000, 9]))
        t.set_enum_player(None)
        t.set_send_result(r.choice([0, 0, 0x88770096]))
        players = sp.players_of(t, a)
        ids = [x['id'] for x in players]
        groups = [o.r32(g + 4) for g in items(o, a + 0x34)]
        local = o.r32(a + 0xc8)
        pid = r.choice(ids + [0, 0x7777] if ids else [0, 0x7777])
        w = avoid_dialog(t, random_world(t, r))
        set_world(t, w)
        skip = ()
        k = r.randrange(30)
        if r.random() < 0.3:  # who serves, and the lobby
            if local:
                o.u32(a + 0x130, r.randrange(2))
                p.probe_sm6_set(m, 1, o.r32(a + 0x130))
            set_word(t, mp, pm, 0x2e8, r.randrange(2))
            set_lobby_flag(t, r.random() < 0.3)
        if k in (2, 6, 7) and groups:  # a team with players, one of them asked about
            team = r.choice(items(o, a + 0x34))
            set_word(t, mp, pm, 0x18, o.r32(team + 4))
            members = [o.r32(x) for x in items(o, team + 0x158)]
            if members and r.random() < 0.6:
                pid = r.choice(members)
            if k != 2 and r.random() < 0.6:  # the leaving player's row in playerGroups, on the team or not
                row = r.randrange(6)
                set_word(t, mp, pm, 0x3d8 + 8 * row, pid)
                set_word(t, mp, pm, 0x3dc + 8 * row, r.choice([o.r32(team + 4), 0]))
        if k == 5:  # the check-ins the new server clears
            for i in range(6):
                set_word(t, mp, pm, 0x39c + 4 * i, r.randrange(2))
        if k in (0, 3, 6, 7, 11, 12, 13, 24) and not enumerates(t, a):
            continue
        if r.random() < 0.3:  # MultiPlayer's words moved
            for _ in range(r.randrange(1, 6)):
                off = r.choice(SETTABLE)
                if off in (0x2e8, 0x2ec, 0x3cc, 0x3d0) or 0x39c <= off < 0x3cc:
                    v = r.randrange(2)
                elif off in (0x18, 0x1c, 0x0c, 0x10, 0x14):
                    v = r.choice(groups + [0])
                elif off in (0x20, 0x24) or 0x3d8 <= off < 0x408:
                    v = r.choice(ids + groups + [0])
                elif off == 0x2c:
                    v = r.randrange(0, 30)
                else:
                    v = r.randrange(1 << 32)
                set_word(t, mp, pm, off, v)
        if k == 0:
            same(ws + ' numPlayers', *call(t, 4, NUM_PLAYERS, (), mp, pm))
            same(ws + ' playersInSession', *call(t, 12, IN_SESSION, (), mp, pm))
        elif k == 1:
            for op, addr in ((13, HOME), (14, ENEMY)):
                orig, port = call(t, op, addr, (), mp, pm)
                gid = next((o.r32(g + 4) for g in items(o, a + 0x34) if g + 0x158 == orig), 0 if not orig else END)
                same(ws + ' players on a team', gid, port)
        elif k == 2:
            same(ws + ' isMyTeammate', *call(t, 15, TEAMMATE, (pid,), mp, pm, a_=pid))
        elif k == 3 and numbers_ok(t, a):
            same(ws + ' allPlayersCheckedIn', *call(t, 16, ALL_IN, (), mp, pm))
        elif k == 4:
            call(t, 17, SWITCH, (), mp, pm)
        elif k == 5 and (local or not o.r32(a + 0x130)):
            call(t, 11, SET_SERVER, (pid,), mp, pm, a_=pid)
        elif k <= 7 and numbers_ok(t, a) and left_ok(t, a, mp):
            call(t, 18, LEFT, (pid,), mp, pm, a_=pid)
            t.count('playerLeftGame')
        elif k == 8 and r.random() < 0.3:
            call(t, 19, LEAVE, (), mp, pm)
        elif k == 9:
            call(t, 20, RESET, (), mp, pm)
        elif k == 10:
            call(t, 21, STARTUP, (), mp, pm)
        elif k <= 13:  # the system callback: a player made, leaving, added to a group, the session lost, another
            kind = r.choice([3, 3, 5, 5, 7, 7, 0x31, 0x21])
            word1 = r.choice([1, 1, 0]) if kind in (3, 5) else r.choice(groups + [0])
            body = struct.pack('<III', kind, word1, pid) + bytes(r.randrange(256) for _ in range(8))
            if kind == 5 and word1 == 1 and not (numbers_ok(t, a) and left_ok(t, a, mp)):
                continue
            if kind == 0x31:
                if w[17] == END or w[17] == 0:
                    skip = removed_world(t, r, w)
                else:
                    w[2] = r.randrange(0, 10)
                    set_world(t, w)
            mid += 1
            ma, pm_msg = t.message(mid, pid, body)
            prepared, held = o.r32(PREPARED), o.r32(mp + 0x3d0)
            call(t, 27, SYS_CB, (ma, 0), mp, pm, msg=(ma, pm_msg), ecx=False)
            if skip:
                check_removed(t, ws, prepared, held)
            t.count(f'system message {kind:#x}')
        elif k <= 20:  # the application callback, every kind
            kind = r.choice([6, 9, 0xc, 0xd, 0xf] + list(range(0x10, 0x2e)) + [0, 0x3ff]) | r.choice([0, 0x400, 0x1000])
            if kind & 0x3ff == 0x2d:
                good = [x['id'] for x in players if 0 <= x['number'] <= 5]
                if not good:
                    continue
                pid = r.choice(good)
            if kind & 0x3ff == 0xd and not o.r32(mp + 0x408):
                continue
            if kind & 0x3ff == 6 and not (local or not o.r32(a + 0x130)):
                continue
            if kind & 0x3ff == 9:
                skip = removed_world(t, r, w)
            if kind & 0x3ff in (0x20, 0x21, 0x23, 0x2d):
                w[8] = r.randrange(2)
                w[10] = r.choice([0, 2])
                set_world(t, w)
            body = struct.pack('<HHHHI', kind, 0, 0, 0, r.choice(ids + [0]) if ids else 0) + bytes(8)
            mid += 1
            ma, pm_msg = t.message(mid, pid, body)
            prepared, held = o.r32(PREPARED), o.r32(mp + 0x3d0)
            call(t, 28, APP_CB, (ma, 0), mp, pm, msg=(ma, pm_msg), ecx=False)
            if skip:
                check_removed(t, ws, prepared, held)
            t.count(f'application message {kind & 0x3ff:#x}')
        elif k == 21:
            skip = removed_world(t, r, w)
            prepared, held = o.r32(PREPARED), o.r32(mp + 0x3d0)
            body = bytes(16)
            call(t, 26, LOCAL_REMOVED, (pid, t.cstr(body)), mp, pm, a_=pid, data=body, ecx=False)
            check_removed(t, ws, prepared, held)
        elif k == 22 and o.r32(mp + 0x408):
            body = struct.pack('<III', 0x2d, 0, pid)
            call(t, 23, SYS_CREATE, (t.cstr(body),), mp, pm, data=body, ecx=False)
            gid = r.choice(groups + [0])
            body = struct.pack('<III', 7, gid, pid)
            call(t, 24, SYS_ADD, (t.cstr(body),), mp, pm, data=body, ecx=False)
        elif k == 23:
            pick_prefs(t, r)
            call(t, 2, INIT_FREQ, (), mp, pm)
        elif k == 24:
            set_lobby_result = r.choice([0, 0, NOT_LOBBIED, 0x80004005])
            t.set_lobby(set_lobby_result)
            if set_lobby_result == 0 and o.r32(a + 0x130) and not local:
                continue
            same(ws + ' setupLobbyGame', *call(t, 5, SETUP_LOBBY, (), mp, pm))
            t.count(f'setupLobbyGame {set_lobby_result:#x}')
        elif k == 25:
            same(ws + ' connectIPX', *connection_call(t, r, a, m, mp, pm, ws, 6, CONNECT_IPX, ()))
        elif k == 26:
            address = r.choice([b'', b'127.0.0.1', b'game.example:27940'])
            same(ws + ' connectInternet', *connection_call(t, r, a, m, mp, pm, ws, 7, CONNECT_INET,
                                                           (t.cstr(address),), text=address))
        elif k == 27:  # init(FitIniFile*): never called; preserved
            result = r.choice([0, 0, NOT_LOBBIED, 0x80004005])
            if result == 0 and o.r32(a + 0x130) and not local:
                continue
            t.set_lobby(result)
            kinds = {'Server': 'b', 'NumPlayers': 'l', 'CheckInId': 'l', 'HomeTeam': 'l',
                     'MoverUpdateFrequency': 'f', 'WorldStateUpdateFrequency': 'f', 'Protocol': 'ul',
                     'SessionName': 'st', 'PlayerName': 'st'}
            values = {'Server': r.randrange(2), 'NumPlayers': r.randrange(1, 7), 'CheckInId': r.randrange(0, 6),
                      'HomeTeam': r.randrange(2), 'MoverUpdateFrequency': r.choice(FREQ_VALUES),
                      'WorldStateUpdateFrequency': r.choice(FREQ_VALUES), 'Protocol': r.choice([1, 2, 8]),
                      'SessionName': lr.text_bytes(r, r.choice([0, 5, 20])).replace(b'"', b'x'),
                      'PlayerName': lr.text_bytes(r, r.choice([0, 5, 20])).replace(b'"', b'x')}
            keys = {k_: v for k_, v in values.items() if r.random() < 0.9 or k_ in ('CheckInId', 'Protocol')}
            write_fit(t, 'mp.fit', keys, kinds)
            # the server's own check-in at checkedIn[CheckInId]: outside 0 to 5 the port's guard (FIX (A))
            if o.r32(a + 0x130) and not 0 <= keys.get('CheckInId', 0) <= 5:
                continue
            set_word(t, mp, pm, 0x2e8, r.randrange(2))
            if result == NOT_LOBBIED:
                orig, port = connection_call(t, r, a, m, mp, pm, ws, 3, INIT_FIT, (o.alloc(4),), text=b'mp.fit')
            else:
                orig, port = call(t, 3, INIT_FIT, (o.alloc(4),), mp, pm, text=b'mp.fit')
            same(ws + ' init(FitIniFile*)', orig, port)
            t.count(f'init(FitIniFile*) {result:#x}')
        elif k == 28:
            data = bytes(r.randrange(256) for _ in range(r.choice([4, 16, 40])))
            guaranteed = r.randrange(2)
            if guaranteed and o.r32(mp + 0x24) not in ids:
                continue
            same(ws + ' sendToHost', *call(t, 10, SEND_HOST, (t.cstr(data), len(data), guaranteed), mp, pm,
                                           a_=len(data), b=guaranteed, data=data))
        else:
            call(t, 30, FILE_SENT, (t.cstr(b'f.txt'), 0), mp, pm, text=b'f.txt', ecx=False)
            o.call(FILE_RECEIVED, stack_args=(t.cstr(b'f.txt'), 0))
        check(t, ws, a, m, mp, pm, skip)
        # the global MPlayer stays this one on both sides
        same(ws + ' MPlayer', o.r32(MPLAYER), mp)
    # the end: destroy, or the lost connection's dialog's exit (not from a lobby: killTheGame is the bounds test's)
    set_world(t, random_world(t, r))
    if r.random() < 0.5:
        call(t, 22, DESTROY, (), mp, pm)
        check(t, what + ' destroy', a, m, mp, pm, manager=False)
        p.probe_mp_delete(pm)
        t.count('destroy')
    else:
        o.u32(sp.FROM_LOBBY, 0)
        p.probe_sm6_globals(1, (U32 * 10)(*([0] * 10)))
        call(t, 29, LOST_EXIT, (), mp, pm, ecx=False)
        check(t, what + ' LostConnectionDialogExit', a, m, None, None, manager=False)
        same(what + ' MPlayer gone', o.r32(MPLAYER), 0)
        t.count('LostConnectionDialogExit')
    o.u32(MPLAYER, 0)


def main():
    t = Net()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 24
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 275)
    os.chdir(scratch('test_multiplayer'))
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    t.p.probe_mp_setup()
    sp.sm.read_guids(t)
    for number in range(games):
        game(t, r, number)
    t.p.probe_sm_hooks_clear()
    if len(sys.argv) > 3:
        print('calls', sorted(t.ops.items()), t.results)
    finish(True, f'ok: {ll.checks} checks in {games} games ({len(t.ops)} kinds of call, '
                 f'{sum(v for k, v in t.results.items() if k.startswith("application"))} application messages), '
                 'against the original')


if __name__ == '__main__':
    main()
