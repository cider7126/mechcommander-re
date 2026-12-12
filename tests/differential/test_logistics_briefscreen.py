"""The briefing screen (logistics\\logbri.cpp, docs/logistics.md, L12): BriefingScreen's init, drawBackground (the terrain
map, the slot covers and, in a multiplayer game, the drop zones' markers), display, destroy, mpCalcTonnages, setUpMission,
setUpOperation, StopSmackerMovies, ShowGUIWindow and handleEvent (the hover tips, the clicks, the launch, the keys, the
timers) against the original x86 running the real functions, on test_logistics_brief.py's world. The routines the screen
calls that belong to later stories, the sounds, the chat and the timers are logged on both sides. The movie is not played
(no movie name): the Smacker player has its own tests (docs/movies.md).

    python3 -I tests/differential/test_logistics_briefscreen.py [rounds] [seed]
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_brief as tbr  # noqa: E402
import test_widgets as tw  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
SCREEN_VTABLE = 0x00782f14
SCREEN_INIT, DRAW_BG, DISPLAY, DESTROY, MP_CALC, CALC, DRAW_BAR = (0x006da4b0, 0x006da9c0, 0x006db5b0, 0x006db6e0, 0x006db880,
                                                                   0x006dbb10, 0x006dbee0)
HANDLE, SHOW, SET_OP, SET_MISSION, STOP, SET_DEPLOY, DELETE = (0x006dc270, 0x006dcef0, 0x006dcf30, 0x006dd290, 0x006dd3b0,
                                                              0x006dd410, 0x006f0310)
EXTERNALS = {  # address: (log code, arguments, what it pops)
    0x006f3c30: (60, 0, 0), 0x006f3780: (61, 1, 4), 0x006f43f0: (62, 1, 4), 0x006f1a80: (63, 1, 4), 0x006ffa50: (64, 1, 4),
    0x007062d0: (65, 0, 0), 0x0072b720: (66, 0, 4), 0x0061e2e0: (68, 0, 0), 0x00606b60: (69, 0, 0),
}
IS_CHANNEL, SEND_CHAT, HOME_TEAM, ADD_TIMER, REMOVE_TIMER, SET_CURSOR, TICKER_SET, LOAD_STRING = (
    0x0073a6c0, 0x00606690, 0x006086c0, 0x00615530, 0x006155f0, 0x00615690, 0x007297d0, 0x0075aa30)
MPLAYER, SCREEN_WINDOW, TERRAIN_PATH, MOVIE_OVER, RESOURCE, CHEATS, IN_DEMO = (0x007a9e2c, 0x007ab154, 0x007aa8d0, 0x007ab294,
                                                                               0x00808638, 0x0080879c, 0x00808798)
MISSION_PTR = 0x008087a8
SHOW_SCREEN = 0x0071eba0  # BriefingBox::drawVehicleBackground, never called: stands for the session screen's vtable slot 0xfc
SIGS = {
    'probe_s12_make': ([], None), 'probe_s12_call': ([I32, I32], None), 'probe_s12_event': ([I32] * 6, None),
    'probe_s12_dump': ([ctypes.POINTER(I32)], I32), 'probe_s12_pixels': ([S], I32), 'probe_s12_ticker': ([S], I32),
    'probe_s12_world': ([S, S, I32], None), 'probe_s12_log': ([ctypes.POINTER(I32), I32], I32), 'probe_s12_hover': ([I32, S], None),
    'probe_s12_mp': ([I32, I32, I32, S, I32], None), 'probe_s12_pos': ([I32, ctypes.c_uint32], None), 'probe_s12_misc': ([I32, I32], None),
    'probe_s12_free': ([], None), 'probe_s12_timers': ([ctypes.POINTER(I32)], I32), 'probe_cloadstring': ([ctypes.c_uint32, ctypes.c_char_p, I32], I32),
}
HOVERS = ((2, 2), (5, 0x14), (5, 0x28), (5, 0x3a), (5, 0x4c), (0x210, 5), (0x100, 0x60), (0x100, 0x1a0), (0x215, 0x150),
          (0x300, 0x1b0), (0x30, 0x1c0), (0xc5, 0x70), (0xc5, 0xf0), (0x1f4, 0x3), (0x60, 0x60), (0x2d0, 0x1e0))
CLICKS = ((5, 0x3a), (5, 0x4c), (5, 0x14), (0xc5, 0x70), (0xc5, 0xe5), (0x210, 0x150), (0x20, 0x20), (0xe0, 0x30),
          (0x211, 0x14b), (0x206, 0x14f))


RECTS = ((2, 2, 0xd0, 0xd), (2, 0x10, 0xd0, 0x21), (2, 0x22, 0xd0, 0x33), (2, 0x34, 0xd0, 0x45), (2, 0x46, 0xd0, 0x57),
         (0x20c, 2, 0x24d, 0xd), (0xde, 0x1a, 0x14a, 0x164), (0x20d, 0x148, 0x26a, 0x15a), (0xd3, 0x16f, 0x27f, 0x1df),
         (7, 0x15d, 0xcb, 0x1d8), (0xc2, 0x67, 0xcf, 0xde), (0xc2, 0xe0, 0xcf, 0x14a), (2, 0x34, 0xd1, 0x45), (2, 0x46, 0xd1, 0x57),
         (2, 0x10, 0xd1, 0x21), (0xc2, 0x67, 0xd1, 0xde), (0xc2, 0xdf, 0xd1, 0x14a), (0x205, 0x14a, 0x270, 0x15c)) + tuple(
    tbr.SLOT_RECTS)


def edge_point(r):
    """A point on or one off the edge of one of the screen's rectangles."""
    left, top, right, bottom = r.choice(RECTS)
    x = r.choice((left - 1, left, right - 1, right, r.randrange(left, right)))
    y = r.choice((top - 1, top, bottom - 1, bottom, r.randrange(top, bottom)))
    return x, y


