"""The mech lab's vehicle and component inventory blocks (logistics\\invblock.cpp, docs/logistics.md, L17):
VehicleInventoryBlock and CompInventoryBlock (their init, destroy, draw, drawBackground and handleEvent) and
VehicleSellCallback and CompSellCallback against the original x86 running the real functions, on test_logistics_invblock.py's
world (the screens, their panes, the mechs and the logistics heap), where the vehicles and the player's components keep real blocks.

    python3 -I tests/differential/test_logistics_invblock2.py [rounds] [seed]

Each round makes a purchase and a lab screen, a few mechs (with weights, deployed or not), vehicles in the two vehicle lists (each
with a repair block and a real VehicleInventoryBlock, made by the block's init) and a list of the player's components (a master
table of 256 random components, items with counts, icons and real CompInventoryBlocks), shows the vehicles' or the components' blocks
in the inventory pane, and sends the blocks random events: moves over the blocks, the two mouse buttons going down on one, the
drag (moves) and the buttons coming up over the list pane, the inventory pane, a mech or off all, keys, on the purchase screen and
on the lab; then the two sell callbacks, sold or not, and redraws of every block. After each: the calls the blocks make that belong
to later stories or to the sound, the dialogs (logged on both sides), the drag globals, the drag icon, the grabbed object, the
deployed slots, the vehicles', the mechs' (weights, battle value, carried components) and the items' fields, the blocks' texts,
the ticker, every port's pixels, the screens' pixels and the logistics heap.

Left out: a missing screen, list or port (the original reads address 0; the port passes it, FIX (A),
gui_logistics_l17_guards under the address sanitizer), a description on a vehicle or an item (the parser has its own tests).
"""
import ctypes
import math
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_invblock as bl  # noqa: E402
import test_logistics_invscreen as inv  # noqa: E402
import test_logistics_lab as lab  # noqa: E402
import test_widgets as tw  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ECX  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
VEH_INIT, VEH_VTABLE, VEH_EVENT, VEH_CALLBACK = 0x006d7410, 0x00783650, 0x006d7680, 0x006d45c0
COMP_INIT, COMP_VTABLE, COMP_EVENT, COMP_CALLBACK = 0x006d8920, 0x00780e0c, 0x006d8fb0, 0x006d4550
ADD_VEHICLE, SELECT_VEHICLE, UNDEPLOY, SET_INVENTORY = 0x007079d0, 0x00707710, 0x007162a0, 0x0071c8b0
VDRAG, CDRAG = 0x00808084, 0x00808094  # vehicle: dragging, X, Y, selling; component: dragging, selling, X, Y
GLOBAL_COMP, GLOBAL_VEHICLE = 0x00808058, 0x0080805c
MASTER_LIST, NUM_MASTER, OBJECT_PATH, OBJECT_DESC = 0x007dd054, 0x007dd050, 0x007942ec, 0x00797804
V_KIND, C_KIND = 5, 1
inv.FIELDS[V_KIND] = ((0x4bc, 0), (0x4c0, 1))
SIGS = {
    'probe_l17_setup': ([], None), 'probe_l17_world': ([], None), 'probe_l17_masters': ([I32, S], None),
    'probe_l17_tables': ([I32, P, P, S], None), 'probe_l17_mechfields': ([I32, ctypes.c_float, ctypes.c_float, I32, I32, I32], None),
    'probe_l17_vehicle': ([PI32], I32), 'probe_l17_panes': ([I32] * 4, None), 'probe_l17_counts': ([I32, I32], None), 'probe_l17_cur': ([I32, ctypes.c_float], None), 'probe_l17_item': ([PI32], I32), 'probe_l17_event': ([I32] * 6, None),
    'probe_l17_sell': ([I32] * 5, None), 'probe_l17_dump': ([PI32], I32),
}
ICONS = 4


def tga(path, w, h, made):
    head = bytearray(18)
    head[1], head[2], head[16] = 1, 1, 8
    struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, w, h)
    path.write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + w * h)))


