"""The briefing's mech blocks and briefing box (logistics\\logbri.cpp and mrblock.cpp, docs/logistics.md, L11):
MechBriefBlock (init for a mech and for a vehicle, destroy, drawBackground, handleEvent: the drag from the pane and from a
slot, the drop on a slot, the left and right button's placing, the keys 1 to 3) and BriefingBox (init, destroy,
drawBackground, draw, handleEvent) against the original x86, on test_logistics_bridge.py's world.

    .venv/bin/python tests/differential/test_logistics_brief.py [rounds] [seed]

Each of `rounds` (default 12) rounds makes the force of the bridge test (its B lists of pilots, vehicles and mechs), sets
the mechs' and vehicles' fields the blocks draw from (the pilot's list entry or warrior, the health, the condition, the
tonnages, the names), a briefing box for each and a block for each, in a slot of the briefing screen (a slot flag, the
slot's mech or vehicle, the tonnage taken) or in the mech pane. Then random events go to the blocks (the one with the
mouse while a drag is on): both buttons down, moves, both buttons up at random places (a slot, the pane, anywhere),
the keys, the tonnages and the keys 1 to 3 changed between events, and calls of the boxes. After each: the log (the
hooks, the sounds), the drag globals, the tonnages, the slots, the drag icon, the screen's and pane's children, each
mech's, vehicle's and pilot's flags and where its blocks are, the screen's pixels and the drag icon's, and every 8 calls
the logistics heap. Last the blocks and boxes are deleted and the heap compared again.

What the port stands in for (docs/fixes.md, BriefingHooks and BriefingBoxHooks): BriefingScreen::setUpDeploy,
drawTonnageBar and calcTonnages, Logistics::SendAddMechMessage, SendAddVehicleMessage and SendRemoveForceMessage,
MechRepairBlock::setInventory and drawBackground and VehicleRepairBlock::drawBackground, the sound and Betty's: stubs on
both sides, logged. The screen is an lObject of 0x5c8 bytes with its fields (the slot picture, the 12 slots, the mech
pane) set by the test. Left out: what opens the refusal dialog (a slot too heavy for the mech, a mech with a hit
component or a part missing: the original's dialog is not made here) and what runs past the original's memory (a mech
with no component of form 4: the port passes it, FIX (A)); checked in gui_logistics_l11_guards under the address
sanitizer. The ticker's text on a move is not made either (the move has a key set).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_bridge as tb  # noqa: E402
import test_widgets as tw  # noqa: E402
from test_logistics_lab import put32  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT, PANE_NEW, PANE_VTABLE, PANE_INIT0, PANE_INIT5  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
GLOBAL_LOG, SOUND_SYSTEM, GREEN_FONT = 0x00808634, 0x00809454, 0x007ab180
DRAG, CUR_TON, MAX_TON = (0x008080b4, 0x008080b8, 0x008080bc, 0x008080c0, 0x008080c4), 0x008080a8, 0x008080ac
SET_UP_DEPLOY, DRAW_BAR, CALC_TON = 0x006dd410, 0x006dbee0, 0x006dbb10
SEND_MECH, SEND_VEHICLE, SEND_REMOVE = 0x006fe1c0, 0x006fe330, 0x006fe160
SET_INVENTORY, MECH_DRAW_BG, VEHICLE_DRAW_BG = 0x0071c8b0, 0x007191b0, 0x0071df00
PLAY_SAMPLE, PLAY_BETTY = 0x0073a6f0, 0x0073a5d0
FADE_TABLE = 0x00794738
PT_IN_RECT, ASYNC_KEY = 0x0077a2ac, 0x0077a21c
BLOCK_CTOR, BLOCK_INIT_MECH, BLOCK_INIT_VEHICLE, BLOCK_VTABLE = 0x006dd760, 0x006dd7c0, 0x006dd810, 0x00781470
BOX_VTABLE, BOX_INIT, BOX_DRAW_BG, BOX_DRAW = 0x00782574, 0x0071e6c0, 0x0071e7b0, 0x0071ec10
FRAME, WIPE, LPORT_INIT, SET_DISPLAY_PORT = 0x0060cbe0, 0x0076f7cc, 0x007105b0, 0x00727f80
SIGNATURES = {
    'probe_bs_setup': ([PI32, I32], None), 'probe_bs_set': ([I32] * 3, None), 'probe_bs_poke': ([I32] * 5, None),
    'probe_bs_box': ([I32] * 2, None), 'probe_bs_block': ([I32] * 5, None), 'probe_bs_event': ([I32] * 6, None),
    'probe_bs_boxcall': ([I32] * 6, None), 'probe_bs_log': ([PI32, I32, I32], I32),
    'probe_bs_dump': ([PI32, I32], I32), 'probe_bs_pixels': ([I32, P], I32), 'probe_bs_refusal': ([I32], I32),
    'probe_lab_shapes': ([I32, I32, P, I32], None), 'probe_bs_warrior': ([I32] * 3, None), 'probe_bs_fade': ([S], None), 'probe_bs_content': ([I32, I32, I32, S], None), 'probe_bs_free': ([], None), 'probe_br_font': ([], None), 'probe_bs_call': ([I32], None),
}
SLOT_RECTS = [(0x100 + 0x3c * c, 0x20 + 0x34 * r, 0x100 + 0x3c * c + 0x34, 0x20 + 0x34 * r + 0x2e)
              for r in range(3) for c in range(4)]
import os  # noqa: E402
TRACE = os.environ.get('BRIEF_TRACE') == '1'
TEXTS = ['Ace', 'Bear', 'Cat', 'Zed', 'Fox', 'Z']


def shape_table(r, shapes=16):
    """test_logistics_lab.py's table of 25 by 30 pictures, with every row inside the 25 (its skips count): the body port the
    block draws them into is exactly that size (the original's pane draw does not clip a picture drawn past a row's end)."""
    head = 8 + 8 * shapes
    data, offsets = bytearray(), []
    for _ in range(shapes):
        offsets.append(head + len(data))
        shape = bytearray(24)
        put32(shape, 8, 0), put32(shape, 12, 0), put32(shape, 16, 24), put32(shape, 20, 29)
        for _ in range(30):
            at = 0
            while at < 25 and r.random() < 0.85:
                n = min(r.randrange(1, 9), 25 - at)
                if r.random() < 0.3:
                    n = min(r.randrange(0, 4), 25 - at)
                    shape += bytes([1, n])
                elif r.random() < 0.5:
                    shape += bytes([2 * n, r.choice([0xe7, 0xe8, 0xea, 0xe7, r.randrange(256)])])
                else:
                    shape += bytes([2 * n + 1]) + bytes(r.choice([0xe7, 0xe8, 0xea, r.randrange(256)]) for _ in range(n))
                at += n
            shape += b'\0'
        data += shape
    table = bytearray(head)
    table[0:4] = b'1.10'
    put32(table, 4, shapes)
    for k, off in enumerate(offsets):
        put32(table, 8 + 8 * k, off)
    return bytes(table + data)


def f32b(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


class Brief(tb.Bridge):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.blog = []
        self.last = None
        self.keys = set()
        self.seen.update(events=0, boxes=0, blocks=0, mechs=0, vehicles=0, removed=0, sounds=0, tonnages=0, deploys=0, drags=0)
        # The art the blocks read: the picture frames, and the pilots' pictures.
        art = Path(self.art_dir.name)
        made = random.Random(238)

        def tga(path, w, h):
            head = bytearray(18)
            head[1], head[2], head[16] = 1, 1, 8
            struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, w, h)
            path.write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + w * h)))
        for name in ('lscupm00', 'lscupv00'):
            tga(art / 'logart' / f'{name}.tga', 0x34, 0x2e)
        for k in range(-1, 12):
            tga(art / f'pilot{k:02d}.tga', 0x19, 0x1e)
        # The pictures drawMechBodyLoc and drawVehicleBodyLoc draw (Logistics +0x5fc and +0x65c, by the item's name index).
        for kind in range(2):
            for t in range(24):
                data = shape_table(made)
                a = o.alloc(len(data) + 8)
                o.write(a, data)
                o.u32(self.logistics + (0x5fc if kind == 0 else 0x65c) + 4 * t, a)
                p.probe_lab_shapes(kind, t, data, len(data))
        for name, (aw, ah) in (('lsbdf00', (60, 20)), ('lsbdf00a', (60, 20)), ('lsbdf01', (60, 20)), ('lsbdf02', (100, 28)),
                               ('lsbdf03', (100, 28)), ('lsbdf04', (100, 28)), ('lsbdf05', (149, 14)), ('lsbdf07', (130, 30))):
            tga(art / 'logart' / f'{name}.tga', aw, ah)
        for addr, k in ((0x7ab170, 0), (0x7ab17c, 1), (0x7ab188, 1), (0x7ab190, 0)):
            o.u32(addr, self.fonts_at[k])
        fade = list(range(256))
        made.shuffle(fade)
        table = o.alloc(256)
        o.write(table, bytes(fade))
        o.u32(FADE_TABLE, table)
        p.probe_bs_fade(bytes(fade))
        # The stand-ins.
        lg = self.logistics
        o.u32(SOUND_SYSTEM, o.alloc(0x100))
        o.u32(GREEN_FONT, self.fonts_at[0])
        p.probe_br_font()

        def hook(code, n, pops, args=lambda o_, k: [], at=None):
            def fn(o_):
                self.blog += [code] + args(o_, n)
                return 0
            o.stub_function(at, fn, pops)
        hook(53, 3, 12, lambda o_, k: [self.mech_no(o_.arg(0)), s32(o_.arg(1)), s32(o_.arg(2))], at=SEND_MECH)
        hook(54, 3, 12, lambda o_, k: [self.vehicle_no(o_.arg(0)), s32(o_.arg(1)), s32(o_.arg(2))], at=SEND_VEHICLE)
        hook(55, 2, 8, lambda o_, k: [s32(o_.arg(0)), s32(o_.arg(1))], at=SEND_REMOVE)
        hook(56, 0, 4, at=SET_INVENTORY)
        hook(57, 2, 8, lambda o_, k: [s32(o_.arg(0))], at=MECH_DRAW_BG)
        hook(58, 2, 8, lambda o_, k: [s32(o_.arg(0))], at=VEHICLE_DRAW_BG)
        o.stub_function(PLAY_SAMPLE, lambda o_: (self.blog.extend([7, s32(o_.arg(0))]), 0xffffffff)[1], 0x14)
        o.stub_function(PLAY_BETTY, lambda o_: (self.blog.extend([59, s32(o_.arg(0))]), 0)[1], 4)
        o.stub_import(PT_IN_RECT, lambda o_: int(s32(o_.r32(o_.arg(0))) <= s32(o_.arg(1)) < s32(o_.r32(o_.arg(0) + 8)) and
                                                 s32(o_.r32(o_.arg(0) + 4)) <= s32(o_.arg(2)) < s32(o_.r32(o_.arg(0) + 12))), 12)
        o.stub_import(ASYNC_KEY, lambda o_: 0x8000 if o_.arg(0) in self.keys else 0, 4)
        # The briefing screen and its mech pane, on both sides.
        scr = o.call(LOBJ_NEW, stack_args=(0x5c8,))
        o.call(tw.OBJ_CTOR, ecx=scr)
        o.u32(scr, LOBJ_VTABLE)
        o.write(scr + 0x4bc, bytes(0x5c8 - 0x4bc))
        if s32(o.call(LOBJ_INIT, ecx=scr, stack_args=(0, 0, 0x380, 0x1e0, 0, 0))) != 0:
            raise SystemExit('FAIL: the original could not make the briefing screen')
        slot = self.new_lport()
        o.call(LPORT_INIT, ecx=slot, stack_args=(0x34, 0x2e, u(-1)))
        o.call(WIPE, stack_args=(o.call(FRAME, ecx=slot), 0x2a))
        o.u32(scr + 0x4e8, slot)
        pane = o.call(PANE_NEW, stack_args=(0x508,))
        o.call(tw.OBJ_CTOR, ecx=pane)
        o.u32(pane, PANE_VTABLE)
        o.call(PANE_INIT0, ecx=pane)
        o.call(PANE_INIT5, ecx=pane, stack_args=(0xd0, 0x100, 0x10, 0x20, 0))
        self.vc(scr, 0x28, pane)
        o.u32(scr + 0x5c0, pane)
        for k, rect in enumerate(SLOT_RECTS):
            for j, v in enumerate(rect):
                o.u32(scr + 0x500 + 16 * k + 4 * j, v)
        o.u32(lg + 0x4e0, scr)
        self.scr, self.pane = scr, pane
        rects = (I32 * 48)(*[v for rect in SLOT_RECTS for v in rect])
        p.probe_bs_setup(rects, 0x2a)
        self.compare_heap(self.lheap, 'logisticsHeap', 'the briefing screen')

    # --- helpers ---
    def vc(self, obj, slot, *args):
        o = self.o
        return o.call(o.r32(o.r32(obj) + slot), ecx=obj, stack_args=[u(a) for a in args])

    def mech_no(self, addr):
        return self.mech_index(self.mech_handles[1], addr)

    def vehicle_no(self, addr):
        return self.node_index(1, self.vehicle_handles[1], addr)

    def kind(self, parent):
        return 0 if parent == 0 else 1 if parent == self.scr else 2 if parent == self.pane else 3

    def mech(self, i):
        return self.mech_at(self.mech_handles[1], i)

    def vehicle(self, i):
        return self.node_at(1, self.vehicle_handles[1], i)

    def warrior(self, i):
        return self.node_at(0, self.warrior_handles[1], i)

    def string(self, text):
        a = self.o.alloc(len(text) + 1)
        self.o.write(a, text.encode() + b'\0')
        return a

    # --- the state ---
    def orig_dump(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        lg = self.logistics
        v = [r(a) for a in DRAG] + [r(CUR_TON), r(MAX_TON)]
        for i in range(12):
            v += [r(lg + 0x2a0 + 8 * i), r(lg + 0x2a4 + 8 * i)]
        icon = o.r32(lg + 0x189c)
        v.append(int(icon != 0))
        if icon:
            v += [r(icon + 0x14), r(icon + 0x18), self.kind(o.r32(icon + 0x474))]
        v += [int(o.r32(self.scr + 0x4fc) != 0), r(self.scr + 0x470), r(self.pane + 0x470)]

        def block(b):
            v.append(int(b != 0))
            if b:
                v.extend([self.kind(o.r32(b + 0x474)), r(b + 0x14), r(b + 0x18)])
        for i in range(self.nm):
            m = self.mech(i)
            v += [r(m + 0x78), int(o.r32(m + 0x90) != 0)]
            block(o.r32(m + 0x24c))
        for i in range(self.nv):
            x = self.vehicle(i)
            v += [r(x + 0x78), int(o.r32(x + 0x90) != 0)]
            block(o.r32(x + 0xc8))
        for i in range(self.nw):
            v.append(r(self.warrior(i) + 0x90))
        return v

    def orig_pixels(self, a):
        o, r32 = self.o, self.o.r32
        p = r32(a + 0x4ac)
        w = r32(p + 0xc) if p else 0
        if not w or not r32(w):
            return None
        return o.read(r32(w), max(s32(r32(p + 4)), 0) * max(s32(r32(p + 8)), 0))

    def check(self, what, heap=False):
        p = self.probe
        if TRACE:
            info = (I32 * 4)()
            p.probe_bs_paneinfo(info)
            f = self.o.r32(self.pane + 0x4f4)
            print('PANE port', list(info), 'orig', [s32(self.o.r32(f + 4)), s32(self.o.r32(f + 8))] if f else None,
                  s32(self.o.r32(self.pane + 0x470)), flush=True)
        out = (I32 * 8192)()
        n = p.probe_bs_log(out, 8192, 1)
        got, want = list(out[:n]), self.blog
        self.blog = []
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the log differs at {k}: port {got[max(0, k - 6):k + 6]}, original {want[max(0, k - 6):k + 6]}')
        for code, name in ((53, 'mechs'), (54, 'vehicles'), (55, 'removed'), (7, 'sounds')):
            self.seen[name] += sum(1 for j in range(0, len(want)) if want[j] == code and (j == 0 or want[j - 1] not in (53, 54, 55, 7)))
        n = p.probe_bs_dump(out, 8192)
        got, want = list(out[:n]), self.orig_dump()
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the state differs at {k} of {len(got)}/{len(want)}: port {got[max(0, k - 4):k + 4]}, '
                      f'original {want[max(0, k - 4):k + 4]}')
        for which, a in ((0, self.scr), (1, o_icon(self))):
            want = self.orig_pixels(a) if a else None
            buf = ctypes.create_string_buffer(0x380 * 0x1e0 + 16)
            n = p.probe_bs_pixels(which, buf)
            got = None if n < 0 else buf.raw[:n]
            if got != want:
                k = next((j for j in range(min(len(got or b''), len(want or b''))) if got[j] != want[j]), None)
                self.fail(f'{what}: the {"screen" if which == 0 else "drag icon"}\'s pixels differ at {k}: port '
                          f'{None if got is None else len(got)} bytes, original {None if want is None else len(want)}')
        if heap:
            self.compare_heap(self.lheap, 'logisticsHeap', what)

    # --- the round ---
    def make_round(self, r, rnd):
        o, p = self.o, self.probe
        self.make_force(r, rnd)
        self.nm = s32(o.r32(self.mlists[self.mech_handles[1]] + 4))
        self.nv = s32(o.r32(self.lists[1][self.vehicle_handles[1]] + 4))
        self.nw = s32(o.r32(self.lists[0][self.warrior_handles[1]] + 4))
        lg = self.logistics
        self.blog = []
        p.probe_bs_log((I32 * 4)(), 4, 1)
        if self.nm and not self.nw:
            return False  # a mech with no warrior at all: the title reads the warrior's callsign (the original reads address 0x1c)
        # The warriors the blocks show.
        for i in range(self.nw):
            health = r.choice((0.0, 1.5, 5.99, 6.0, 9.0, float('nan')))
            o.u32(self.warrior(i) + 0x74, f32b(health))
            p.probe_bs_warrior(0, i, f32b(health))
            o.u32(self.warrior(i) + 0x20, self.string('pane0.tga'))
            p.probe_bs_warrior(1, i, 0)
            t = r.randrange(6)
            o.u32(self.warrior(i) + 0x1c, self.string(TEXTS[t]))
            p.probe_bs_warrior(2, i, t)
        for i in range(self.nm):
            m = self.mech(i)
            field84 = r.choice((0, 1, 1, 1))
            pilot = r.randrange(0, self.nw) if field84 else r.choice((-1, 0, 1, 2))
            win = r.randrange(0, self.nw)
            for off, size, val in ((0x84, 4, field84), (0xb4, 4, pilot), (0x24, 4, f32b(r.choice((10.0, 25.0, 35.0, 60.5, 100.0)))),
                                   (0x240, 4, f32b(r.choice((0.0, 0.1, 0.2, 0.3, 0.5, 0.75, 1.0, float('nan'))))),
                                   (0xac, 4, f32b(r.choice((0.0, 5.0, 12.5, 40.0)))), (0xb0, 4, f32b(r.choice((0.0, 3.0, 12.5, 30.0)))),
                                   (0x78, 4, 0), (0x101, 1, 1), (0x103, 1, 1), (0x105, 1, 1), (0x107, 1, 1),
                                   (0x109, 1, 1), (0x10b, 1, 1), (0x10d, 1, 1), (0x10f, 1, 1)):
                o.write(m + off, struct.pack('<I', val & 0xffffffff)[:size])
                p.probe_bs_poke(0, i, off, val, size)
            o.u32(m + 0x250, self.warrior(win) if win >= 0 and self.nw else 0)
            p.probe_bs_warrior(3, i, win if self.nw else -1)
        for i in range(self.nv):
            x = self.vehicle(i)
            field84 = r.choice((0, 1, 1, 1))
            ton = f32b(r.choice((10.0, 20.0, 40.0)))
            for off, val in ((0x84, field84), (0x24, ton), (0x78, 0)):
                o.u32(x + off, val)
                p.probe_bs_poke(1, i, off, val, 4)
            t = r.randrange(6)
            o.u32(x + 0x18, self.string(TEXTS[t]))
            p.probe_bs_warrior(4, i, t)
        # The globals.
        flags = [r.choice((0, 1, 1, 5)) for _ in range(12)]
        for i, f in enumerate(flags):
            o.u32(lg + 0x240 + 16 * (i // 4) + 4 * (i % 4), f)
            p.probe_bs_set(3, i, f)
        for i in range(12):
            for j in (0, 1):
                o.u32(lg + 0x2a0 + 8 * i + 4 * j, u(-1))
                p.probe_bs_set(4 + j, i, -1)
        self.set_global(CUR_TON, 0, 0)
        self.set_global(MAX_TON, 100000, 1)
        self.set_global(lg + 0x18bc, 0, 2)
        self.set_global(self.scr + 0x4c8, 0, 6)
        for k in range(5):
            o.u32(DRAG[k], 0)
            p.probe_bs_set(7, k, 0)
        self.check(f'round {rnd}: the force', heap=True)
        # A box and a block for each.
        free = [i for i, f in enumerate(flags) if f]
        r.shuffle(free)
        for kind, count in ((0, self.nm), (1, self.nv)):
            for i in range(count):
                self.make_box(kind, i, r, rnd)
        for kind, count in ((0, self.nm), (1, self.nv)):
            for i in range(count):
                self.make_block(kind, i, free, r, rnd)
        return True

    def set_global(self, addr, value, what):
        self.o.u32(addr, value & 0xffffffff)
        self.probe.probe_bs_set(what, 0, value)

    def make_box(self, kind, i, r, rnd):
        o, p = self.o, self.probe
        a = o.call(LOBJ_NEW, stack_args=(0x4c8,))
        o.call(tw.OBJ_CTOR, ecx=a)
        o.u32(a, BOX_VTABLE)
        o.write(a + 0x4bc, bytes(12))
        item = self.mech(i) if kind == 0 else self.vehicle(i)
        o.call(BOX_INIT, ecx=a, stack_args=(item, 0) if kind == 0 else (0, item))
        o.u32(item + 0x90, a)
        if kind == 0:  # the content setInventory makes in the game: a port the pane scrolls over
            w, h = 0x55, r.choice((0x40, 0x58, 0x90, 0x100))
            pixels = bytes(r.choice((0, 0xe7, 0x10, r.randrange(256))) for _ in range(w * h))
            port = self.new_lport()
            o.call(LPORT_INIT, ecx=port, stack_args=(w, h, u(-1)))
            o.write(o.r32(o.r32(port + 0xc)), pixels)
            o.call(SET_DISPLAY_PORT, ecx=o.r32(a + 0x4c4), stack_args=(port, 1, 0))
        p.probe_bs_box(i if kind == 0 else -1, i if kind == 1 else -1)
        if kind == 0:
            p.probe_bs_content(i, w, h, pixels)
        self.seen['boxes'] += 1
        self.check(f'round {rnd}: box {kind} {i}', heap=True)

    def make_block(self, kind, i, free, r, rnd):
        o, p = self.o, self.probe
        item = self.mech(i) if kind == 0 else self.vehicle(i)
        lg = self.logistics
        to_slot = bool(free) and r.random() < 0.6
        parent = self.scr if to_slot else self.pane
        if to_slot:
            s = free.pop()
            x, y = SLOT_RECTS[s][0], SLOT_RECTS[s][1]
            o.u32(lg + 0x2a0 + 8 * s + 4 * kind, i)
            p.probe_bs_set(4 + kind, s, i)
            o.u32(item + 0x78, u(-1))
            p.probe_bs_poke(kind, i, 0x78, -1, 4)
        else:
            x, y = r.randrange(0, 4) * 0x3a, r.randrange(0, 3) * 0x30
        if TRACE:
            print('BLOCK', kind, i, 'slot' if to_slot else 'pane', x, y, 'field84', s32(o.r32(item + 0x84)), 'pilot',
                  s32(o.r32(item + 0xb4)), 'warrior', hex(o.r32(item + 0x250)), 'cond',
                  struct.unpack('<f', struct.pack('<I', o.r32(item + 0x240)))[0], flush=True)
        a = o.call(LOBJ_NEW, stack_args=(0x4c4,))
        o.call(BLOCK_CTOR, ecx=a)
        o.call(BLOCK_INIT_MECH if kind == 0 else BLOCK_INIT_VEHICLE, ecx=a, stack_args=(item, parent, x, y))
        p.probe_bs_block(i if kind == 0 else -1, i if kind == 1 else -1, 0 if to_slot else 1, x, y)
        self.seen['blocks'] += 1
        self.check(f'round {rnd}: block {kind} {i}', heap=True)

    def event(self, kind, i, typ, x, y, key):
        o = self.o
        item = self.mech(i) if kind == 0 else self.vehicle(i)
        block = o.r32(item + (0x24c if kind == 0 else 0xc8))
        ev = o.alloc(0x30)
        o.write(ev, bytes(0x30))
        o.u32(ev, typ)
        o.write(ev + 0xe, bytes([key]))
        o.u32(ev + 0x14, u(x))
        o.u32(ev + 0x18, u(y))
        if TRACE:
            print('EVENT', kind, i, typ, x, y, key, 'drag', [s32(o.r32(a)) for a in DRAG], flush=True)
        self.vc(block, 0x54, ev)
        self.probe.probe_bs_event(i if kind == 0 else -1, i if kind == 1 else -1, typ, x, y, key)
        self.seen['events'] += 1

    def step(self, r, rnd, k):
        o, p = self.o, self.probe
        lg = self.logistics
        roll = r.random()
        what = f'round {rnd} step {k}'
        if roll < 0.08:
            value = r.choice((0, 0, 20, 45, 120))
            self.set_global(CUR_TON, value, 0)
            what += f': curDeployTonnage {value}'
        elif roll < 0.12:
            self.set_global(lg + 0x18bc, r.choice((0, 1)), 2)
        elif roll < 0.16:
            self.keys = set(r.sample((0x31, 0x32, 0x33), r.choice((0, 0, 1, 1, 2))))
            for vk in (0x31, 0x32, 0x33):
                p.probe_bs_set(8, vk, int(vk in self.keys))
        elif roll < 0.20:
            self.set_global(self.scr + 0x4c8, r.choice((0, 0, 0, 1)), 6)
        elif roll < 0.26:
            kind = r.choice((0, 1)) if self.nv else 0
            count = self.nm if kind == 0 else self.nv
            if count:
                i = r.randrange(count)
                item = self.mech(i) if kind == 0 else self.vehicle(i)
                a = o.r32(item + 0x90)
                call = r.choice((0, 1, 2))
                if call == 2 and not o.r32(a + 0x474):
                    call = 0  # a pane's events with no parent crash the original (the box is only asked while shown)
                typ, x, y = r.choice((7, 8, 9)), r.randrange(0x10, 0x200), r.randrange(0x10, 0x100)
                if call == 2:
                    self.vc(a, 0x54, self.make_event(typ, x, y))
                else:
                    o.call(BOX_DRAW_BG if call == 0 else BOX_DRAW, ecx=a)
                if TRACE:
                    print('BOX', kind, i, call, flush=True)
                p.probe_bs_boxcall(i if kind == 0 else -1, i if kind == 1 else -1, call, typ, x, y)
                self.seen['boxes'] += 1
                what += f': box call {call}'
        elif roll < 0.34:
            which = r.choice((0, 1, 1, 2))
            if which == 0 and not self.deployable():
                return
            if which == 0 and any(o.r32(self.mech(i) + 0x24c) == 0 for i in range(self.nm) if s32(o.r32(self.mech(i) + 0x78)) != 0):
                return  # a deployed mech with no block: the original draws a null block (FIX (A))
            if which == 0 and any(o.r32(self.vehicle(i) + 0xc8) == 0 for i in range(self.nv) if s32(o.r32(self.vehicle(i) + 0x78)) != 0):
                return
            o.call((SET_UP_DEPLOY, CALC_TON, DRAW_BAR)[which], ecx=self.scr)
            p.probe_bs_call(which)
            self.seen['tonnages' if which else 'deploys'] += 1
            what += f': screen call {which}'
        else:
            target = self.last if self.last and self.drag_on() and r.random() < 0.9 else None
            grabbed = self.o.r32(self.app + 0xaa0)
            if grabbed:  # every event goes to the grabbed block (handleEvent 0x00610fb0)
                target = next(((kind, i) for kind, count in ((0, self.nm), (1, self.nv)) for i in range(count)
                               if o.r32((self.mech(i) + 0x24c) if kind == 0 else (self.vehicle(i) + 0xc8)) == grabbed), target)
            if target is None:
                kind = r.choice((0, 1)) if self.nv else 0
                count = self.nm if kind == 0 else self.nv
                if not count:
                    return
                target = (kind, r.randrange(count))
            kind, i = target
            item = self.mech(i) if kind == 0 else self.vehicle(i)
            if not o.r32(item + (0x24c if kind == 0 else 0xc8)):
                self.make_block(kind, i, [], r, rnd)  # the slot's occupant was deleted: setUpDeploy makes it a block in the pane
            dragging = self.drag_on() and target == self.last
            typ = r.choices((1, 3, 4, 6, 7, 8, 9, 2, 5), (4, 3, 30, 25, 25, 3, 3, 2, 2) if dragging else (14, 12, 8, 8, 20, 4, 4, 2, 2))[0]
            item = self.mech(i) if kind == 0 else self.vehicle(i)
            if typ in (1, 3) and kind == 0 and p.probe_bs_refusal(i) and self.parent_kind(item, kind) == 2:
                typ = 7
            x, y = self.point(r, item, kind)
            if dragging and typ in (4, 6) and r.random() < 0.8:
                left, top, right, bottom = r.choice(SLOT_RECTS)
                x, y = r.randrange(left, right), r.randrange(top, bottom)
            b = o.r32(item + (0x24c if kind == 0 else 0xc8))
            if typ in (1, 3) and b and not o.r32(b + 0x474):
                return  # a press on a block with no owner: the original reads the owner's port through 0 (0x6ddbd0)
            if typ in (1, 3) and b and self.kind(o.r32(b + 0x474)) == 1:
                # the screen's slot scan takes the event's point (the original asserts when no slot has it: the game
                # only sends a click that is on the block, whose slot it is)
                gx, gy = s32(self.vc(b, 0x38)), s32(self.vc(b, 0x3c))
                if not (gx <= x < gx + 0x34 and gy <= y < gy + 0x2e):
                    x, y = gx + r.randrange(0, 0x34), gy + r.randrange(0, 0x2e)
            key = 1 if typ == 7 else r.choice((0, 0x31, 0x41))
            self.event(kind, i, typ, x, y, key)
            self.seen['drags'] += int(self.drag_on() and typ in (1, 3))
            if self.drag_on() or typ in (1, 3):
                self.last = target
            if typ in (4, 6):
                self.last = None if not self.drag_on() else self.last
            what += f': event {typ} at ({x}, {y}) on {"mech" if kind == 0 else "vehicle"} {i}'
        self.check(what, heap=(k % 8 == 0))

    def make_event(self, typ, x, y):
        o = self.o
        ev = o.alloc(0x30)
        o.write(ev, bytes(0x30))
        o.u32(ev, typ)
        o.u32(ev + 0x14, u(x))
        o.u32(ev + 0x18, u(y))
        return ev

    def deployable(self):
        return True

    def drag_on(self):
        return self.o.r32(self.logistics + 0x189c) != 0

    def parent_kind(self, item, kind):
        b = self.o.r32(item + (0x24c if kind == 0 else 0xc8))
        return self.kind(self.o.r32(b + 0x474)) if b else 0

    def point(self, r, item, kind):
        b = self.o.r32(item + (0x24c if kind == 0 else 0xc8))
        roll = r.random()
        if roll < 0.35:
            return r.randrange(0, 0x380), r.randrange(0, 0x1e0)
        if roll < 0.7:
            left, top, right, bottom = r.choice(SLOT_RECTS)
            return r.choice((left - 1, left, left + 5, right - 1, right)), r.choice((top - 1, top + 3, bottom - 1, bottom))
        if roll < 0.85 and b:
            gx, gy = s32(self.vc(b, 0x38)), s32(self.vc(b, 0x3c))
            return gx + r.randrange(-2, 0x37), gy + r.randrange(-2, 0x31)
        return r.randrange(0x10, 0xe0), r.randrange(0x20, 0x120)

    def finish_round(self, rnd):
        o, p = self.o, self.probe
        lg = self.logistics
        for _ in range(3):
            if not self.drag_on() or self.last is None:
                break
            kind, i = self.last
            self.event(kind, i, 4, 0x3f0, 0x1f0, 0)
            self.check(f'round {rnd}: the drag ended')
        for kind, count in ((0, self.nm), (1, self.nv)):
            for i in range(count):
                item = self.mech(i) if kind == 0 else self.vehicle(i)
                for off in ((0x24c, 0x90) if kind == 0 else (0xc8, 0x90)):
                    b = o.r32(item + off)
                    if b:
                        parent = o.r32(b + 0x474)
                        if parent:
                            self.vc(parent, 0x2c, b)
                        self.vc(b, 0, 1)
                        o.u32(item + off, 0)
        o.u32(self.scr + 0x4fc, 0)
        p.probe_bs_free()
        self.last = None
        self.check(f'round {rnd}: freed', heap=True)


def o_icon(t):
    return t.o.r32(t.logistics + 0x189c)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 12
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 238)
    t = Brief()
    calls = 0
    try:
        for rnd in range(rounds):
            if not t.make_round(r, rnd):
                continue
            for k in range(60):
                t.step(r, rnd, k)
                calls += 1
            t.finish_round(rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the briefing blocks and boxes, {calls} steps in {rounds} rounds ({s["events"]} events, {s["boxes"]} '
                 f'box calls, {s["blocks"]} blocks; {s["mechs"]} mechs and {s["vehicles"]} vehicles placed, {s["removed"]} removed, '
                 f'{s["deploys"]} deploys, {s["tonnages"]} tonnages, {s["sounds"]} sounds, {s["drags"]} drags), against the original')


if __name__ == '__main__':
    main()
