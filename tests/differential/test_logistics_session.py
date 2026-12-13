"""The lobby screen (logistics\\logsession.cpp, docs/logistics.md, M3): SessionScreen's init, destroy, draw, handleEvent (the
timer's point sync and ping, a name dropped on a team's row) and activate against the original x86 running the real
functions, on test_logistics_brief.py's world.

    python3 -I tests/differential/test_logistics_session.py [rounds] [seed]

Each of `rounds` (default 14) rounds makes a network game at random (this machine the host or not, the server or not,
the session's players, the two teams' groups or none, a session or none, the local player's number), the screen (init),
then 30 random calls: activate (joined or not), draw (the mission and players text, the map name, the teams' points over
their groups' counts), the timer events (the points typed in the two boxes, the last sent, the ping window, the clock), the
drop events (a name object moved over a team's row or off them) and display. After each: the calls the screen made to
what belongs to M3b and the network (a log), every field of the screen and of each child (the buttons' pictures,
callbacks and states, the points' boxes, the description, the name objects), the chat window, ticker and lights the
screen takes, MPlayer's check-in table and chat callback, the screen's pixels, the timers, and every 8 calls the logistics
heap. Last the screen is deleted and the heap compared again.

What the port stands in for (docs/fixes.md, SessionScreenHooks): assignPlayer, cancelMission, controlsOn, controlsOff,
someoneCheckedIn, PlayerNameObject::setPlayerId, SessionManager::SendPing, Cancel and the sending of a message, timeGetTime:
stubs on the original, logged. lToolButton and lSpinnerButton are lButton on both sides, PlayerNameObject keeps its own init, setFont and destroy, its draw and handleEvent are lObject's (M3b's)
(the original's vtables hold lButton's and lObject's slots), and the routines the screen hands its buttons and its paint routine
(SessionScreenDrawRoutine) are compared by which one they are, not run.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_brief as tbr  # noqa: E402
import test_widgets as tw  # noqa: E402
from netsession import make_manager  # noqa: E402
from unicorn import UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
SCREEN_VTABLE = 0x0078317c
INIT, DRAW, HANDLE, ACTIVATE, DELETE = 0x0070cb30, 0x0070dbe0, 0x0070ddd0, 0x0070e120, 0x006f04f0
LTOOL_VTABLE, LBUTTON_VTABLE, LSPINNER_VTABLE, PLAYER_VTABLE = 0x00781d14, 0x007816f0, 0x007839f8, 0x007838c4
CHAT_VTABLE, CHAT_SIZE, CHAT_INIT, CHAT_INPUT_VTABLE = 0x007832b0, 0x4d0, 0x0070aed0, 0x00783790
ASSIGN, CANCEL_MISSION, CONTROLS_ON, CONTROLS_OFF, CHECKED_IN, SET_ID = (0x0070e6b0, 0x0070fa30, 0x00710030, 0x00710180, 0x0070ef90,
                                                                        0x0070c570)
CANCEL_TO_MPLAYER, CANCEL_TO_SESSION = 0x00703800, 0x007038b0
CANCEL, SEND_PING, SEND_GROUP, CLOADSTRING, SET_STRING = 0x00703650, 0x00752f80, 0x00753470, 0x0075aa30, 0x006e1a20
OPERATOR_NEW, OPERATOR_DELETE = 0x007602a4, 0x007602b2
ADD_TIMER, REMOVE_TIMER = 0x00615530, 0x006155f0
IMP_TIME, IMP_INTERSECT = 0x0077a304, 0x0077a2a0
SCREEN_WINDOW, MPLAYER, LAUNCHED = 0x007ab154, 0x007a9e2c, 0x0080a850
PING_UNTIL, PINGING = 0x00808684, 0x00808688
LG_BLACK, LG_WHITE, MED_WHITE = 0x007ab1b8, 0x007ab1c0, 0x007ab1a0
TABLE, COLORS = 0x007aadf8, 0x1484
ROUTINES = {0x0070b780: 1, 0x0070c730: 2, 0x0070c7d0: 3, 0x0070cac0: 4, 0x00703800: 5, 0x00703650: 6, 0x006fe650: 7, 0x0070c5d0: 8,
            0x0070c5f0: 9, 0x0070c900: 10, 0x0070c980: 11, 0x0070c9d0: 12, 0x0070ca20: 13, 0x0070ca70: 14, 0x0070b750: 15, 0x0070b6e0: 16}
SIGS = {
    'probe_lb_world': ([], None), 'probe_lb_font': ([], None),
    'probe_lb_net': ([I32] * 8, None), 'probe_lb_make': ([], None), 'probe_lb_scrub': ([], None), 'probe_lb_call': ([I32, I32], None),
    'probe_lb_event': ([I32] * 5, None), 'probe_lb_call4': ([I32] * 5, None), 'probe_lb_child': ([I32] * 7, None), 'probe_lb_set': ([I32] * 4, None), 'probe_lb_dump': ([ctypes.POINTER(I32)], I32),
    'probe_lb_pixels': ([S], I32), 'probe_lb_timers': ([ctypes.POINTER(I32)], I32),
    'probe_lb_log': ([ctypes.POINTER(I32), I32], I32), 'probe_lb_free': ([], None), 'probe_ch_make': ([I32] * 5, I32),
    'probe_ch_setup': ([ctypes.POINTER(I32)], None), 'probe_load_strings': ([S], I32),
    'probe_cloadstring': ([ctypes.c_uint32, ctypes.c_void_p, I32], I32),
}
ART = {  # name: (width, height)
    'bn_session': (0xcf, 0x12), 'bg_session': (0xcf, 0x12), 'bh_session': (0xcf, 0x12), 'bn_exit': (0xcf, 0x12),
    'bg_exit': (0xcf, 0x12), 'bh_exit': (0xcf, 0x12), 'ses_bn_map': (0x5e, 0x13), 'ses_bg_map': (0x5e, 0x13),
    'ses_bh_map': (0x5e, 0x13), 'ses_bn_begin': (0x5e, 0x13), 'ses_bg_begin': (0x5e, 0x13), 'ses_bh_begin': (0x5e, 0x13),
    'Ses_bn_rpup': (9, 7), 'Ses_bg_rpup': (9, 7), 'Ses_bh_rpup': (9, 7), 'Ses_bn_rpdn': (9, 7), 'Ses_bg_rpdn': (9, 7),
    'Ses_bh_rpdn': (9, 7), 'ses_bh_is': (0x27, 0xe), 'ses_bg_is': (0x27, 0xe), 'ses_bh_clan': (0x27, 0xe),
    'ses_bg_clan': (0x27, 0xe), 'ses_p1': (0x90, 0xe), 'ses_p2': (0x90, 0xe), 'ses_p3': (0x90, 0xe), 'ses_p4': (0x90, 0xe),
    'ses_p5': (0x90, 0xe), 'ses_p6': (0x90, 0xe), 'ses_bk00': (0x280, 0x1e0),
}
TEXTS = ('0', '7', '12345', 'x')
TEXTS2 = ('0', '9', '2000', 'y')
DROP_SPOTS = ((0xf8, 0x133), (0xf8, 0x149), (0xf8, 0x15e), (0x1ba, 0x133), (0x1ba, 0x149), (0x1ba, 0x15e), (0x25a, 0x15e), (0x199, 0x144),
              (0xe0, 0x120), (0x190, 0x130), (0x1f0, 0x175), (0x25b, 0x16f), (0xf7, 0x132), (0xf7 - 0x14, 0x132), (0x1b9 - 0x14, 0x15d))


class Lobby(tbr.Brief):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.lblog, self.pairs, self.clock = [], [], 0
        self.seen.update(dialogs=0, ops=0, keys=0, screens=0, activations=0, joined=0, cancels=0, draws=0, groups=0, timers=0, sends=0, pings=0, drops=0,
                         hits=0, spins=0)
        exe = next(f for f in (tw.ROOT / 'game' / 'install').iterdir() if f.name.upper() == 'MCX.EXE')
        if not p.probe_load_strings(str(exe).encode()):
            raise SystemExit('FAIL: the port could not read the exe\'s strings')
        art = Path(self.art_dir.name)
        made = random.Random(286)
        for name, (w, h) in ART.items():
            self.lb_tga(art / f'{name}.tga', w, h, made)
        (art / 'logart').mkdir(exist_ok=True)
        self.lb_tga(art / 'logart' / 'lsbdw04.tga', 184, 26, made)
        for name in ('lsbdw05', 'lsbdw06', 'lsbdw07'):
            self.lb_tga(art / f'{name}.tga', 12, 26, made)
        for name in ('lsc_p0', 'lsc_p1', 'lsc_p2', 'lsc_p3', 'lsc_p4', 'lsc_p5', 'lsc_p6', 'lsc_pn', 'lsc_pg', 'lsc_pg1', 'lsc_ph'):
            self.lb_tga(art / 'logart' / f'{name}.tga', 12, 12, made)
        for name, (w, h) in (('dbox_top', (200, 30)), ('dbox_middle', (200, 14)), ('dbox_bottom', (200, 30)), ('bh_okay', (0x3f, 0xe)),
                             ('bg_okay', (0x3f, 0xe)), ('bh_cancel', (0x3f, 0xe)), ('bg_cancel', (0x3f, 0xe))):
            self.lb_tga(art / f'{name}.tga', w, h, made)
        for addr, k in ((LG_BLACK, 0), (LG_WHITE, 1), (MED_WHITE, 1), (0x007ab198, 0), (0x007ab1a4, 0), (0x007ab1b0, 1)):
            o.u32(addr, self.fonts_at[k])
        p.probe_lb_font()
        o.stub_function(tw.ASSERT, self.assert_text)
        o.stub_function(OPERATOR_NEW, lambda o_: o_.alloc(o_.arg(0) or 1))
        o.stub_function(OPERATOR_DELETE, lambda o_: 0)
        o.stub_function(CLOADSTRING, self.load_string, 0)
        for code, addr in ((87, CANCEL), (88, SEND_PING), (90, CANCEL_TO_MPLAYER), (91, CANCEL_TO_SESSION)):
            o.stub_function(addr, (lambda c: lambda o_: (self.lblog.append(c), 0)[1])(code), 0)
        fake = o.alloc(8)
        vt = o.alloc(4 * 64)
        code_base = o.alloc(16 * 64)
        o.u32(fake, vt)
        for k in range(64):
            slot = code_base + 16 * k
            o.u32(vt + 4 * k, slot)
            o.write(slot, b'\x90' * 16)
            o.stub_function(slot, (lambda k_: lambda o_: (self.lblog.extend([92, k_, s32(o_.arg(1)), s32(o_.arg(2))]) if k_ in (3, 7) else self.fail(f'DirectPlay slot {k_}'), 0)[1])(k), 12)
        self.fake_dp = fake

        def send_group(o_):
            size = o_.arg(2)
            raw = bytearray(o_.read(o_.arg(1), 16 if size == 0x10 and o_.read(o_.arg(1), 2) == b'\x2b\x10' else min(size, 12)))
            if raw[:2] in (b'\x27\x10', b'\x28\x10'):
                raw[8:12] = bytes(4)
            self.lblog.extend([89, s32(o_.arg(0)), size] + list(raw))
            return 0
        o.stub_function(SEND_GROUP, send_group, 0xc)
        o.stub_import(IMP_TIME, lambda o_: self.clock, 0)
        o.stub_import(0x0077a290, lambda o_: 530, 0)
        o.stub_import(tw.GET_CURSOR_POS, lambda o_: (o_.write(o_.arg(0), bytes(8)), 1)[1], 4)
        o.stub_import(IMP_INTERSECT, self.lb_intersect, 12)
        o.stub_function(ADD_TIMER, self.add_timer, 0x18)
        o.stub_function(REMOVE_TIMER, self.remove_timer, 8)
        link_heap = self.new_heap()
        self.init(link_heap, 0x100000, 'LinkUpHeap')
        o.u32(0x0080a690, link_heap[0])
        lg = self.logistics
        window = o.call(LOBJ_NEW, stack_args=(0x4bc,))
        o.call(tw.OBJ_CTOR, ecx=window)
        o.u32(window, LOBJ_VTABLE)
        o.u32(SCREEN_WINDOW, window)
        self.window = window
        ticker = o.call(LOBJ_NEW, stack_args=(0x5e0,))
        o.call(tw.OBJ_CTOR, ecx=ticker)
        o.u32(ticker, 0x00782cac)
        o.call(0x00729520, ecx=ticker)
        o.call(0x00729570, ecx=ticker, stack_args=(3, 3, 0xcd, 1, 0))
        o.call(0x007297c0, ecx=ticker, stack_args=(self.fonts_at[1],))
        o.u32(lg, ticker)
        self.ticker = ticker
        o.u32(lg + 4, 0)
        for c in range(10):
            for k in range(3):
                o.u32(TABLE + 4 * (3 * c + k), 0 if c >= 8 and k == 2 else self.fonts_at[(c // 2 + k) % 2])
        for k in range(8):
            o.u32(lg + COLORS + 4 * k, k)
        p.probe_ch_setup((I32 * 8)(*range(8)))
        chat = o.call(LOBJ_NEW, stack_args=(CHAT_SIZE,))
        o.call(tw.OBJ_CTOR, ecx=chat)
        o.write(chat + 0x4ac, bytes(CHAT_SIZE - 0x4ac))
        o.u32(chat, CHAT_VTABLE)
        o.call(CHAT_INIT, ecx=chat, stack_args=(7, 0x44, 0xbf, 0x101, 100000))
        self.vc(chat, 0xfc, 0)
        o.u32(lg + 0x50c, chat)
        self.chat = chat
        dialog = o.call(LOBJ_NEW, stack_args=(0x4ec,))
        o.call(tw.OBJ_CTOR, ecx=dialog)
        o.write(dialog + 0x4ac, bytes(0x4ec - 0x4ac))
        o.u32(dialog, 0x00782a44)
        self.vc(dialog, 0x04, 0, 0, 0, 0, 0)
        o.u32(lg + 0x18a8, dialog)
        self.dialog = dialog
        self.mp = o.alloc(0x2460)
        o.write(self.mp, bytes(0x2460))
        p.probe_lb_world()
        self.mission, self.players_text = self.string('Mission text'), self.string('Players text')
        self.compare_heap(self.lheap, 'logisticsHeap', 'the world')

    def lb_tga(self, path, w, h, made):
        head = bytearray(18)
        head[1], head[2], head[16] = 1, 1, 8
        struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, w, h)
        path.write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + w * h)))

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

    def lb_intersect(self, o_):
        a, b = struct.unpack('<4i', o_.read(o_.arg(1), 16)), struct.unpack('<4i', o_.read(o_.arg(2), 16))
        left, top, right, bottom = max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3])
        empty = a[0] >= a[2] or a[1] >= a[3] or b[0] >= b[2] or b[1] >= b[3]
        if empty or left >= right or top >= bottom:
            o_.write(o_.arg(0), bytes(16))
            return 0
        o_.write(o_.arg(0), struct.pack('<4i', left, top, right, bottom))
        return 1

    def add_timer(self, o_):
        self.pairs.append((o_.arg(0), o_.arg(1) & 0xffff))
        return 0

    def remove_timer(self, o_):
        pair = (o_.arg(0), o_.arg(1) & 0xffff)
        if pair in self.pairs:
            self.pairs.remove(pair)
        return 0

    def vc(self, obj, slot, *args):
        o = self.o
        return o.call(o.r32(o.r32(obj) + slot), ecx=obj, stack_args=[u(a) for a in args])

    # --- the network game ---
    def lb_net(self, on, host, server, count1, count2, players, current, local):
        o, p = self.o, self.probe
        recs = [(0x10 + 3 * k, local if k == 0 else k, b'P%d' % (0x10 + k)) for k in range(players)]
        manager = make_manager(o, recs, 0x10 if local >= 0 and players else None)
        if local < 0 or not players:
            o.u32(manager + 0xc8, 0)
        o.u32(manager + 0xc0, 0x77)
        o.u32(manager + 0x13c, self.fake_dp)
        o.u32(manager + 0xac, 1 if current else 0)
        o.u32(manager + 0x130, server)
        head = tail = 0
        groups = 0
        for gid, count in ((0x31, count1), (0x32, count2)):
            if count < 0:
                continue
            block = o.alloc(0x400)
            o.write(block, bytes(0x400))
            o.u32(block + 4, gid)
            ghead = gtail = 0
            for pid in range(1, count + 1):
                datum = o.alloc(16)
                o.u32(datum, pid)
                node = o.alloc(0x10)
                o.write(node, bytes(0x10))
                o.u32(node + 8, datum)
                if gtail:
                    o.u32(gtail + 4, node)
                else:
                    ghead = node
                gtail = node
            o.write(block + 0x158, struct.pack('<4I', gtail, ghead, count, ghead))
            link = o.alloc(0x10)
            o.write(link, bytes(0x10))
            o.u32(link + 8, block)
            if tail:
                o.u32(tail + 4, link)
            else:
                head = link
            tail = link
            groups += 1
        o.write(manager + 0x34, struct.pack('<4I', tail, head, groups, head))
        mp = self.mp
        o.write(mp, bytes(0x2460))
        o.u32(mp + 4, manager)
        o.u32(mp + 0x10, 0x31)
        o.u32(mp + 0x14, 0x32)
        o.u32(mp + 0x2ec, host)
        for k in range(6):
            o.u32(mp + 0x3b4 + 4 * k, 0x55)
        o.u32(MPLAYER, mp if on else 0)
        p.probe_lb_net(on, host, server, count1, count2, players, current, local)
        self.mgr = manager

    def lb_poke(self, what, a, b=0, c=0, addr=None, value=None):
        if addr is not None:
            self.o.u32(addr, u(value))
        self.probe.probe_lb_set(what, a, b, c)

    # --- the state ---
    def lb_rid(self, a):
        return 0 if a == 0 else ROUTINES.get(a, -1)

    def lb_sum(self, data):
        h = 0
        for k, b in enumerate(data):
            h = (h + (k + 1) * b) & 0x7fffffff
        return h

    def lb_port(self, v, p, pixels=True):
        o, r32 = self.o, self.o.r32
        if p == 0:
            v.append(-9)
            return
        w, h = s32(r32(p + 4)), s32(r32(p + 8))
        v += [w, h]
        bm = r32(p + 0xc)
        buf = r32(bm) if bm else 0
        v.append((self.lb_sum(o.read(buf, max(w, 0) * max(h, 0))) if pixels else 0) if buf else -9)

    def lb_parent(self, a):
        lg = self.logistics
        r32 = self.o.r32
        if a == 0:
            return 0
        return {self.scr_addr: 1, self.window: 2, r32(lg + 0x50c): 3}.get(a, 4)

    def lb_object(self, v, a):
        r32 = self.o.r32
        if a == 0:
            v.append(-9)
            return
        v += [s32(r32(a + off)) for off in (0x14, 0x18, 0xc, 0x10, 0x50, 0x54, 0x70, 0x494, 0x470)]
        v += [self.lb_parent(r32(a + 0x474)), self.lb_rid(r32(a + 0x49c)), self.lb_rid(r32(a + 0x4a0)), s32(r32(a + 0x4a4))]

    def lb_button(self, v, a):
        r32 = self.o.r32
        self.lb_object(v, a)
        if a == 0:
            return
        self.lb_port(v, r32(a + 0x4ac), False)
        for off in (0x4c0, 0x4c4, 0x4c8, 0x4cc):
            self.lb_port(v, r32(a + off))
        cb = r32(a + 0x4d0)
        v += [self.lb_rid(r32(cb + 4)) if cb else -1, s32(r32(a + 0x4d4)), s32(r32(a + 0x4dc))]

    def lb_read(self, at, limit=0x400):
        if at == 0:
            return b''
        out = bytearray()
        while len(out) < limit:
            c = self.o.read(at + len(out), 1)[0]
            if c == 0:
                break
            out.append(c)
        return bytes(out)

    def lb_text(self, v, a):
        r32 = self.o.r32
        self.lb_object(v, a)
        if a == 0:
            return
        self.lb_port(v, r32(a + 0x4ac))
        font = r32(a + 0x4e4)
        v += [s32(r32(a + 0x4bc)), s32(r32(a + 0x4cc)), s32(r32(a + 0x4d0)), s32(r32(a + 0x4dc)),
              1 if font == r32(LG_WHITE) else 2 if font == r32(LG_BLACK) else 0]
        text = self.lb_read(r32(a + 0x4c0))
        v += [len(text)] + list(text)

    def lb_dump(self):
        o, r32 = self.o, self.o.r32
        lg, scr = self.logistics, self.scr_addr
        sat = lambda off: s32(r32(scr + off))  # noqa: E731
        v = []
        self.lb_object(v, scr)
        self.lb_port(v, r32(scr + 0x4ac))
        self.lb_port(v, r32(scr + 0x4b4))
        v += [sat(0x520), sat(0x524)] + [sat(0x528 + 4 * k) for k in range(3)] + [sat(0x534 + 4 * k) for k in range(3)]
        v += [sat(0x540), sat(0x544), struct.unpack('<b', o.read(scr + 0x504, 1))[0], struct.unpack('<b', o.read(scr + 0x505, 1))[0],
              int(r32(scr + 0x548) != 0), int(r32(scr + 0x54c) != 0), int(r32(scr + 0x550) != 0)]
        v += list(o.read(scr + 0x4e8, 12))
        targets, count = r32(scr + 0x4a8), s32(r32(scr + 0x4a4))
        for k in range(6):
            v += list(struct.unpack('<4i', o.read(targets + 16 * k, 16))) if targets and k < count else [-9]
        for off in (0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4d8, 0x4dc, 0x4e0, 0x4e4):
            self.lb_button(v, r32(scr + off))
        for off in (0x4f4, 0x4f8, 0x4fc, 0x500):
            a = r32(scr + off)
            self.lb_button(v, a)
            if a:
                v += [s32(r32(a + 0x4e4)), s32(r32(a + 0x4e8)), s32(r32(a + 0x4ec))]
        for off in (0x4bc, 0x4c0):
            if r32(scr + off):
                v.append(s32(r32(r32(scr + off) + 0x4e4)))
        self.lb_text(v, r32(scr + 0x4cc))
        self.lb_text(v, r32(scr + 0x4d0))
        d = r32(scr + 0x4d4)
        self.lb_object(v, d)
        if d:
            self.lb_port(v, r32(d + 0x4ac), False)
            tab = r32(d + 0x4d8)
            v += [s32(r32(d + 0x4ec)), s32(r32(d + 0x4f4)), s32(r32(tab + 0x54)) if tab else -9, s32(r32(d + 0x4e0)),
                  struct.unpack('<h', o.read(d + 0x4dc, 2))[0]]
            text = self.lb_read(r32(d + 0x4d4))
            v += [len(text)] + list(text)
        for k in range(6):
            a = r32(scr + 0x508 + 4 * k)
            self.lb_object(v, a)
            if a:
                self.lb_port(v, r32(a + 0x4ac))
                v += [o.read(a + 0x4bc, 1)[0], s32(r32(a + 0x4c8)), s32(r32(a + 0x4cc)), int(r32(a + 0x4c0) != 0),
                      int(r32(a + 0x4c4) == r32(LG_WHITE))]
        self.lb_object(v, r32(lg + 0x50c))
        ticker = r32(lg)
        self.lb_object(v, ticker)
        v += [s32(r32(ticker + 0x5d0)), s32(r32(ticker + 0x5d4)), (int(r32(ticker + 0x4ac) == r32(scr + 0x4ac)) if r32(ticker + 0x474) == scr else -1)]
        lights = r32(lg + 4)
        self.lb_object(v, lights)
        if lights:
            v.append(s32(r32(lights + 0x4bc)))
            for k in range(6):
                v += [s32(r32(lights + 0x4c0 + 4 * k)), s32(r32(lights + 0x4d8 + 4 * k))]
        dlg = self.dialog
        v += [s32(r32(dlg + off)) for off in (0x4bc, 0x4c0)] + [self.lb_rid(r32(dlg + 0x4c8))] + [s32(r32(dlg + off)) for off in (0x4cc, 0x4d0, 0x4d4)]
        v.append(int(r32(dlg + 0x4c4) != 0))
        text = self.lb_read(r32(dlg + 0x4c4))
        v += [len(text)] + list(text)
        for off in (0x4d8, 0x4dc):
            b = r32(dlg + off)
            cb = r32(b + 0x4d0)
            v += [self.lb_rid(r32(cb + 4)) if cb else -1, s32(r32(b + 0x4d4))]
        self.lb_port(v, r32(r32(dlg + 0x4d8) + 0x4c0))
        self.lb_port(v, r32(r32(dlg + 0x4d8) + 0x4c4))
        self.lb_object(v, dlg)
        v += [s32(r32(self.mp + 0x3b4 + 4 * k)) for k in range(6)]
        v += [self.lb_rid(r32(self.mp + 0x408)), s32(r32(PING_UNTIL)), s32(r32(PINGING))]
        return v

    def lb_compare(self, what, heap=False):
        o, p = self.o, self.probe
        out = (I32 * 8192)()
        n = p.probe_lb_log(out, 8192)
        got, want = list(out[:n]), self.lblog
        self.lblog = []
        for code, name in ((87, 'cancels'), (89, 'sends'), (88, 'pings')):
            self.seen[name] += got.count(code)
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the calls differ at {k}: port {got[max(0, k - 6):k + 6]}, original {want[max(0, k - 6):k + 6]}')
        n = p.probe_lb_dump(out)
        got, want = list(out[:n]), self.lb_dump()
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the state differs at {k}: port {got[max(0, k - 5):k + 5]}, original {want[max(0, k - 5):k + 5]} '
                      f'(of {len(got)} and {len(want)})')
        buf = ctypes.create_string_buffer(0x280 * 0x1e0 + 16)
        n = p.probe_lb_pixels(buf)
        got = None if n < 0 else buf.raw[:n]
        self.seen['dialogs'] += int(o.r32(self.dialog + 0x4c4) != 0)
        want = self.orig_pixels(self.scr_addr)
        if got != want:
            k = next((j for j in range(min(len(got or b''), len(want or b''))) if got[j] != want[j]), None)
            self.fail(f'{what}: the pixels differ at {k}: port {None if got is None else len(got)} bytes, original '
                      f'{None if want is None else len(want)}')
        timers = (I32 * 64)()
        n = p.probe_lb_timers(timers)
        port = sorted((timers[2 * k], timers[2 * k + 1]) for k in range(n // 2))
        lights = o.r32(self.logistics + 4)
        orig = sorted((1 if a == self.scr_addr else 2 if a == lights and a else 3, i) for a, i in self.pairs)
        if port != orig:
            self.fail(f'{what}: the timers: port {port}, original {orig}')
        if heap:
            self.compare_heap(self.lheap, 'logisticsHeap', what)

    # --- the screen ---
    def lb_make(self, rnd=0):
        o = self.o
        scr = o.call(LOBJ_NEW, stack_args=(0x554,))
        o.call(tw.OBJ_CTOR, ecx=scr)
        o.u32(scr, SCREEN_VTABLE)
        o.write(scr + 0x4bc, bytes(0x554 - 0x4bc))
        self.scr_addr = scr
        o.u32(self.logistics + 0x4b8, scr)
        o.call(INIT, ecx=scr, stack_args=(0, 0, 0x280, 0x1e0, 0))
        self.probe.probe_lb_make()
        port = o.r32(scr + 0x4ac)
        o.write(o.r32(o.r32(port + 0xc)), b'\x5a' * (o.r32(port + 4) * o.r32(port + 8)))
        self.probe.probe_lb_scrub()
        self.lb_compare(f'round {rnd}: init', heap=True)

    def lb_event(self, typ, obj, x, y, w):
        o = self.o
        ev = o.alloc(0x30)
        o.write(ev, bytes(0x30))
        o.u32(ev, typ)
        o.u32(ev + 4, o.r32(self.scr_addr + 0x508 + 4 * obj) if obj >= 0 else 0)
        o.u32(ev + 0x14, u(x))
        o.u32(ev + 0x18, u(y))
        o.u32(ev + 0x1c, w)
        o.call(HANDLE, ecx=self.scr_addr, stack_args=(ev,))
        self.probe.probe_lb_event(typ, obj, x, y, w)

    def lb_pair(self, addr, which, orig_args, probe_args):
        self.o.call(addr, ecx=self.scr_addr, stack_args=[u(a) for a in orig_args])
        self.probe.probe_lb_call4(which, *probe_args)

    def lb_child_event(self, r):
        o = self.o
        scr = self.scr_addr
        which = r.randrange(17)
        offs = [0x4bc, 0x4c0, 0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4f4, 0x4f8, 0x4fc, 0x500] + [0x508 + 4 * k for k in range(6)]
        target = o.r32(scr + offs[which]) if which < 16 else o.r32(o.r32(self.logistics + 0x50c) + 0x4c4)
        typ = r.choice((1, 1, 2, 3, 4, 5, 7, 9, 9, 0x1d, 0x13))
        x, y = r.randrange(-4, 0x100), r.randrange(-4, 0x30)
        w = r.choice((0, 1, 5, 0x20))
        key = r.choice((0, 8, 13, 27, 0x41, 0x7a, 0x30, 0x20, 0xff, 0x7f))
        flags = r.randrange(64) if r.random() < 0.5 else r.choice((0, 1, 1, 0x20))
        ev = o.alloc(0x30)
        o.write(ev, bytes(0x30))
        o.u32(ev, typ)
        o.write(ev + 8, bytes([flags & 1, (flags >> 1) & 1, (flags >> 2) & 1, (flags >> 3) & 1, (flags >> 4) & 1, (flags >> 5) & 1, key]))
        o.u32(ev + 0x14, u(x))
        o.u32(ev + 0x18, u(y))
        o.u32(ev + 0x1c, w)
        self.vc(target, 0x54, ev)
        self.probe.probe_lb_child(which, typ, x, y, w, key, flags)
        self.seen['hits'] += 1

    def lb_slots_ok(self, idx=None, pid=None):
        o = self.o
        slots = [o.r32(self.scr_addr + 0x528 + 4 * k) for k in range(6)]
        ids = [o.r32(o.r32(self.scr_addr + 0x508 + 4 * k) + 0x4c8) for k in range(6)]
        if idx is not None:
            ids[idx] = pid
        return 0 not in slots and all(sl == 0xffffffff or sl in ids for sl in slots)

    def lb_nameless(self, pid):
        o = self.o
        return any(o.r32(o.r32(self.scr_addr + 0x508 + 4 * k) + 0x4c8) == pid and o.r32(o.r32(self.scr_addr + 0x508 + 4 * k) + 0x4c0) == 0
                   for k in range(6))

    def lb_m3b(self, r):
        self.seen['ops'] += 1
        ids = [0x10, 0x13, 0x16, 0x19, 0x1c, 0x1f, 0x99, 0xffffffff]
        roll = r.random()
        if roll < 0.2:
            if not self.lb_slots_ok():
                return
            names = [self.o.r32(self.o.r32(self.scr_addr + 0x508 + 4 * k) + 0x4c8) for k in range(6)]
            pid, team, slot, flag = r.choice([n for n in names if n not in (0, 0xffffffff)] or [0x10]), r.choice((0, 0, 1)), r.choice((0, 1, 2)), r.choice((0, -1, 1))
            self.lb_pair(0x0070e6b0, 0, (pid, team, slot, flag), (pid if pid < 0x80000000 else pid - 2 ** 32, team, slot, flag))
        elif roll < 0.3:
            pid, have = r.choice(ids), r.choice((0, 1))
            if self.lb_nameless(pid):
                return
            self.lb_pair(0x0070f040, 5, (pid, have), (pid if pid < 0x80000000 else pid - 2 ** 32, have, 0, 0))
        elif roll < 0.4:
            team, tb = r.choice((0, 1)), r.choice((-1, 0, 1, 2))
            self.lb_pair(0x0070fec0, 6, (team, tb), (team, tb, 0, 0))
        elif roll < 0.45:
            self.lb_pair(0x0070ef90, 3, (), (0, 0, 0, 0))
        elif roll < 0.5:
            on = r.random() < 0.5
            self.lb_pair(0x00710030 if on else 0x00710180, 1 if on else 2, (), (0, 0, 0, 0))
        elif roll < 0.55:
            self.lb_pair(0x0070fb70, 7, (), (0, 0, 0, 0))
        elif roll < 0.62:
            pts = r.choice((0, 1, 5, 99, 1000, 100000))
            two = r.random() < 0.5
            self.lb_pair(0x0070ec80 if two else 0x0070ec40, 9 if two else 8, (pts,), (pts, 0, 0, 0))
        elif roll < 0.67:
            self.o.call(0x0070fa30, ecx=self.scr_addr)
            self.probe.probe_lb_call(4, 0)
        elif roll < 0.7:
            for idx in range(6):
                state = r.choice((0xff, 0, 0, 1, 2))
                if self.o.r32(self.o.r32(self.scr_addr + 0x508 + 4 * idx) + 0x4c0) == 0:
                    state = 0xff  # (the original reads a name that is not there through 0)
                self.o.write(self.o.r32(self.scr_addr + 0x508 + 4 * idx) + 0x4bc, bytes([state]))
                self.probe.probe_lb_set(15, idx, state, 0)
            for idx in r.sample(range(6), r.randrange(1, 7)):
                pid = self.o.r32(self.o.r32(self.scr_addr + 0x508 + 4 * idx) + 0x4c8)
                have = r.choice((0, 1))
                if self.lb_nameless(pid):
                    continue
                self.lb_pair(0x0070f040, 5, (pid, have), (pid if pid < 0x80000000 else pid - 2 ** 32, have, 0, 0))
                self.lb_compare('file reports')
        elif roll < 0.72:
            self.o.call(0x0070c5d0)
            self.probe.probe_lb_call4(10, 0, 0, 0, 0)
        else:
            self.lb_child_event(r)

    def lb_step(self, r, rnd, k):
        o, p = self.o, self.probe
        scr = self.scr_addr
        what = f'round {rnd} step {k}'
        roll = r.random()
        if r.random() < 0.5:
            self.lb_m3b(r)
            self.lb_compare(what, heap=(k % 8 == 0))
            return
        if roll < 0.14:
            joined = r.choice((0, 0, 1))
            o.call(ACTIVATE, ecx=scr, stack_args=(joined,))
            p.probe_lb_call(0, joined)
            self.seen['activations'] += 1
            self.seen['joined'] += joined
        elif roll < 0.3:
            o.call(DRAW, ecx=scr)
            p.probe_lb_call(1, 0)
            self.seen['draws'] += 1
        elif roll < 0.36:
            self.vc(scr, 0xc8)
            p.probe_lb_call(3, 0)
        elif roll < 0.5:
            which = r.choice((0, 1, 2, 3))
            if r.random() < 0.5:
                o.call(SET_STRING, ecx=o.r32(scr + 0x4cc), stack_args=(self.string(TEXTS[which]),))
                p.probe_lb_set(6, which, 0, 0)
            else:
                o.call(SET_STRING, ecx=o.r32(scr + 0x4d0), stack_args=(self.string(TEXTS2[which]),))
                p.probe_lb_set(7, which, 0, 0)
        elif roll < 0.58:
            which = r.choice((0, 1, 2, 3, 4))
            if r.random() < 0.5:
                self.lb_poke(8, which * 3, addr=scr + 0x540, value=which * 3)
            else:
                self.lb_poke(9, which * 7, addr=scr + 0x544, value=which * 7)
        elif roll < 0.64:
            self.clock = r.choice((0, 100, 2999, 3000, 3001, 5000))
            self.lb_poke(0, self.clock)
            until = r.choice((0, 3000, 4000))
            o.u32(PING_UNTIL, until)
            p.probe_lb_set(1, until, 0, 0)
            pinging = r.choice((0, -1, -1))
            self.lb_poke(2, pinging, addr=PINGING, value=pinging)
        elif roll < 0.68:
            on = r.choice((0, 1))
            self.lb_poke(10, on, addr=scr + 0x548, value=self.mission if on else 0)
            self.lb_poke(11, on, addr=scr + 0x550, value=self.players_text if on else 0)
            o.write(scr + 0x4e8, b'MapName\0\0\0\0\0' if r.random() < 0.5 else bytes(12))
            p.probe_lb_set(12, int(o.read(scr + 0x4e8, 1)[0] != 0), 0, 0)
        elif roll < 0.72:
            val = r.choice((0, 1, 2))
            self.lb_poke(13, val, addr=self.mp + 0x2ec, value=val)
        elif roll < 0.76:
            val = r.choice((0, 0x32))
            self.lb_poke(14, val, addr=self.mp + 0x14, value=val)
        elif roll < 0.84:
            idx = r.randrange(6)
            x, y = r.choice(DROP_SPOTS) if r.random() < 0.8 else (r.randrange(0, 0x290), r.randrange(0, 0x1f0))
            self.vc(o.r32(scr + 0x508 + 4 * idx), 0x1c, x, y, 0)
            p.probe_lb_set(5, idx, x, y)
            pid = r.choice((0x10, 0x13, 0x16, 0x1234))
            if not self.lb_slots_ok(idx, pid):
                self.lb_compare(what, heap=(k % 8 == 0))
                return
            o.u32(o.r32(scr + 0x508 + 4 * idx) + 0x4c8, pid)
            p.probe_lb_set(4, idx, s32(pid), 0)
            self.lb_event(0x1d, idx, 0, 0, 0)
            self.seen['drops'] += 1
        elif roll < 0.9:
            launched = r.choice((0, 1))
            self.lb_poke(3, launched, addr=LAUNCHED, value=launched)
        else:
            self.lb_event(0x13, -1, 5, 5, r.choice((0, 0, 0, 1, 3)))
            self.seen['timers'] += 1
        self.lb_compare(what, heap=(k % 8 == 0))

    def lb_finish(self, rnd):
        o = self.o
        scr, lg = self.scr_addr, self.logistics
        o.u32(scr + 0x548, 0)
        o.u32(scr + 0x550, 0)
        self.probe.probe_lb_set(10, 0, 0, 0)
        self.probe.probe_lb_set(11, 0, 0, 0)
        for a in (o.r32(lg + 4), o.r32(lg + 0x50c), o.r32(lg)):
            if a and o.r32(a + 0x474) == scr:
                self.vc(scr, 0x2c, a)
        kids = {scr} | {o.r32(scr + off) for off in (0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0, 0x4d4, 0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4f4, 0x4f8, 0x4fc, 0x500)}
        kids |= {o.r32(scr + 0x508 + 4 * k) for k in range(6)}
        o.call(DELETE, ecx=scr, stack_args=(1,))
        self.probe.probe_lb_free()
        o.u32(lg + 0x4b8, 0)
        self.pairs = [pair for pair in self.pairs if pair[0] not in kids]
        self.compare_heap(self.lheap, 'logisticsHeap', f'round {rnd}: the screen freed')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 14
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 286)
    t = Lobby()
    calls = 0
    try:
        for rnd in range(rounds):
            players = r.choice((1, 2, 2, 3, 4, 5, 6, 6))
            t.lb_net(1, r.choice((0, 1)), r.choice((0, 1)), r.choice((0, 1, 2, 4)), r.choice((0, 1, 3)), players,
                  r.choice((1, 1, 0)), r.choice((0, 1, 2, 3, 4, 5)))
            t.lb_make(rnd)
            t.seen['screens'] += 1
            t.o.call(ACTIVATE, ecx=t.scr_addr, stack_args=(0,))
            t.probe.probe_lb_call(0, 0)
            t.lb_compare(f'round {rnd}: activate', heap=True)
            for k in range(30):
                t.lb_step(r, rnd, k)
                calls += 1
            t.lb_finish(rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    except UcError as e:
        uc = t.o.uc
        esp = uc.reg_read(UC_X86_REG_ESP)
        finish(False, f'FAIL: the original faulted ({e}) at {uc.reg_read(UC_X86_REG_EIP):#x}, stack '
                      f'{[hex(t.o.r32(esp + 4 * k)) for k in range(6)]}, {calls} steps in')
    s = t.seen
    finish(True, f'OK: the lobby screen, {calls} steps in {rounds} rounds ({s["screens"]} screens, {s["activations"]} activations '
                 f'({s["joined"]} joined, {s["cancels"]} cancelled), {s["draws"]} draws, {s["timers"]} timers, {s["drops"]} drops, '
                 f'{s["sends"]} messages, {s["pings"]} pings; {s["ops"]} M3b calls, {s["hits"]} events to the children, {s["dialogs"]} dialog texts), against the original')


if __name__ == '__main__':
    main()
