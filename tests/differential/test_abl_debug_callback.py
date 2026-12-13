"""The script debugger's event routine (HonorB.cpp ABLDebuggerEventRoutine 0x00759b40, MC1-219) and
MechWarrior::debugOrders (0x006a8200) against the original x86 running the real function.

    .venv/bin/python tests/differential/test_abl_debug_callback.py [rounds] [seed]

Each round sets a world at random (the debugger, its module and the scenario's pilots with their orders, targets and way
points, the network's session manager and its sessions, MPlayer, the pending flag) and gives the input line one of the
debugger's commands (every letter and its sub-commands, and noise). After the call both sides are compared on every call the
routine made (the debugger's processCommand with its arguments and where in the line the text starts, debugMode, the
network calls, the debugger's printed lines, which include debugOrders') and the state it left (the input line, MPlayer, the
pilots' debug flags, the pending flag, the session list's current).

What the port stands in for (docs/fixes.md): the debugger's processCommand and debugMode, the session manager's methods, the
MultiPlayer's make, connect, chat and delete are logged stubs on the original and logged hooks on the port. Left out
where the original reads through address 0 (tests/test_honorb_debugger_bounds.cpp checks the port's guards): a debug module
none or out of the pilots' table for the f command, a scenario none, a session list with no first session, a last target (getLastTarget calls the target's own methods: its tests are
test_mechs.py's).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from test_abl import Abl, Fail, s32  # noqa: E402

I32, U32, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
SIGNATURES = {
    'probe_dc_run': ([PI32, U32, S, PI32], I32),
}
CALLBACK, SCENARIO, DEBUGGER, MPLAYER, PENDING = 0x00759b40, 0x00809404, 0x007bbdd8, 0x007a9e2c, 0x007a5514
PROCESS_COMMAND, DEBUG_MODE, PRINT, SET_TEXT = 0x00620720, 0x00620c50, 0x0061f9f0, 0x00616b80
GLOBAL_POINTER, START_GAME, HOST, GET_SESSIONS, JOIN, TCP, SYSTEM = 0x007546b0, 0x00752f00, 0x0074f660, 0x00751750, 0x0074f8a0, 0x00750490, 0x00751d90
LINKUP_HEAP, MANAGER_NEW, MANAGER_CTOR = 0x0074d810, 0x0074dd70, 0x0074ddb0
PLAYER_NEW, PLAYER_INIT, PLAYER_INIT3, CONNECT_IPX, PLAYER_DESTROY, PLAYER_DELETE, SEND_CHAT = \
    0x00604e40, 0x00604ec0, 0x00604f20, 0x006061d0, 0x00609400, 0x00604e80, 0x00606690
WARRIOR_SIZE, MANAGER_SIZE, PLAYER_SIZE, TEXT_SIZE = 0x1e5c, 0xba0, 0x2458, 0x600
GUID_AT = 0xc
CFLTCVT_INIT = 0x0075f92b  # the CRT's float formatter, for debugOrders' "%.2f"
TEXT_AT, LENGTH_AT = 0x4b0, 0x5b0  # aTextObject's text and length in the original's layout

COMMANDS = ['po', 'po', 'po', 'po', 'po', 'po', '?', '??', '?x', 'b+ 12', 'b- 7', 'b+', 'bx 3', 'c', 'm', 'm 0', 'm 3', 'm2', 'nd', 'ng', 'nh', 'ni', 'nj', 'no',
            'np', 'ns', 'nt hello', 'nt', 'ntabc def', 'nx', 'n', 'po', 'pxy', 'p', 'p 12', 's+', 's-', 'sx', 't+', 't-', 'tz',
            'w+ abc', 'w+.abc', 'w- abc', 'w-', 'wf+ abc', 'wf+.abc', 'wf- abc', 'ws+ abc', 'ws+.abc', 'ws- abc', 'wf',
            'ws', 'w', 'wz', 'z', 'x', '', 'q', 'f 5', 'f-3', 'f', 'f 40000']


class Callback(Abl):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        self.text_at, self.length_at = TEXT_AT, LENGTH_AT
        self.dlog = []
        self.seen = {'calls': 0, 'commands': 0, 'prints': 0, 'network': 0}
        self.o.call(CFLTCVT_INIT)
        self.init()
        self.module = self.probe.probe_abl_malloc(1, 0x48)
        o = self.o
        self.dbg = o.alloc(0x30)
        self.modblock = o.alloc(0x48)
        self.event = o.alloc(0x20)
        self.input = o.alloc(TEXT_SIZE)
        self.manager = o.alloc(MANAGER_SIZE)
        self.player = o.alloc(PLAYER_SIZE)
        self.list = o.alloc(0x10)
        self.link = o.alloc(0x10)
        self.session = o.alloc(0xe0)
        self.scenario = o.alloc(0x300)
        self.table = o.alloc(0x20)
        self.made = False
        self.connect = 0
        self.stubs()

    def cstr_at(self, address):
        out = b''
        while address:
            c = self.o.read(address, 1)
            if c == b'\0':
                break
            out += c
            address += 1
        return out

    def total(self, address):
        h = 0
        for c in self.cstr_at(address):
            h = (h * 31 + c) & 0x7fffffff
        return h

    def stubs(self):
        o = self.o

        def log(*values):
            self.dlog.extend(values)

        def offset(address):
            return -1 if address == 0 else address - (self.input + self.text_at)

        def command(o_):
            log(1, s32(o_.arg(0)), offset(o_.arg(1)), self.total(o_.arg(1)), s32(o_.arg(2)), o_.arg(3))
            self.seen['commands'] += 1
        o.stub_function(PROCESS_COMMAND, command, 16)
        o.stub_function(DEBUG_MODE, lambda o_: log(2))

        def manager(o_):
            log(3)
            return self.manager if self.made else 0
        o.stub_function(GLOBAL_POINTER, manager)
        o.stub_function(START_GAME, lambda o_: log(4))
        o.stub_function(HOST, lambda o_: log(5, self.total(o_.arg(0) + 0x54), o_.r32(o_.arg(0) + 0x2c), self.total(o_.arg(1))), 8)

        def sessions(o_):
            log(6)
            return self.list
        o.stub_function(GET_SESSIONS, sessions)

        def join(o_):
            s = 0
            for c in o_.read(o_.arg(0), 16):
                s = (s * 31 + c) & 0xffffffff
            log(7, s - (1 << 32) if s >= 1 << 31 else s, self.total(o_.arg(1)))
        o.stub_function(JOIN, join, 8)
        o.stub_function(TCP, lambda o_: log(8, self.total(o_.arg(0))), 4)
        o.stub_function(SYSTEM, lambda o_: log(9))
        o.stub_function(LINKUP_HEAP, lambda o_: log(10))
        o.stub_function(MANAGER_NEW, lambda o_: self.manager)
        o.stub_function(MANAGER_CTOR, lambda o_: log(11), 16)
        o.stub_function(PLAYER_NEW, lambda o_: (log(12), self.player)[1])
        o.stub_function(PLAYER_INIT, lambda o_: 0)
        o.stub_function(PLAYER_INIT3, lambda o_: 0, 12)
        o.stub_function(CONNECT_IPX, lambda o_: (log(13), self.connect)[1])
        o.stub_function(PLAYER_DESTROY, lambda o_: log(15))
        o.stub_function(PLAYER_DELETE, lambda o_: 0)
        o.stub_function(SEND_CHAT, lambda o_: log(14, o_.arg(0), offset(o_.arg(1)), self.total(o_.arg(1))), 8)

        def printed(o_):
            log(17, self.total(o_.arg(0)))
            self.seen['prints'] += 1
        o.stub_function(PRINT, printed, 4)

        def set_text(o_):
            o_.write(o_.ecx + self.text_at, b'\0')
            o_.write(o_.ecx + self.length_at, b'\0\0')
        o.stub_function(SET_TEXT, set_text, 4)

    def world(self, r, command):
        """The world as the words the probe reads, and the original's memory the same."""
        n = r.choice([0, 1, 2, 3, 3])
        pilots = []
        for k in range(n):
            pilots.append([r.choice([1, 1, 1, 0]), r.choice([0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 0x1f]),
                           r.choice([-1, 0, 7, 300]), -1, r.randrange(-50, 50), r.randrange(-50, 50),
                           r.randrange(-50, 50), r.randrange(-5, 5)])
        needs_pilot = command.startswith('f')
        valid = [k + 1 for k, v in enumerate(pilots) if v[0]]
        if needs_pilot and not valid:
            return None
        ident = r.choice(valid) if needs_pilot else r.choice([-1, 0] + list(range(1, n + 3)))
        words = [r.choice([1, 1, 1, 1, 0]), r.choice([0, 0, 1]), r.choice([0, 0x1234, 0x7fff0000]), 1, n, ident, 1, int(r.random() < 0.7), r.choice([0, 1, 1, 2]),
                 r.choice([0, 1]), r.choice([1, 2]), 0, int(r.random() < 0.5), r.choice([0, 1]), r.choice([10, 10, 10, 10, 3]),
                 r.choice([0xd, 0xd, 0xd, 0xd, 0xa])]
        for k in range(3):
            words += pilots[k] if k < n else [0] * 8
        return words

    def setup(self, words, command):
        o, p = self.o, self.probe
        o.write(self.dbg, bytes(0x30))
        o.u32(DEBUGGER, self.dbg if words[0] else 0)
        o.u32(self.dbg + 0xc, self.modblock)
        o.u32(self.modblock, words[5] & 0xffffffff)
        p.probe_abl_write(self.module, struct.pack('<i', words[5]), 4)
        o.u32(PENDING, words[1])
        n = words[4]
        o.write(self.scenario, bytes(0x300))
        o.u32(self.scenario + 0x1b4, words[2])
        o.u32(self.scenario + 0x214, n)
        o.u32(self.scenario + 0x218, self.table)
        o.write(self.table, bytes(0x20))
        o.u32(SCENARIO, self.scenario if words[3] else 0)
        self.warriors = {}
        for k in range(1, n + 1):
            v = words[16 + 8 * (k - 1):24 + 8 * (k - 1)]
            if not v[0]:
                continue
            block = o.alloc(WARRIOR_SIZE)
            o.write(block, bytes(WARRIOR_SIZE))
            o.u32(block + 0x964, v[1])
            for off, part in ((0xa68, v[2]), (0x1e28, v[3])):
                if part >= 0:
                    obj = o.alloc(0x20)
                    o.write(obj, bytes(0x20))
                    o.u32(obj + 0xc, part)
                    o.u32(block + off, obj)
            o.write(block + 0x970, struct.pack('<3f', *map(float, v[4:7])))
            o.u32(block + 0x1e44, v[7] & 0xffffffff)
            o.u32(self.table + 4 * k, block)
            self.warriors[k] = block
        o.write(self.manager, bytes(MANAGER_SIZE))
        o.u32(self.manager + 0xb0, words[8])
        o.u32(self.manager + 0x130, words[9])
        self.made = bool(words[7])
        o.write(self.list, bytes(0x10))
        o.write(self.link, bytes(0x10))
        o.write(self.session, bytes(0xe0))
        o.write(self.session + GUID_AT, bytes((0x30 + 7 * k) & 0xff for k in range(16)))
        o.u32(self.link + 8, self.session)
        if words[11] == 0:
            o.u32(self.list + 0xc, self.link)
        o.u32(self.list + 8, words[10])
        o.write(self.player, bytes(PLAYER_SIZE))
        o.u32(MPLAYER, self.player if words[12] else 0)
        self.connect = words[13]
        o.write(self.input, bytes(TEXT_SIZE))
        o.write(self.input + self.text_at, command.encode() + b'\0')
        o.write(self.input + self.length_at, struct.pack('<h', 77))
        o.write(self.event, bytes(0x20))
        o.u32(self.event, words[14])
        o.write(self.event + 0xe, bytes([words[15]]))

    def run(self, what, words, command):
        o = self.o
        self.setup(words, command)
        self.dlog = []
        o.call(CALLBACK, stack_args=(self.input, self.event))
        mine = list(self.dlog)
        mine += [struct.unpack('<h', o.read(self.input + self.length_at, 2))[0], o.read(self.input + self.text_at, 1)[0],
                 int(o.r32(MPLAYER) != 0), s32(o.r32(PENDING)), int(o.r32(self.list + 4) != 0)]
        n = words[4]
        for k in range(1, n + 1):
            mine.append(s32(o.r32(self.warriors[k] + 0x1e44)) if k in self.warriors else -1)
        out = (I32 * 4096)()
        arr = (I32 * len(words))(*words)
        count = self.probe.probe_dc_run(arr, self.module, command.encode(), out)
        ported = list(out[:count])
        self.seen['calls'] += 1
        if ported != mine:
            raise Fail(f'{what}: {command!r} {words}: port {ported}, original {mine}')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 219)
    t = Callback()
    try:
        # every order code debugOrders names, once, on a pilot with a target and a way point
        for code in list(range(0x15)) + [0x1f, 0x80000000 - (1 << 32)]:
            words = t.world(r, 'po')
            words[0], words[1], words[3], words[4], words[5], words[14], words[15] = 1, 0, 1, 1, 1, 10, 13
            words[16:24] = [1, code, 300, -1, 3, -5, 7, 0]
            t.run(f'order {code:#x}', words, 'po')
        for k in range(rounds):
            command = r.choice(COMMANDS)
            if r.random() < 0.1:
                command = ''.join(r.choice('?bcfmnpstwz+-. 0123456789') for _ in range(r.randrange(1, 8)))
            words = t.world(r, command)
            if words is None:
                continue
            if command.startswith('nj'):
                words[10] = r.choice([0, 1, 2])
            t.run(f'round {k}', words, command)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    if not (s['commands'] and s['prints']):
        finish(False, f'FAIL: the routine\'s calls weren\'t reached: {s}')
    finish(True, f'ok: {s["calls"]} calls of the debugger\'s event routine, each compared with the original (processCommand '
                 f'calls {s["commands"]}, printed lines {s["prints"]})')


if __name__ == '__main__':
    main()
