"""The inventory list (logistics.cpp, docs/logistics.md, L8: InventoryList) against the original x86, on
test_logistics_panes.py's logistics heap.

    .venv/bin/python tests/differential/test_logistics_inventory.py [rounds] [seed]

Each of `rounds` (default 30) rounds writes a table of components (forms, weapon types, long ranges (some NaN), names, the master
IDs' index table and values) on both sides, makes a few lists on the logistics heap and calls createStat, addItem
(with the blocks or without), removeItem (a copy, the first, one that isn't there, a component that isn't), the
queries (getItemInfo, getItemStatIndex, getItemStatID, getIndexFromMasterID, getMasterIDFromIndex, getMasterID,
getFacing, getAmount, getItemName, getItemCount), hitItem, setStatLoc, addCountToItem, loadDescription, getBinaryData
(its size, and its buffer on a list of one component), sortRange and sortName, then destroy and delete. After each call:
its result, the list's state (every component and copy, the descriptions, the blocks' indexes) and every 4 calls the
logistics heap.

What the port stands in for (docs/fixes.md): the blocks addItem makes (CompPurchaseBlock::init, CompInventoryBlock::init)
are not run on either side: their vtables hold lObject's.
"""
import ctypes
import math
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_logistics_panes as tp  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
GLOBAL_LOG = 0x00808634
NAN_RNG = random.Random(9)
MASTER_LIST, NUM_MASTER = 0x007dd054, 0x007dd050
OBJECT_PATH, OBJECT_DESC = 0x007942ec, 0x00797804
LIST_NEW, LIST_CTOR = 0x006e7c00, 0x006e7980
CREATE_STAT, GET_ITEM_INFO, ADD_COUNT, DESTROY = 0x006e7af0, 0x006e7b80, 0x006e7bb0, 0x006e7c40
ADD_ITEM, REMOVE_ITEM, STAT_INDEX, STAT_ID = 0x006e7ce0, 0x006e80a0, 0x006e81d0, 0x006e8210
INDEX_FROM, ID_FROM_INDEX, MASTER_ID, FACING = 0x006e8260, 0x006e8290, 0x006e82c0, 0x006e8320
AMOUNT, ITEM_NAME, ITEM_COUNT, HIT, SET_LOC = 0x006e8380, 0x006e83f0, 0x006e8420, 0x006e8450, 0x006e84c0
BINARY, SORT_RANGE, SORT_NAME, LOAD_DESC = 0x006e8530, 0x006e85e0, 0x006e8a70, 0x006e7990
PURCHASE_INIT, INVENTORY_INIT = 0x00724bd0, 0x006d8920
PURCHASE_VTABLE, INVENTORY_VTABLE, LOBJECT_VTABLE = 0x0078230c, 0x00780e0c, 0x00780f40
SIGNATURES = {
    'probe_inv_setup': ([I32, ctypes.POINTER(I32), ctypes.POINTER(ctypes.c_float), S, I32, ctypes.POINTER(ctypes.c_uint32),
                         ctypes.POINTER(I32), S, S], None),
    'probe_inv_new': ([], I32), 'probe_inv_dump': ([I32, ctypes.POINTER(I32), I32], I32),
    'probe_inv_op': ([I32] * 10 + [], I32),
}
SIGNATURES['probe_inv_op'] = ([I32] * 9 + [ctypes.POINTER(I32)], I32)
NAME_LETTERS = 'ABCabcd '


