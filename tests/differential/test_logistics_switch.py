"""Logistics' screen switching (logistics\\logistics.cpp, docs/logistics.md, L13): showLogScreen, setUpMainScreen,
setUpPurchaseScreen, setUpRepairScreen, setUpBriefingScreen, setUpSessionScreen, drawScreenButtons, getCurrentMission and
transition against the original x86 running the real functions, on test_logistics_briefscreen.py's world (the real briefing
screen, its panes and the ticker), with the main, purchase and lab screens, a chat window, the network window, the slide
ports and the button pictures added. The purchase and lab screens are plain screens with the fields Logistics reaches into;
what belongs to later stories (their drawing and set-ups, the session screen, destroyMultiplayer, the palette load) is logged
on both sides, the slide's clock is a counter that steps a set amount per read, and each frame of a slide is logged with a hash
of the layer's pixels. The chat window is a plain screen: the multiplayer branch that resizes it is not reached (it is the
briefing's child already), and setUpMainScreen's reset of it is left out (the chat window is absent for that call).

    python3 -I tests/differential/test_logistics_switch.py [rounds] [seed]
"""
import ctypes
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_brief as tbr  # noqa: E402
import test_logistics_briefscreen as tbs  # noqa: E402
import test_widgets as tw  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
SHOW_LOG, MAIN, PURCHASE, DRAW_BUTTONS, BRIEFING, SESSION, REPAIR, CURRENT, TRANSITION = (
    0x006f1a20, 0x006f1a80, 0x006f3780, 0x006f3c30, 0x006f3dc0, 0x006f4390, 0x006f43f0, 0x006fc810, 0x006fce70)
ACTIVATE_TGA, SESSION_ACTIVATE, PURCHASE_BG, REPAIR_BG, SELECT_MECH, SELECT_VEHICLE, DESTROY_MP, MP_DESTROY, MP_DELETE = (
    0x00615240, 0x0070e120, 0x00706a90, 0x007082d0, 0x00707650, 0x00707710, 0x006f0b60, 0x00609400, 0x00604e80)
SETUP_INV = (0x00709b20, 0x00709f60, 0x0070a230, 0x0070a500)
SETUP_PURCHASE = (0x00709de0, 0x0070a8f0, 0x0070aaa0, 0x0070a7c0)
UPDATE_DISPLAY, QPC, QPF, MISSION_PATH = 0x0061e2e0, 0x0077a0ac, 0x0077a0a0, 0x0079433c
PICTURES = (0x1138, 0x1144, 0x1150, 0x1158, 0x115c, 0x1164, 0x1168, 0x1170)
SIGS = {
    'probe_s13_hooks': ([], None), 'probe_s13_make': ([], None), 'probe_s13_wipe': ([I32], None), 'probe_s13_pic': ([I32, S], None),
    'probe_s13_ports': ([S, S], None), 'probe_s13_missionname': ([S], None), 'probe_s13_set': ([I32, I32], None),
    'probe_s13_call': ([I32, I32, I32], None), 'probe_s13_dump': ([ctypes.POINTER(I32)], I32),
    'probe_s13_pixels': ([I32, S], I32), 'probe_s13_timers': ([I32, ctypes.POINTER(I32)], I32), 'probe_s13_free': ([I32], None),
    'probe_s13_missionpath': ([S], None), 'probe_s13_detach': ([], None), 'probe_s13_ticker': ([], None),
}
VT_ADD_CHILD, VT_REMOVE_CHILD = 0x28, 0x2c


def fit(blocks):
    lines = ['FITini']
    for name, keys in blocks:
        lines.append(f'[{name}]')
        lines += [f'{t} {k} = "{v}"' if t == 'st' else f'{t} {k} = {v}' for t, k, v in keys]
    return ('\r\n'.join(lines + ['FITend', '']) + '\r\n').encode('latin-1')


