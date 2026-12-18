"""The logistics lists and drawing (logistics.cpp, docs/logistics.md, L8: Logistics' setPilot, reorderMechs,
reorderVehicles, reorderWarriors, shiftPilots, requiredAssigned, the reorder-index routines, darken, drawPilotSkillBar,
drawMechBodyLoc, drawVehicleBodyLoc) against the original x86, on test_logistics_panes.py's logistics heap.

    .venv/bin/python tests/differential/test_logistics_lab.py [rounds] [seed]

Each round makes random mech, vehicle and warrior lists (the two lists of each) on both sides, then calls the list
functions and compares the lists, the nodes' changing fields and the calls the functions make to L6's, L7's and
L19's routines (stood in for on both sides: the pilot's stats and health, clearing a pilot, the pilot's modifier).
It then draws on random panes (the bar, the body locations through random shape tables, the darkened strip) and
compares the pixels and the logistics heap. A list call the port can't survive (the original's reorder loops
corrupt a list when two moved nodes sit side by side: docs/discoveries.md) is left out, found by running it in a
child process first.
"""
import ctypes
import json
import os
import random
import signal
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_panes as tp  # noqa: E402
from heaps import s32  # noqa: E402
from original import child, finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ECX  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
GLOBAL_LOG = 0x00808634
SET_PILOT, REORDER_MECHS, REORDER_VEHICLES, REORDER_WARRIORS = 0x006fae20, 0x006faf10, 0x006fb080, 0x006fb1f0
SHIFT_PILOTS, REQUIRED_ASSIGNED, DARKEN = 0x006fb3e0, 0x006fb420, 0x006fd090
REINDEX_INVENTORY = 0x006fd200
COMPARE_MECH_IDS, COMPARE_VEHICLE_IDS = 0x006e7920, 0x006e7950
ADD_REORDER, REMOVE_REORDER = 0x006fd8d0, 0x006fd900
SKILL_BAR_PILOT, SKILL_BAR_VALUE, MECH_BODY, VEHICLE_BODY = 0x0071b6d0, 0x0071b700, 0x006d49e0, 0x006d8780
PILOT_STATS, PILOT_HEALTH, CLEAR_PILOT, PILOT_MODIFIER = 0x0071b3e0, 0x0071b940, 0x0071b300, 0x006eaee0
MIN_SKILL, MAX_SKILL = 0x00808750, 0x0080877c
LPORT_NEW, LPORT_INIT = tp.LPORT_NEW, tp.LPORT_INIT
SIGNATURES = {
    'probe_lab_world': ([ctypes.POINTER(I32), S, I32], None),
    'probe_lab_dump': ([ctypes.POINTER(I32), I32], I32),
    'probe_lab_op': ([I32] * 4, I32),
    'probe_die_quietly': ([], None),
    'probe_lab_port': ([I32, I32, P], I32),
    'probe_lab_port_read': ([I32, P, I32], I32),
    'probe_lab_shapes': ([I32, I32, P, I32], None),
    'probe_lab_skill_range': ([ctypes.c_float, ctypes.c_float], None),
    'probe_lab_draw': ([I32] * 9 + [P], I32),
}
SIGNATURES['probe_lab_draw'] = ([I32] * 9 + [P], I32)


def put32(v, at, x):
    v[at:at + 4] = struct.pack('<I', x & 0xffffffff)


def shape_table(r, shapes=16):
    """A VFX shape table of `shapes` pictures, 25 by 30, in the recolored palette entries and others."""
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
                    shape += bytes([1, r.randrange(0, 4)])
                    at += 0  # a skip does not count toward the width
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