class Inventory(tp.Panes):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        # The Logistics block: the logistics heap's pointer at +0x23c, the rest ours.
        logistics = o.alloc(0x1908)
        o.u32(logistics + 0x23c, self.lheap[0])
        o.u32(GLOBAL_LOG, logistics)
        self.logistics = logistics
        # The blocks addItem makes are lObjects on both sides, their init stood in for.
        for vtable in (PURCHASE_VTABLE, INVENTORY_VTABLE):
            o.write(vtable, o.read(LOBJECT_VTABLE, 0x134))
        for init in (PURCHASE_INIT, INVENTORY_INIT):
            o.stub_function(init, lambda o_: 0, 4)
        self.dir = Path(self.art_dir.name)
        os.chdir(self.dir)
        self.lists = []      # the original's lists
        self.stats = []      # the original's statistics
        self.seen.update(adds=0, removes=0, queries=0, sorts=0, descriptions=0, dumps=0)

    # --- the tables ---
    def names_of(self, i):
        return self.name_bytes[i * 30:(i + 1) * 30]

    def make_tables(self, r, extra=False):
        o, p = self.o, self.probe
        n = r.randrange(6, 22)
        self.n = n
        masters, ranges, names = [], [], bytearray()
        for i in range(n):
            masters += [i + 100, r.choice([2, 7, 8, 9, 2, 7, 8, 9, 10, 1, 4]), r.choice([2, 7, 8, 9, 2, 7, 8, 9, 0, 3]), 0]
            ranges.append(r.choice([1.0, 2.5, 3.0, 10.0, 120.0, 0.5]))
            name = ''.join(r.choice(NAME_LETTERS) for _ in range(r.randrange(1, 31)))
            same = [j for j in range(i) if masters[j * 4 + 1] == masters[i * 4 + 1]]
            if extra and same and r.random() < 0.8:  # the same name as an earlier component's of its kind, or its start (sortName's compare)
                before = names[r.choice(same) * 30:][:30].rstrip(b'\0').decode()
                name = before if r.random() < 0.5 else before[:r.randrange(1, len(before) + 1)] + name[:3]
            names += name.encode().ljust(30, b'\0')[:30]
        for i in range(n):
            if NAN_RNG.random() < 0.1:
                ranges[i] = math.nan
        self.masters, self.ranges = masters, ranges
        self.name_bytes = bytes(names)
        id_count = r.randrange(0, 12)
        id_table = [r.randrange(0, n + 3) for _ in range(id_count)]
        values = [r.randrange(0, 40) for _ in range(0x100)]
        table = o.alloc(0x84 * max(n, 0x100) + 16)  # (zeros to id 255: the bridge's ids reach past n)
        o.write(table, bytes(0x84 * max(n, 0x100) + 16))
        for i in range(n):
            e = table + 0x84 * i
            o.u32(e, masters[i * 4])
            o.u32(e + 8, masters[i * 4 + 1])
            o.write(e + 0xc, names[i * 30:(i + 1) * 30])
            o.write(e + 0x7a, struct.pack('<h', masters[i * 4 + 2]))
            o.write(e + 0x74, struct.pack('<f', ranges[i]))
        o.u32(MASTER_LIST, table)
        o.u32(NUM_MASTER, n)
        lg = self.logistics
        o.u32(lg + 0x21c, id_count)
        ids = o.alloc(4 * max(id_count, 1))
        for k, v in enumerate(id_table):
            o.u32(ids + 4 * k, v)
        o.u32(lg + 0x220, ids)
        for k, v in enumerate(values):
            o.u32(lg + 0x149c + 4 * k, v)
        # The descriptions: a block for most of the components.
        lines = ['FITini']
        for i in range(n):
            if r.random() < 0.8:
                lines += ['', f'[Desc{i}]', 'st DescString="%s"' % ''.join(r.choice('abc xyz') for _ in range(r.randrange(0, 40) if not extra or r.random() < 0.95 else r.randrange(1020, 1100)))]  # longer than 0x3ff: FIT_TOO_LONG
        (self.dir / 'desc.fit').write_bytes(('\r\n'.join(lines + ['FITend']) + '\r\n').encode())
        o.write(OBJECT_PATH, b'\0')
        o.write(OBJECT_DESC, b'desc.fit\0')
        c_ints = (I32 * len(masters))(*masters)
        c_floats = (ctypes.c_float * n)(*ranges)
        c_ids = (ctypes.c_uint32 * max(id_count, 1))(*id_table)
        c_values = (I32 * 0x100)(*values)
        p.probe_inv_setup(n, c_ints, c_floats, bytes(names), id_count, c_ids, c_values, b'', b'desc.fit')
        self.ids_in_use = [m for m in masters[0::4]]

    # --- the original's state ---
    def text_at(self, addr, limit):
        out = []
        for k in range(limit):
            b = self.o.read(addr + k, 1)[0]
            if b == 0:
                break
            out.append(b)
        return out

    def orig_dump(self, lst):
        o, r32 = self.o, self.o.r32
        v = [s32(r32(lst + 4)), o.read(lst + 8, 1)[0]]
        item = r32(lst)
        while item:
            v += [o.read(item, 1)[0], s32(r32(item + 0x2c)), s32(r32(item + 4)), s32(r32(item + 8)), s32(r32(item + 0x30))]
            v += self.text_at(item + 0xc, 0x1d) + [-1]
            desc = r32(item + 0x34)
            v.append(int(desc != 0))
            if desc:
                v += self.text_at(desc, 0x400) + [-1]
            purchase, inventory = r32(item + 0x3c), r32(item + 0x40)
            v.append(s32(r32(purchase + 0x4c0)) if purchase else -7)
            v.append(s32(r32(inventory + 0x504)) if inventory else -7)
            stats, stat = [], r32(item + 0x38)
            while stat:
                stats.append([o.read(stat, 1)[0], o.read(stat + 1, 1)[0], s32(r32(stat + 4)), o.read(stat + 0xc, 1)[0],
                              struct.unpack('<h', o.read(stat + 0xe, 2))[0], struct.unpack('<h', o.read(stat + 0x10, 2))[0],
                              o.read(stat + 0x12, 1)[0], s32(r32(stat + 0x14))])
                stat = r32(stat + 0x18)
            v.append(len(stats))
            for s in stats:
                v += s
            item = r32(item + 0x44)
        return v

    def port_dump(self, h):
        out = (I32 * 20000)()
        n = self.probe.probe_inv_dump(h, out, 20000)
        if n < 0:
            self.fail(f'the port\'s dump is {-n} numbers')
        return list(out[:n])

    def check(self, h, what, heap=False):
        want, got = self.orig_dump(self.lists[h]), self.port_dump(h)
        if want != got:
            k = next((i for i in range(min(len(want), len(got))) if want[i] != got[i]), min(len(want), len(got)))
            self.fail(f'{what}: the list differs at number {k}: original {want[max(0, k - 6):k + 6]}, port {got[max(0, k - 6):k + 6]}')
        self.seen['dumps'] += 1
        if heap:
            self.compare_heap(self.lheap, 'logisticsHeap', what)
            self.seen['heaps'] += 1

    # --- the calls ---
    def orig_call(self, h, op, a, b, c, d, e, f, g, text):
        o = self.o
        lst = self.lists[h]
        if op == 0:
            self.stats.append(o.call(CREATE_STAT, ecx=lst, stack_args=(u(a), u(b), u(c), u(d), u(e), u(f), u(g))))
            return len(self.stats) - 1
        if op == 1:
            return s32(o.call(ADD_ITEM, ecx=lst, stack_args=(u(a), self.stats[b], u(c))))
        if op == 2:
            return s32(o.call(REMOVE_ITEM, ecx=lst, stack_args=(u(a), u(b))))
        if op == 3:
            item = o.call(STAT_INDEX, ecx=lst, stack_args=(u(a),))
            return o.read(item, 1)[0] if item else -1
        if op == 4:
            return s32(o.call(STAT_ID, ecx=lst, stack_args=(u(a), u(b))))
        if op == 5:
            return s32(o.call(INDEX_FROM, ecx=lst, stack_args=(u(a),)))
        if op == 6:
            return s32(o.call(ID_FROM_INDEX, ecx=lst, stack_args=(u(a),)))
        if op == 7:
            return o.call(MASTER_ID, ecx=lst, stack_args=(u(a),)) & 0xff
        if op == 8:
            return o.call(FACING, ecx=lst, stack_args=(u(a),)) & 0xff
        if op == 9:
            return s32(o.call(AMOUNT, ecx=lst, stack_args=(u(a),)))
        if op == 10:
            p = o.call(ITEM_NAME, ecx=lst, stack_args=(u(a),))
            return self.text_at(p, 0x1d) if p else -1
        if op == 11:
            return s32(o.call(ITEM_COUNT, ecx=lst, stack_args=(u(a),)))
        if op == 12:
            return s32(o.call(HIT, ecx=lst, stack_args=(u(a), u(b))))
        if op == 13:
            return s32(o.call(SET_LOC, ecx=lst, stack_args=(u(a), u(b))))
        if op == 14:
            o.call(ADD_COUNT, ecx=lst, stack_args=(u(a), u(b)))
            return 0
        if op == 15:
            return s32(o.call(BINARY, ecx=lst, stack_args=(0,)))
        if op == 16:
            buf = o.alloc(a + 16)
            o.write(buf, bytes(a + 16))
            r = s32(o.call(BINARY, ecx=lst, stack_args=(buf,)))
            return (r, list(o.read(buf, a)))
        if op in (17, 18):
            p = o.call(SORT_RANGE if op == 17 else SORT_NAME, ecx=lst)
            return [s32(o.r32(p + 4 * k)) for k in range(a)]
        if op == 19:
            item = o.call(GET_ITEM_INFO, ecx=lst, stack_args=(u(a),)) if b else 0
            o.call(LOAD_DESC, ecx=lst, stack_args=(u(a), item))
            return 0
        if op == 20:
            item = o.call(GET_ITEM_INFO, ecx=lst, stack_args=(u(a),))
            return o.read(item, 1)[0] if item else -1
        if op == 30:
            o.call(DESTROY, ecx=lst)
            return 0
        if op == 31:
            o.call(0x006e7c20, stack_args=(lst,))
            return 0
        raise SystemExit(f'op {op}')

    def run_op(self, h, op, a=0, b=0, c=0, d=0, e=0, f=0, g=0, what=''):
        want = self.orig_call(h, op, a, b, c, d, e, f, g, None)
        out = (I32 * 0x400)()
        got = self.probe.probe_inv_op(h, op, a, b, c, d, e, f, g, out)
        if op == 10:
            got = list(out[:got]) if got >= 0 else -1
        elif op == 16:
            got = (got, list(ctypes.string_at(ctypes.addressof(out), a)))
        elif op in (17, 18):
            got = list(out[:a])
        if want != got:
            self.fail(f'{what}: the original gave {want}, the port {got}')
        return want

    def new_list(self):
        o = self.o
        lst = o.call(LIST_NEW, stack_args=(0xc,))
        o.call(LIST_CTOR, ecx=lst)
        self.lists.append(lst)
        h = self.probe.probe_inv_new()
        if h != len(self.lists) - 1:
            self.fail(f'the port\'s list is number {h}')
        return h