class Screen(tbr.Brief):
    real = ()  # EXTERNALS' addresses the subclass runs for real

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.l12log = []
        self.timers = []
        self.lobby = []
        self.ticker_text = ''
        self.channel = 0
        art = Path(self.art_dir.name)
        made = random.Random(239)
        for name, (w, h) in (('lsbbk00', (0x280, 0x1e0)), ('lsbbk01', (0xb9, 0x6b)), ('lsbdw00', (0xe6, 0x6b)),
                             ('lsbdw01', (0xe6, 0x6b)), ('lsbdw02', (0xe6, 0x6b)), ('lsbdw03', (0xe6, 0x6b)),
                             ('lsbdw08', (0xe6, 0x6b)), ('lsbdf06', (0x32, 0x2c)), ('lsb_op0', (0xb0, 0x70)),
                             ('lsb_op6', (0xb0, 0x70)), ('lsbdf01', (60, 20))):
            self.tga(art / 'logart' / f'{name}.tga', w, h, made)
        # The terrain: the mission's .log.tga and .fit under terrainPath.
        terrain = art
        self.tga(terrain / 'bsmission.log.tga', 64, 64, made)
        (terrain / 'bsmission.fit').write_bytes(b'FITini\r\n[TerrainData]\r\nl VerticesBlockSide = 20\r\nl BlocksMapSide = 8\r\n'
                                                b'f MetersPerVertex = 5.5\r\nFITend\r\n')
        path = (str(terrain) + '/').encode()
        o.write(TERRAIN_PATH, path + b'\0')
        p.probe_s12_world(path, b'bsmission', 0)
        lg = self.logistics
        o.u32(lg + 0x480, self.string('bsmission'))
        o.u32(lg + 0x18b8, 0)
        # The stand-ins, logged.
        o.stub_function(tw.ASSERT, self.assert_text)
        for at, (code, n, pops) in EXTERNALS.items():
            if at not in self.real:
                self.external(at, code, n, pops)
        o.stub_function(IS_CHANNEL, lambda o_: (self.l12log.extend([67, s32(o_.arg(0))]), 0)[1], 4)
        o.stub_function(ADD_TIMER, self.add_timer, 0x18)
        o.stub_function(REMOVE_TIMER, self.remove_timer, 8)
        o.stub_function(SET_CURSOR, lambda o_: 0, 4)
        o.stub_function(SEND_CHAT, lambda o_: (self.l12log.extend([70, s32(o_.arg(0)), *self.text(o_.arg(1))]), 0)[1], 8)
        o.stub_function(HOME_TEAM, lambda o_: self.home, 0)  # (the port's runs: tests/netsession.h)
        o.stub_function(SHOW_SCREEN, lambda o_: (self.l12log.extend([75, s32(o_.arg(0))]), 0)[1], 4)
        o.stub_function(LOAD_STRING, self.load_string, 0)
        self.home = o.alloc(0x20)
        self.vt = o.alloc(0x200)
        o.u32(self.vt + 0xfc, SHOW_SCREEN)
        self.session = o.alloc(0x600)
        o.u32(self.session, self.vt)
        self.lobby.append(o.alloc(0x600))
        o.u32(self.lobby[0], self.vt)
        window = o.call(LOBJ_NEW, stack_args=(0x4bc,))
        o.call(tw.OBJ_CTOR, ecx=window)
        o.u32(window, LOBJ_VTABLE)
        o.u32(SCREEN_WINDOW, window)
        ticker = o.call(LOBJ_NEW, stack_args=(0x5e0,))
        o.call(tw.OBJ_CTOR, ecx=ticker)
        o.u32(ticker, 0x00782cac)
        o.call(0x00729520, ecx=ticker)
        o.call(0x007297c0, ecx=ticker, stack_args=(self.fonts_at[1],))
        o.u32(0x007ab1a0, self.fonts_at[1])
        o.u32(lg, ticker)
        self.ticker = ticker
        self.l12log = []
        scenarios = o.alloc(0x10)
        o.u32(scenarios, self.string('scenario'))
        o.u32(self.mission + 0x24, scenarios)
        o.u32(self.mission + 0x20, 0)
        self.mp = o.alloc(0x400)
        o.u32(self.mp + 4, o.alloc(0x100))
        for k, off in enumerate((0x113c, 0x1148, 0x1160, 0x116c)):
            port = self.new_lport()
            o.call(tbr.LPORT_INIT, ecx=port, stack_args=(40, 12, u(-1)))
            pixels = bytes(made.randrange(256) for _ in range(40 * 12))
            o.write(o.r32(o.r32(port + 0xc)), pixels)
            o.u32(lg + off, port)
            p.probe_s12_hover(k, pixels)
        self.seen.update(screens=0, hovers=0, clicks=0, mp=0, backgrounds=0, ops=0, keys=0, timers=0, events=0, launches=0, ready=0, main=0, purchase=0, repair=0, exits=0, cheats=0)

    def tga(self, path, w, h, made):
        head = bytearray(18)
        head[1], head[2], head[16] = 1, 1, 8
        struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, w, h)
        path.write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + w * h)))

    def external(self, at, code, n, pops):
        def fn(o_):
            self.l12log += [code] + [(s32(o_.arg(k)) & 0xffff) if code == 64 else s32(o_.arg(k)) for k in range(n)]
            return 0
        self.o.stub_function(at, fn, pops)

    def text(self, addr):
        raw = bytearray()
        while True:
            c = self.o.read(addr + len(raw), 1)[0]
            if c == 0:
                break
            raw.append(c)
        return [len(raw)] + list(raw)

    def add_timer(self, o_):
        if o_.arg(0) == getattr(self, 'fs', None):
            self.timers.append(o_.arg(1) & 0xffff)
        return 0

    def remove_timer(self, o_):
        if o_.arg(0) == getattr(self, 'fs', None):
            if (o_.arg(1) & 0xffff) in self.timers:
                self.timers.remove(o_.arg(1) & 0xffff)
        elif o_.arg(0) in (self.lobby[0], self.o.r32(self.logistics + 0x4e8)):
            self.l12log += [76, o_.arg(1) & 0xffff]
        return 0

    def assert_text(self, o_):
        if o_.arg(0):
            return 0
        at, text = o_.arg(2), b''
        while at and len(text) < 100 and o_.read(at, 1) != b'\0':
            text += o_.read(at, 1)
            at += 1
        self.fail(f'the original asserted ({o_.arg(1):#x}) {text!r}')

    def load_string(self, o_):
        buf = ctypes.create_string_buffer(0x400)
        n = self.probe.probe_cloadstring(o_.arg(1), buf, s32(o_.arg(3)))
        self.o.write(o_.arg(2), buf.raw[:max(n, 0)] + b'\0')
        return max(n, 0)

    # --- the screen ---
    def misc(self, what, value, addr):
        """A global or field set on both sides (addr: the original's)."""
        self.o.u32(addr, value & 0xffffffff)
        self.probe.probe_s12_misc(what, value)

    def memory(self, pair, address, size):
        """The heaps' bytes, less the 8 after the last block: the ticker's text pane (Ticker::setString, docs/fixes.md) is
        written one row wider than its buffer, and the original's overrun lands on the heap's end marker."""
        a, c = super().memory(pair, address, size)
        a, c = bytearray(a), bytearray(c)
        a[-12:-4] = c[-12:-4] = bytes(8)
        return bytes(a), bytes(c)

    def lobby_screens(self, on):
        o, lg = self.o, self.logistics
        if on:
            self.kept = [o.r32(lg + 0x4e4), o.r32(lg + 0x50c)]
        o.u32(lg + 0x50c, self.session if on else self.kept[1])
        o.u32(lg + 0x4e4, self.lobby[0] if on else self.kept[0])

    def make_screen(self):
        o = self.o
        self.lobby_screens(True)
        scr = o.call(LOBJ_NEW, stack_args=(0x5cc,))
        o.call(tw.OBJ_CTOR, ecx=scr)
        o.u32(scr, SCREEN_VTABLE)
        o.write(scr + 0x4bc, bytes(0x5cc - 0x4bc))
        self.fs = scr
        self.timers = []
        o.call(SCREEN_INIT, ecx=scr)
        self.saved_current = o.r32(self.logistics + 0x4b4)
        o.u32(self.logistics + 0x4b4, scr)
        self.fs = scr
        self.probe.probe_s12_make()
        self.cmp12('init', heap=True)

    def pixels_of(self, a):
        return self.orig_pixels(a)

    def cmp12(self, what, heap=False):
        o, p = self.o, self.probe
        out = (I32 * 8192)()
        n = p.probe_s12_log(out, 8192)
        got, want = list(out[:n]), self.l12log
        self.l12log = []
        for code, name in ((66, 'launches'), (69, 'ready'), (63, 'main'), (61, 'purchase'), (62, 'repair'), (65, 'exits'), (64, 'cheats')):
            self.seen[name] += got.count(code)
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the calls differ at {k}: port {got[max(0, k - 6):k + 6]}, original {want[max(0, k - 6):k + 6]}')
        n = p.probe_bs_log(out, 8192, 1)
        got, want = list(out[:n]), self.blog
        self.blog = []
        if got != want:
            self.fail(f'{what}: the sounds differ: port {got[:12]}, original {want[:12]}')
        fs, lg = self.fs, self.logistics
        r = lambda a: s32(o.r32(a))  # noqa: E731
        want = [r(fs + 0x5c4), r(fs + 0x4bc), r(fs + 0x4c4), r(fs + 0x4c8), r(fs + 0x4cc), r(fs + 0x4d0), r(fs + 0x4d4),
                r(fs + 0x5c8), r(fs + 0x54), r(tbr.CUR_TON), r(RESOURCE), r(MOVIE_OVER), r(lg + 0x18c0)]
        want += [int(o.r32(fs + off) != 0) for off in (0x4dc, 0x4e0, 0x4e8, 0x4ec, 0x4f0, 0x4c0, 0x4f4, 0x4f8, 0x4fc)]
        n = p.probe_s12_dump(out)
        got = list(out[:n])
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), 0)
            self.fail(f'{what}: the state differs at {k}: port {got}, original {want}')
        buf = ctypes.create_string_buffer(0x280 * 0x1e0 + 16)
        n = p.probe_s12_pixels(buf)
        got = None if n < 0 else buf.raw[:n]
        want = self.pixels_of(fs)
        if got != want:
            k = next((j for j in range(min(len(got or b''), len(want or b''))) if got[j] != want[j]), None)
            self.fail(f'{what}: the pixels differ at {k}: port {None if got is None else len(got)} bytes, original '
                      f'{None if want is None else len(want)}')
        timers = (I32 * 32)()
        n = p.probe_s12_timers(timers)
        if sorted(timers[:n]) != sorted(self.timers):
            self.fail(f'{what}: the timers: port {sorted(timers[:n])}, original {sorted(self.timers)}')
        text = ctypes.create_string_buffer(0x200)
        p.probe_s12_ticker(text)
        want = o.read(self.ticker + 0x4bc, 0x100).split(b'\0')[0]
        if text.value != want:
            self.fail(f'{what}: the ticker reads {text.value!r}, the original {want!r}')
        if heap:
            self.compare_heap(self.lheap, 'logisticsHeap', what)

    def ev12(self, typ, x, y, key=0, w=0, scan=0):
        o = self.o
        ev = o.alloc(0x30)
        o.write(ev, bytes(0x30))
        o.u32(ev, typ)
        o.write(ev + 0xe, bytes([key]))
        o.write(ev + 0x10, struct.pack('<h', scan))
        o.u32(ev + 0x14, u(x))
        o.u32(ev + 0x18, u(y))
        o.u32(ev + 0x1c, w)
        o.call(HANDLE, ecx=self.fs, stack_args=(ev,))
        self.probe.probe_s12_event(typ, x, y, key, w, scan)
        self.seen['events'] += 1

    def mp_world(self, on, team, home, name, r):
        o, p = self.o, self.probe
        o.u32(MPLAYER, self.mp if on else 0)
        o.u32(self.mp + 0x2f8, team)
        rec = o.alloc(0x40)
        o.write(rec + 4, name + b'\0')
        o.u32(o.r32(self.mp + 4) + 0xc8, rec)
        o.u32(self.home + 8, home)
        p.probe_s12_mp(on, team, home, name, 0)
        lg = self.logistics
        for i in range(12):
            bits = f32b(r.choice((0.0, r.uniform(-900, 900), r.uniform(-60, 60), 2000.0)))
            o.u32(lg + 0x270 + 4 * i, bits)
            p.probe_s12_pos(i, bits)

    def step12(self, r, rnd, k):
        o, p = self.o, self.probe
        mp = o.r32(MPLAYER) != 0
        for off in (0x4e4, 0x4e8):  # the lobby screens' timer flags: the original removes a timer only when set
            o.u32(o.r32(self.logistics + off) + 0x4c0, 1)
        what = f'round {rnd} step {k}'
        roll = r.random()
        if roll < 0.08:
            self.scall(0, 'drawBackground', DRAW_BG)
            self.seen['backgrounds'] += 1
        elif roll < 0.12:
            self.scall(1, 'display', DISPLAY)
        elif roll < 0.18:
            self.scall(4, 'setUpMission', SET_MISSION)
        elif roll < 0.24:
            self.scall(5, 'setUpOperation', SET_OP)
            self.seen['ops'] += 1
        elif roll < 0.28:
            self.scall(6, 'StopSmackerMovies', STOP)
        elif roll < 0.33 and mp:
            self.scall(3, 'mpCalcTonnages', MP_CALC)
        elif roll < 0.36:
            self.scall(8, 'calcTonnages', CALC)
        elif roll < 0.37:
            self.set_global(tbr.CUR_TON, r.choice((0, 1, 20, 99, 100, 101, 400, 5000)), 0)
            self.set_global(tbr.MAX_TON, r.choice((1, 50, 100, 400, 100000)), 1)
            self.scall(9, 'drawTonnageBar', DRAW_BAR)
        elif roll < 0.38:
            v = r.choice((0, -1))
            o.call(SHOW, ecx=self.fs, stack_args=(u(v),))
            p.probe_s12_call(7, v)
        elif roll < 0.46:
            which = r.choice((3, 6, 7))
            val = r.choice((0, 0, -1, 1))
            self.misc(which, val, self.fs + {3: 0x4c8, 6: 0x5c8, 7: 0x4c4}[which])
        elif roll < 0.5:
            self.misc(1, r.choice((0, -1)), MOVIE_OVER)
            self.misc(5, r.choice((0, 0, 1)), self.logistics + 0x18c0)
            self.misc(2, r.choice((0, 0, 1)), IN_DEMO)
        elif roll < 0.54:
            self.misc(0, r.choice((0, 1)), CHEATS)
            self.keys = set(r.sample((0x11, 0x12), r.choice((0, 1, 2, 2))))
            for vk in (0x11, 0x12):
                p.probe_bs_set(8, vk, int(vk in self.keys))
                p.probe_s12_misc(9, vk)
        elif roll < 0.66:
            x, y = edge_point(r) if r.random() < 0.6 else r.choice(HOVERS) if r.random() < 0.6 else (r.randrange(0, 0x290), r.randrange(0, 0x1f0))
            self.ev12(7, x, y)
            self.seen['hovers'] += 1
        elif roll < 0.82:
            x, y = edge_point(r) if r.random() < 0.5 else r.choice(CLICKS) if r.random() < 0.7 else (r.randrange(0, 0x290), r.randrange(0, 0x1f0))
            self.ev12(1, x, y)
            self.ev12(4, x, y)
            self.seen['clicks'] += 1
        elif roll < 0.9:
            key = r.choice((0x1b, 0x41, 0xbb, 0x1b))
            typ = r.choice((8, 9))
            self.ev12(typ, 5, 5, key, 0, r.choice((0x1c, 0x2a, 0x30)))
            self.seen['keys'] += 1
        else:
            self.ev12(0x13, 5, 5, 0, r.choice((5, 6, 6)), 0)
            self.seen['timers'] += 1
        self.cmp12(what, heap=(k % 8 == 0))

    def scall(self, which, name, addr):
        self.o.call(addr, ecx=self.fs)
        self.probe.probe_s12_call(which, 0)