class Lab(tp.Panes):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        logistics = o.alloc(0x1908)
        o.write(logistics, bytes(0x1908))
        o.u32(logistics + 0x23c, self.lheap[0])
        o.u32(GLOBAL_LOG, logistics)
        self.logistics = logistics
        self.log = []
        for addr, kind, pop in ((PILOT_STATS, 1, 4), (PILOT_HEALTH, 2, 4), (CLEAR_PILOT, 3, 0)):
            o.stub_function(addr, (lambda k: lambda o_: self.log.extend([k, self.repair_number(o_.uc.reg_read(UC_X86_REG_ECX))]))(kind), pop)
        self.seen.update(listcalls=0, skipped=0, draws=0, pixels=0, ports=0)
        self.shape_rounds = 0

    # --- the world ---
    def make_world(self, r):
        nm, nv, nw = r.randrange(0, 7), r.randrange(0, 7), r.randrange(0, 7)
        crowded = r.random() < 0.35  # more of every list, most of the mechs and vehicles required, two names: the reorder's ties, requiredAssigned's walks
        if crowded:
            nm, nv, nw = r.randrange(2, 9), r.randrange(2, 9), r.randrange(6, 15)
        need = 0.6 if crowded else 0.2
        mechs = [dict(id=r.randrange(0, 100), type=r.randrange(0, 3), field30=r.randrange(0, 2), deployed=r.choice([0, 0, 1]),
                      field78=r.choice([0, 1]), required=int(r.random() < need), pilot=r.randrange(-1, max(nw, 1)),
                      sortKey=r.randrange(0, 8), list=r.randrange(0, 2), index=r.randrange(0, 9),
                      part=[r.choice([0, 1, 5, 20, 100, 255, r.randrange(256)]) for _ in range(0x50)]) for _ in range(nm)]
        vehicles = [dict(id=r.randrange(0, 50), type=r.randrange(0, 3), tonnage=r.choice([20.0, 35.0, 50.0, 80.0, r.randrange(5, 100) * 1.0]),
                         field30=r.randrange(0, 4), deployed=r.choice([0, 0, 1]), field78=r.choice([0, 1]),
                         required=int(r.random() < need), list=r.randrange(0, 2), index=r.randrange(0, 9),
                         part=[r.choice([0, 1, 5, 20, 100, 255, r.randrange(256)]) for _ in range(0x20)]) for _ in range(nv)]
        steps = [0, 1, 25, 26, 50, 51, 75, 76, 99, 100]
        for m in mechs:
            for loc in range(12):
                if r.random() < 0.5:
                    m['part'][1 + 2 * loc], m['part'][2 + 2 * loc] = 100, r.choice(steps)
                if r.random() < 0.3:
                    m['part'][0xf + 2 * loc], m['part'][0x10 + 2 * loc] = 100, r.choice(steps)
        for m in vehicles:
            for loc in range(16):
                if r.random() < 0.5:
                    m['part'][0xb + loc], m['part'][0x10 + loc] = 100, r.choice(steps)
        names = [''.join(r.choice('ABC') for _ in range(r.randrange(1, 4))) for _ in range(3 if crowded else 4)]
        warriors = [dict(rank=r.randrange(0, 5), name=r.randrange(0, len(names)), field8c=r.choice([0, 0, 1]),
                         list=r.randrange(0, 2), index=r.randrange(0, 9),
                         skills=[r.randrange(-3, 90) for _ in range(16)]) for _ in range(nw)]
        nwb = sum(1 for x in warriors if x['list'] == 1)  # setPilot looks the pilot up in the second list of warriors
        for m in mechs:
            if m['pilot'] >= nwb and r.random() < 0.8:
                m['pilot'] = r.randrange(-1, max(nwb, 1))
        return dict(mechs=mechs, vehicles=vehicles, warriors=warriors, names=names)

    def flat(self, w):
        v = [len(w['mechs']), len(w['vehicles']), len(w['warriors'])]
        for m in w['mechs']:
            v += [m['id'], m['type'], m['field30'], m['deployed'], m['field78'], m['required'], m['pilot'], m['sortKey'],
                  m['list'], m['index']] + m['part']
        for m in w['vehicles']:
            v += [m['id'], m['type'], struct.unpack('<i', struct.pack('<f', m['tonnage']))[0], m['field30'], m['deployed'],
                  m['field78'], m['required'], m['list'], m['index']] + m['part']
        for m in w['warriors']:
            v += [m['rank'], m['name'], m['field8c'], m['list'], m['index']] + m['skills']
        return v

    def build_port(self, w):
        v = self.flat(w)
        text = b''.join(n.encode() + b'\0' for n in w['names'])
        self.probe.probe_lab_world((I32 * len(v))(*v), text, len(text))

    def build_orig(self, w):
        o = self.o
        lg = self.logistics
        self.mech_at, self.vehicle_at, self.warrior_at, self.repair_at = {}, {}, {}, {}
        names = []
        for n in w['names']:
            a = o.alloc(8)
            o.write(a, n.encode() + b'\0')
            names.append(a)
        lists = [[o.alloc(8) for _ in range(2)] for _ in range(3)]  # [kind][list]
        for k in range(3):
            for l in range(2):
                o.write(lists[k][l], bytes(8))
        tails = {}

        def link(kind, lst, node, next_off):
            head = lists[kind][lst]
            if (kind, lst) in tails:
                o.u32(tails[(kind, lst)] + next_off, node)
            else:
                o.u32(head, node)
            tails[(kind, lst)] = node
            o.u32(head + 4, o.r32(head + 4) + 1)

        def block(index):
            b = o.alloc(0x508)
            o.write(b, bytes(0x508))
            o.u32(b + 0x4c0, u(index))
            return b
        for i, m in enumerate(w['mechs']):
            a = o.alloc(0x300)
            o.write(a, bytes(0x300))
            repair = o.alloc(16)
            o.write(a + 0x24, struct.pack('<f', float(m['id'])))
            for off, key in ((0x1c, 'type'), (0x30, 'field30'), (0x74, 'deployed'), (0x78, 'field78'), (0x7c, 'required'),
                             (0xb4, 'pilot'), (0xc4, 'sortKey')):
                o.u32(a + off, u(m[key]))
            o.write(a + 0xc8, bytes(m['part']))
            o.u32(a + 0x244, repair)
            o.u32(a + 0x248, block(m['index']))
            self.mech_at[a], self.repair_at[repair] = i, i
            link(0, m['list'], a, 0x254)
        for i, m in enumerate(w['vehicles']):
            a = o.alloc(0x200)
            o.write(a, bytes(0x200))
            o.write(a + 8, struct.pack('<i', m['id']))
            o.write(a + 0x24, struct.pack('<f', m['tonnage']))
            for off, key in ((0x1c, 'type'), (0x30, 'field30'), (0x74, 'deployed'), (0x78, 'field78'), (0x7c, 'required')):
                o.u32(a + off, u(m[key]))
            o.write(a + 0xa0, bytes(m['part']))
            o.u32(a + 0xc4, block(m['index']))
            self.vehicle_at[a] = i
            link(1, m['list'], a, 0xcc)
        for i, m in enumerate(w['warriors']):
            a = o.alloc(0x200)
            o.write(a, bytes(0x200))
            o.u32(a + 0x1c, names[m['name']])
            o.u32(a + 0x34, u(m['rank']))
            o.write(a + 0x4c, bytes(s & 0xff for s in m['skills']))
            o.u32(a + 0x8c, u(m['field8c']))
            o.u32(a + 0x128, block(m['index']))
            self.warrior_at[a] = i
            link(2, m['list'], a, 0xc)
        o.u32(lg + 0x1bc, lists[2][0]), o.u32(lg + 0x1c0, lists[2][1])
        o.u32(lg + 0x1c4, lists[0][0]), o.u32(lg + 0x1c8, lists[1][0])
        o.u32(lg + 0x1cc, lists[0][1]), o.u32(lg + 0x1d0, lists[1][1])
        self.lists = lists
        self.log.clear()

    def mech_number(self, a):
        return self.mech_at.get(a, -1)

    def repair_number(self, a):
        return self.repair_at.get(a, -1)

    def lab_orig_dump(self):
        o, r32 = self.o, self.o.r32
        v = []
        for l in range(2):
            for kind, ids, nxt in ((0, self.mech_at, 0x254), (1, self.vehicle_at, 0xcc), (2, self.warrior_at, 0xc)):
                head = self.lists[kind][l]
                v.append(s32(r32(head + 4)))
                node = r32(head)
                while node and len(v) < 4000:
                    if kind == 1:
                        if node in ids:
                            v.append(ids[node])
                    else:
                        v.append(ids.get(node, -1))
                    node = r32(node + nxt)
                v.append(-1)
        blocks = lambda a, off: s32(r32(r32(a + off) + 0x4c0))  # noqa: E731
        for a in self.mech_at:
            v += [s32(r32(a + 0xb4)), blocks(a, 0x248), s32(r32(a + 0x23c))]
        for a in self.vehicle_at:
            v.append(blocks(a, 0xc4))
        for a in self.warrior_at:
            b = r32(a + 0x128)
            v += [s32(r32(b + 0x4c0)), self.mech_number(r32(b + 0x4d0))]
        v.append(-2)
        v += self.log
        self.log.clear()
        return v

    def lab_port_dump(self):
        out = (I32 * 20000)()
        n = self.probe.probe_lab_dump(out, 20000)
        if n < 0:
            self.fail(f'the port\'s dump is {-n} numbers')
        return list(out[:n])

    def lab_check(self, what):
        want, got = self.lab_orig_dump(), self.lab_port_dump()
        if want != got:
            k = next((i for i in range(min(len(want), len(got))) if want[i] != got[i]), min(len(want), len(got)))
            self.fail(f'{what}: the lists differ at number {k}: original {want[max(0, k - 8):k + 8]}, port {got[max(0, k - 8):k + 8]}')

    def survives(self, w, history, op, a, b):
        """Whether the port gets through the call (a child process runs it: a list the original corrupts can loop).
        Without fork (Windows), the child is this script started afresh with the world and the calls (MC1-323)."""
        if not hasattr(os, 'fork'):
            cmd, env = child(__file__, ['survive'])
            try:
                done = subprocess.run(cmd, input=json.dumps(dict(w=w, ops=history + [(op, a, b)])), text=True, env=env,
                                      capture_output=True, timeout=6)
            except subprocess.TimeoutExpired:
                return False
            return done.returncode == 0
        pid = os.fork()
        if pid == 0:
            signal.alarm(6)
            self.probe.probe_die_quietly()
            try:
                self.build_port(w)
                for h in history + [(op, a, b)]:
                    self.probe.probe_lab_op(h[0], h[1], h[2], 0)
            finally:
                os._exit(0)
        _, status = os.waitpid(pid, 0)
        return status == 0

    def orig_op(self, op, a, b):
        o, lg = self.o, self.logistics
        if op == 0:
            o.call(SET_PILOT, ecx=lg, stack_args=(u(a), u(b)))
        elif op == 1:
            o.call(REORDER_MECHS, ecx=lg)
        elif op == 2:
            o.call(REORDER_VEHICLES, ecx=lg)
        elif op == 3:
            o.call(REORDER_WARRIORS, ecx=lg)
        elif op == 4:
            o.call(SHIFT_PILOTS, ecx=lg, stack_args=(u(a), u(b)))
        elif op == 5:
            return s32(o.call(REQUIRED_ASSIGNED, ecx=lg))
        elif op in (10, 11):  # CompareLogMechIDs, CompareLogVehicleIDs: two nodes holding the ids at +0x8
            nodes = [o.alloc(0x20), o.alloc(0x20)]
            for n, v in zip(nodes, (a, b)):
                o.write(n, bytes(0x20))
                o.u32(n + 8, u(v))
            cells = [o.alloc(4), o.alloc(4)]
            for c, n in zip(cells, nodes):
                o.u32(c, n)
            return s32(o.call(COMPARE_MECH_IDS if op == 10 else COMPARE_VEHICLE_IDS, stack_args=(cells[0], cells[1])))
        elif op == 9:  # reIndexInventory on a list built here
            items = [(o.alloc(0x48), o.alloc(0x508)) for _ in range(a)]
            lst = o.alloc(12)
            o.write(lst, bytes(12))
            for i, (item, blk) in enumerate(items):
                o.write(item, bytes(0x48))
                o.write(blk, bytes(0x508))
                o.u32(item + 0x2c, 0 if (b >> i) & 1 else 3)
                o.u32(item + 0x40, blk)
                o.u32(item + 0x44, items[i + 1][0] if i + 1 < a else 0)
                o.u32(blk + 0x504, a - 1 - i)
                o.u32(blk + 0x4c0, 77)
            o.u32(lst, items[0][0] if a else 0)
            o.u32(lst + 4, a)
            o.u32(lg + 0x214, lst)
            h = s32(o.call(REINDEX_INVENTORY, ecx=lg)) & 0xffffffff
            for item, blk in items:
                h = (h * 31 + o.r32(blk + 0x4c0)) & 0xffffffff
            return s32(h)
        elif op == 6:
            o.u32(lg + 0x18f4, u(a))
        elif op == 7:
            first = self.lists[0][0]
            o.call(ADD_REORDER, ecx=lg, stack_args=(o.r32(first),))
        elif op == 8:
            o.call(REMOVE_REORDER, ecx=lg, stack_args=(o.r32(self.lists[0][0]), u(a)))
        return 0

    def run_lists(self, r, rnd):
        w = self.make_world(r)
        self.build_orig(w)
        self.build_port(w)
        self.lab_check(f'round {rnd}: built')
        history = []
        for step in range(r.randrange(4, 10)):
            what = f'round {rnd} call {step}'
            op = r.choice([0, 0, 1, 2, 3, 4, 5, 5, 5, 6, 7, 8, 1, 2, 3, 9, 10, 11])
            a, b = r.randrange(-1, 7), r.randrange(-1, 7)
            if op == 0:
                if r.random() < 0.3:
                    b = -1  # setPilot's clear
                elif r.random() < 0.6:
                    b = r.randrange(0, max(sum(1 for x in w['warriors'] if x['list'] == 1), 1))
                if b == -1 and r.random() < 0.5:
                    a = r.randrange(0, 7)
                if not w['mechs'] or not w['warriors']:
                    continue
            if op == 4:
                a, b = r.randrange(-1, 5), r.randrange(-2, 3)
            if op == 6:
                a = r.choice([0, 0, 0, 1])
            if op == 9:
                a, b = r.randrange(0, 9), r.randrange(0, 256)
            if op in (10, 11):
                a, b = r.randrange(-3, 4), r.randrange(-3, 4)
            if not self.survives(w, history, op, a, b):
                self.seen['skipped'] += 1
                continue
            # the world as it is now: the child builds it afresh, so replay the ops done so far on the port
            self.seen['listcalls'] += 1
            want = self.orig_op(op, a, b)
            got = self.probe.probe_lab_op(op, a, b, 0)
            history.append((op, a, b))
            if op in (5, 9, 10, 11) and want != got:
                self.fail(f'{what}: {"requiredAssigned" if op == 5 else "reIndexInventory" if op == 9 else "the id comparator"}: original {want}, port {got}')
            self.lab_check(what)
            self.compare_heap(self.lheap, 'logisticsHeap', what)
        return w

    # --- drawing ---
    def draw(self, op, port, a, b, c, d, e, f, table, g=0):
        return self.probe.probe_lab_draw(op, port, a, b, c, d, e, f, g, table)

    def lab_make_port(self, r, w, h):
        o = self.o
        pixels = bytes(r.choice([0, 0xff, 0x14, 0xe7, r.randrange(256)]) for _ in range(w * h))
        port = self.new_lport()
        o.call(LPORT_INIT, ecx=port, stack_args=(w, h, 1))
        window = o.r32(port + 0xc)
        o.write(o.r32(window), pixels)
        h_port = self.probe.probe_lab_port(w, h, pixels)
        self.seen['ports'] += 1
        return port, h_port, w, h

    def lab_orig_pixels(self, port):
        o = self.o
        window = o.r32(port + 0xc)
        return o.read(o.r32(window), s32(o.r32(port + 4)) * s32(o.r32(port + 8)))

    def lab_pixels(self, port, h_port, w, h, what):
        out = (ctypes.c_uint8 * (w * h))()
        n = self.probe.probe_lab_port_read(h_port, out, w * h)
        if n != w * h:
            self.fail(f'{what}: the port\'s picture is {n} bytes')
        want, got = self.lab_orig_pixels(port), bytes(out)
        if want != got:
            k = next(i for i in range(len(want)) if want[i] != got[i])
            self.fail(f'{what}: the pixels differ at ({k % w}, {k // w}): original {want[k]}, port {got[k]}')
        self.seen['pixels'] += 1

    def run_drawing(self, r, rnd):
        o, lg = self.o, self.logistics
        w = self.make_world(r)
        self.build_orig(w)
        self.build_port(w)
        tables = []
        for kind in range(2):
            for t in range(3):
                data = shape_table(r)
                a = o.alloc(len(data) + 8)
                o.write(a, data)
                o.u32(lg + (0x5fc if kind == 0 else 0x65c) + 4 * t, a)
                self.probe.probe_lab_shapes(kind, t, data, len(data))
                tables.append(a)
        lo = r.choice([0.0, 1.0, 10.0, 25.0])
        hi = lo + r.choice([50.0, 75.0, 100.0, 90.0])
        o.write(MIN_SKILL, struct.pack('<f', lo))
        o.write(MAX_SKILL, struct.pack('<f', hi))
        self.probe.probe_lab_skill_range(lo, hi)
        for step in range(r.randrange(8, 20)):
            what = f'round {rnd} draw {step}'
            x = r.random()
            pw, ph = r.randrange(30, 70), r.randrange(34, 70)
            port, hp, pw, ph = self.lab_make_port(r, pw, ph)
            if x < 0.25:
                value = r.choice([0, 1, int(lo), int((lo + hi) / 2), int(hi), r.randrange(-5, 120)])
                px, py, row, length, rh = r.randrange(-4, 30), r.randrange(-4, 20), r.randrange(0, 3), r.randrange(0, 50), r.randrange(0, 12)
                o.call(SKILL_BAR_VALUE, ecx=lg, stack_args=(u(value), u(px), u(py), u(row), u(length), u(rh), port))
                self.draw(1, hp, value, px, py, row, length, rh, None)
            elif x < 0.4 and w['warriors']:
                pilot = r.randrange(0, len(w['warriors']))
                skill, px, py, row, length, rh = r.randrange(0, 16), r.randrange(0, 25), r.randrange(0, 15), r.randrange(0, 3), r.randrange(10, 40), r.randrange(0, 12)
                o.call(SKILL_BAR_PILOT, ecx=lg, stack_args=(next(a for a, i in self.warrior_at.items() if i == pilot),
                                                              skill, px, py, row, length, rh, port))
                self.draw(2, hp, pilot, skill, px, py, row, length, None, g=rh)
            elif x < 0.55:
                table = bytes(r.randrange(256) for _ in range(256))
                ta = o.alloc(256)
                o.write(ta, table)
                row = r.randrange(0, 2)
                o.call(DARKEN, ecx=lg, stack_args=(row, ta, port))
                buf = (ctypes.c_uint8 * 256).from_buffer_copy(table)
                self.draw(0, hp, row, 0, 0, 0, 0, 0, buf)
            elif x < 0.8 and w['mechs']:
                m = r.randrange(0, len(w['mechs']))
                loc, px, py = r.randrange(0, 12), r.randrange(-10, 40), r.randrange(-10, 40)
                o.call(MECH_BODY, ecx=lg, stack_args=(next(a for a, i in self.mech_at.items() if i == m), loc, port, px, py))
                self.draw(3, hp, m, loc, px, py, 0, 0, None)
            elif w['vehicles']:
                m = r.randrange(0, len(w['vehicles']))
                loc, px, py = r.randrange(0, 16), r.randrange(-10, 40), r.randrange(-10, 40)
                o.call(VEHICLE_BODY, ecx=lg, stack_args=(next(a for a, i in self.vehicle_at.items() if i == m), loc, port, px, py))
                self.draw(4, hp, m, loc, px, py, 0, 0, None)
            else:
                continue
            self.seen['draws'] += 1
            self.lab_pixels(port, hp, pw, ph, what)
            self.compare_heap(self.lheap, 'logisticsHeap', what)


def survive():
    """The child of survives() without fork: the world and the calls from stdin, run on the port alone."""
    job = json.loads(sys.stdin.read())
    t = Lab()
    t.probe.probe_die_quietly()
    t.build_port(job['w'])
    for h in job['ops']:
        t.probe.probe_lab_op(h[0], h[1], h[2], 0)
    os._exit(0)


def main():
    if len(sys.argv) > 1 and sys.argv[1] == 'survive':
        return survive()
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 40
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 234)
    t = Lab()
    try:
        for rnd in range(rounds):
            t.run_lists(r, rnd)
            t.run_drawing(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the logistics lists and drawing, {rounds} rounds ({s["listcalls"]} list calls, {s["skipped"]} left out, '
                 f'{s["draws"]} drawings, {s["pixels"]} pixel compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
