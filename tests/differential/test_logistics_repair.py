"""The mech lab's repair block, drawing and set-up (logistics\\mrblock.cpp, docs/logistics.md, L19):
MechRepairBlock::init, drawBackground, drawButtons, drawDamageDiagram, drawBR, drawSlider (and the three one-line sliders that call it),
drawInventory and RefitItemCallback against the original x86 running the real functions, on test_logistics_invblock.py's world
(the screens, their panes, the mechs, the logistics heap), where every mech has a real repair block made by the original's init.

    python3 -I tests/differential/test_logistics_repair.py [rounds] [seed]

Each round makes the lab and purchase screens, mechs with random part bytes (armor and internal structure, name variants, pilots,
battle value, pilot modifier, a fifth with every armor and internal part whole, a fifth with the armor whole, chassis values past
the bar's cap of 18010), inventories (random items, copies and hit marks), a master table of 256 random components, the logistics'
pictures, shape tables and lookaside tables, and a real repair block per mech (the sliders' set-up routines of the story after are
stood in for on both sides, writing the same numbers). Then it draws: the whole block at a row or on a port of its own, each part of
it on the lab's pane or on a port, with the mech selected or not, the lab on screen or not, and the refit callback. After each: the
calls to later stories' routines, every block's numbers, the mechs' weights, battle value and inventories, the lab pane's and the
ports' pixels, the screens' pixels and the logistics heap.

Left out: a mech with no engine item and a slider number other than 0 to 2 (the original stops or reads the stack; the port goes
on, FIX (A)); gui_logistics_l19_guards under the address sanitizer.
"""
import ctypes
import os
import random
import struct
import sys
import tempfile
from pathlib import Path

# The original's picture names are built in an 88-byte buffer: the art folder's path must be short.
os.environ['TMPDIR'] = '/tmp'
tempfile.tempdir = None

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_invblock as bl  # noqa: E402
import test_logistics_invblock2 as l17  # noqa: E402
import test_logistics_invscreen as inv  # noqa: E402
import test_logistics_lab as lab  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_FPSW  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
BLOCK_VTABLE, BLOCK_INIT, REFIT = 0x007827dc, 0x00715f20, 0x00715d80
DRAWS = [0x007191b0, 0x00719630, 0x00719a50, 0x00719db0, 0x0071a370, 0x0071a840, 0x0071a860, 0x0071a8b0, 0x0071a390]
SET_ENGINE, SET_ARMOR, SET_INTERNAL, SET_INVENTORY = 0x0071b0a0, 0x0071b1e0, 0x0071b170, 0x0071c8b0
GLOBAL_BLOCK = 0x00808694
MASTER_LIST, NUM_MASTER = 0x007dd054, 0x007dd050
R_KIND = 6
inv.FIELDS[R_KIND] = ((0x4bc, 0),)
NAMES = [1, 2, 3, 5, 0xe, 0x10]
SLOTS = {0: (0x10e8, 0x19a, 0x70), 5: (0x110c, 0x40, 0xe), 7: (0x1114, 0x40, 0xe), 8: (0x1118, 0x40, 0xe), 9: (0x111c, 0x40, 0xe)}
SIGS = {
    'probe_l17_setup': ([], None), 'probe_l17_masters': ([I32, S], None),
    'probe_l19_setup': ([], None), 'probe_l19_world': ([], None), 'probe_l19_port': ([I32, I32, I32, S], None),
    'probe_l19_lookaside': ([S], None), 'probe_l19_mech': ([I32, S, I32, I32, I32, I32, I32, I32, I32], None),
    'probe_l19_part': ([I32] * 3, None), 'probe_l19_item': ([I32, I32, I32, I32, S, S], None), 'probe_l19_slider': ([I32] * 3, None),
    'probe_l19_block': ([I32, I32], I32), 'probe_l19_numbers': ([I32] * 7, None), 'probe_l19_dest': ([I32, I32, S], I32),
    'probe_l19_dest_read': ([I32, P, I32], I32), 'probe_l19_pane_read': ([P, I32], I32), 'probe_l19_call': ([I32] * 4, None),
    'probe_l19_refit': ([I32], None), 'probe_l19_dump': ([PI32], I32), 'probe_l19_hit': ([I32, I32, I32, I32], None),
    'probe_l17_mechfields': ([I32, ctypes.c_float, ctypes.c_float, I32, I32, I32], None),
}


