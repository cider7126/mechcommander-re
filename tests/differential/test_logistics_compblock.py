"""The components for sale in the purchase screen (logistics\\purchase.cpp, docs/logistics.md, L24b): CompPurchaseBlock's init, handleEvent
and drawBackground and CompPurchaseCallback against the original x86 running the real functions, on test_logistics_invblock2.py's
world (the master table of 256 components, the player's components with real inventory blocks, the screens and their panes).

    python3 -I tests/differential/test_logistics_compblock.py [rounds] [seed]

Each round makes a few items in the purchase list (random parts: weapons, sensors, ECM, probes, others; stock of none, some or
below zero), each with its block made by the block's own init, shows them with the purchase screen's own set-up (which draws every
block), then random gestures on them: the two mouse buttons going down on a block, moves, the buttons coming up over the lists, the
panes or off all, with points enough or too few, the lab or the purchase screen showing; redraws of a block's picture (the stock
changed between), and the purchase callback, bought or not, for one to three parts, with or without the part in the player's
list. After each: the dialogs, the sounds and the ticker (logged on both sides), the drag globals, the drag icon, the points, every
item's stock, row and texts, the player's list, every port's pixels (the component list's among them) and the logistics heap.

Left out: a description on an item (the parser has its own tests).
"""
import ctypes
import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_invblock as bl  # noqa: E402
import test_logistics_invblock2 as l17  # noqa: E402
import test_logistics_invscreen as inv  # noqa: E402
import test_logistics_panes as panes  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, P = ctypes.c_int32, ctypes.c_void_p
PI32 = ctypes.POINTER(I32)
CP_VTABLE, CP_INIT, CP_EVENT, CP_DRAW, CP_CALLBACK = 0x0078230c, 0x00724bd0, 0x00725050, 0x00725860, 0x0071f8a0
LEFT, ICON_X, ICON_Y, RIGHT, GLOBAL_ITEM = 0x00808718, 0x0080871c, 0x00808720, 0x00808728, 0x008086e8
LIST_W, ROW_H = 0x19a, 0x70
SIGS = {
    'probe_cb_setup': ([], None), 'probe_cb_ports': ([I32, I32, P], None), 'probe_cb_reset': ([I32], None),
    'probe_cb_item': ([I32] * 4, I32), 'probe_cb_event': ([I32] * 5, None), 'probe_cb_draw': ([I32, I32], None),
    'probe_cb_callback': ([I32] * 4, None), 'probe_cb_count': ([I32, I32], None), 'probe_cb_dump': ([PI32], I32),
}