def parse(dump):
    """A list's dump as (the master index, the count, the number of copies) of each component."""
    count = dump[0]
    items, at = [], 2
    while at < len(dump) and len(items) < count:
        mid, amount = dump[at], dump[at + 1]
        at += 5
        while dump[at] != -1:
            at += 1
        at += 1
        has = dump[at]
        at += 1
        if has:
            while dump[at] != -1:
                at += 1
            at += 1
        at += 2
        stats = dump[at]
        at += 1 + 8 * stats
        items.append((mid, amount, stats))
    return items


def totals(t, items, by_form):
    """What sortRange and sortName hand back: the components of the first count - 1 whose type (or form) is 2, 7, 8 or 9."""
    total = 0
    if len(items) != 1:
        for mid, _, _ in items[:-1]:
            kind = t.masters[mid * 4 + 1] if by_form else t.masters[mid * 4 + 2]
            if kind in (2, 7, 8, 9):
                total += 1
    return total


def empty_chain(t, r):
    # an item whose count is above its statistics (addCountToItem, then removeItem takes the last statistic): the original's
    # addItem reads +0x14 of the null first statistic at 0x006e7d91 and faults, so the port's guard is checked alone
    mid = next(m for m in range(t.n) if t.masters[m * 4 + 1] != 10)
    h = t.new_list()
    stat = t.run_op(h, 0, 1, 0, 0, 0, 0, 1, 0, what='empty chain: createStat')
    t.run_op(h, 1, mid, stat, -1, what='empty chain: addItem')
    t.run_op(h, 14, 1, mid, what='empty chain: addCountToItem')
    t.run_op(h, 2, mid, -1, what='empty chain: removeItem')
    t.check(h, 'empty chain: the item with no statistics')
    t.run_op(h, 0, 2, 0, 0, 0, 0, 1, 0, what='empty chain: createStat again')
    out = (I32 * 0x400)()
    got = t.probe.probe_inv_op(h, 1, mid, 1, -1, 0, 0, 0, 0, out)
    items = parse(t.port_dump(h))
    if got < 0 or items != [(mid, 2, 1)]:
        t.fail(f'empty chain: the port\'s addItem gave {got}, the list {items}')