def tga(path, w, h, made):
    head = bytearray(18)
    head[1], head[2], head[16] = 1, 1, 8
    struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, w, h)
    path.write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + w * h)))


class L19(l17.L17):
    hooks = [h for h in inv.HOOKS if h[1] not in (1, 7, 8, 9, 10)]
    LENGTHS = {**l17.L17.LENGTHS, 61: 2, 62: 2, 63: 2}

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        o.stubs.pop(bl.DRAW_BR, None)
        # lPort's operator new hands out the heap's memory as it is; the port's lPort starts cleared, so the original's gets the same
        trampoline = o.alloc(64)
        code = b''.join(b'\xc7\x40' + bytes([off]) + bytes(4) for off in (4, 8, 0xc, 0x10)) + b'\x5d\xc3'
        o.write(trampoline, code)
        o.write(0x00710588, b'\xe9' + struct.pack('<i', trampoline - (0x00710588 + 5)))
        self.seen.update(draws=0, refits=0, backgrounds=0, ports=0)
        art = Path(self.art_dir.name)
        made = random.Random(250)
        for name, w, h in [('lsrupm05', 0x10, 0x0c), ('lsbbkm00', 0x19a, 0x70), ('lsrupm09', 0x10, 0x58), ('lsrupm11', 0xb0, 0x10),
                           ('lsrupm12', 0xb0, 0x10), ('lsrupm13', 0xb0, 0x10)]:
            tga(art / 'logart' / f'{name}.tga', w, h, made)
        for k in NAMES:
            for prefix, w, h in (('lscflma', 0x76, 0x64), ('lscflmw', 0x76, 0x64), ('lscflmj', 0x70, 0x60), ('lscdsm', 0x2a, 0x1c)):
                tga(art / 'logart' / f'{prefix}{k:02d}.tga', w, h, made)
        # a partner is always listed before its weapon (a weapon's own removal never frees what the callback is standing on)
        pr = random.Random(2501)
        for i in range(256):
            self.masters[i * 0x84 + 0x65] = pr.randrange(i + 1, 256) if i < 255 else 0
        # the cases added after the world was settled draw from their own stream (the shared one builds the same worlds)
        self.xr = random.Random(2502)
        for i in self.xr.sample(range(256), 12):
            if struct.unpack_from('<i', self.masters, i * 0x84 + 8)[0] in (1, 10):
                struct.pack_into('<i', self.masters, i * 0x84 + 8, 0x12)
        o.write(o.r32(MASTER_LIST), bytes(self.masters))
        p.probe_l17_masters(256, bytes(self.masters))
        p.probe_l19_setup()
        self.slider = [0, 0, 0]
        self.four = [i for i in range(256) if struct.unpack_from('<i', self.masters, i * 0x84 + 8)[0] == 4]
        for addr, code, field, k in ((SET_ENGINE, 61, 0x578, 0), (SET_ARMOR, 62, 0x508, 1), (SET_INTERNAL, 63, 0x540, 2)):
            o.stub_function(addr, lambda o_, c=code, f=field, i=k: (self.log.extend([c, s32(o_.arg(0))]),
                                                                   o.u32(o.uc.reg_read(UC_X86_REG_ECX) + f, u(self.slider[i])), 0)[2], 4)
        self.ids_by_block = {}
        shapes = random.Random(25)
        self.shape_data = {}
        for t in NAMES:
            data = lab.shape_table(shapes, 20)
            a = o.alloc(len(data) + 8)
            o.write(a, data)
            o.u32(self.logistics + 0x510 + 4 * t, a)
            p.probe_lab_shapes(2, t, data, len(data))

    # --- the world ---
    def build(self, r):
        super().build(r)
        o, p, lg = self.o, self.probe, self.logistics
        p.probe_l19_world()
        self.dests = []
        for slot, (off, w, h) in SLOTS.items():
            port, pixels = self.new_port(r, w, h)
            o.u32(lg + off, port)
            p.probe_l19_port(slot, w, h, pixels)
        tables = bytes(r.randrange(256) for _ in range(2560))
        o.write(lg + 0x6e8, tables)
        p.probe_l19_lookaside(tables)
        self.blocks = []
        self.mitems = {}
        for i, a in enumerate(self.mechs):
            part = bytearray(r.randrange(256) for _ in range(0x170))
            full, armor_full = self.xr.random() < 0.2, self.xr.random() < 0.2
            for k in range(8):
                maximum = r.randrange(1, 200)
                part[0x100 + 2 * k - 0xc8] = maximum
                pick = r.choice([0, maximum, r.randrange(0, maximum + 1), r.randrange(0, 256), maximum // 2])
                part[0x101 + 2 * k - 0xc8] = maximum if full else pick
            for k in range(11):
                maximum = r.randrange(1, 80)
                part[0xc9 + 2 * k - 0xc8] = maximum
                pick = r.choice([0, maximum, r.randrange(0, maximum + 1), maximum // 2, maximum // 4])
                part[0xca + 2 * k - 0xc8] = maximum if full or armor_full else pick
            variant, pilot, warrior = r.randrange(0, 3), r.choice([-1, 0, 1, 3]), r.choice([0, 1])
            br, modifier = r.choice([0, 100, 5000, 18010, 18011, 20000, r.randrange(0, 25000)]), r.choice([0, 0, -250, -600, -3000, -10, -1, 1, 5, 100, 400, 3000, 16000, 20000])
            name_index = r.choice(NAMES)
            assigned = s32(o.r32(a + 0x74))
            o.write(a + 0xc8, bytes(part))
            o.u32(a + 0xbc, variant), o.u32(a + 0xb4, u(pilot)), o.u32(a + 0x250, a if warrior else 0), o.u32(a + 0x6c, br)
            o.u32(a + 0x23c, u(modifier)), o.u32(a + 0x1c, name_index)
            p.probe_l19_mech(i, bytes(part), variant, pilot, warrior, br, modifier, name_index, assigned)
            weight = r.choice([0.0, 10.0, 22.5, 55.0, 80.0])
            wt = r.choice([0.0, 2.5, 8.0, 12.0])
            chassis = r.randrange(0, 900)
            chassis = self.xr.choice([chassis] * 3 + [18010, 30000])
            o.write(a + 0xa8, struct.pack('<f', weight)), o.write(a + 0xb0, struct.pack('<f', wt)), o.u32(a + 0x238, chassis)
            o.u32(a + 0x78, 0)
            p.probe_l17_mechfields(i, weight, wt, 0, chassis, name_index)
            ids = sorted(set(r.sample(range(256), r.randrange(3, 8)) + [r.choice(self.four)]), reverse=True)
            ids = [m for m in ids if not (struct.unpack_from('<i', self.masters, m * 0x84 + 8)[0] in (8, 9) and self.masters[m * 0x84 + 0x65] in ids and self.masters[m * 0x84 + 0x65] < m)]
            tail = None
            lst = o.r32(a + 0x8c)
            self.mitems[i] = []
            for mid in ids:
                count = r.choice([1, 1, 2, 3])
                stats = count if (r.random() < 0.95 or struct.unpack_from('<i', self.masters, mid * 0x84 + 8)[0] == 4) else 0
                hits = bytes(r.choice([0, 0, 0, 1, 2]) for _ in range(stats))
                sids = bytes(r.sample(range(256), stats))
                item = self.heap_alloc(0x48)
                o.write(item, bytes([mid])), o.u32(item + 0x2c, count)
                prev = 0
                for k in range(stats):
                    stat = self.heap_alloc(0x1c)
                    o.write(stat, bytes([sids[k], hits[k]]))
                    if prev:
                        o.u32(prev + 0x18, stat)
                    else:
                        o.u32(item + 0x38, stat)
                    prev = stat
                if tail:
                    o.u32(tail + 0x44, item)
                else:
                    o.u32(lst, item)
                tail = item
                o.u32(lst + 4, o.r32(lst + 4) + 1)
                p.probe_l19_item(i, mid, count, stats, hits, sids)
                self.mitems[i].append((item, stats))
            sliders = [r.randrange(0, 0x140) for _ in range(3)]
            self.slider = sliders
            p.probe_l19_slider(*sliders)
            block = self.real_block(R_KIND, 0x584, BLOCK_VTABLE, BLOCK_INIT, a)
            o.u32(block + 0x4bc, i)
            bid = p.probe_l19_block(i, i)
            o.u32(a + 0x244, block)
            self.ids[block] = bid
            self.addr.append(block)
            self.kinds.append(R_KIND)
            self.blocks.append((block, bid, i))
            self.seen['blocks'] += 1
            if bid != len(self.addr) - 1:
                raise SystemExit('FAIL: the blocks are numbered differently')

    def new_dest(self, r, w, h):
        port, pixels = self.new_port(r, w, h)
        i = self.probe.probe_l19_dest(w, h, pixels)
        self.dests.append(port)
        if i != len(self.dests) - 1:
            raise SystemExit('FAIL: the ports are numbered differently')
        return i

    # --- the calls ---
    def draw(self, op, k, row, dest):
        o = self.o
        block, bid, _ = self.blocks[k]
        port = self.dests[dest] if dest >= 0 else 0
        if op == 0:
            args = (row & 0xffffffff, port)
        elif op == 8:
            args = (port, row)
        else:
            args = (port,)
        o.call(DRAWS[op], ecx=block, stack_args=args)
        self.probe.probe_l19_call(op, bid, row, dest)
        self.seen['draws'] += 1
        if op == 0:
            self.seen['backgrounds'] += 1

    def refit(self, k):
        o = self.o
        block, bid, _ = self.blocks[k]
        o.u32(GLOBAL_BLOCK, block)
        o.uc.reg_write(UC_X86_REG_FPSW, 0)
        o.call(REFIT)
        self.probe.probe_l19_refit(bid)
        self.seen['refits'] += 1

    # --- the compare ---
    def mech_items(self, a):
        o = self.o
        item = o.r32(o.r32(a + 0x8c))
        while item:
            yield item
            item = o.r32(item + 0x44)

    def item_stats(self, item):
        o = self.o
        stat = o.r32(item + 0x38)
        while stat:
            yield stat
            stat = o.r32(stat + 0x18)

    def orig_l19(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        v = []
        for block, _, _ in self.blocks:
            v += [r(block + 0x4bc), self.mech_id(o.r32(block + 0x4c0)), r(block + 0x4c8)]
            v += [r(block + 0x4cc + 4 * k) for k in range(11)]
            v += [r(block + 0x4f8), int(o.r32(block + 0x4fc) != 0), int(o.r32(block + 0x4c4) != 0), int(o.r32(block + 0x4ac) != 0),
                  r(block + 0x500), r(block + 0x504), r(block + 0x508), r(block + 0x50c)]
            v += [r(block + 0x510 + 4 * k) for k in range(11)]
            v += [r(block + 0x53c), r(block + 0x540), r(block + 0x544)]
            v += [r(block + 0x548 + 4 * k) for k in range(8)]
            v += [r(block + 0x574), r(block + 0x578), r(block + 0x57c)]
            stat = o.r32(block + 0x580)
            found = None
            for item in self.mech_items(o.r32(block + 0x4c0)):
                for s_ in self.item_stats(item):
                    if s_ == stat:
                        found = s_
            v += [int(stat != 0), o.read(found, 1)[0] if found else -1, o.read(found + 1, 1)[0] if found else -1]
        for a in self.mechs:
            lst = o.r32(a + 0x8c)
            v += [r(a + 0xa8), r(a + 0xb0), r(a + 0x6c), r(lst + 4)]
            item = o.r32(lst)
            while item:
                v += [o.read(item, 1)[0], r(item + 0x2c)]
                stat = o.r32(item + 0x38)
                while stat:
                    v += [o.read(stat, 1)[0], o.read(stat + 1, 1)[0]]
                    stat = o.r32(stat + 0x18)
                v.append(-1)
                item = o.r32(item + 0x44)
            v.append(-3)
        return v

    def check(self, what):
        o, p = self.o, self.probe
        out = (I32 * 40000)()
        n = p.probe_l19_dump(out)
        got, want = list(out[:n]), self.orig_l19()
        if got != want:
            k = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
            self.fail(f'{what}: the repair blocks\' state differs at {k} of {len(got)}/{len(want)}: port {got[max(0, k - 6):k + 6]}, '
                      f'original {want[max(0, k - 6):k + 6]}')
        buf = ctypes.create_string_buffer(0x40000)
        m = p.probe_l19_pane_read(buf, 0x40000)
        _, _, pixels = self.orig_pixels(o.r32(self.panes[1] + 0x4f4))
        if buf.raw[:m] != pixels:
            at = next((i for i in range(min(m, len(pixels))) if buf.raw[i] != pixels[i]), None)
            self.fail(f'{what}: the lab pane\'s pixels differ at {at}')
        for i, port in enumerate(self.dests):
            m = p.probe_l19_dest_read(i, buf, 0x40000)
            _, _, pixels = self.orig_pixels(port)
            if buf.raw[:m] != pixels:
                at = next((j for j in range(min(m, len(pixels))) if buf.raw[j] != pixels[j]), None)
                self.fail(f'{what}: port {i}\'s pixels differ at {at}')
        self.seen['ports'] += 1 + len(self.dests)
        super().check(what)

    # --- a round ---
    def mutate(self, r):
        o, p = self.o, self.probe
        k = r.randrange(len(self.blocks))
        block, bid, i = self.blocks[k]
        a = self.mechs[i]
        what = r.choice([0, 1, 2, 3, 4])
        if what == 0:
            for _ in range(r.randrange(1, 6)):
                off = r.choice([0x101 + 2 * j for j in range(8)] + [0xca + 2 * j for j in range(11)])
                value = r.randrange(0, 200)
                o.write(a + off, bytes([value]))
                p.probe_l19_part(i, off, value)
        elif what == 1:
            vals = [r.randrange(0, 0x140) for _ in range(6)]
            for off, val in zip((0x508, 0x53c, 0x540, 0x574, 0x578, 0x57c), vals):
                o.u32(block + off, val)
            p.probe_l19_numbers(bid, *vals)
        elif what == 2:
            live = list(self.mech_items(a))
            if live:
                at = r.randrange(len(live))
                stats = list(self.item_stats(live[at]))
                if stats:
                    k = r.randrange(len(stats))
                    hit = r.choice([0, 1, 2])
                    o.write(stats[k] + 1, bytes([hit]))
                    p.probe_l19_hit(i, at, k, hit)
        elif what == 3:
            modifier = r.choice([0, -250, -600, -1500, -9000, -10, -1, 1, 5, 100, 400, 3000, 16000, 20000])
            o.u32(a + 0x23c, u(modifier))
            self.probe.probe_l19_mech(i, bytes(o.read(a + 0xc8, 0x170)), s32(o.r32(a + 0xbc)), s32(o.r32(a + 0xb4)), int(o.r32(a + 0x250) != 0),
                                      s32(o.r32(a + 0x6c)), modifier, s32(o.r32(a + 0x1c)), s32(o.r32(a + 0x74)))
        else:
            weight = r.choice([0.0, 10.0, 22.5, 55.0, 80.0])
            o.write(a + 0xa8, struct.pack('<f', weight))
            wt = struct.unpack('<f', o.read(a + 0xb0, 4))[0]
            p.probe_l17_mechfields(i, weight, wt, 0, s32(o.r32(a + 0x238)), s32(o.r32(a + 0x1c)))

    def run(self, r, rnd):
        self.build(r)
        self.dests = []
        for _ in range(2):
            self.new_dest(r, r.choice([0x19a, 0x1b0]), r.choice([0x70, 0x80]))
        self.check(f'round {rnd}: built')
        for step in range(r.randrange(25, 60)):
            what = f'round {rnd} step {step}'
            roll = r.random()
            if roll < 0.08:
                self.select(r)
            elif roll < 0.16:
                self.set_current(r)
            elif roll < 0.3:
                self.mutate(r)
            elif roll < 0.38:
                self.refit(r.randrange(len(self.blocks)))
            else:
                k = r.randrange(len(self.blocks))
                op = r.choice([0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8])
                dest = r.choice([-1, -1, 0, 1])
                row = r.choice([-1, k, k, r.randrange(0, 6)])
                if op == 0:
                    if row < 0 and dest < 0:
                        dest = r.randrange(2)
                elif op == 8:
                    row = r.randrange(0, 3)
                self.draw(op, k, row, dest)
            self.check(what)
        self.seen['rounds'] += 1

    def set_current(self, r):
        which = r.choice([0, 1, 1])
        self.o.u32(self.logistics + 0x4b4, self.purchase if which == 0 else self.lab)
        self.probe.probe_ivs_set(0, which)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 250)
    t = L19()
    try:
        for rnd in range(rounds):
            t.run(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the mech lab\'s repair blocks, {rounds} rounds ({s["draws"]} draws, {s["backgrounds"]} whole blocks, {s["refits"]} '
                 f'refits, {s["blocks"]} blocks, {s["ports"]} port compares, {s["screens"]} screen compares, {s["heaps"]} heap compares), '
                 f'against the original')


if __name__ == '__main__':
    main()
