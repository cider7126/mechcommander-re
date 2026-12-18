"""The mech lab's repair block, part 2 (logistics\\mrblock.cpp, docs/logistics.md, L20): MechRepairBlock::destroy-less set-up and
repair routines: undeployMech, draw, setBar, setEngineSlider, setInternalSlider, setArmorSlider, clearPilot, setPilotStats,
setPilotHealth, setMechStats, setWeaponLists, sortWeaponList, getInvItem, repairArmor, repairInternal, setInventory,
getItemFromScrollPane, setUpItemDragIcon and DebugFunction1, against the original x86 running the real functions, on
test_logistics_repair.py's world (every mech has a real repair block made by the original's init, whose sliders are now the
real routines).

    python3 -I tests/differential/test_logistics_repair2.py [rounds] [seed]   (three rounds fill the original's logistics heap)

Each round makes the world of the L19 test, then pilots (the skills, a second list of warriors), mechs carrying a warrior, a pilot
index or neither, the briefing screen (a port of its own, the box it shows), the spies for a mech's object in the briefing, and
stats on every copy of every item. Then it calls the routines in random order on random blocks: the bars and sliders on the lab's
pane or a port, the pilots, the weapon lists made again, sorted after the lists are shuffled, read by line and by index, armor and
internal structure repaired by random points (or all of it), the lists drawn on the pane or on the briefing screen (the network game
on or off, the mech's box shown or not), the mech undeployed (the remove message and the spies' calls logged), and the item picked
up for the drag icon (four a round, the copy picked up the last of its list now and then). The pilots carry ranks past 3 and health
of 0 or below; the mechs a free tonnage of their weapons' or more. Each round ends with the corners: each location the only one
damaged and a point repaired, the engine hit more than 3 times, every inventory on the briefing screen and on its card with the
tonnage bar part full, the inventories in the network game in the shown briefing box and another, the mech undeployed from a slot
after one that is not its own with the network game on and off, and every block's bar and pilot on the lab's pane and on a port.
After each: the calls logged, the lists and hit marks of every block, every mech's parts, condition and deployed flag, the deployed
slots, the block panes', the lab pane's, the ports', the briefing screen's and the drag icon's pixels, the screens' pixels and the
logistics heap.

Left out: an item with fewer stats than copies (the original reads the null stat), a warrior that is not there for the pilot stats
(the original reads null; the port goes on, FIX (A)), a mech with no engine item for the engine slider (FIX (A)), a weapon of form 8
or 9 picked up (its partner leaves with it; test_logistics_repair3.py's handleEvent picks them up) and the engine picked up (the
engine slider's case); gui_logistics_l20_guards under the address sanitizer.
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_invblock as bl  # noqa: E402
import test_logistics_invblock2 as l17  # noqa: E402
import test_logistics_invscreen as inv  # noqa: E402
import test_logistics_repair as l19  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from unicorn.x86_const import UC_X86_REG_FPSW  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
SEND_REMOVE, MPLAYER, FONT_TABLE, GREEN_FONT = 0x006fe160, 0x007a9e2c, 0x007aadf8, 0x007ab180
ADDRS = [0x0071ad30, 0x0071b0a0, 0x0071b1e0, 0x0071b170, 0x0071b300, 0x0071b3e0, 0x0071b940, 0x0071baa0, 0x0071bab0, 0x0071bf50,
         0x0071c090, 0x0071ed40, 0x0071c0f0, 0x0071c510, 0x0071c8b0, 0x007162a0, 0x0071a880, 0x0071f3e0]
DRAG = 0x0071ee40
LISTS = [(0x4cc, 0x4d0), (0x4d4, 0x4d8), (0x4dc, 0x4e0), (0x4e4, 0x4e8)]
SIGS = {
    'probe_l20_setup': ([], None), 'probe_l20_fonts': ([], None), 'probe_l20_brief': ([I32, I32], None), 'probe_l20_brief_read': ([P, I32], I32),
    'probe_l20_current': ([I32], None), 'probe_l20_mplayer': ([I32], None), 'probe_l20_mechbox': ([I32, I32], None),
    'probe_l20_pilot': ([I32] * 5, None), 'probe_l20_skills': ([I32, S], None), 'probe_l20_deployed': ([I32, I32], None),
    'probe_l20_spy': ([I32], None), 'probe_l20_list': ([I32, I32, PI32, I32, PI32], None),
    'probe_l20_call': ([I32] * 5 + [PI32], I32), 'probe_l20_dump': ([PI32], I32), 'probe_l20_order': ([I32] * 4, None),
    'probe_l20_drag': ([I32] * 5 + [PI32], I32), 'probe_l20_icon_read': ([P, I32], I32), 'probe_l20_addstat': ([I32] * 4, None),
    'probe_l20_pane_read': ([I32, P, I32], I32), 'probe_l20_warrior': ([I32, I32, ctypes.c_float], None),
    'probe_l20_free': ([I32, ctypes.c_float], None),
}


class L20(l19.L19):
    LENGTHS = {**l19.L19.LENGTHS, 70: 3, 71: 1, 72: 2}
    HIGH_RANKS = True

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for addr in (l19.SET_ENGINE, l19.SET_ARMOR, l19.SET_INTERNAL, l17.SET_INVENTORY, l17.UNDEPLOY, bl.PILOT_STATS, bl.PILOT_HEALTH,
                     bl.PILOT_CLEAR):
            o.stubs.pop(addr, None)
        o.stub_function(SEND_REMOVE, lambda o_: (self.log.extend([70, s32(o_.arg(0)), s32(o_.arg(1))]), 0)[1], 8)
        stubs = o.alloc(32)
        self.x_show, self.x_remove = stubs, stubs + 8
        o.stub_function(self.x_show, lambda o_: (self.log.extend([72, s32(o_.arg(0))]), 0)[1], 4)
        o.stub_function(self.x_remove, lambda o_: (self.log.extend([71]), 0)[1], 4)
        p.probe_l20_setup()
        for k in range(27):
            if o.r32(0x007ab16c + 4 * k) == 0:
                o.u32(0x007ab16c + 4 * k, self.fonts_at[0])
        for k in range(30):
            o.u32(FONT_TABLE + 4 * k, self.fonts_at[0])
        p.probe_l20_fonts()
        art = Path(self.art_dir.name)
        made = random.Random(251)
        for name, w, h in [('lsrupm10', 0x60, 0x40), ('lscicc00', 0x1e, 0x1e)]:
            l19.tga(art / 'logart' / f'{name}.tga', w, h, made)
        self.scratch = o.alloc(32)
        self.event_block = o.alloc(0x28)
        self.seen.update(calls=0, drags=0, lists=0, repairs=0, panes=0)

    # --- the world ---
    def build(self, r):
        super().build(r)
        o, p, lg = self.o, self.probe, self.logistics
        for k in range(12):
            o.u32(lg + 0x2a0 + 8 * k, 0xffffffff)
            p.probe_l20_deployed(k, -1)
        brief = self.lobject(0x5cc, 0x280, 0x1e0)
        o.call(inv.WIPE, stack_args=(o.call(inv.FRAME, ecx=o.r32(brief + 0x4ac)), 0))
        o.u32(brief + 0x4fc, 0x5000)
        o.u32(lg + 0x4e0, brief)
        self.brief = brief
        p.probe_l20_brief(0x280, 0x1e0)
        for k, pilot in enumerate(self.pilots):
            skills = bytes(r.choice([0, 1, 20, 50, 75, 100, r.randrange(0, 101)]) for _ in range(4))
            o.write(pilot + 0x4c, skills)
            p.probe_l20_skills(k, skills)
            rank = r.choice([0, 1, 2, 3, 4, 9])
            if not self.HIGH_RANKS:
                rank &= 3
            health = struct.unpack('<f', o.read(pilot + 0x74, 4))[0]
            if r.random() < 0.3:
                health = r.choice([0.0, -1.0, 0.9])
            o.u32(pilot + 0x34, rank), o.write(pilot + 0x74, struct.pack('<f', health))
            p.probe_l20_warrior(k, rank, health)
        lst = o.r32(lg + 0x1c0)
        self.bnodes = []
        node = o.r32(lst)
        while node:
            self.bnodes.append(node)
            node = o.r32(node + 0xc)
        self.modes = {}
        self.mp = 0
        o.u32(MPLAYER, 0)
        p.probe_l20_mplayer(0)
        for i, a in enumerate(self.mechs):
            weapons = struct.unpack('<f', o.read(a + 0xb0, 4))[0]
            free = r.choice([weapons, weapons * 2, 40.0, 1000.0]) if weapons else r.choice([40.0, 1000.0])
            o.write(a + 0xac, struct.pack('<f', free))
            p.probe_l20_free(i, free)
            # a copy of an item without its stat is never made by the game
            for at, item in enumerate(self.mech_items(a)):
                count = s32(o.r32(item + 0x2c))
                have = list(self.item_stats(item))
                used = {o.read(s_, 1)[0] for s_ in have}
                while len(have) < count:
                    sid = next(v for v in range(256) if v not in used)
                    used.add(sid)
                    hit = r.choice([0, 0, 0, 1, 2])
                    stat = self.heap_alloc(0x1c)
                    o.write(stat, bytes([sid, hit]))
                    if have:
                        o.u32(have[-1] + 0x18, stat)
                    else:
                        o.u32(item + 0x38, stat)
                    have.append(stat)
                    p.probe_l20_addstat(i, at, sid, hit)
                orders = r.sample(range(1, len(have) + 1), len(have))
                for k, stat in enumerate(have):
                    o.u32(stat + 0x14, orders[k])
                    p.probe_l20_order(i, at, k, orders[k])
            child, parent, table_c, table_p = o.alloc(0x500), o.alloc(0x500), o.alloc(0x200), o.alloc(0x200)
            for chunk in (child, parent, table_c, table_p):
                o.write(chunk, bytes(0x200 if chunk in (table_c, table_p) else 0x500))
            o.u32(child, table_c), o.u32(table_c + 0xfc, self.x_show)
            o.u32(child + 0x474, parent), o.u32(parent, table_p), o.u32(table_p + 0x2c, self.x_remove)
            o.u32(a + 0x24c, child)
            p.probe_l20_spy(i)
            self.assign(i, r)
            o.u32(a + 0x90, 0)
            p.probe_l20_mechbox(i, 0)

    def assign(self, i, r):
        o, p = self.o, self.probe
        a = self.mechs[i]
        mode = r.choice(['none', 'warrior', 'list', 'list', 'nullw'])
        b_index = [self.pilots.index(n) for n in self.bnodes]
        if mode == 'list' and not b_index:
            mode = 'warrior'
        pilot, warrior, field84 = -1, -1, r.choice([0, 1])
        if mode == 'warrior':
            field84, warrior, pilot = 0, r.randrange(len(self.pilots)), r.choice([-1, r.randrange(0, 4)])
        elif mode == 'list':
            field84, pilot, warrior = 1, r.randrange(len(b_index)), r.choice([-1, r.randrange(len(self.pilots))])
        elif mode == 'nullw':
            field84, pilot = 0, r.randrange(0, 4)
        deployed = r.choice([0, 1])
        o.u32(a + 0xb4, u(pilot)), o.u32(a + 0x250, self.pilots[warrior] if warrior >= 0 else 0), o.u32(a + 0x84, field84)
        o.u32(a + 0x78, deployed)
        p.probe_l20_pilot(i, pilot, warrior, field84, deployed)
        self.modes[i] = mode

    # --- the calls ---
    def ordinal(self, a, item):
        if item == 0:
            return -1
        for k, it in enumerate(self.mech_items(a)):
            if it == item:
                return k
        return 99

    def op(self, op, k, a=0, b=0, dest=-1):
        o = self.o
        block, bid, i = self.blocks[k]
        mech = self.mechs[i]
        port = self.dests[dest] if dest >= 0 else 0
        s = self.scratch
        o.write(s, bytes(32))
        if op in (0, 5, 6, 7):
            args = (port,)
        elif op in (1, 2, 3, 12, 13):
            args = (u(a),)
        elif op == 9:
            args = (o.r32(block + LISTS[a][0]), s32(o.r32(block + LISTS[a][1])))
        elif op == 10:
            args = (o.r32(block + LISTS[a][0]), b, s)
        elif op == 11:
            args = (o.r32(block + 0x4c4), a, s)
        elif op == 14:
            args = (o.r32(block + 0x4c4) if a else 0,)
        else:
            args = ()
        o.uc.reg_write(UC_X86_REG_FPSW, 0)
        ret = o.call(ADDRS[op], ecx=block, stack_args=args)
        out = (I32 * 8)()
        n = self.probe.probe_l20_call(op, bid, a, b, dest, out)
        got = list(out[:n])
        want = []
        if op in (10, 11):
            want = [self.ordinal(mech, ret), o.read(s, 1)[0]]
        elif op == 17:
            want = [s32(ret)]
        if got != want:
            self.fail(f'op {op} on block {k}: returns {got}, the original {want}')
        self.seen['calls'] += 1

    def drag(self, k, item, order, x, y):
        o = self.o
        block, bid, i = self.blocks[k]
        o.write(self.event_block, bytes(0x28))
        o.u32(self.event_block + 0x14, u(x)), o.u32(self.event_block + 0x18, u(y))
        s = self.scratch
        o.write(s, bytes(32))
        a = self.mechs[i]
        item_addr = list(self.mech_items(a))[item]
        o.uc.reg_write(UC_X86_REG_FPSW, 0)
        o.call(DRAG, ecx=block, stack_args=(item_addr, order, self.event_block, s, s + 4))
        out = (I32 * 8)()
        n = self.probe.probe_l20_drag(bid, item, order, x, y, out)
        got, want = list(out[:n]), [s32(o.r32(s)), s32(o.r32(s + 4))]
        if got != want:
            self.fail(f'the drag icon of item {item} on block {k}: returns {got}, the original {want}')
        self.seen['drags'] += 1

    # --- the compare ---
    def orig_l19(self):
        v = super().orig_l19()
        for b in range(len(self.blocks)):
            base = 50 * b
            if v[base] != self.blocks[b][2]:
                raise SystemExit('FAIL: the repair blocks\' dump is not 50 words each')
            for k in (0, 2, 4, 6, 8):
                v[base + 3 + k] = 0
            v[base + 13] = int(v[base + 13] != 0)
        return v

    def orig_l20(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        v = []
        for block, _, _ in self.blocks:
            v += [r(block + 0x4d0), r(block + 0x4d8), r(block + 0x4e0), r(block + 0x4e8), r(block + 0x4f0), int(o.r32(block + 0x4f4) != 0)]
            v += [int(o.r32(block + off) != 0) for off in (0x4cc, 0x4d4, 0x4dc, 0x4e4, 0x4ec)]
            for ptr, cnt in LISTS:
                v += [r(o.r32(block + ptr) + 4 * k) for k in range(r(block + cnt))]
            v += [r(o.r32(block + 0x4ec) + 4 * k) for k in range(r(block + 0x4f0))]
        for a in self.mechs:
            v += list(o.read(a + 0xc8, 0x170))
            v += [r(a + 0x240), r(a + 0x78)]
        v += [r(self.logistics + 0x2a0 + 8 * k) for k in range(12)]
        return v

    def check(self, what):
        o, p = self.o, self.probe
        out = (I32 * 40000)()
        n = p.probe_l20_dump(out)
        got, want = list(out[:n]), self.orig_l20()
        if got != want:
            k = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
            self.fail(f'{what}: the weapon lists and parts differ at {k} of {len(got)}/{len(want)}: port {got[max(0, k - 6):k + 6]}, '
                      f'original {want[max(0, k - 6):k + 6]}')
        buf = ctypes.create_string_buffer(0x80000)
        m = p.probe_l20_brief_read(buf, 0x80000)
        _, _, pixels = self.orig_pixels(o.r32(self.brief + 0x4ac))
        if buf.raw[:m] != pixels:
            self.fail(f'{what}: the briefing screen\'s pixels differ at {next((i for i in range(m) if buf.raw[i] != pixels[i]), None)}')
        for block, bid, _ in self.blocks:
            m = p.probe_l20_pane_read(bid, buf, 0x80000)
            _, _, pixels = self.orig_pixels(o.r32(o.r32(block + 0x4c4) + 0x4f4))
            if buf.raw[:m] != pixels:
                self.fail(f'{what}: block {bid}\'s pane differs at {next((i for i in range(m) if buf.raw[i] != pixels[i]), None)}')
            self.seen['panes'] += 1
        icon = o.r32(self.logistics + 0x189c)
        m = p.probe_l20_icon_read(buf, 0x80000)
        pixels = self.orig_pixels(o.r32(icon + 0x4ac))[2] if icon else b''
        if buf.raw[:m] != pixels:
            self.fail(f'{what}: the drag icon\'s pixels differ at {next((i for i in range(min(m, len(pixels))) if buf.raw[i] != pixels[i]), None)}')
        super().check(what)

    # --- a round ---
    def lists_of(self, k):
        block = self.blocks[k][0]
        return [s32(self.o.r32(block + cnt)) for _, cnt in LISTS]

    def shuffle(self, r, k):
        o, p = self.o, self.probe
        block, bid, i = self.blocks[k]
        counts = self.lists_of(k)
        pool = [a for a in range(4) if counts[a] >= 2]
        items = len(list(self.mech_items(self.mechs[i])))
        if not pool or items == 0:
            return
        which = r.choice(pool)
        n = counts[which]
        values = [s32(o.r32(o.r32(block + LISTS[which][0]) + 4 * j)) for j in range(n)]
        r.shuffle(values)
        flags = [r.choice([0, 0, 1, 2]) for _ in range(n)]
        base = sum(counts[:which])
        for j in range(n):
            o.u32(o.r32(block + LISTS[which][0]) + 4 * j, values[j])
            o.u32(o.r32(block + 0x4ec) + 4 * (base + j), flags[j])
        p.probe_l20_list(bid, which, (I32 * n)(*values), n, (I32 * n)(*flags))
        self.seen['lists'] += 1

    def step(self, r, rnd, step):
        o, p = self.o, self.probe
        k = r.randrange(len(self.blocks))
        block, bid, i = self.blocks[k]
        a = self.mechs[i]
        dest = r.choice([-1, -1, 0, 1])
        roll = r.random()
        if roll < 0.05:
            self.mp = 1 - self.mp
            o.u32(MPLAYER, 0x1000 if self.mp else 0)
            p.probe_l20_mplayer(self.mp)
        elif roll < 0.08:
            self.select(r)
        elif roll < 0.1:
            mark = r.choice([0, 1, 2])
            o.u32(a + 0x90, [0, 0x5000, 0x1234][mark])
            p.probe_l20_mechbox(i, mark)
        elif roll < 0.15:
            self.assign(i, r)
        elif roll < 0.2:
            which = r.choice([0, 1, 1, 2])
            o.u32(self.logistics + 0x4b4, [self.purchase, self.lab, self.brief][which])
            p.probe_l20_current(which)
        elif roll < 0.25:
            for slot in range(12):
                value = r.choice([-1, -1, r.randrange(len(self.blocks)), r.randrange(0, 3)])
                o.u32(self.logistics + 0x2a0 + 8 * slot, u(value))
                p.probe_l20_deployed(slot, value)
        elif roll < 0.3:
            self.shuffle(r, k)
        elif roll < 0.4:
            self.op(r.choice([1, 2, 3]), k, r.choice([-1, -1, -1, 0, 5]))
        elif roll < 0.5:
            self.op(0, k, dest=dest)
        elif roll < 0.58:
            op = r.choice([4, 6, 7, 17, 16, 15])
            if op == 16 and r.random() < 0.5:
                o.u32(self.lab + 0x4cc, a)
                p.probe_ivb_select(i)
            self.op(op, k, dest=dest)
        elif roll < 0.62:
            if self.modes[i] != 'nullw':
                self.op(5, k, dest=dest)
            else:
                self.op(6, k, dest=dest)
        elif roll < 0.68:
            self.op(8, k)
        elif roll < 0.73:
            self.op(9, k, r.randrange(4))
        elif roll < 0.8:
            counts = self.lists_of(k)
            pool = [a_ for a_ in range(4) if counts[a_] > 0]
            if pool:
                which = r.choice(pool)
                self.op(10, k, which, r.randrange(counts[which]))
            self.op(11, k, r.randrange(0, sum(counts) + 5))
        elif roll < 0.87:
            self.op(r.choice([12, 12, 13]), k, r.choice([-1, 0, 1, 3, 8, 20, r.randrange(0, 200)]))
            self.seen['repairs'] += 1
        elif roll < 0.95:
            self.op(14, k, r.choice([0, 1]))
        else:
            items = []
            for at, item in enumerate(self.mech_items(a)):
                form = struct.unpack_from('<i', self.masters, o.read(item, 1)[0] * 0x84 + 8)[0]
                # the copy picked up leaves the mech: never the engine's (the engine slider's left-out case)
                if form not in (4, 8, 9) and o.r32(item + 0x38):
                    items.append((at, item))
            if items and self.round_drags < 4:
                self.round_drags += 1
                at, item = r.choice(items)
                stats = list(self.item_stats(item))
                # the copy picked up is the last of its item's list now and then (the search for it walks the whole list)
                stat = stats[-1] if r.random() < 0.4 else r.choice(stats)
                self.drag(k, at, o.r32(stat + 0x14), r.randrange(0, 640), r.randrange(0, 480))
                self.op(8, k)

    def run(self, r, rnd):
        self.round_drags = 0
        self.build(r)
        self.dests = []
        for _ in range(2):
            self.new_dest(r, r.choice([0x19a, 0x1b0]), r.choice([0x70, 0x80]))
        self.check(f'round {rnd}: built')
        for _ in range(12):
            self.op(r.choice([12, 12, 13]), r.randrange(len(self.blocks)), r.randrange(1, 60))
            self.seen['repairs'] += 1
        self.check(f'round {rnd}: repaired')
        for step in range(r.randrange(120, 200)):
            self.step(r, rnd, step)
            self.check(f'round {rnd} step {step}')
        self.corners(r, rnd)
        self.seen['rounds'] += 1

    def corners(self, r, rnd):
        o, p = self.o, self.probe
        k = r.randrange(len(self.blocks))
        block, bid, i = self.blocks[k]
        a = self.mechs[i]
        # each location the only one damaged, then a point repaired: the repair goes to it
        for base, count, first, op in ((0x100, 8, 0, 13), (0xc9, 11, 1, 12)):
            for loc in range(first, count):
                for n in range(count):
                    whole = o.read(a + base + 2 * n, 1)[0]
                    now = 0 if n == loc else whole
                    o.write(a + base + 2 * n + 1, bytes([now]))
                    p.probe_l19_part(i, base + 2 * n + 1, now)
                self.op(op, k, 1)
                self.check(f'round {rnd}: location {loc} at {base:#x} repaired')
        # the engine hit more than 3 times
        for at, item in enumerate(self.mech_items(a)):
            if o.read(item, 1)[0] in self.four:
                for n, stat in enumerate(self.item_stats(item)):
                    hit = r.choice([4, 9, 200])
                    o.write(stat + 1, bytes([hit]))
                    p.probe_l19_hit(i, at, n, hit)
                self.op(1, k, -1)
                self.check(f'round {rnd}: the engine slider past 3 hits')
                break
        # each inventory on the briefing screen and on its card, the weapons' tonnage bar drawn
        o.u32(MPLAYER, 0)
        p.probe_l20_mplayer(0)
        for kk, (_, _, j) in enumerate(self.blocks):
            weapons = struct.unpack('<f', o.read(self.mechs[j] + 0xb0, 4))[0]
            if weapons > 0:
                free = weapons / r.choice([0.5, 0.75, 0.9])
                o.write(self.mechs[j] + 0xac, struct.pack('<f', free))
                p.probe_l20_free(j, free)
            for scroll in (1, 0):
                self.op(14, kk, scroll)
                self.check(f'round {rnd}: block {kk}\'s inventory, scroll pane {scroll}')
        # the network game: the inventory of a mech in the shown briefing box, and in another
        o.u32(MPLAYER, 0x1000)
        p.probe_l20_mplayer(1)
        for kk, (_, _, j) in enumerate(self.blocks):
            for mark in (1, 2):
                o.u32(self.mechs[j] + 0x90, [0, 0x5000, 0x1234][mark])
                p.probe_l20_mechbox(j, mark)
                self.op(14, kk, r.choice([0, 1]))
            o.u32(self.mechs[j] + 0x90, 0)
            p.probe_l20_mechbox(j, 0)
        self.check(f'round {rnd}: the inventories in the network game')
        # the mech undeployed from its slot, with the network game on and off
        for mp in (1, 0):
            o.u32(MPLAYER, 0x1000 if mp else 0)
            p.probe_l20_mplayer(mp)
            slot = r.randrange(1, 12)
            value = s32(o.r32(block + 0x4bc))
            for n, v in ((0, value + 1), (slot, value)):
                o.u32(self.logistics + 0x2a0 + 8 * n, u(v))
                p.probe_l20_deployed(n, v)
            warrior = o.r32(a + 0x250)
            o.u32(a + 0x78, 1)
            p.probe_l20_pilot(i, s32(o.r32(a + 0xb4)), self.pilots.index(warrior) if warrior else -1, s32(o.r32(a + 0x84)), 1)
            self.op(15, k)
            self.check(f'round {rnd}: undeployed from slot {slot}, the network game {mp}')
        # the bar and every block's pilot on the lab's pane and on a port
        for kk, (_, _, j) in enumerate(self.blocks):
            for op in (0, 4, 5, 6) if self.modes[j] != 'nullw' else (0, 4, 6):
                for dest in (-1, 0):
                    self.op(op, kk, dest=dest)
            self.check(f'round {rnd}: block {kk}\'s bar and pilot on the pane and a port')
        o.u32(MPLAYER, 0x1000 if self.mp else 0)
        p.probe_l20_mplayer(self.mp)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 251)
    t = L20()
    try:
        for rnd in range(rounds):
            t.run(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the mech lab\'s repair blocks, part 2, {rounds} rounds ({s["calls"]} calls, {s["lists"]} shuffled lists, '
                 f'{s["repairs"]} repairs, {s["drags"]} drag icons, {s["panes"]} pane compares, {s["ports"]} port compares, '
                 f'{s["screens"]} screen compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