def run_round(t, r, rnd, calls):
    t.make_tables(r, True)
    if rnd == 0:
        empty_chain(t, r)
    handles = [t.new_list() for _ in range(r.randrange(1, 4))]
    n = 0
    for step in range(r.randrange(50, 110)):
        h = r.choice(handles)
        what = f'round {rnd} call {step}'
        x = r.random()
        items = parse(t.port_dump(h))
        count = len(items)
        sane = all(amount <= stats for _, amount, stats in items)  # the walks over the copies run `amount` steps
        if x < 0.35:
            mid = r.randrange(0, t.n)
            ammo = t.masters[mid * 4 + 1] == 10
            stat = t.run_op(h, 0, r.randrange(0, 6), r.randrange(0, 2), r.randrange(-50, 50), r.randrange(0, 4),
                          r.randrange(-30, 30), r.randrange(1, 6) if ammo else 1, r.randrange(0, 12), what=f'{what}: createStat')
            t.run_op(h, 1, mid, stat, r.choice([-1, -1, -1, -1, 0]), what=f'{what}: addItem {mid}')
            t.seen['adds'] += 1
        elif x < 0.5:
            mid = r.choice([r.randrange(0, t.n), r.randrange(0, t.n), t.n + 1])
            t.run_op(h, 2, mid, r.choice([-1, -1, 0, 1, 2, 3, 40, -5]), what=f'{what}: removeItem {mid}')
            t.seen['removes'] += 1
        elif x < 0.7:
            q = r.choice([3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 20])
            if count == 0 and r.random() < 0.4:
                q = 5  # getIndexFromMasterID on an empty list (0x006e826d)
            if not sane and q in (3, 4, 7, 8, 9, 12, 13):
                continue
            if count == 0 and q in (7, 8, 9, 12, 13):
                # 0x006e82c0 to 0x006e84c0 read the first component with no test: the original faults on an empty list,
                # so the port's guard (FIX (A), docs/fixes.md) is checked alone
                out = (I32 * 0x400)()
                got = t.probe.probe_inv_op(h, q, 3, 1, 0, 0, 0, 0, 0, out)
                if got != {7: 0xff, 8: 0xff, 9: 0xff, 12: -1, 13: -1}[q]:
                    t.fail(f'{what}: query {q} on an empty list gave {got}')
                t.seen['queries'] += 1
                continue
            mid = r.randrange(0, t.n + 2)
            a, b = mid, r.randrange(0, 4)
            if q == 3:
                a = r.randrange(0, 12)
            if q in (6, 20):
                a = r.randrange(-1, count + 2)
                if a < 0 and q == 6:
                    a = r.randrange(0, count + 2)
            if q in (7, 8, 9, 12, 13):
                a = r.randrange(0, 14)
            if q == 10:
                a = r.randrange(0, count + 1)
            if q == 12 or q == 13:
                b = r.randrange(0, 5)
            if q == 14:
                a, b = r.randrange(-40, 40), mid
            t.run_op(h, q, a, b, what=f'{what}: query {q}')
            t.seen['queries'] += 1
        elif x < 0.78 and count <= 1 and sane:
            size = t.run_op(h, 15, what=f'{what}: getBinaryData size')
            t.run_op(h, 16, size + 8, what=f'{what}: getBinaryData buffer')
        elif x < 0.81 and count > 0 and sane:
            # components of count zero (addCountToItem clamps at zero): one that isn't the last, or every one but the last
            # (the original's buffer copy of a component with copies overwrites the buffer pointer, so only the last may
            # have any; with a last one zeroed and restored a later addItem faulted in the original, not pinned down)
            zeroed = items[:-1] if count > 1 and r.random() < 0.5 else [items[r.randrange(0, max(count - 1, 1))]]
            for mid, _, _ in zeroed:
                t.run_op(h, 14, -1000, mid, what=f'{what}: addCountToItem to zero')
            t.check(h, what)
            for q in (7, 8, 9, 12, 13):
                t.run_op(h, q, r.randrange(0, 14), r.randrange(0, 5), what=f'{what}: query {q} after a count of zero')
            size = t.run_op(h, 15, what=f'{what}: getBinaryData size after a count of zero')
            if len(zeroed) == count - 1 or (count == 1 and len(zeroed) == 1):
                t.run_op(h, 16, 4 + sum(5 + amount * 0x1c for _, amount, _ in items) + 8, what=f'{what}: getBinaryData buffer after a count of zero')
            for mid, amount, _ in zeroed:
                t.run_op(h, 14, amount, mid, what=f'{what}: addCountToItem back')
        elif x < 0.84:
            t.run_op(h, 15, what=f'{what}: getBinaryData size')
        elif x < 0.92:
            by_form = r.random() < 0.5
            pairs = [(i, j) for i in range(1, t.n) for j in range(i) if j and t.masters[i * 4 + 1] == t.masters[j * 4 + 1] in (2, 7, 8, 9)
                     and t.names_of(i) == t.names_of(j)]
            if pairs and r.random() < 0.5:  # two components of one kind with the same name, and the lowest id last (sortName's compare)
                for mid in [*r.choice(pairs), 0]:
                    stat = t.run_op(h, 0, r.randrange(0, 6), 0, 0, 0, 0, 1, 0, what=f'{what}: createStat')
                    t.run_op(h, 1, mid, stat, -1, what=f'{what}: addItem {mid}')
                items = parse(t.port_dump(h))
            total = totals(t, items, by_form)
            if total > 0 or r.random() < 0.5:
                t.run_op(h, 18 if by_form else 17, total, what=f'{what}: sort')
                t.seen['sorts'] += 1
        elif x < 0.97 and count > 0:
            t.run_op(h, 19, r.randrange(0, count), r.choice([0, 1]), what=f'{what}: loadDescription')
            t.seen['descriptions'] += 1
        else:
            continue
        t.check(h, what, heap=(n % 4 == 0))
        n += 1
    for h in handles:
        t.run_op(h, 30, what=f'round {rnd}: destroy')
        t.check(h, f'round {rnd}: destroyed')
        t.run_op(h, 31, what=f'round {rnd}: delete')
    t.compare_heap(t.lheap, 'logisticsHeap', f'round {rnd}: the end')
    return calls + n


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 234)
    t = Inventory()
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the inventory list, {calls} calls in {rounds} rounds ({s["adds"]} components added, {s["removes"]} removed, '
                 f'{s["queries"]} queries, {s["sorts"]} sorts, {s["descriptions"]} descriptions, {s["dumps"]} state compares, '
                 f'{s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
