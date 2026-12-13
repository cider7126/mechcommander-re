"""The front end's network menus (logistics/logmain.cpp, docs/logistics.md, M1b) against the original x86 running the real
functions: the connect, modem, serial and LAN screens' routines (ShowModemScreen, ShowSerialScreen, ShowLANScreen,
CancelToConnect, CancelToLAN, HostGame, JoinGame, CreateSession, CreateSerialSession, SerialJoinButtonPressed, GO, Leave,
WaitForCall, GetNumber, Dial, CancelDial, CancelToMPlayer, CancelToSession, ShowMultiPlayer), the dialogs' callbacks
(TCPIPXDialogCallback, CallDoTheIPXThang, CallDoTheTCPThang, GOCallback, AllGoneCallback) and the screens' event routines.

    .venv/bin/python tests/differential/test_logistics_netmenu.py [rounds] [seed]

Each round is test_logistics_init.py's world (the whole of Logistics::init on both sides), then 30 random calls. Before
each call the world is set at random on both sides: the MPlayer and its session manager (the players, the session, the
connection, the server), what the manager answers (which connections are there, the modems, the session found, the join,
create, dial, connect and lock results), the screen up and its state, the name boxes' texts and the game list. After each
call: every call the routines made to the manager and MPlayer (with their arguments), the screens, the dialog and its
buttons' routines, and Logistics::init's dump (every screen's elements and texts).

What the port stands in for (docs/fixes.md, LogNetCalls and LogNetHooks): the calls on the session manager and MPlayer,
killTheGame and leaveSession are logged stubs on the original and logged hooks on the port.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_init as ti  # noqa: E402
import test_widgets as tw  # noqa: E402
from heaps import s32  # noqa: E402
from netsession import make_manager  # noqa: E402
from original import child, finish  # noqa: E402
from test_widgets import Fail  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
ONLY = 0x007a9e2c
NUM_LAN = 0x007a9e14
# (code, address, bytes the callee pops, arguments logged)
KILL, LEAVE = 0x00758d50, 0x00608fc0
SEND_PING = 0x00752f80
SCREENS = (0x4b8, 0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0, 0x4d4)
ROUTINES = (0x00703950, 0x00703a80, 0x00703c90, 0x00704920, 0x00703690, 0x00703810, 0x00704a90, 0x00704bd0, 0x00704dd0, 0,  # (GO calls GOCallback, which activates the lobby screen: not in this world)
            0x00705590, 0x007055a0, 0x00705720, 0x00705780, 0x00704eb0, 0x00704fb0, 0x00703800, 0x007038b0, 0x00705760, 0x00702830,
            0x00704810, 0x007046a0, 0x00704070, 0x00701570)
CALLBACKS = (0x00703c50, 0x00703c70, 0x00703c80, 0x007007e0, 0, 0x007053a0)  # (GOCallback activates the lobby screen: not in this world)
HANDLERS = (0x00705a50, 0x00705a70, 0x00705ae0, 0x00705be0, 0x00705d30, 0x00705f00, 0x00705fb0, 0x00706020)
IDS = {0x703c50: 1, 0x705470: 2, 0x7053a0: 3, 0x703800: 4, 0x703690: 5, 0x703810: 6, 0x703c70: 7, 0x703c80: 8, 0x705760: 9,
       0x7038b0: 10, 0x7007e0: 11, 0x7046a0: 12, 0x704810: 13, 0x704070: 14}
WORDS = [b'', b'a', b'Pilot', b'Sam Jones', b'123', b'4', b'2400', b'555 0100', b'x' * 12]
EVENT_TYPES = (0x13, 0x1e, 10, 1)
SIGNATURES = {
    'probe_nm_session': ([I32, I32], None), 'probe_nm_zone': ([I32, I32, I32, I32, I32, S, I32, S, S], None), 'probe_nm_real': ([I32], None), 'probe_nm_set': ([I32, I32], None), 'probe_nm_net': ([I32] * 9, None), 'probe_nm_hooks': ([], None),
    'probe_nm_text': ([I32, I32, S], None), 'probe_nm_games': ([I32] * 4, None), 'probe_nm_screen': ([I32, I32], None),
    'probe_nm_call': ([I32, I32, I32], None), 'probe_nm_handler': ([I32] * 6, None),
    'probe_nm_log': ([ctypes.POINTER(I32)], I32), 'probe_nm_dump': ([ctypes.POINTER(I32)], I32),
}


class NetMenu(ti.Init):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for addr in ROUTINES + CALLBACKS + HANDLERS:  # the originals run, not the earlier tests' logging stubs
            o.stubs.pop(addr, None)
        p.probe_nm_real(1)
        self.nlog = []
        self.world = [0] * 16
        self.modems = []
        self.seen.update(calls=0, logs=0, handlers=0, zone=0)

        def logged(code, *, text=(), words=0, result=None):
            def fn(o_):
                items = [code]
                for k in range(words):
                    items.append(s32(o_.arg(k)))
                for k in text:
                    items.append(self.psum(o_.arg(k)))
                self.nlog.extend(items)
                return result(o_) if callable(result) else (0 if result is None else result)
            return fn

        def stub(addr, fn, pops):
            o.stub_function(addr, fn, pops)
        stub(KILL, logged(1), 0)
        stub(LEAVE, logged(2), 0)
        stub(SEND_PING, logged(3), 0)
        stub(0x00755660, lambda o_: (self.nlog.extend([10, self.world[0]]), self.world[0])[1], 0)
        stub(0x00755560, lambda o_: (self.nlog.extend([11, self.world[1]]), self.world[1])[1], 0)
        stub(0x00755460, lambda o_: (self.nlog.extend([12, self.world[2]]), self.world[2])[1], 0)
        stub(0x007509d0, lambda o_: (self.nlog.extend([13, self.world[3]]), self.world[3])[1], 0)

        def modem_name(o_):
            index = s32(o_.arg(0))
            self.nlog.extend([14, index])
            return self.modems[index] if 0 <= index < 4 else 0
        stub(0x00750ad0, modem_name, 4)
        stub(0x00750370, logged(15), 0)
        stub(0x00750490, logged(16, text=(0,)), 4)
        stub(0x00750560, logged(17, text=(0, 1), result=lambda o_: self.world[9]), 8)
        stub(0x007506d0, logged(18, words=5, result=lambda o_: self.world[8]), 20)
        stub(0x00751a90, logged(19, result=lambda o_: self.world[7]), 0)
        stub(0x00751b50, logged(20), 0)
        stub(0x0074fac0, logged(21, result=lambda o_: self.world[10]), 0)
        stub(0x00751850, logged(22, result=lambda o_: o_.r32(ONLY) and o_.r32(o_.r32(ONLY) + 4) + 0x24), 4)
        def find_session(o_):
            if o_.arg(0) == 0:  # (the port does not ask for a game that is not selected: FIX (A), docs/fixes.md)
                return 0
            self.nlog.append(23)
            return self.session if self.world[4] else 0
        stub(0x0074f800, find_session, 4)
        stub(0x0074f8a0, logged(24, text=(1,), result=lambda o_: self.world[5]), 8)
        def create_session(o_):
            self.nlog.extend([25, self.psum(o_.arg(0)), self.psum(o_.arg(1)), s32(o_.arg(2))])
            return self.world[6]
        stub(0x00606230, create_session, 12)
        stub(0x006064a0, logged(26, text=(0, 1), result=lambda o_: self.world[5]), 8)
        stub(0x00615240, logged(30), 4)
        stub(0x00706410, logged(4, text=(0,)), 0)  # SaveUserName (the registry)
        stub(0x007602b2, lambda o_: 0, 0)  # operator delete
        self.zone = dict(zone=0, web=0, game=0, launch=0, error=0, browser=b'', values=[])
        self.handles = {}
        zone_key, web_key, game_key = b'Software\\Microsoft\\Internet Gaming Zone', b'Software\\CLASSES\\http\\shell\\open\\command', \
            b'Software\\Fasa Interactive\\MechCommander Expansion'

        def reg_open(o_):
            key = self.cbytes(o_.arg(1))
            z = self.zone
            found = {zone_key: z['zone'], web_key: z['web'], game_key: z['game']}.get(key, 0)
            if not found:
                return 2
            handle = 0x100 + len(self.handles) + 1
            self.handles[handle] = key
            o_.u32(o_.arg(4), handle)
            return 0

        def reg_close(o_):
            self.handles.pop(o_.arg(0), None)
            return 0

        def reg_enum(o_):
            key = self.handles.get(o_.arg(0))
            index, name_size, data_size = o_.arg(1), o_.arg(3), o_.arg(7)
            z = self.zone
            if key is None:
                return 6
            if key == web_key:
                if index != 0:
                    return 259
                label, text = b'', z['browser']
            else:
                if index >= len(z['values']):
                    return 259
                label, text = z['values'][index]
            if len(text) + 1 > o_.r32(data_size) or len(label) + 1 > o_.r32(name_size):
                return 234
            o_.write(o_.arg(2), label + b'\0')
            o_.write(o_.arg(6), text + b'\0')
            o_.u32(name_size, len(label))
            o_.u32(data_size, len(text) + 1)
            o_.u32(o_.arg(5), 1)
            return 0

        def create_process(o_):
            app = self.cbytes(o_.arg(0)) if o_.arg(0) else None
            cmd = self.cbytes(o_.arg(1)) if o_.arg(1) else None
            if app == b'mplaynow.exe' or cmd == b'mplaynow.exe':
                self.nlog.append(5)
                return self.world[12]
            self.nlog.extend([40, self.sum(app) if app is not None else -1, self.sum(cmd) if cmd is not None else -1])
            return self.zone['launch']
        o.stub_import(0x0077a01c, reg_open, 20)
        o.stub_import(0x0077a010, reg_close, 4)
        o.stub_import(0x0077a014, reg_enum, 32)
        o.stub_import(0x0077a0f4, create_process, 40)
        o.stub_import(0x0077a080, lambda o_: self.zone['error'], 0)
        o.stub_import(0x0077a29c, lambda o_: (self.nlog.extend([41, self.psum(o_.arg(1)), self.psum(o_.arg(2))]), 1)[1], 16)
        stub(0x006125d0, logged(42), 0)
        self.disc = 0
        self.world13 = 0x4000000
        stub(0x00700840, lambda o_: 1, 0)  # CheckRegistryVersionNumber (the port's hook is unset)
        o.stub_import(0x0077a0ec, lambda o_: 5 if self.disc and o_.read(o_.arg(0), 1)[0] == ord('D') else 3, 4)
        o.stub_function(0x00645340, lambda o_: self.disc, 0, when=lambda o_: b'gtiles90' in self.cbytes(o_.arg(0)))
        o.stub_import(0x0077a098, lambda o_: (o_.write(o_.arg(0) + 8, struct.pack('<I', self.world13)), 0)[1], 4)
        self.session = o.alloc(0x100)
        self.event = o.alloc(0x28)
        self.mp = o.alloc(0x2460)
        for k in range(4):
            self.modems.append(o.alloc(16))
            o.write(self.modems[k], b'Modem %d\0' % k)

    # --- the original's side ---
    def sum(self, data):
        h = 0
        for c in data:
            h = (h * 31 + c) & 0x7fffffff
        return h

    def cbytes(self, addr):
        data = bytearray()
        while self.o.read(addr + len(data), 1)[0]:
            data.append(self.o.read(addr + len(data), 1)[0])
        return bytes(data)

    def psum(self, addr):
        if addr == 0:
            return -1
        data = bytearray()
        while True:
            b = self.o.read(addr + len(data), 1)[0]
            if b == 0:
                return self.sum(data)
            data.append(b)

    def screen_at(self, off):
        return self.o.r32(self.o.r32(ti.GLOBAL_LOG) + off)

    def element_at(self, off, index):
        screen = self.screen_at(off)
        if screen == 0:
            return 0
        count, table = s32(self.o.r32(screen + 0x4c0)), self.o.r32(screen + 0x4bc)
        return self.o.r32(table + 4 * index) if table and 0 <= index < count else 0

    def set_world(self, r):
        o, p = self.o, self.probe
        on = True  # (the original reads through a null MPlayer: the port's guards are the bounds tests')
        host, server, current = r.randrange(2), r.randrange(2), r.random() < 0.7
        connection, types = r.choice((0, 1, 2, 3)), r.randrange(8)
        players = r.randrange(4)
        self.world = [r.randrange(2), r.randrange(2), r.randrange(2), r.randrange(4), r.randrange(2),
                      r.choice((0, 1, 0x80004005)), r.choice((0, 1, 0x80004005)), r.choice((-0x7788fea2, 0, 0, 5)), r.choice((0, 1, 0x80004005)),
                      r.choice((0, 1, 0x80004005)), r.choice((0, 1))]
        self.world += [0] * (16 - len(self.world))
        self.world[12] = r.randrange(2)
        p.probe_nm_set(12, self.world[12])
        self.set_zone(r)
        self.disc = int(r.random() < 0.7)
        disc_file = Path('data/tiles/gtiles90.pak')
        if self.disc:
            disc_file.parent.mkdir(parents=True, exist_ok=True)
            disc_file.write_bytes(b'x')
        elif disc_file.exists():
            disc_file.unlink()
        self.world13 = r.choice((0x4000000, 0x1000000, 31999999, 32000000))
        p.probe_nm_set(13, self.world13)
        for k, v in enumerate(self.world[:11]):
            p.probe_nm_set(k, v)
        recs = [(0x10 + 3 * k, k, b'P%d' % (0x10 + k)) for k in range(players)]
        manager = make_manager(o, recs, 0x10 if players else None)
        for k in range(players):
            link = o.r32(manager + 0x24 + 0xc) if k == 0 else o.r32(link + 4)
            o.u32(o.r32(link + 8) + 0x5dc, 40 * (k + 1))
        o.write(self.session, bytes(0x100))
        o.u32(self.session + 0xc, 0x1234)
        maxp, curp = r.choice((1, 2, 4, 6)), r.randrange(0, 7)
        o.u32(self.session + 0x2c, maxp)
        o.u32(self.session + 0x30, curp)
        o.u32(manager + 0xac, self.session if current else 0)
        o.u32(manager + 0xb0, connection)
        o.u32(manager + 0x130, server)
        o.u32(manager + 0x140, types)
        o.write(self.mp, bytes(0x2460))
        o.u32(self.mp + 4, manager)
        o.u32(self.mp + 0x2ec, host)
        o.u32(ONLY, self.mp if on else 0)
        p.probe_li_run  # (the ctypes handle exists)
        p.probe_nm_net(int(on), host, server, int(current), connection, players, types, maxp, curp)
        off = r.choice((0x4cc, 0x4d0, 0x4c8, 0x4c4, 0x4bc, 0x4c0))
        state = r.choice((1, 8, 10, 0xb, 0xc, 0xd, 0xe))
        lg = o.r32(ti.GLOBAL_LOG)
        o.u32(lg + 0x4b4, self.screen_at(off))
        o.u32(lg + 0x224, state)
        p.probe_nm_screen(off, state)
        for offset, index in ((0x4c8, 4), (0x4c8, 10), (0x4c4, 4), (0x4c4, 5), (0x4bc, 4), (0x4bc, 5)):
            text = r.choice(WORDS)
            e = self.element_at(offset, index)
            if e:
                size = s32(o.r32(e + 0x4bc))
                data = text[:max(size - 1, 0)] if size > 0 else b''
                o.write(o.r32(e + 0x4c0), data + b'\0')
            p.probe_nm_text(offset, index, text[:max(size - 1, 0)] if e and size > 0 else b'')
        games, selected = 0, r.choice((-1, -1, -1, 0, 1, 2))
        self.selected = selected  # (no lines: the list's draw reads the lines it holds)
        e = self.element_at(0x4c8, 2)
        if e:
            o.u32(e + 0x8f8, games)
            o.u32(e + 0x8fc, selected & 0xffffffff)
        p.probe_nm_games(0x4c8, 2, games, selected)
        self.world[11] = on

    def set_zone(self, r):
        browsers = [b'', b'"C:\\Program Files\\Internet Explorer\\iexplore.exe" -nohome', b'"C:\\Program Files\\Internet Explorer\\IEXPLORE.EXE" %1',
                    b'C:\\Foo\\bar.exe %1', b'iexplore', b'C:\\Foo\\bar.exe -x %1 -y', b'"C:\\a b\\c.exe"', b' "x.exe" /k %1',
                    b'%1', b'c:\\a.exe %', b'C:\\' + b'long' * 30 + b'.exe -a -b %1', b'.', b'"', b'""', b'C:\\Program Files\\x.exe " %1']
        names = [b'Path', b'path', b'Pkey', b'x', b'Language', b'Player']
        z = self.zone
        z.update(zone=r.randrange(2), web=r.randrange(2), game=r.randrange(2), launch=r.randrange(2), error=r.choice((0, 2, 5, 193)),
                 browser=r.choice(browsers), values=[(r.choice(names), b'C:\\Games\\' + r.choice((b'MC', b'x y', b''))) for _ in range(r.randrange(4))])
        count = len(z['values'])
        self.probe.probe_nm_zone(z['zone'], z['web'], z['game'], z['launch'], z['error'], z['browser'], count,
                                 b''.join(n + b'\0' for n, _ in z['values']) or b'\0', b''.join(v + b'\0' for _, v in z['values']) or b'\0')

    # --- the compare ---
    def orig_nm_dump(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        lg = o.r32(ti.GLOBAL_LOG)
        cur = o.r32(lg + 0x4b4)
        place = 0
        if cur:
            place = 99
            for k, off in enumerate(SCREENS):
                if o.r32(lg + off) == cur:
                    place = k + 1
                    break
        v = [place, r(lg + 0x224), r(lg + 0x228), r(NUM_LAN)]
        for off in SCREENS:
            s = o.r32(lg + off)
            v.append(r(s + 0x54) if s else -1)
        for dlg_off in (0x18a8, 0x18ac):
            d = o.r32(lg + dlg_off)
            if not d:
                continue
            routine = o.r32(d + 0x4c8)
            v += [IDS.get(routine, 99) if routine else 0, r(d + 0x4bc), r(d + 0x4cc), r(d + 0x4d4),
                  self.psum(o.r32(d + 0x4c4)), r(d + 0x54)]
            for off in (0x4d8, 0x4dc):
                b = o.r32(d + off)
                if b:
                    f = o.r32(self.vcall_at(b, 0x144) + 4)
                    v.append(IDS.get(f, 99) if f else 0)
                else:
                    v.append(-1)
        buf = o.alloc(0x100)
        for off, index in ((0x4c8, 2), (0x4c8, 3), (0x4c4, 10), (0x4c0, 3)):
            e = self.element_at(off, index)
            if e == 0:
                v.append(-9)
                continue
            v.append(r(e + 0x4c4))
            for line in range(1, 9):
                o.write(buf, bytes(0x100))
                got = s32(o.call(0x006e7090, ecx=e, stack_args=(line, buf, 0xff)))
                v += [got, self.psum(buf) if got else 0]
        return v

    def check(self, what):
        got = (I32 * 4096)()
        n = self.probe.probe_nm_log(got)
        port_log, orig_log = list(got[:n]), self.nlog
        self.nlog = []
        if port_log != orig_log:
            k = next((j for j in range(min(len(port_log), len(orig_log))) if port_log[j] != orig_log[j]),
                     min(len(port_log), len(orig_log)))
            raise Fail(f'{what}: the calls differ at {k}: port {port_log}, original {orig_log}')
        self.seen['logs'] += len(orig_log)
        out = (I32 * 256)()
        n = self.probe.probe_nm_dump(out)
        want, have = self.orig_nm_dump(), list(out[:n])
        if want != have:
            k = next((j for j in range(min(len(have), len(want))) if have[j] != want[j]), min(len(have), len(want)))
            raise Fail(f'{what}: the state differs at {k} of {len(have)}/{len(want)}: port {have}, original {want}')
        self.compare_init(what)

    def run_original(self, what, addr, args=()):
        try:
            self.o.call(addr, stack_args=args)
        except Exception as e:  # noqa: BLE001
            from unicorn.x86_const import UC_X86_REG_EIP
            raise Fail(f'{what}: the original faulted at {self.o.uc.reg_read(UC_X86_REG_EIP):#x}: {e}')

    def one_call(self, r, rnd, k):
        o, p = self.o, self.probe
        self.set_world(r)
        kind = r.choice(('routine', 'routine', 'callback', 'handler', 'handler', 'lan'))
        if kind == 'lan':  # the LAN screen's game list changing with a session found: the join button's state
            maxp = r.choice((1, 2, 4, 6))
            curp = r.choice((maxp - 1, maxp, maxp + 1)) if r.random() < 0.8 else r.randrange(7)
            self.world[4] = 1
            p.probe_nm_set(4, 1)
            o.u32(self.session + 0x2c, maxp)
            o.u32(self.session + 0x30, curp)
            p.probe_nm_session(maxp, curp)
            e = self.element_at(0x4c8, 2)
            o.u32(e + 0x8fc, 0xffffffff)
            p.probe_nm_games(0x4c8, 2, 0, -1)
            self.selected = -1
            kind = 'handler'
            forced = True
        else:
            forced = False
        if kind == 'routine':
            a = 22 if r.random() < 0.2 else r.choice([i for i, x in enumerate(ROUTINES) if x])
            what = f'round {rnd} call {k}: routine {a} ({ROUTINES[a]:#x})'
            if a == 13 and self.world[7] not in (0, -0x7788fea2):  # (Dial asserts)
                return
            z = self.zone
            if a == 22 and not z['zone'] and z['game']:
                name_size, data_size, found = 0x31, 0x63, False
                for label, text in z['values']:  # (each read leaves the sizes at what it read: a longer one then fails)
                    if len(label) + 1 > name_size or len(text) + 1 > data_size:
                        break
                    name_size, data_size = len(label), len(text) + 1
                    if label[:1] in (b'P', b'p'):
                        found = True
                        break
                if not found:
                    return  # (the original asks the Zone's key for a value named P until it gets one: for ever, FIX (bug))
            if a == 22:
                text = z['browser'].lstrip(b'" ') if z['web'] and len(z['browser']) < 99 else b''
                if not any(c in text for c in b'".'):
                    return  # (without a value to read, or a quote or a dot in it, the original scans on through its stack: FIX (A), FIX (bug))
            if a == 22:  # (the original parses the stack it did not fill when the registry read fails: the port clears it, FIX (bug))
                o.write(0x30000000 - 0x20000, bytes(0x1f000))
            self.run_original(what, ROUTINES[a])
            p.probe_nm_call(1, a, 0)
            self.seen['zone'] += int(a == 22)
        elif kind == 'callback':
            a = r.choice([i for i, x in enumerate(CALLBACKS) if x])
            arg = r.choice((0, 1, 2, -1, 3, 0x80004005))
            what = f'round {rnd} call {k}: callback {a} ({CALLBACKS[a]:#x}, {arg})'
            self.run_original(what, CALLBACKS[a], () if a == 4 else (arg & 0xffffffff,))
            p.probe_nm_call(2, a, arg)
        else:
            which = 4 if forced else r.randrange(8)
            off, index = ((0x4cc, 2), (0x4c4, 10), (0x4c8, 3), (0x4c0, 3), (0x4c8, -1), (0x4bc, 5), (0x4bc, -1), (0x4c4, -1))[which]
            etype, wparam, key = r.choice(EVENT_TYPES), r.randrange(9), r.choice((0, 8, 0x30, 0x31, 0x39, 0x41, 0x0d))
            if forced or (which in (2, 4) and r.random() < 0.5):
                etype, wparam = 0x1e, 3
            what = f'round {rnd} call {k}: handler {which} ({HANDLERS[which]:#x}) on {off:#x}[{index}], event {etype:#x}/{wparam}/{key:#x}'
            obj = self.screen_at(off) if index < 0 else self.element_at(off, index)
            if obj == 0 or (which == 4 and etype == 0x1e and wparam == 3 and (not self.world[4] or self.selected >= 0)):  # (the original reads through the session it did not find)
                return
            o.write(self.event, bytes(0x28))
            o.u32(self.event, etype)
            o.write(self.event + 0xe, bytes([key]))
            o.u32(self.event + 0x1c, wparam)
            self.run_original(what, HANDLERS[which], (obj, self.event))
            p.probe_nm_handler(which, off, index, etype, wparam, key)
            self.seen['handlers'] += 1
        self.seen['calls'] += 1
        self.check(what)

    def run_world(self, r, rnd):
        self.run_round(r, 2 * rnd + 1)  # the whole of Logistics::init, both sides, compared
        if self.screen_at(0x4d0) == 0:  # a demo has no network screens
            return
        self.probe.probe_nm_hooks()
        self.nlog = []
        for k in range(30):
            self.one_call(r, rnd, k)


def run_chunk(rounds, seed):
    r = random.Random(seed)
    t = NetMenu()
    try:
        for rnd in range(rounds):
            t.run_world(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: {s["calls"]} calls, {s["handlers"]} handlers, {s["zone"]} browser launches, {s["logs"]} logged numbers')


def main():
    if len(sys.argv) > 3 and sys.argv[1] == 'chunk':
        return run_chunk(int(sys.argv[2]), int(sys.argv[3]))
    import re
    import subprocess
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 24
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 288
    total, k = {}, 0
    for k in range(rounds):
        cmd, env = child(__file__, ['chunk', '1', str(seed + k)])
        done = subprocess.run(cmd, capture_output=True, text=True, env=env)
        line = next((ln for ln in reversed(done.stdout.splitlines()) if ln.startswith(('OK', 'FAIL'))), '')
        if done.returncode != 0 or not line.startswith('OK'):
            finish(False, f'chunk {k} (seed {seed + k}): {line or done.stderr.strip()[-600:]}')
        for count, name in re.findall(r'(\d+) ([a-z ]+?)(?:,|$)', line[4:]):
            total[name] = total.get(name, 0) + int(count)
    finish(True, f'OK: the network menus against the original ({", ".join(f"{v} {kk}" for kk, v in total.items())})')


if __name__ == '__main__':
    main()
