"""The purchase screen's unit checks and callbacks (logistics\\purchase.cpp, docs/logistics.md, L24b): checkMaxUnits, checkNumUnits,
MechPurchaseCallback and VehiclePurchaseCallback against the original x86 running the real functions, on test_logistics_invblock.py's
world (the purchase and lab screens, the dialogs, the sound, the logistics heap).

    python3 -I tests/differential/test_logistics_unitcb.py [rounds] [seed]

Each round sets the four lists' unit counts (on both sides) around the limits (39, 40, 49, 50, 51 and beyond) and the points, makes
a mech purchase block (three variants with their stocks) and a vehicle purchase block by hand, and calls the four functions in random
order, bought or not, one unit or several, with a block or without. After each: the calls they make (the mechs and vehicles added by
name, the reorders, the inventory blocks, the redraw of the block's row, the dialogs and their text, the warning sample), the return
value, the points, the stocks, every port's pixels and the logistics heap.

Left out: what the screens' own functions do (their tests are apart), the block drawing itself.
"""
import ctypes
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_invblock as bl  # noqa: E402
import test_logistics_invscreen as inv  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
CHECK_MAX, CHECK_NUM, MECH_CB, VEHICLE_CB = 0x0071f3f0, 0x0071f520, 0x0071f670, 0x0071fa30
ADD_MECH, REORDER_MECHS, CREATE_MECH_INV, SETUP_MECH_INV, MECH_DRAW = 0x006eb6c0, 0x006faf10, 0x00709660, 0x00709b20, 0x00721810
ADD_VEHICLE, REORDER_VEHICLES, CREATE_VHCL_INV, SETUP_VHCL_INV, VEHICLE_DRAW = 0x006fb5d0, 0x006fb080, 0x00709750, 0x0070a500, 0x00724270
MECH_BLOCK, VEHICLE_BLOCK = 0x008086e0, 0x008086ec
SIGS = {
    'probe_uc_setup': ([], None), 'probe_uc_counts': ([I32] * 4, None), 'probe_uc_mech': ([I32, I32, S, S, S, I32, I32, I32], None),
    'probe_uc_vehicle': ([I32, S, I32], None), 'probe_uc_call': ([I32] * 5, I32), 'probe_uc_dump': ([PI32], I32),
}
LIMITS = [0, 1, 20, 38, 39, 40, 41, 45, 48, 49, 50, 51, 60]