class Switch(tbs.Screen):
    pinned_brief = None  # a briefing text both sides read in place of the random one (test_logistics_campaign.py brf0401)
    real = (0x006f3c30, 0x006f3780, 0x006f43f0, 0x006f1a80)
    t13 = {}

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.clock = 0
        self.step_ticks = 100
        self.t13 = {}
        p.probe_s13_hooks()
        self.mission_dir = str(Path(self.art_dir.name)) + '/'
        if len(self.mission_dir) > 78:
            raise Fail(f'the scratch path is too long for missionPath: {self.mission_dir}')
        tport = self.new_lport()
        o.call(tbr.LPORT_INIT, ecx=tport, stack_args=(0x10, 0x10, u(-1)))
        o.call(0x00729570, ecx=self.ticker, stack_args=(3, 3, 0xcd, 1, tport))
        p.probe_s13_ticker()
        o.write(MISSION_PATH, self.mission_dir.encode() + b'\0')
        p.probe_s13_missionpath(self.mission_dir.encode())

        def logged(code, n=0):
            def fn(o_):
                self.l12log.extend([code] + [s32(o_.arg(k)) for k in range(n)])
                return 0
            return fn
        o.stub_function(ACTIVATE_TGA, lambda o_: (self.l12log.extend([80] + self.text(o_.arg(0))), 0)[1], 4)
        o.stub_function(SESSION_ACTIVATE, logged(81, 1), 4)
        o.stub_function(PURCHASE_BG, logged(82), 0)
        o.stub_function(REPAIR_BG, logged(83), 0)
        for mode in range(4):
            o.stub_function(SETUP_INV[mode], (lambda m: lambda o_: (self.l12log.extend([84, m]), 0)[1])(mode), 8)
            o.stub_function(SETUP_PURCHASE[mode], (lambda m: lambda o_: (self.l12log.extend([85, m]), 0)[1])(mode), 0)
        o.stub_function(SELECT_MECH, lambda o_: (self.l12log.extend([86, int(o_.arg(0) != 0)]), 0)[1], 4)
        o.stub_function(SELECT_VEHICLE, lambda o_: (self.l12log.extend([87, int(o_.arg(0) != 0)]), 0)[1], 4)
        o.stub_function(DESTROY_MP, logged(88), 0)
        o.stub_function(MP_DESTROY, logged(89), 0)
        o.stub_function(MP_DELETE, lambda o_: 0, 0)
        o.stub_function(UPDATE_DISPLAY, self.update_display, 0)

        def counter(o_):
            o_.u32(o_.arg(0), self.clock)
            o_.u32(o_.arg(0) + 4, 0)
            self.clock += self.step_ticks
            return 1
        o.stub_import(QPC, counter, 4)

        def frequency(o_):
            o_.u32(o_.arg(0), 1000)
            o_.u32(o_.arg(0) + 4, 0)
            return 1
        o.stub_import(QPF, frequency, 4)
        self.seen.update(shows=0, mains=0, purchases=0, repairs=0, briefings=0, sessions=0, buttons=0, missions=0, slides=0,
                         frames=0, zones=0, missing=0, chats=0)

    # --- the original's stand-ins ---
    def layer_hash(self):
        o = self.o
        cur = o.r32(self.logistics + 0x4b4)
        n = s32(o.r32(cur + 0x470))
        if n <= 0:
            return 0
        layer = o.r32(cur + 0x74 + 4 * (n - 1))
        port = o.r32(layer + 0x4ac)
        bits = o.r32(port + 0xc) if port else 0
        buf = o.r32(bits) if bits else 0
        if not buf:
            return 0
        h = 2166136261
        for b in o.read(buf, max(s32(o.r32(port + 4)), 0) * max(s32(o.r32(port + 8)), 0)):
            h = ((h ^ b) * 16777619) & 0xffffffff
        return h

    def update_display(self, o_):
        self.l12log.extend([68, s32(self.layer_hash())])
        self.seen['frames'] += 1
        return 0

    def add_timer(self, o_):
        obj, ident = o_.arg(0), o_.arg(1) & 0xffff
        if obj == getattr(self, 'fs', None):
            self.timers.append(ident)
        elif obj in self.t13:
            self.t13[obj].append(ident)
        return 0

    def remove_timer(self, o_):
        obj, ident = o_.arg(0), o_.arg(1) & 0xffff
        group = self.timers if obj == getattr(self, 'fs', None) else self.t13.get(obj)
        if group is not None and ident in group:
            group.remove(ident)
        return 0

    # --- the world ---
    def pixels(self, r, n):
        return bytes(r.randrange(256) for _ in range(n))

    def build13(self, r):
        o, p, lg = self.o, self.probe, self.logistics
        self.kept13 = {off: o.r32(lg + off) for off in (0x4, 0x4b8, 0x4cc, 0x4e0, 0x4e4, 0x4e8, 0x50c, 0x1130, 0x1134, 0x18a4,
                                                        0x480, *PICTURES)}

        def screen(size, w, h):
            a = o.call(LOBJ_NEW, stack_args=(size,))
            o.call(tw.OBJ_CTOR, ecx=a)
            o.u32(a, LOBJ_VTABLE)
            o.write(a + 0x4bc, bytes(size - 0x4bc))
            o.call(LOBJ_INIT, ecx=a, stack_args=(0, 0, w, h, 0, 0))
            return a
        self.main = screen(0x4bc, 0x100, 0x80)
        self.purchase = screen(0x4ec, 0x100, 0x80)
        self.lab = screen(0x4ec, 0x100, 0x80)
        self.chat = screen(0x4bc, 0xe7, 0x40)
        self.netwin = screen(0x4bc, 0x40, 0x20)
        self.from_port, self.to_port = self.new_lport(), self.new_lport()
        for port in (self.from_port, self.to_port):
            o.call(tbr.LPORT_INIT, ecx=port, stack_args=(0x1ab, 0x16c, u(-1)))
        p.probe_s13_make()
        for k, scr in ((1, self.purchase), (2, self.lab), (3, self.main)):  # the screens' buffers start as unwritten heap on both sides
            lport = o.r32(scr + 0x4ac)
            o.write(o.r32(o.r32(lport + 0xc)), bytes(s32(o.r32(lport + 4)) * s32(o.r32(lport + 8))))
            p.probe_s13_wipe(k)
        for k, port in ((4, self.from_port), (5, self.to_port)):  # the slide ports too: a fresh port holds whatever the heap held
            o.write(o.r32(o.r32(port + 0xc)), bytes(0x1ab * 0x16c))
            p.probe_s13_wipe(k)
        self.vslot(self.main, VT_ADD_CHILD, self.netwin)
        pane = o.r32(self.fs + 0x4d8)
        for scr in (self.purchase, self.lab):
            o.u32(scr + 0x4c8, pane)
        for off, val in ((0x4b8, self.session), (0x18a4, self.session), (0x4cc, self.main), (0x4e0, self.fs),
                         (0x4e4, self.purchase), (0x4e8, self.lab), (0x50c, self.chat), (0x4, self.netwin),
                         (0x1130, self.from_port), (0x1134, self.to_port)):
            o.u32(lg + off, val)
        for k, off in enumerate(PICTURES):
            port = self.new_lport()
            o.call(tbr.LPORT_INIT, ecx=port, stack_args=(40, 12, u(-1)))
            pixels = self.pixels(r, 40 * 12)
            o.write(o.r32(o.r32(port + 0xc)), pixels)
            o.u32(lg + off, port)
            p.probe_s13_pic(k, pixels)
        self.t13 = {self.purchase: [], self.lab: []}
        o.u32(lg + 0x480, self.heap_string('bsmission'))
        p.probe_s13_missionname(b'bsmission')

    def prime13(self, r):
        """The mission pane shows a mission's text, as it does once a mission is loaded."""
        o, p, lg = self.o, self.probe, self.logistics
        mp = o.r32(tbs.MPLAYER) != 0
        self.write_mission(r, mp)
        self.chat_on(True)
        if mp:
            o.u32(lg + 0x1904, self.string('scenario'))
        p.probe_s13_set(13, int(mp))
        o.call(CURRENT, ecx=lg)
        p.probe_s13_call(7, 0, 0)
        self.scall(4, 'setUpMission', tbs.SET_MISSION)
        self.cmp13('primed', heap=True)

    def vslot(self, obj, slot, *args):
        o = self.o
        return o.call(o.r32(o.r32(obj) + slot), ecx=obj, stack_args=args)

    def drop13(self):
        o, p, lg = self.o, self.probe, self.logistics
        for obj in (self.ticker, self.chat, self.netwin):
            parent = o.r32(obj + 0x474)
            if parent:
                self.vslot(parent, VT_REMOVE_CHILD, obj)
        p.probe_s13_detach()
        for k, scr in enumerate((self.main, self.purchase, self.lab, self.chat, self.netwin)):
            o.call(o.r32(o.r32(scr)), ecx=scr, stack_args=(1,))
            p.probe_s13_free(k)
        for k, port in enumerate((self.from_port, self.to_port)):
            o.call(o.r32(o.r32(port) + 4), ecx=port)
            o.call(0x00710590, stack_args=(port,))
            p.probe_s13_free(5 + k)
        for off, val in self.kept13.items():
            o.u32(lg + off, val)

    def write_mission(self, r, mp):
        zones = r.choice((0, 1, 2, 4, 6))
        self.seen['zones'] += zones
        blocks = [('Campaign', [('l', 'MaxTonnage', r.choice((100, 250, 400, 1000))), ('st', 'BriefingFile', 'brief.txt'),
                                 ('st', 'ISBriefingFile', 'brief.txt'), ('st', 'ClanBriefingFile', 'brief2.txt'),
                                 ('st', 'MapFile', 'bsmission'), ('l', 'NumDropZones', zones)])]
        for z in range(zones):
            keys = [('l', 'NumSlots', r.choice((0, 1, 2, 3, 4, 4))), ('f', 'PositionX', round(r.uniform(-900, 900), 2)),
                    ('f', 'PositionY', round(r.uniform(-900, 900), 2))]
            for k in range(4):
                keys += [('f', f'OffsetX{k}', round(r.uniform(-50, 50), 2)), ('f', f'OffsetY{k}', round(r.uniform(-50, 50), 2)),
                         ('f', f'Rotation{k}', round(r.uniform(0, 359), 1))]
            blocks.append((f'DropZone{z}', keys))
        art = Path(self.art_dir.name)
        (art / 'scenario.fit').write_bytes(fit(blocks))
        words = ['The', 'raiders', 'hold', 'the', 'pass', 'strike', 'before', 'dawn', 'and', 'hold', 'the', 'ridge']
        for name in ('brief.txt', 'brief2.txt'):
            (art / name).write_bytes(self.pinned_brief if self.pinned_brief is not None else ' '.join(r.choice(words) for _ in range(r.randrange(20, 400))).encode() + b'\n')

    def set13(self, what, value, orig=None):
        if orig is not None:
            self.o.u32(orig, value & 0xffffffff)
        self.probe.probe_s13_set(what, value)

    def screens13(self):
        return [self.fs, self.purchase, self.lab, self.main, self.session]

    # --- the compare ---
    def orig_dump13(self):
        o, lg = self.o, self.logistics
        r = lambda a: s32(o.r32(a))  # noqa: E731
        fs = self.fs
        kinds = {0: 0, self.fs: 1, self.purchase: 2, self.lab: 3, self.main: 4, self.session: 5}
        mport = o.r32(fs + 0x4dc)
        v = [kinds.get(o.r32(lg + 0x4b4), 6), r(lg + 0x224), r(lg + 0x228), r(self.purchase + 0x4c0), r(self.lab + 0x4c0),
             r(fs + 0x4cc), r(fs + 0x4d4), int(o.r32(fs + 0x4fc) != 0), r(fs + 0x5c8), r(tbr.MAX_TON), r(fs + 0x54),
             r(self.purchase + 0x54), r(self.lab + 0x54), r(self.main + 0x54), r(self.chat + 0x54), 0, int(mport != 0),
             r(mport + 4) if mport else 0, r(mport + 8) if mport else 0]
        v += [r(lg + 0x240 + 4 * i) for i in range(16)] + [r(lg + 0x280 + 4 * i) for i in range(8)]
        v += [r(lg + 0x300 + 4 * i) for i in range(72)]
        name = o.r32(lg + 0x480)
        text = bytearray()
        while name and len(text) < 40:
            c = o.read(name + len(text), 1)[0]
            text.append(c)
            if c == 0:
                break
        v += list(text) if name else [0]
        v += [int(o.r32(tbs.MPLAYER) != 0), kinds.get(o.r32(self.chat + 0x474), 6) if o.r32(self.chat + 0x474) else 0,
              kinds.get(o.r32(self.netwin + 0x474), 6) if o.r32(self.netwin + 0x474) else 0,
              kinds.get(o.r32(self.ticker + 0x474), 6) if o.r32(self.ticker + 0x474) else 0]
        return v

    def cmp13(self, what, heap=False):
        o, p = self.o, self.probe
        out = (I32 * 512)()
        n = p.probe_s13_dump(out)
        got, want = list(out[:n]), self.orig_dump13()
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the state differs at {k} of {len(got)}/{len(want)}: port {got[max(0, k - 3):k + 3]}, '
                      f'original {want[max(0, k - 3):k + 3]}')
        for which, addr in ((1, self.purchase), (2, self.lab), (3, self.main)):
            if self.port13(which) != self.orig_pixels(addr):
                self.fail(f'{what}: screen {which}\'s pixels differ')
        for which, port in ((4, self.from_port), (5, self.to_port)):
            got = self.port13(which)
            want = o.read(o.r32(o.r32(port + 0xc)), 0x1ab * 0x16c)
            if got != want:
                k = next((j for j in range(min(len(got or b''), len(want))) if got[j] != want[j]), None)
                self.fail(f'{what}: the slide port {which} differs at {k}')
        timers = (I32 * 32)()
        for which, addr in ((1, self.purchase), (2, self.lab)):
            n = p.probe_s13_timers(which, timers)
            if sorted(timers[:n]) != sorted(self.t13[addr]):
                self.fail(f'{what}: screen {which}\'s timers: port {sorted(timers[:n])}, original {sorted(self.t13[addr])}')
        self.cmp12(what, heap=heap)

    def port13(self, which):
        buf = ctypes.create_string_buffer(0x1ab * 0x16c + 16)
        n = self.probe.probe_s13_pixels(which, buf)
        return None if n < 0 else buf.raw[:n]

    def to_ports(self, r):
        a, b = self.pixels(r, 0x1ab * 0x16c), self.pixels(r, 0x1ab * 0x16c)
        o = self.o
        o.write(o.r32(o.r32(self.from_port + 0xc)), a)
        o.write(o.r32(o.r32(self.to_port + 0xc)), b)
        self.probe.probe_s13_ports(a, b)

    def heap_string(self, text):
        a = self.o.call(0x00648020, ecx=self.lheap[0], stack_args=(len(text) + 1,))
        self.o.write(a, text.encode() + b'\0')
        return a

    def chat_on(self, on):
        self.o.u32(self.logistics + 0x50c, self.chat if on else 0)
        self.probe.probe_s13_set(14, int(on))

    def chat_parent(self, on):
        """The chat window is the briefing's child (the original's resize and move are then skipped), or no one's."""
        o = self.o
        parent = o.r32(self.chat + 0x474)
        if parent:
            self.vslot(parent, VT_REMOVE_CHILD, self.chat)
        if on:
            self.vslot(self.fs, VT_ADD_CHILD, self.chat)
        self.probe.probe_s13_set(15, int(on))

    def step13(self, r, rnd, k, want_mp):
        o, p, lg = self.o, self.probe, self.logistics
        what = f'round {rnd} step {k}'
        if want_mp and o.r32(tbs.MPLAYER) == 0:
            self.mp_world(True, r.choice((0, 1)), r.choice((1, 2, 3)), r.choice((b'Alpha', b'Bo')), r)
        mp = o.r32(tbs.MPLAYER) != 0
        cur = r.choice((0, 1, 2, 3, 4, 5, 1, 2, 3))
        o.u32(lg + 0x4b4, 0 if cur == 0 else self.screens13()[cur - 1])
        p.probe_s13_set(0, cur - 1)
        for which, val, addr in ((1, r.choice((0, 1, 2, 3, 4, 8)), lg + 0x224), (2, r.choice((0, 1, 2, 3, 4, 8)), lg + 0x228),
                                 (3, r.choice((0, 1, 2, 3)), lg + 0x490), (4, r.choice((0, 1)), self.purchase + 0x4c0),
                                 (5, r.choice((0, 1)), self.lab + 0x4c0), (6, r.choice((0, 0, 1)), self.lab + 0x4cc),
                                 (7, r.choice((0, 0, 1)), self.lab + 0x4d0), (10, r.choice((0, 1)), self.fs + 0x4cc),
                                 (11, r.choice((0, 0, 1)), self.fs + 0x4d4), (12, r.choice((0, 1)), lg + 0x18f4)):
            self.set13(which, val, addr)
        self.step_ticks = r.choice((40, 100, 130, 250, 400))
        self.clock = 0
        p.probe_s13_set(8, self.step_ticks)
        self.to_ports(r)
        self.chat_on(True)
        self.chat_parent(mp and r.random() < 0.8)
        roll = r.random()
        if roll < 0.1:
            if cur == 0:
                return
            show, palette = r.choice((0, 1, -1)), r.choice((0, 1, 2))
            o.call(SHOW_LOG, ecx=lg, stack_args=(u(show), u(palette)))
            p.probe_s13_call(0, show, palette)
            self.seen['shows'] += 1
        elif roll < 0.2:
            keep = r.choice((0, 1))
            self.chat_parent(False)
            self.chat_on(False)
            lobby = r.random() < 0.7  # 0x6f1b93
            o.u32(lg + 0x18a4, self.session if lobby else 0)
            p.probe_s13_set(16, int(lobby))
            o.call(MAIN, ecx=lg, stack_args=(keep,))
            p.probe_s13_call(1, keep, 0)
            o.u32(lg + 0x18a4, self.session)
            p.probe_s13_set(16, 1)
            self.seen['mains'] += 1
        elif roll < 0.34:
            slide = r.choice((0, 0, 1, -1))
            o.call(PURCHASE, ecx=lg, stack_args=(u(slide),))
            p.probe_s13_call(2, slide, 0)
            self.seen['purchases'] += 1
            self.seen['slides'] += int(slide != 0)
        elif roll < 0.48:
            slide = r.choice((0, 0, 1, -1))
            o.call(REPAIR, ecx=lg, stack_args=(u(slide),))
            p.probe_s13_call(6, slide, 0)
            self.seen['repairs'] += 1
            self.seen['slides'] += int(slide != 0)
        elif roll < 0.62:
            slide = r.choice((0, 0, 1, -1))
            self.chat_parent(mp)
            o.call(BRIEFING, ecx=lg, stack_args=(u(slide),))
            p.probe_s13_call(4, slide, 0)
            self.seen['briefings'] += 1
            self.seen['slides'] += int(slide != 0)
            self.seen['chats'] += int(mp)
        elif roll < 0.68:
            if cur == 0:
                return
            o.call(SESSION, ecx=lg)
            p.probe_s13_call(5, 0, 0)
            self.seen['sessions'] += 1
        elif roll < 0.78:
            if cur == 0:
                return
            o.call(DRAW_BUTTONS, ecx=lg)
            p.probe_s13_call(3, 0, 0)
            self.seen['buttons'] += 1
        elif roll < 0.92:
            self.write_mission(r, mp)
            missing = r.random() < 0.1
            if missing:
                (Path(self.art_dir.name) / 'scenario.fit').unlink()
                self.seen['missing'] += 1
            text = r.choice(('', 'oldname', 'x' * 30))
            o.u32(lg + 0x480, self.heap_string(text) if text else 0)
            p.probe_s13_missionname(text.encode())
            tonnage = r.choice((100, 400, 1000, 4000))
            o.u32(tbr.MAX_TON, tonnage)
            p.probe_s13_set(9, tonnage)
            if mp:
                o.u32(lg + 0x1904, self.string('scenario'))
            p.probe_s13_set(13, int(mp))
            o.call(CURRENT, ecx=lg)
            p.probe_s13_call(7, 0, 0)
            self.seen['missions'] += 1
            if text and missing:
                o.u32(lg + 0x480, self.heap_string('bsmission'))
                p.probe_s13_missionname(b'bsmission')
        else:
            if cur in (0, 5):  # the session screen is a stand-in with no children
                return
            direction = r.choice((0, 1))
            o.call(TRANSITION, ecx=lg, stack_args=(self.from_port, self.to_port, direction))
            p.probe_s13_call(8, direction, 0)
        self.cmp13(what, heap=(k % 6 == 0))


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 240)
    t = Switch()
    calls = 0
    try:
        for rnd in range(rounds):
            if not t.make_round(r, rnd):
                continue
            mp = r.random() < 0.4
            t.mp_world(mp, r.choice((0, 1)), r.choice((1, 2, 3)), r.choice((b'Alpha', b'Bo')), r)
            for i in range(12):
                for j in (0, 1):
                    if r.random() < 0.4:
                        count = t.nm if j == 0 else t.nv
                        if count:
                            v = r.randrange(count)
                            t.o.u32(t.logistics + 0x2a0 + 8 * i + 4 * j, v)
                            t.probe.probe_bs_set(4 + j, i, v)
            t.misc(4, r.choice((0, 500, 100000)), tbs.RESOURCE)
            t.set_global(t.logistics + 0x18bc, r.choice((0, 1, 1)), 2)
            t.set_global(tbr.MAX_TON, r.choice((100000, 100000, 50, 400)), 1)
            t.make_screen()
            t.build13(r)
            t.prime13(r)
            t.seen['screens'] += 1
            t.seen['mp'] += int(mp)
            for k in range(30):
                t.step13(r, rnd, k, mp)
                calls += 1
            t.chat_parent(False)
            t.drop13()
            t.finish_round(rnd)
            t.o.call(tbs.DELETE, ecx=t.fs, stack_args=(1,))
            t.probe.probe_s12_free()
            t.o.u32(t.logistics + 0x4b4, t.saved_current)
            t.lobby_screens(False)
            t.compare_heap(t.lheap, 'logisticsHeap', f'round {rnd}: the screens freed')
            t.o.u32(tbs.MPLAYER, 0)
            t.probe.probe_s12_mp(0, 0, 0, b'', 0)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the screen switching, {calls} steps in {rounds} rounds ({s["screens"]} worlds, {s["mp"]} multiplayer; '
                 f'{s["shows"]} showLogScreen, {s["mains"]} main, {s["purchases"]} purchase, {s["repairs"]} repair, '
                 f'{s["briefings"]} briefing ({s["chats"]} multiplayer), {s["sessions"]} session, {s["buttons"]} buttons, '
                 f'{s["missions"]} getCurrentMission ({s["zones"]} drop zones, {s["missing"]} missing files), '
                 f'{s["slides"]} slides, {s["frames"]} frames), against the original')


if __name__ == '__main__':
    main()