def f32b(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 12
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 239)
    t = Screen()
    calls = 0
    try:
        for rnd in range(rounds):
            if not t.make_round(r, rnd):
                continue
            mp = r.random() < 0.5
            t.mp_world(mp, r.choice((0, 1)), r.choice((1, 2, 3)), r.choice((b'Alpha', b'Bo', b'x' * 20)), r)
            for i in range(12):
                for j in (0, 1):
                    if r.random() < 0.4:
                        count = t.nm if j == 0 else t.nv
                        if count:
                            v = r.randrange(count)
                            t.o.u32(t.logistics + 0x2a0 + 8 * i + 4 * j, v)
                            t.probe.probe_bs_set(4 + j, i, v)
            t.misc(4, r.choice((0, 500, 100000)), RESOURCE)
            t.set_global(t.logistics + 0x18bc, r.choice((0, 1, 1)), 2)
            t.set_global(tbr.MAX_TON, r.choice((100000, 100000, 50, 400)), 1)
            t.make_screen()
            t.seen['screens'] += 1
            t.seen['mp'] += int(mp)
            for k in range(40):
                t.step12(r, rnd, k)
                calls += 1
            t.finish_round(rnd)
            t.o.call(DELETE, ecx=t.fs, stack_args=(1,))
            t.probe.probe_s12_free()
            t.o.u32(t.logistics + 0x4b4, t.saved_current)
            t.lobby_screens(False)
            t.compare_heap(t.lheap, 'logisticsHeap', f'round {rnd}: the screen freed')
            t.o.u32(MPLAYER, 0)
            t.probe.probe_s12_mp(0, 0, 0, b'', 0)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the briefing screen, {calls} steps in {rounds} rounds ({s["screens"]} screens, {s["mp"]} multiplayer, '
                 f'{s["events"]} events: {s["hovers"]} hovers, {s["clicks"]} clicks, {s["keys"]} keys, {s["timers"]} timers; '
                 f'{s["backgrounds"]} backgrounds, {s["ops"]} operations; {s["launches"]} launches, {s["ready"]} ready, '
                 f'{s["main"]} main, {s["purchase"]} purchase, {s["repair"]} repair, {s["exits"]} exits), against the original')


if __name__ == '__main__':
    main()