class UC(bl.Blocks):
    hooks = [h for h in inv.HOOKS if h[1] not in (3, 4, 7, 9)]

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(checks=0, maxes=0, mechs=0, vehicles=0, dialogs=0, heaps=0)
        lg = lambda: self.logistics  # noqa: E731
        on = lambda _: self.stubbing  # noqa: E731
        stub = o.stub_function
        stub(ADD_MECH, lambda o_: (self.log.extend([111, self.hash_at(o_.arg(0))]), 0)[1], 16, when=on)
        stub(REORDER_MECHS, lambda o_: (self.log.extend([112]), 0)[1], 0, when=on)
        stub(CREATE_MECH_INV, lambda o_: (self.log.extend([113]), 0)[1], 0, when=on)
        stub(SETUP_MECH_INV, lambda o_: (self.log.extend([114]), 0)[1], 8, when=on)
        stub(MECH_DRAW, lambda o_: (self.log.extend([115, s32(o_.arg(0))]), 0)[1], 4, when=on)
        stub(ADD_VEHICLE, lambda o_: (self.log.extend([116, self.hash_at(o_.arg(0))]), 0)[1], 16, when=on)
        stub(REORDER_VEHICLES, lambda o_: (self.log.extend([117]), 0)[1], 0, when=on)
        stub(CREATE_VHCL_INV, lambda o_: (self.log.extend([118]), 0)[1], 0, when=on)
        stub(SETUP_VHCL_INV, lambda o_: (self.log.extend([119]), 0)[1], 8, when=on)
        stub(VEHICLE_DRAW, lambda o_: (self.log.extend([120, s32(o_.arg(0))]), 0)[1], 4, when=on)
        p.probe_uc_setup()
        self.stubbing = False
        self.mech = self.vehicle = 0
        del lg

    # --- the world ---
    def build(self, r):
        super().build(r)
        o, p, lg = self.o, self.probe, self.logistics
        counts = [r.choice(LIMITS[:-1]) if r.random() < 0.5 else r.randrange(0, 30) for _ in range(4)]
        if r.random() < 0.6:  # the sum on a limit
            target = r.choice([39, 40, 41, 49, 50, 51, 52])
            counts = [0, 0, 0, 0]
            for _ in range(target):
                counts[r.randrange(4)] += 1
        for off, n in zip((0x1c4, 0x1cc, 0x1c8, 0x1d0), counts):
            o.u32(o.r32(lg + off) + 4, n)
        p.probe_uc_counts(counts[0], counts[1], counts[2], counts[3])
        self.counts = counts
        self.row = r.randrange(0, 6)
        self.state = r.randrange(0, 3)
        names = [f'mech{r.randrange(0, 90)}'.encode() for _ in range(3)]
        stocks = [r.choice([-1, 0, 1, 3, 9, r.randrange(0, 50)]) for _ in range(3)]
        datas = [o.alloc(0x148) for _ in range(3)]
        self.mech_node = o.alloc(0x14)
        for d, name, stock in zip(datas, names, stocks):
            o.write(d, bytes(0x148))
            o.write(d, name + b'\0')
            o.u32(d + 0x130, u(stock))
        o.write(self.mech_node, bytes(0x14))
        for k, d in enumerate(datas):
            o.u32(self.mech_node + 4 * k, d)
        self.mech_data = datas
        self.mech = o.alloc(0x4e0)
        o.write(self.mech, bytes(0x4e0))
        o.u32(self.mech + 0x4bc, self.row), o.u32(self.mech + 0x4c0, self.mech_node), o.u32(self.mech + 0x4c8, self.state)
        p.probe_uc_mech(self.row, self.state, names[0], names[1], names[2], stocks[0], stocks[1], stocks[2])
        vname, vstock = f'veh{r.randrange(0, 90)}'.encode(), r.choice([-1, 0, 1, 5, r.randrange(0, 40)])
        self.vehicle_data = o.alloc(0x38)
        o.write(self.vehicle_data, bytes(0x38))
        o.write(self.vehicle_data, vname + b'\0')
        o.u32(self.vehicle_data + 0x34, u(vstock))
        self.vehicle_node = o.alloc(0xc)
        o.write(self.vehicle_node, bytes(0xc))
        o.u32(self.vehicle_node, self.vehicle_data)
        self.vehicle = o.alloc(0x4e0)
        o.write(self.vehicle, bytes(0x4e0))
        o.u32(self.vehicle + 0x4bc, self.row + 1), o.u32(self.vehicle + 0x4c0, self.vehicle_node)
        p.probe_uc_vehicle(self.row + 1, vname, vstock)
        o.u32(MECH_BLOCK, self.mech), o.u32(VEHICLE_BLOCK, self.vehicle)
        self.log.clear()

    # --- the compare ---
    def orig_values(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        return [r(bl.RESOURCE)] + [r(d + 0x130) for d in self.mech_data] + [r(self.vehicle_data + 0x34)]

    def check(self, what):
        out = (I32 * 16)()
        n = self.probe.probe_uc_dump(out)
        got, want = list(out[:n]), self.orig_values()
        if got != want:
            self.fail(f'{what}: the points and stocks differ: port {got}, original {want}')
        super().check(what)

    # --- the calls ---
    def unit_call(self, which, bought, count, price, points):
        o = self.o
        o.u32(self.purchase_dlg + 0x4f0, u(price))
        o.u32(bl.RESOURCE, u(points))
        if which == 4:
            o.u32(MECH_BLOCK, 0)
        self.stubbing = True
        try:
            if which == 0:
                want = s32(o.call(CHECK_MAX))
            elif which == 1:
                o.call(CHECK_NUM)
                want = 0
            elif which in (2, 4):
                o.call(MECH_CB, stack_args=(bought, u(count)))
                want = 0
            else:
                o.call(VEHICLE_CB, stack_args=(bought, u(count)))
                want = 0
        finally:
            self.stubbing = False
        got = self.probe.probe_uc_call(which, bought, count, price, points)
        if got != want:
            self.fail(f'call {which}: returned {got}, original {want}')
        if which == 4:
            o.u32(MECH_BLOCK, self.mech)
            self.probe.probe_uc_mech(self.row, self.state, *self.names, *self.stocks_now())
        self.seen['checks'] += 1
        self.seen['maxes'] += which == 0 and want != 0
        self.seen['mechs'] += which in (2, 4) and bought != 0
        self.seen['vehicles'] += which == 3 and bought != 0
        self.check(f'call {which} bought {bought} x{count} price {price} points {points}')

    def run(self, r, rnd):
        self.build(r)
        self.names = [self.o.read(d, 12).split(b'\0')[0] for d in self.mech_data]
        self.stocks_now = lambda: [s32(self.o.r32(d + 0x130)) for d in self.mech_data]
        self.check(f'round {rnd}: built')
        for _ in range(r.randrange(10, 30)):
            which = r.choice([0, 1, 2, 2, 3, 3, 4])
            self.unit_call(which, r.choice([0, 1, 1, 1]), r.choice([0, 1, 1, 2, 3, 5, 9]), r.choice([0, 10, 150, 4000]),
                      r.choice([0, 100, 3000, r.randrange(0, 20000)]))
            if r.random() < 0.5:  # the lists grow or shrink between the calls, often to a limit exactly
                if r.random() < 0.6:
                    self.counts = [0, 0, 0, 0]
                    for _ in range(r.choice([38, 39, 40, 41, 49, 50, 51])):
                        self.counts[r.randrange(4)] += 1
                else:
                    self.counts[r.randrange(4)] = r.choice(LIMITS)
                for off, n in zip((0x1c4, 0x1cc, 0x1c8, 0x1d0), self.counts):
                    self.o.u32(self.o.r32(self.logistics + off) + 4, n)
                self.probe.probe_uc_counts(*self.counts)
        for price in (0x7fffffff, -0x80000000, 0x40000001, 0x10000):  # price * count wraps (docs/testing.md, Whole-number overflow)
            for which, count in ((2, 3), (3, 3), (2, 2), (3, 2)):
                self.unit_call(which, 1, count, price, 3000 * (count & 1))
        self.compare_heap(self.lheap, 'logisticsHeap', f'round {rnd}: the end')
        self.seen['heaps'] += 1
        self.seen['rounds'] += 1


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 256)
    t = UC()
    try:
        for rnd in range(rounds):
            t.run(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the purchase unit checks and callbacks, {rounds} rounds ({s["checks"]} calls, {s["maxes"]} full-list warnings, '
                 f'{s["mechs"]} mechs and {s["vehicles"]} vehicles bought, {s["ports"]} port compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