NAN_ARMOR = -0x80000000  # the vehicle's armor tonnage is NaN on both sides


class L17(bl.Blocks):
    hooks = [h for h in inv.HOOKS if h[1] not in (7, 8, 9, 10)]

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(vevents=0, cevents=0, vsells=0, csells=0, fits=0, redraws=0)
        art = Path(self.art_dir.name)
        made = random.Random(249)
        for name in ('redinv', 'blueinv', 'greeninv'):
            tga(art / 'logart' / f'{name}.tga', 0xab, 0x2b, made)
        for k in range(ICONS):
            tga(art / 'logart' / f'lscicc{k:02d}.tga', 0x1c, 0x1c, made)
        r = random.Random(2490)
        lines = ['FITini']
        for i in range(256):
            if r.random() < 0.8:
                lines += ['', f'[Desc{i}]', 'st DescString="%s"' % ''.join(r.choice('abc xyz') for _ in range(r.randrange(0, 40)))]
        (art / 'desc.fit').write_bytes(('\r\n'.join(lines + ['FITend']) + '\r\n').encode())
        os.chdir(art)
        o.write(OBJECT_PATH, b'\0')
        o.write(OBJECT_DESC, b'desc.fit\0')
        self.masters = bytearray()
        self.nan_rng = random.Random(31)  # NaN tonnages, mech weights and vehicle armor: the classes' and fits' NaN senses
        for i in range(256):
            e = bytearray(r.randrange(256) for _ in range(0x84))
            struct.pack_into('<iii', e, 0, i, r.randrange(0, 4000), r.choice([2, 7, 8, 9, 0x10, 0x11, 1, 4, 10, 7, 8, 9]))
            name = ('Comp%d%s' % (i, r.choice(['', ' ER', ' Pulse']))).encode()
            e[0xc:0x2a] = name.ljust(30, b'\0')[:30]
            e[0x28:0x2a] = b'\0\0'
            struct.pack_into('<f', e, 0x3c, r.choice([0.5, 1.0, 1.5, 2.0, 3.0, 5.0, 8.0, 12.0]))
            if self.nan_rng.random() < 0.05:
                struct.pack_into('<f', e, 0x3c, math.nan)
            e[0x4c] = r.choice([0, 1, 2, 3])
            struct.pack_into('<f', e, 0x50, r.choice([0.0, 10.0, 55.0, 120.0]))
            for off in (0x54, 0x58, 0x5c, 0x74):
                struct.pack_into('<f', e, off, r.choice([0.0, 0.5, 1.0, 2.5, 7.0, 40.0, 76.0, 100.0, 150.0, 151.0, 300.0]))
            e[0x65] = r.randrange(0, 256)
            e[0x78] = r.choice([0, 1, 2, 3, 4, 5])
            self.masters += e
        a = o.alloc(len(self.masters))
        o.write(a, bytes(self.masters))
        o.u32(MASTER_LIST, a)
        o.u32(NUM_MASTER, 256)
        id_table = [r.randrange(0, 256) for _ in range(12)]
        values = [r.randrange(0, 40) for _ in range(256)]
        lg = self.logistics
        o.u32(lg + 0x21c, len(id_table))
        ids = o.alloc(4 * len(id_table))
        for k, v in enumerate(id_table):
            o.u32(ids + 4 * k, v)
        o.u32(lg + 0x220, ids)
        for k, v in enumerate(values):
            o.u32(lg + 0x149c + 4 * k, v)
        p.probe_l17_masters(256, bytes(self.masters))
        p.probe_l17_tables(len(id_table), (ctypes.c_uint32 * len(id_table))(*id_table), (I32 * 256)(*values), b'desc.fit')
        p.probe_l17_setup()
        callbacks = {bl.MECH_CALLBACK: 1, bl.PILOT_CALLBACK: 2, VEH_CALLBACK: 3, COMP_CALLBACK: 4}
        o.stub_function(bl.SET_CALLBACK, lambda o_: (self.log.extend([32, callbacks.get(o_.arg(0), 99), 0, 0, -1, -1, -1]), 0)[1], 4)
        vid = lambda a_: self.vehicles.index(a_) if a_ in self.vehicles else (-1 if a_ == 0 else 99)  # noqa: E731
        o.stub_function(ADD_VEHICLE, lambda o_: (self.log.extend([47, vid(o_.arg(0))]), 0)[1], 4)
        o.stub_function(SELECT_VEHICLE, lambda o_: (self.log.extend([48, vid(o_.arg(0))]), 0)[1], 4)
        o.stub_function(UNDEPLOY, lambda o_: (self.log.extend([49, self.ids.get(o.uc.reg_read(UC_X86_REG_ECX), -1)]), 0)[1], 0)
        o.stub_function(SET_INVENTORY, lambda o_: (self.log.extend([50, self.ids.get(o.uc.reg_read(UC_X86_REG_ECX), -1),
                                                                   int(o_.arg(0) != 0)]), 0)[1], 4)
        self.vehicles, self.items = [], []
        self.calls = {}
        shapes = random.Random(24)
        for t in range(8):
            data = lab.shape_table(shapes)
            a = o.alloc(len(data) + 8)
            o.write(a, data)
            o.u32(self.logistics + 0x65c + 4 * t, a)
            p.probe_lab_shapes(1, t, data, len(data))

    # --- the world ---
    def build(self, r):
        super().build(r)
        o, p, lg = self.o, self.probe, self.logistics
        p.probe_l17_world()
        if r.random() < 0.7:
            o.u32(0x0080865c, 0)
            p.probe_ivb_solo(0)
        for off in (GLOBAL_COMP, GLOBAL_VEHICLE) + tuple(range(VDRAG, CDRAG + 16, 4)):
            o.u32(off, 0)
        self.vehicles, self.items, self.vrepair = [], [], {}
        for i, a in enumerate(self.mechs):
            cur = struct.unpack('<f', o.read(a + 0x24, 4))[0]
            weight = max(0.0, cur - r.choice([0.0, 0.5, 3.0, 10.0, 40.0, 100.0]))
            if self.nan_rng.random() < 0.08:
                weight = math.nan
            wt = r.choice([0.0, 2.5, 8.0])
            deployed = r.choice([0, 0, 1])
            chassis = r.randrange(0, 900)
            o.write(a + 0xa8, struct.pack('<f', weight)), o.write(a + 0xb0, struct.pack('<f', wt))
            o.u32(a + 0x78, deployed), o.u32(a + 0x238, chassis)
            name_index = r.choice([1, 2, 3, 5, 0xe, 0x10])
            o.u32(a + 0x1c, name_index)
            p.probe_l17_mechfields(i, weight, wt, deployed, chassis, name_index)
        self.at = (r.choice([0, 8]), r.choice([0, 20]))
        self.list_at = (self.at[0] + inv.INV_W + r.choice([0, 10]), r.choice([0, 20]))
        for k, pane in enumerate(self.panes):
            x, y = self.at if k % 2 == 0 else self.list_at
            o.u32(pane + 0x14, x), o.u32(pane + 0x18, y)
        p.probe_l17_panes(*self.at, *self.list_at)
        tails = {}
        heads = {0: o.r32(lg + 0x1c8), 1: o.r32(lg + 0x1d0)}
        for which in (0, 1):
            for _ in range(r.randrange(1, 5) if which == 0 else r.randrange(0, 3)):
                repair = self.mkblock(inv.GENERIC, 0xd3, 0x70, 0x600, ((0, r.randrange(0, 6)), (2, r.randrange(0, 3))))
                spec = [r.randrange(100, 1000), r.randrange(0, 12), r.randrange(0, 8), r.randrange(0, 200), r.randrange(100, 9000),
                        which, r.choice([0, 0, 0, 1]), r.randrange(0, 60), repair, which] + [r.randrange(0, 40) for _ in range(15)]
                if self.nan_rng.random() < 0.25:
                    spec[3] = NAN_ARMOR
                self.make_vehicle(spec, tails, heads[which])
        tails = {}
        chosen = r.sample([r.randrange(0, 256) for _ in range(20)], r.randrange(2, 7)) + r.sample([15, 37, 38, 42, 43, 242], r.randrange(1, 4))
        chosen = sorted(set(chosen), reverse=True)
        order = list(range(len(chosen)))
        r.shuffle(order)
        position = 0
        for k, mid in enumerate(chosen):
            count = r.choice([0, 1, 1, 2, 3, 5])
            if count > 0:
                at, position = position, position + 1
            else:
                at = -1
            self.make_item([mid, count, r.randrange(0, ICONS), at, order[k]], tails, o.r32(lg + 0x214))
        self.log.clear()
        self.invoke(3, 0)
        self.invoke(6, 0)
        self.log.clear()

    def make_vehicle(self, spec, tails, head):
        o, p = self.o, self.probe
        a = self.heap_alloc(0xd0)
        o.write(a + 0x24, struct.pack('<f', spec[0] / 10.0))
        o.u32(a + 0x18, self.heap_text(bl.TEXT[spec[1]]))
        o.u32(a + 0x1c, spec[2])
        o.write(a + 0x54, struct.pack('<f', math.nan if spec[3] == NAN_ARMOR else spec[3] / 10.0))
        o.u32(a + 0xb8, spec[4]), o.u32(a + 0x74, spec[5]), o.u32(a + 0x7c, spec[6])
        o.write(a + 0xa5, bytes([spec[7]]))
        o.u32(a + 0xc0, self.addr[spec[8]])
        o.write(a + 0xa6, bytes(spec[10:15]) + bytes(spec[15:20]) + bytes(spec[20:25]))
        self.repair_of[a] = spec[8]
        block = self.real_block(V_KIND, 0x4d4, VEH_VTABLE, VEH_INIT, a)
        o.u32(a + 0xc4, block)
        self.vehicles.append(a)
        self.block_of[a] = len(self.addr)
        self.list_node(head, tails, a, 0xcc)
        arr = (I32 * 25)(*spec)
        bid = p.probe_l17_vehicle(arr)
        self.ids[block] = bid
        self.addr.append(block)
        self.kinds.append(V_KIND)
        self.seen['blocks'] += 1
        if bid != len(self.addr) - 1:
            raise SystemExit('FAIL: the blocks are numbered differently')
        return bid

    def make_item(self, spec, tails, head):
        o, p = self.o, self.probe
        a = self.heap_alloc(0x48)
        o.write(a, bytes([spec[0]]))
        o.u32(a + 0x4, struct.unpack_from('<i', self.masters, spec[0] * 0x84)[0])
        o.u32(a + 0x8, u(spec[4])), o.u32(a + 0x2c, spec[1]), o.u32(a + 0x30, spec[2])
        block = self.real_block(C_KIND, 0x508, COMP_VTABLE, COMP_INIT, a)
        o.u32(a + 0x40, block)
        o.u32(block + 0x4c0, u(spec[3])), o.u32(block + 0x504, u(spec[4]))
        self.items.append(a)
        self.list_node(head, tails, a, 0x44)
        arr = (I32 * 5)(*spec)
        bid = p.probe_l17_item(arr)
        self.ids[block] = bid
        self.addr.append(block)
        self.kinds.append(C_KIND)
        self.seen['blocks'] += 1
        if bid != len(self.addr) - 1:
            raise SystemExit('FAIL: the blocks are numbered differently')
        return bid

    # --- the events ---
    def l17_event(self, kind, bid, typ, x, y, key):
        o = self.o
        self.last_event = (kind, bid, typ, x, y, key)
        if os.environ.get('IVB_TRACE'):
            print('EV', self.last_event, flush=True)
        ev = o.alloc(0x28)
        o.write(ev, bytes(0x28))
        o.u32(ev, typ), o.u32(ev + 0x14, u(x)), o.u32(ev + 0x18, u(y))
        o.write(ev + 0xe, bytes([key]))
        o.call(VEH_EVENT if kind == 2 else COMP_EVENT, ecx=self.addr[bid], stack_args=(ev,))
        self.probe.probe_l17_event(bid, kind, typ, x, y, key)
        self.seen['vevents' if kind == 2 else 'cevents'] += 1
        self.seen['events'] += 1

    def l17_sell(self, which, sold, index, price, count):
        o = self.o
        if os.environ.get('IVB_TRACE'):
            print('SELL', which, sold, index, price, count, flush=True)
        o.u32(self.purchase_dlg + 0x4f0, u(price))
        if which == 0:
            o.u32(GLOBAL_VEHICLE, self.vehicles[index])
            o.call(VEH_CALLBACK, stack_args=(sold, 0))
        else:
            o.u32(GLOBAL_COMP, self.items[index])
            o.call(COMP_CALLBACK, stack_args=(sold, count))
        self.probe.probe_l17_sell(which, sold, index, price, count)
        self.seen['vsells' if which == 0 else 'csells'] += 1
        self.seen['sells'] += 1
        alive = self.alive()
        for a in self.vehicles:
            if a not in alive:
                for dead in (self.block_of[a], self.repair_of[a]):
                    if dead not in self.dead:
                        self.dead.add(dead)
                        self.probe.probe_ivb_dead(dead)

    def alive(self):
        alive = super().alive()
        o = self.o
        for off in (0x1c8, 0x1d0):
            node = o.r32(o.r32(self.logistics + off))
            while node:
                alive.add(node)
                node = o.r32(node + 0xcc)
        return alive

    # --- the compare ---
    def c_string(self, ptr):
        if ptr == 0:
            return [-1]
        out = []
        for i in range(16):
            c = self.o.read(ptr + i, 1)[0]
            out.append(c)
            if c == 0:
                break
        return out

    def orig_l17(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        lg = self.logistics
        v = [r(VDRAG), r(VDRAG + 4), r(VDRAG + 8), r(VDRAG + 12), r(CDRAG), r(CDRAG + 4), r(CDRAG + 8), r(CDRAG + 12)]
        g = o.r32(GLOBAL_VEHICLE)
        v.append(self.vehicles.index(g) if g in self.vehicles else (-1 if g == 0 else 99))
        for i in range(12):
            v += [r(lg + 0x2a0 + 8 * i), r(lg + 0x2a4 + 8 * i)]
        alive = self.alive()
        for a in self.vehicles:
            v += [r(a + 0x74), r(a + 0x78)] if a in alive else [-2]
        for off in (0x1c8, 0x1d0):
            v.append(r(o.r32(lg + off) + 4))
        for a in self.mechs:
            if a not in alive:
                v.append(-2)
                continue
            lst = o.r32(a + 0x8c)
            v += [r(a + 0xa8), r(a + 0xb0), r(a + 0x6c), r(a + 0x78), r(lst + 4)]
            item = o.r32(lst)
            while item:
                v += [o.read(item, 1)[0], r(item + 0x2c)]
                stat = o.r32(item + 0x38)
                while stat:
                    v += [o.read(stat, 1)[0], o.read(stat + 1, 1)[0], struct.unpack('<h', o.read(stat + 0x10, 2))[0], o.read(stat + 0xc, 1)[0],
                          struct.unpack('<h', o.read(stat + 0xe, 2))[0]]
                    stat = o.r32(stat + 0x18)
                v.append(-1)
                item = o.r32(item + 0x44)
        lst = o.r32(lg + 0x214)
        v.append(r(lst + 4))
        item = o.r32(lst)
        while item:
            b = o.r32(item + 0x40)
            v += [r(item + 0x2c), r(b + 0x4c0), r(b + 0x504), r(b + 0x4f4), r(b + 0x500)] + list(o.read(b + 0x4c4, 0x30))
            item = o.r32(item + 0x44)
        for a in self.vehicles:
            if a not in alive:
                continue
            b = o.r32(a + 0xc4)
            v += self.c_string(o.r32(b + 0x4cc)) + self.c_string(o.r32(b + 0x4d0))
        return v

    LENGTHS = {20: 2, 21: 3, 31: 7, 32: 7, 33: 7, 34: 7, 35: 7, 36: 7, 38: 2, 39: 7, 40: 2, 41: 2, 42: 3, 43: 3, 44: 2, 45: 2, 46: 2,
               47: 2, 48: 2, 49: 2, 50: 3}

    def tally(self):
        i = 0
        while i < len(self.log):
            code = self.log[i]
            kind = code
            if code == 31:
                kind = {7: 'sellvehicle', 5: 'sellcomp'}.get(self.log[i + 1], 31)
            self.calls[kind] = self.calls.get(kind, 0) + 1
            i += self.LENGTHS.get(code, 1)

    def mark_stale(self):
        for i, pane in enumerate(self.panes):
            at = self.o.r32(pane + 0x4f4)
            if at != 0 and self.port_kind(at) == 99:
                self.stale[i] = True  # the port it showed was freed: the pointer is not compared

    def check(self, what):
        self.mark_stale()
        self.tally()
        out = (I32 * 20000)()
        n = self.probe.probe_l17_dump(out)
        got, want = list(out[:n]), self.orig_l17()
        if got != want:
            k = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
            self.fail(f'{what}: the vehicles\' and components\' state differs at {k} of {len(got)}/{len(want)}: '
                      f'port {got[max(0, k - 6):k + 6]}, original {want[max(0, k - 6):k + 6]}')
        super().check(what)

    def set_current(self, r):
        which = r.choice([0, 1])
        self.o.u32(self.logistics + 0x4b4, self.purchase if which == 0 else self.lab)
        self.probe.probe_ivs_set(0, which)

    def scripted_vehicle(self, r):
        """A vehicle picked up and dropped on the list pane, on the purchase screen (sold, refused) or the lab (a full lab)."""
        o, lg = self.o, self.logistics
        which = r.choice([0, 1])
        boundary = 0
        o.u32(lg + 0x4b4, self.purchase if which == 0 else self.lab)
        self.probe.probe_ivs_set(0, which)
        if which == 1 and r.random() < 0.8:
            mechs, vehicles = o.r32(o.r32(lg + 0x1cc) + 4), o.r32(o.r32(lg + 0x1d0) + 4)
            total = r.choice([15, 16]) if mechs + vehicles <= 15 else mechs + vehicles
            boundary = total
            o.u32(o.r32(lg + 0x1cc) + 4, mechs + max(total - mechs - vehicles, 0))
            self.probe.probe_l17_counts(mechs + max(total - mechs - vehicles, 0), vehicles)
        self.invoke(3, 0)
        self.invoke(11, which, 0, 1)
        pool = [b for b, kind in enumerate(self.kinds) if kind == V_KIND and b not in self.dead and s32(o.r32(self.addr[b] + 0x4c0)) >= 0
                and o.r32(self.addr[b] + 0x4c8) in self.vehicles and o.r32(o.r32(self.addr[b] + 0x4c8) + 0x74) == 0
                and o.r32(self.addr[b] + 0x4c4) != 0]
        if os.environ.get('IVB_TRACE'):
            print('VSCRIPT', which, boundary, len(pool), flush=True)
        if not pool:
            return
        bid = r.choice(pool)
        (ix, iy), (px, py) = self.at, self.list_at
        row = s32(o.r32(self.addr[bid] + 0x4c0)) * 0x2b
        down = r.choice([1, 3])
        if boundary == 15:
            down = 3
        self.l17_event(2, bid, down, ix + 20, iy + row + 8, 0)
        self.l17_event(2, bid, 7, px + 30, py + 30, 0)
        self.l17_event(2, bid, 4 if down == 1 else 6, px + 20 + r.randrange(0, 60), py + 20 + r.randrange(0, 60), 0)

    def scripted_fit(self, r, down):
        """A component picked up (button down 1 or 3) and dropped on the selected mech in the lab: the fit, or the message that it is too heavy."""
        o, lg = self.o, self.logistics
        o.u32(lg + 0x4b4, self.lab)
        self.probe.probe_ivs_set(0, 1)
        self.select(r)
        sel = o.r32(self.lab + 0x4cc)
        want = None
        held = [a for a in self.items if s32(o.r32(a + 0x2c)) > 0]
        if sel and held and r.random() < 0.7:
            item = held[r.randrange(len(held))]
            want = self.ids.get(o.r32(item + 0x40))
            tons = struct.unpack('<f', o.read(o.r32(item + 0x40) + 0x500, 4))[0]
            cur = float(r.choice([20, 25, 30, 40, 55, 70, 100]))
            i = self.mechs.index(sel)
            weight = cur - tons + r.choice([0.0, 0.0, 0.0, 0.5, -0.5])
            wt, deployed, chassis = struct.unpack('<f', o.read(sel + 0xb0, 4))[0], s32(o.r32(sel + 0x78)), s32(o.r32(sel + 0x238))
            o.write(sel + 0x24, struct.pack('<f', cur))
            o.write(sel + 0xa8, struct.pack('<f', weight))
            self.probe.probe_l17_cur(i, cur)
            self.probe.probe_l17_mechfields(i, weight, wt, deployed, chassis, s32(o.r32(sel + 0x1c)))
        self.invoke(6, 0)
        self.invoke(10, 1, 0, 1)
        node, k = o.r32(o.r32(lg + 0x1cc)), 0
        while node and node != sel:
            node, k = o.r32(node + 0x254), k + 1
        pool = [b for b, kind in enumerate(self.kinds) if kind == C_KIND and b not in self.dead and o.r32(self.addr[b] + 0x4f4) == 0
                and s32(o.r32(self.addr[b] + 0x4c0)) >= 0]
        if os.environ.get('IVB_TRACE'):
            print('FIT', bool(node and sel), len(pool), flush=True)
        if not (node and sel and pool):
            return
        bid = want if want in pool else r.choice(pool)
        (ix, iy), (px, py) = self.at, self.list_at
        row = s32(o.r32(self.addr[bid] + 0x4c0)) * 0x2b
        self.l17_event(3, bid, down, ix + 20, iy + row + 8, 0)
        self.l17_event(3, bid, r.choice([7, 7, 4, 6]), px + 20, py + 0x70 * k + 8, 0)
        self.l17_event(3, bid, 4 if down == 1 else 6, px + 20, py + 0x70 * k + 8, 0)

    # --- a round ---
    def run(self, r, rnd):
        self.build(r)
        self.check(f'round {rnd}: built')
        mode = r.choice([0, 1])
        if mode == 0:
            self.invoke(11, 0, 0, 1)
        else:
            self.invoke(10, 0, 0, 1)
        self.check(f'round {rnd}: shown')
        if mode == 1:
            for down in (1, 3):
                self.scripted_fit(r, down)
                self.check(f'round {rnd}: scripted fit {down}')
        else:
            for _ in range(2):
                self.scripted_vehicle(r)
                self.check(f'round {rnd}: scripted vehicle')
        self.set_current(r)
        if r.random() < 0.8:
            self.select(r)
        self.check(f'round {rnd}: set')
        for step in range(r.randrange(20, 60)):
            what = f'round {rnd} step {step}'
            roll = r.random()
            if roll < 0.06:
                self.select(r)
            elif roll < 0.12:
                self.set_current(r)
            elif roll < 0.18:
                self.invoke(3, 0)
                self.seen['redraws'] += 1
            elif roll < 0.24:
                self.invoke(6, 0)
                self.seen['redraws'] += 1
            elif roll < 0.3 and self.vehicles:
                live = self.alive()
                pool = [i for i, a in enumerate(self.vehicles) if a in live]
                if pool:
                    self.l17_sell(0, r.choice([0, 1]), r.choice(pool), r.randrange(0, 5000), 0)
            elif roll < 0.36 and self.items:
                pool = [i for i, a in enumerate(self.items) if s32(self.o.r32(a + 0x2c)) > 0]
                if pool:
                    k = r.choice(pool)
                    self.l17_sell(1, r.choice([0, 1]), k, r.randrange(0, 900), r.randrange(1, s32(self.o.r32(self.items[k] + 0x2c)) + 1))
            else:
                self.random_l17_event(r, mode)
            self.check(what)
        self.seen['rounds'] += 1

    def random_l17_event(self, kind_mode, mode):
        o = self.o
        r32 = o.r32
        r = kind_mode
        kind = 2 if mode == 0 else 3
        if r.random() < 0.15:
            kind = 5 - kind
        for k, (d, s) in ((2, (VDRAG, VDRAG + 12)), (3, (CDRAG, CDRAG + 4))):
            if r32(d) != 0 or r32(s) != 0:
                kind = k  # the mouse is held by the block that began the drag
        d, s = (VDRAG, VDRAG + 12) if kind == 2 else (CDRAG, CDRAG + 4)
        dragging, selling = r32(d) != 0, r32(s) != 0
        pool = [i for i, k in enumerate(self.kinds) if k == (V_KIND if kind == 2 else C_KIND) and i not in self.dead]
        if not pool:
            return
        bid = r.choice(pool)
        if dragging or selling:
            typ = r.choice([7, 7, 7, 4, 4, 6, 6, 1, 3, 8, 9])
        else:
            typ = r.choice([7, 7, 7, 1, 1, 3, 3, 4, 6, 8, 9])
        a = self.addr[bid]
        if typ in (8, 9) and r32(a + 0x474) != 0 and not (dragging or selling):
            typ = 7  # a key goes on to the pane, whose own routine is tested apart
        row = s32(r32(a + 0x4c0)) * 0x2b
        (ix, iy), (px, py) = self.at, self.list_at
        spots = [(ix + r.randrange(0, 0xad), iy + row + r.randrange(0, 0x2b)), (ix + r.randrange(-4, inv.INV_W + 4), iy + r.randrange(-4, inv.INV_H + 4)),
                 (px + r.randrange(-4, inv.PANE_W + 4), py + r.randrange(-4, inv.PANE_H + 4)), (r.randrange(-4, 0x280), r.randrange(-4, 0x1e0))]
        sel = r32(self.lab + 0x4cc)
        node, k = r32(r32(self.logistics + 0x1cc)), 0
        while node and node != sel:
            node, k = r32(node + 0x254), k + 1
        if node and sel:
            spots.append((px + r.randrange(0, inv.PANE_W - 0xd), py + 0x70 * k + r.randrange(0, 0x70)))
        x, y = r.choice(spots[:2] if not (dragging or selling) else spots[1:])
        if dragging or selling:
            x, y = r.choice([spots[2], spots[1], spots[3], spots[0]] + spots[4:] * 4)
        self.l17_event(kind, bid, typ, x, y, r.choice([0, 0, 0, 1]))
        if typ == 1 or typ == 3:
            self.seen['drags'] += 1
        elif typ in (4, 6):
            self.seen['drops'] += 1


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 249)
    t = L17()
    try:
        for rnd in range(rounds):
            t.run(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the mech lab\'s vehicle and component inventory blocks, {rounds} rounds ({s["vevents"]} vehicle events, '
                 f'{s["cevents"]} component events, {s["drags"]} drags, {s["drops"]} drops, {s["vsells"]} vehicle and {s["csells"]} '
                 f'component sell callbacks, {s["redraws"]} redraws, {s["blocks"]} blocks, {s["ports"]} port compares, '
                 f'{s["screens"]} screen compares, {s["heaps"]} heap compares), against the original; calls {sorted(t.calls.items(), key=str)}')


if __name__ == '__main__':
    main()