class CB(l17.L17):
    hooks = [h for h in inv.HOOKS if h[1] not in (5, 6, 7, 8, 9, 10)]

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(presses=0, moves=0, drops=0, draws=0, callbacks=0, buys=0, denied=0, heaps=0, added=0)
        art = Path(self.art_dir.name)
        made = random.Random(2561)
        for k in range(l17.ICONS):
            l17.tga(art / 'logart' / f'lspilc{k:02d}.tga', 0x40, 0x30, made)
            l17.tga(art / 'logart' / f'lspidc{k:02d}.tga', 0x40, 0x30, made)
            l17.tga(art / 'logart' / f'lspflc{k:02d}.tga', 0x50, 0x30, made)
            l17.tga(art / 'logart' / f'lspfdc{k:02d}.tga', 0x50, 0x30, made)
        for k in range(l17.ICONS, 16):  # the picture of a part the list gets in the callback is by its place in the id table
            l17.tga(art / 'logart' / f'lscicc{k:02d}.tga', 0x1c, 0x1c, made)
        import struct
        nan_rng = random.Random(23)  # NaN damage, recycle times and ranges: the classes' NaN senses
        edge = random.Random(2562)  # the weapons' figures on the edges of the thresholds the block sorts them by
        for i in range(256):
            struct.pack_into('<f', self.masters, i * 0x84 + 0x58, edge.choice([0.0, 0.99, 1.0, 1.01, 2.5, 2.99, 3.0, 3.01, 4.99, 5.0, 5.01,
                                                                           6.99, 7.0, 7.01, 8.99, 9.0, 9.01, 12.0]))
            struct.pack_into('<f', self.masters, i * 0x84 + 0x5c, edge.choice([0.5, 1.99, 2.0, 2.5, 2.99, 3.0, 4.99, 5.0, 5.01, 7.99, 8.0, 12.0]))
            struct.pack_into('<f', self.masters, i * 0x84 + 0x74, edge.choice([0.0, 75.9, 76.0, 100.0, 150.9, 151.0, 152.0, 300.0]))
            for at in (0x58, 0x5c, 0x74):
                if nan_rng.random() < 0.06:
                    struct.pack_into('<f', self.masters, i * 0x84 + at, math.nan)
        o.write(o.r32(l17.MASTER_LIST), bytes(self.masters))
        p.probe_l17_masters(256, bytes(self.masters))
        callbacks = {bl.MECH_CALLBACK: 1, bl.PILOT_CALLBACK: 2, l17.VEH_CALLBACK: 3, CP_CALLBACK: 4}
        o.stub_function(bl.SET_CALLBACK, lambda o_: (self.log.extend([32, callbacks.get(o_.arg(0), 99), 0, 0, -1, -1, -1]), 0)[1], 4)
        o.stub_function(bl.R_TEXT, lambda o_: (self.log.extend([35, 0, 0, 0, self.hash_at(o_.arg(0)), -1, -1]),
                                               self.seen.update(denied=self.seen['denied'] + 1), 0)[2], 4)
        p.probe_cb_setup()
        self.stock = []

    # --- the world ---
    def build(self, r):
        super().build(r)
        o, p, lg = self.o, self.probe, self.logistics
        self.stock = []
        info, pixels = self.new_port(r, LIST_W, ROW_H)
        o.u32(self.purchase + 0x4e4, info)
        p.probe_cb_ports(LIST_W, ROW_H, pixels)
        for off in (LEFT, ICON_X, ICON_Y, RIGHT, GLOBAL_ITEM):
            o.u32(off, 0)
        points = r.choice([0, 400, 3000, 60000, r.randrange(0, 6000)])
        o.u32(bl.RESOURCE, points)
        p.probe_cb_reset(points)
        self.points_set = False
        o.u32(lg + 0x4e4, self.purchase)
        o.u32(lg + 0x4b4, self.purchase)
        head, tails = o.r32(lg + 0x218), {}
        forms = {}
        for k in range(r.randrange(2, 7)):
            owned = [o.read(a, 1)[0] for a in self.items]
            mid = r.choice(owned) if owned and r.random() < 0.5 else r.randrange(0, 256)
            if mid in forms:
                continue
            forms[mid] = 1
            count = r.choice([0, 1, 2, 5, 40, -3])
            icon, field08 = r.randrange(0, l17.ICONS), r.randrange(0, 40)
            a = self.heap_alloc(0x48)
            o.write(a, bytes([mid]))
            o.u32(a + 0x4, int.from_bytes(self.masters[mid * 0x84:mid * 0x84 + 4], 'little'))
            o.u32(a + 0x8, field08), o.u32(a + 0x2c, u(count)), o.u32(a + 0x30, icon)
            block = self.real_block(2, 0x594, CP_VTABLE, CP_INIT, a)
            o.u32(a + 0x3c, block)
            o.u32(block + 0x4c0, field08)
            self.list_node(head, tails, a, 0x44)
            self.stock.append(a)
            got = p.probe_cb_item(mid, count, icon, field08)
            if got != len(self.stock) - 1:
                raise SystemExit('FAIL: the port made item %d as %d' % (len(self.stock) - 1, got))
        if self.stock and r.random() < 0.6:
            cost = int.from_bytes(self.masters[o.read(r.choice(self.stock), 1)[0] * 0x84 + 4:][:4], 'little')
            o.u32(bl.RESOURCE, cost)
            p.probe_cb_reset(cost)
        self.log.clear()
        self.invoke(1, 0, 0)
        self.invoke(15, 0)
        self.log.clear()

    # --- the compare ---
    def orig_cb(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        v = [r(LEFT), r(ICON_X), r(ICON_Y), r(RIGHT), r(bl.RESOURCE)]
        held = o.r32(GLOBAL_ITEM)
        v.append(self.stock.index(held) if held in self.stock else (-1 if held == 0 else 99))
        for a in self.stock:
            b = o.r32(a + 0x3c)
            v += [r(a + 0x2c), r(b + 0x4bc), r(b + 0x4c0)] + list(o.read(b + 0x4c4, 0xcc)) + [int(o.r32(b + 0x4ac) != 0)]
        return v

    def check(self, what):
        out = (I32 * 4000)()
        n = self.probe.probe_cb_dump(out)
        got, want = list(out[:n]), self.orig_cb()
        if got != want:
            k = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
            self.fail(f'{what}: the parts for sale differ at {k} of {len(got)}/{len(want)}: port {got[max(0, k - 5):k + 5]}, '
                      f'original {want[max(0, k - 5):k + 5]}')
        super().check(what)

    # --- the calls ---
    def purchase_init(self, o_):
        self.seen['buys'] += 1
        return super().purchase_init(o_)

    def event(self, k, typ, x, y, key=0):
        o = self.o
        self.last_event = (k, typ, x, y, key)
        ev = o.alloc(0x28)
        o.write(ev, bytes(0x28))
        o.u32(ev, typ), o.u32(ev + 0x14, u(x)), o.u32(ev + 0x18, u(y))
        o.write(ev + 0xe, bytes([key]))
        o.call(CP_EVENT, ecx=o.r32(self.stock[k] + 0x3c), stack_args=(ev,))
        self.probe.probe_cb_event(k, typ, x, y, key)
        self.seen['events'] += 1
        self.check(f'event {self.last_event}')

    def draw(self, k, row):
        o = self.o
        o.call(CP_DRAW, ecx=o.r32(self.stock[k] + 0x3c), stack_args=(row, o.read(self.stock[k], 1)[0]))
        self.probe.probe_cb_draw(k, row)
        self.seen['draws'] += 1
        self.check(f'draw {k} at row {row}')

    def callback(self, k, bought, price, count):
        o = self.o
        o.u32(self.purchase_dlg + 0x4f0, u(price))
        o.u32(GLOBAL_ITEM, self.stock[k])
        o.call(CP_CALLBACK, stack_args=(bought, count))
        self.probe.probe_cb_callback(k, bought, price, count)
        self.seen['callbacks'] += 1
        self.check(f'callback {k} bought {bought} x{count}')

    def state(self, k, value):
        self.o.u32(self.stock[k] + 0x2c, u(value))
        self.probe.probe_cb_count(k, value)

    def point(self, r, k):
        row = s32(self.o.r32(self.o.r32(self.stock[k] + 0x3c) + 0x4bc))
        x = r.choice([r.randrange(-4, LIST_W + 4), r.randrange(0, LIST_W), r.randrange(0, 0x40)])
        y = row * ROW_H + r.choice([r.randrange(-4, ROW_H + 4), r.randrange(0, ROW_H), r.randrange(0, 0x20)])
        return x, y

    def far_point(self, r):
        return r.choice([(r.randrange(-4, 0xc0), r.randrange(-4, 0x118)), (r.randrange(0, 0xb8), r.randrange(0, 0x110)),
                         (r.randrange(0xe, 0xc0), r.randrange(0, 0x118)), (r.randrange(0xc2, 0x1a0), r.randrange(0, 0x140))])

    def gesture(self, r):
        k = r.randrange(len(self.stock))
        x, y = self.point(r, k)
        self.event(k, r.choice([1, 3]), x, y)
        self.seen['presses'] += 1
        for _ in range(r.choice([0, 1, 2, 3])):
            x, y = self.far_point(r) if r.random() < 0.6 else self.point(r, k)
            self.event(k if r.random() < 0.8 else r.randrange(len(self.stock)), 7, x, y, r.choice([0, 0, 0, 1]))
            self.seen['moves'] += 1
        if r.random() < 0.9:
            x, y = self.far_point(r) if r.random() < 0.7 else self.point(r, k)
            self.event(r.choice([k, k, r.randrange(len(self.stock))]), r.choice([4, 6, 4]), x, y)
            self.seen['drops'] += 1

    def run(self, r, rnd):
        self.build(r)
        if not self.stock:
            return
        self.check(f'round {rnd}: built')
        for step in range(r.randrange(20, 50)):
            roll = r.random()
            n = len(self.stock)
            k = r.randrange(n)
            if roll < 0.06:
                self.set_current(r)
            elif roll < 0.16:
                self.state(k, r.choice([0, 1, 2, 7, -2]))
            elif roll < 0.28:
                self.draw(k, s32(self.o.r32(self.o.r32(self.stock[k] + 0x3c) + 0x4bc)))
            elif roll < 0.4:
                self.callback(k, r.choice([0, 1, 1]), r.randrange(0, 300), r.choice([1, 1, 2, 3]))
            elif roll < 0.46:
                held = self.o.r32(LEFT) != 0 or self.o.r32(RIGHT) != 0  # a key goes on to the pane, whose own routine is tested apart
                self.event(k, r.choice([7, 7, 2, 5] + ([8, 9] if held else [])), *self.point(r, k), r.choice([0, 0, 1]))
            else:
                self.gesture(r)
        self.compare_heap(self.lheap, 'logisticsHeap', f'round {rnd}: the end')
        self.seen['heaps'] += 1
        self.seen['rounds'] += 1


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 257)
    t = CB()
    try:
        for rnd in range(rounds):
            t.run(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the components for sale in the purchase screen, {rounds} rounds ({s["events"]} events, {s["presses"]} presses, '
                 f'{s["moves"]} moves, {s["drops"]} drops, {s["draws"]} redraws, {s["callbacks"]} callbacks, {s["buys"]} buy dialogs, '
                 f'{s["denied"]} too-poor dialogs, {s["ports"]} port compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
