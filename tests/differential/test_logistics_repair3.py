"""The mech lab's repair block, part 3 (logistics\\mrblock.cpp, docs/logistics.md, L21): MechRepairBlock::handleEvent against the
original x86 running the real function, on test_logistics_repair2.py's world (every mech has a real repair block made by the
original's init; the lab, the ticker, the lists and the screens are the invblock test's).

    python3 -I tests/differential/test_logistics_repair3.py [rounds] [seed]   (eight rounds of 200 to 300 steps by default)

Each round makes that world, then plays gestures on random blocks: a press (left down or right down) somewhere on the block (the
pilot's picture, the mech's picture, a slider's handle, the repair and refit buttons, the weapon list), some moves (the mouse over
the list, the mech's picture or off both: the info panel; the sliders dragged; the drag icon), and a release (left or right up)
inside or outside the lab's list. Also keys (the parent's forwarding), the tooltip rectangles, the network game on or off, the
screen the logistics shows, another mech selected, and random resource points. A quarter of the gestures are corners: presses on
the list's scroll bar and at each bound handleEvent tests (and one past it), pilots dragged and dropped on the lab's list, its
edges or another block, the sliders with the engine hit 0 to 3 times and the points short of a repair, the mech deployed and the
network game turned on after the press, and objectDrag's lastY set to a slider it doesn't name. The world adds blocks with a
parent (toggled), mechs with no box or a box with no parent, mechs with descriptions and mechs in the deployment slots. What the
original's calls into the dialogs, RepairScreen (selectMech, removeMechFromList), the sounds, the pilots' speech and UpdateDisplay
do is logged, and after every event the log, the drag globals, the resource points, the grabbed object, the drag icon, the mechs,
the lists, the ticker's text, every pixel and the logistics heap are compared.

World rules: every weapon of two parts has its partner in its mech's list (the original takes the partner's count below zero and
overruns the weapon lists) and no partner is an engine (the weapon picked up takes the engine's item, and drawButtons reads the
freed engine stat), the shop lists every part a mech carries (the original reads the null shop item), a pilot with nobody behind
it is not given and no pilot is given to two mechs (the original reads the null warrior), a mech given a pilot from the list has
no warrior of its own (dropping the pilot leaves pilot -1, and 0x71b3e0 names pilot-1.tga), no pilot ranks past 3 (a mech
dropped on the pane redraws the pilots' inventory blocks, whose rank text past 3 is the original's uninitialized stack,
0x006d6080), a mech with no box or a box with no parent is in no deployment slot (undeployMech reads null, 0x7162f9), and no
press on a block's list in the network game (the test's mechs are not in the network game's list, so setInventory returns at
0x71c8ff and the lists go stale after a pick-up). A round ends where the original still reads a null or overruns a weapon list
(counted as abandoned); gui_logistics_l21_guards (ASan) has the port's guards for those.
"""
import collections
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_invblock as bl  # noqa: E402
import test_logistics_repair2 as l20  # noqa: E402
from original import finish  # noqa: E402
from heaps import s32  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from unicorn import UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_FPSW  # noqa: E402


_create_string_buffer = ctypes.create_string_buffer
# The screens' check reads each port into 256 KB; the lab's inventory list grows past that as the drops add items.
ctypes.create_string_buffer = lambda n, *a: _create_string_buffer(0x100000 if n == 0x40000 else n, *a)


class WorldBroke(Exception):
    pass

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
HANDLE_EVENT = 0x00716350
REMOVE_FROM_LIST, UPDATE_DISPLAY, REFIT_TEXT, SET_EXEC = 0x00707cf0, 0x0061e2e0, 0x006e0fd0, 0x00615880
G = dict(dragging=0x00808698, iconX=0x0080869c, iconY=0x008086a0, pressed=0x008086a8, mechDrag=0x008086ac, itemDrag=0x008086b0,
         sliderDrag=0x008086b4, selected=0x008086b8, refitDown=0x008086bc, itemHit=0x008086c0, itemIndex=0x0079fff8,
         lastX=0x007aa988, lastY=0x007aa98c)
ORDER, MASTER_ID, GLOBAL_BLOCK = 0x0080868c, 0x0080868d, 0x00808694
SIGS = {
    'probe_l21_setup': ([], None), 'probe_l21_reset': ([I32], None), 'probe_l21_points': ([I32], None), 'probe_l21_costs': ([I32] * 3, None), 'probe_l21_desc': ([S, S], None),
    'probe_l21_event': ([I32] * 5, None), 'probe_l21_dump': ([PI32], I32), 'probe_l21_ticker': ([S], I32),
    'probe_l21_parent': ([I32, I32], None), 'probe_l21_box': ([I32, I32], None), 'probe_l21_mechdesc': ([I32, I32], None),
    'probe_l21_lasty': ([I32], None), 'probe_l21_engine_min': ([I32, I32], None),
}
MECH_DESC = 0x006ed790
# 0x716350's compares, block-relative, each side of each
EDGE_X = [-1, 0, 1, 99, 100, 101, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 299, 300, 301]
EDGE_Y = [-1, 0, 2, 3, 0x12, 0x13, 0x16, 0x17, 0x26, 0x27, 0x1c, 0x1d, 0x35, 0x36, 0x3d, 0x3e, 0x4a, 0x4b, 0x52, 0x53, 0x5f, 0x60,
          0x67, 0x68, 0x6c, 0x6d, 0x6e, 0x6f, 0x70, 0x71]
TIPS = [(1, 0x1c, 0x6a, 0x6c), (0x72, 5, 0x7a, 0x6a), (0x88, 2, 0xd2, 5), (0xea, 3, 299, 0x12), (0xea, 0x17, 299, 0x26),
        (0xea, 0x37, 299, 0x3f), (0xea, 0x4c, 299, 0x54), (0xea, 0x61, 299, 0x69), (0x134, 6, 0x195, 0xf), (0x134, 0x11, 0x195, 0x69),
        (0x81, 6, 0xe6, 0x6c)]


class L21(l20.L20):
    LENGTHS = {**l20.L20.LENGTHS, 47: 2, 48: 1, 81: 2, 82: 1}
    HIGH_RANKS = False

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        made_desc = random.Random(2521)
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        p.probe_l21_setup()
        # no two-part weapon's partner is an engine: picking the weapon up takes its partner's item off the mech (0x71ee40 calls
        # removeItem 0x6e80a0), and drawButtons then reads the block's engine stat (+0x580) from the freed item
        form = lambda m: struct.unpack_from('<i', self.masters, m * 0x84 + 8)[0]  # noqa: E731
        for m in range(255):
            at = m * 0x84 + 0x65
            if form(m) in (8, 9) and form(self.masters[at]) == 4:
                self.masters[at] = next((n for n in range(self.masters[at] + 1, 256) if form(n) != 4), 0)
        o.write(o.r32(l20.l19.MASTER_LIST), bytes(self.masters))
        p.probe_l17_masters(256, bytes(self.masters))
        os.chdir(self.art_dir.name)
        lines = ['FITini']
        self.long_desc = []
        for k in range(256):
            if made_desc.random() < 0.8:
                text = ''.join(made_desc.choice('abc xyz') for _ in range(made_desc.randrange(0, 40)))
                lines += ['', f'[Desc{k}]', 'st DescString="%s"' % text]
                if len(text) >= 12:
                    self.long_desc.append(k)
        (Path(self.art_dir.name) / 'desc.fit').write_bytes(('\r\n'.join(lines + ['FITend']) + '\r\n').encode())
        o.write(0x007942ec, b'\0')
        o.write(0x00797804, b'desc.fit\0')
        p.probe_l21_desc(b'', b'desc.fit')
        made = random.Random(252)
        for k in range(40):
            l20.l19.tga(Path(self.art_dir.name) / 'logart' / f'pilot{k:02d}.tga', 0x1c, 0x1c, made)
        self.seen.update(events=0, presses=0, drops=0, moves=0, keys=0)
        o.stub_function(REMOVE_FROM_LIST, lambda o_: (self.log.extend([47, self.mech_id(o_.arg(0))]), 0)[1], 4)
        o.stub_function(UPDATE_DISPLAY, lambda o_: (self.log.extend([48]), 0)[1], 0)
        o.stub_function(REFIT_TEXT, lambda o_: (self.log.extend([81, self.hash_at(o_.arg(0))]), 0)[1], 4)
        o.stub_function(SET_EXEC, lambda o_: (self.log.extend([82]), 0)[1], 4)
        fake = o.alloc(0x40)
        o.write(fake, bytes(0x40))
        self.x_callback = o.alloc(32)
        o.stub_function(self.x_callback, lambda o_: fake, 0)
        o.u32(self.button_vt + 0x144, self.x_callback)
        # a mech's message to its parent is a no-op in the original's world; keys go to the block's own parent when it has one
        self.points = 0
        self.coverage = collections.Counter()
        self.entered = []
        from unicorn import UC_HOOK_CODE
        names = {0x71ad30: 'setBar', 0x7191b0: 'drawBackground', 0x719630: 'drawButtons', 0x71a370: 'drawArmorSlider', 0x719a50: 'drawDamageDiagram',
                 0x71a8b0: 'drawInventory', 0x7162a0: 'undeploy', 0x719db0: 'drawBR', 0x71f3e0: 'debug1'}
        for addr, nm in names.items():
            o.uc.hook_add(UC_HOOK_CODE, lambda uc, a, size, ud, n=nm: self.entered.append(n), begin=addr, end=addr)

    # --- the world ---
    def build(self, r):
        super().build(r)
        o, p, lg = self.o, self.probe, self.logistics
        for slot, off in ((4, 0x1108), (6, 0x1110)):
            port, pixels = self.new_port(r, 0x40, 0xe)
            o.u32(lg + off, port)
            p.probe_l19_port(slot, 0x40, 0xe, pixels)
        for t in l20.l19.NAMES:
            if t >= 8:
                data = bl.lab.shape_table(r)
                a = o.alloc(len(data) + 8)
                o.write(a, data)
                o.u32(lg + 0x5fc + 4 * t, a)
                p.probe_lab_shapes(0, t, data, len(data))
        for i, a in enumerate(self.mechs):
            lst = o.r32(a + 0x8c)
            have = {o.read(item, 1)[0] for item, _ in self.mitems[i]}
            for item, _ in list(self.mitems[i]):
                mid = o.read(item, 1)[0]
                form = struct.unpack_from('<i', self.masters, mid * 0x84 + 8)[0]
                partner = self.masters[mid * 0x84 + 0x65]
                if form in (8, 9) and partner not in have:
                    have.add(partner)
                    count = 3
                    hits = bytes(r.choice([0, 0, 0, 1, 2]) for _ in range(count))
                    sids = bytes(r.sample(range(256), count))
                    node = self.heap_alloc(0x48)
                    o.write(node, bytes([partner])), o.u32(node + 0x2c, count)
                    prev = 0
                    for k in range(count):
                        stat = self.heap_alloc(0x1c)
                        o.write(stat, bytes([sids[k], hits[k]]))
                        o.u32(prev + 0x18 if prev else node + 0x38, stat)
                        prev = stat
                    o.u32(self.mitems[i][-1][0] + 0x44, node)
                    o.u32(lst + 4, o.r32(lst + 4) + 1)
                    p.probe_l19_item(i, partner, count, count, hits, sids)
                    self.mitems[i].append((node, count))
        head = o.r32(lg + 0x214)
        tails = {}
        node = o.r32(head)
        while node:
            tails[head] = node
            node = o.r32(node + 0x44)
        wanted = sorted({o.read(item, 1)[0] for a in self.mechs for item in self.mech_items(a)})
        for mid in wanted:
            count = r.choice([0, 0, 1, 2, 5])
            self.make_item([mid, count, r.randrange(0, l20.l17.ICONS), -1, s32(o.r32(head + 4))], tails, head)
        refit = o.alloc(0x4f4)
        o.write(refit, bytes(0x4f4))
        for off in (0x4d8, 0x4dc):
            button = o.alloc(0x500)
            o.write(button, bytes(0x500))
            o.u32(button, self.button_vt)
            o.u32(refit + off, button)
        o.u32(lg + 0x18b0, refit)
        button = o.alloc(0x500)
        o.write(button, bytes(0x500))
        o.u32(button, self.button_vt)
        o.u32(self.reusable_dlg + 0x4dc, button)
        if not hasattr(self, 'parent_obj'):
            self.parent_obj = o.alloc(0x500)
            o.write(self.parent_obj, bytes(0x500))
            o.call(l20.bl.tw.OBJ_CTOR, ecx=self.parent_obj)
        self.parented = False
        boxless = set()
        for i, a in enumerate(self.mechs):
            if r.random() < 0.1:
                mode = r.choice([0, 1])
                o.u32(a + 0x24c if mode == 0 else o.r32(a + 0x24c) + 0x474, 0)
                p.probe_l21_box(i, mode)
                boxless.add(i)
            if r.random() < 0.5:
                # a description of 12 characters or more: a shorter one's block is under 16 bytes, heap_overrun's sign
                index = r.choice(self.long_desc)
                o.u32(a + 0x40, index)
                o.call(MECH_DESC, ecx=a, stack_args=(0,))
                p.probe_l21_mechdesc(i, index)
        # a mech with no box, or a box with no parent, undeployed from its slot: the original reads null (0x7162f9)
        rows = [i for _, _, i in self.blocks if i not in boxless] or [-1]
        free = [v for v in rows if v >= 0]
        for n in range(12):
            v = free.pop(r.randrange(len(free))) if free and r.random() < 0.3 else -1
            o.u32(lg + 0x2a0 + 8 * n, u(v))
            p.probe_l20_deployed(n, v)
        self.reset(r)

    def reset(self, r):
        o, p = self.o, self.probe
        for addr in G.values():
            o.u32(addr, 0)
        o.write(ORDER, bytes(2))
        o.u32(GLOBAL_BLOCK, 0)
        costs = [r.choice([1, 2, 5, 10, 25]) for _ in range(3)]
        for off, cost in zip((0x494, 0x498, 0x49c), costs):
            o.u32(self.logistics + off, cost)
        p.probe_l21_costs(*costs)
        self.points = r.choice([0, 50, 400, 2000, 100000, r.randrange(0, 5000)])
        o.u32(bl.RESOURCE, self.points)
        p.probe_l21_reset(self.points)

    def assign(self, i, r):
        o, p = self.o, self.probe
        a = self.mechs[i]
        b_index = [self.pilots.index(n) for n in self.bnodes]
        mode = r.choice(['none', 'warrior', 'list', 'list'] if b_index else ['none', 'warrior'])
        pilot, warrior, field84 = -1, r.randrange(len(self.pilots)), 0
        # one mech to a pilot, as the lab assigns them: a pilot shared by two mechs leaves one pointing past the list after the
        # other's pilot is dropped (0x6fb3e0 shifts both), and the original reads the null warrior
        taken = {s32(self.o.r32(m + 0xb4)) for j, m in enumerate(self.mechs) if j != i}
        left = [n for n in range(len(b_index)) if n not in taken]
        if mode == 'warrior':
            field84, warrior, pilot = 0, r.randrange(len(self.pilots)), r.choice([-1] + left)
        elif mode == 'list':
            if left:
                # no warrior of its own: a list pilot dropped leaves pilot -1 with field84 1, and 0x71b3e0 then names pilot-1.tga
                field84, pilot, warrior = 1, r.choice(left), -1
        deployed = r.choice([0, 1])
        o.u32(a + 0xb4, u(pilot)), o.u32(a + 0x250, self.pilots[warrior] if warrior >= 0 else 0), o.u32(a + 0x84, field84)
        o.u32(a + 0x78, deployed)
        p.probe_l20_pilot(i, pilot, warrior, field84, deployed)
        self.modes[i] = mode

    # --- positions ---
    def vslot(self, obj, slot, *args):
        return self.o.call(self.o.r32(self.o.r32(obj) + slot), ecx=obj, stack_args=args)

    def gxy(self, obj):
        return s32(self.vslot(obj, 0x38)), s32(self.vslot(obj, 0x3c))

    def list_box(self, block):
        pane = self.vslot(block, 0x8c, 0)
        x, y = self.gxy(pane)
        return x, y, s32(self.vslot(pane, 0xc)), s32(self.vslot(pane, 0x10))

    def pilot_gone(self, k):
        # a pilot index past the list: the original reads or writes the null warrior (the port guards it, FIX (A))
        o = self.o
        pilot = s32(o.r32(self.mechs[self.blocks[k][2]] + 0xb4))
        count, node = 0, o.r32(o.r32(self.logistics + 0x1c0))
        while node:
            count += 1
            node = o.r32(node + 0xc)
        return pilot >= count

    def event(self, k, typ, lx, ly, key=0, absolute=None):
        o = self.o
        if self.pilot_gone(k):
            return
        block, bid, _ = self.blocks[k]
        gx, gy = self.gxy(block)
        x, y = (lx + gx, ly + gy) if absolute is None else absolute
        if self.mp and typ in (1, 3):
            # the test's mechs are not in the network game's list, so setInventory returns at 0x71c8ff and a pick-up there
            # leaves the block's lists stale: the next move over the list reads past them (0x71c0cf)
            bx, by, bw, bh = self.list_box(block)
            if bx < x < bx + bw and by < y < by + bh:
                return
        ev = o.alloc(0x28)
        o.write(ev, bytes(0x28))
        o.u32(ev, typ), o.u32(ev + 0x14, u(x)), o.u32(ev + 0x18, u(y))
        o.write(ev + 0xe, bytes([key]))
        o.uc.reg_write(UC_X86_REG_FPSW, 0)
        self.last = (k, typ, lx, ly, key, x, y)
        before = [s32(o.r32(G[name])) != 0 for name in ('itemDrag', 'mechDrag', 'sliderDrag', 'dragging')]
        start = len(self.log)
        self.entered.clear()
        cond0 = [o.r32(a + 0x240) for a in self.mechs]
        try:
            o.call(HANDLE_EVENT, ecx=block, stack_args=(ev,))
        except UcError:
            raise WorldBroke()
        except (Fail, SystemExit) as e:
            if 'called Fatal' not in str(e):
                raise
            raise WorldBroke()
        codes = []
        j = start
        while j < len(self.log):
            codes.append(self.log[j])
            j += self.LENGTHS.get(self.log[j], 1)
        after = [s32(o.r32(G[name])) != 0 for name in ('itemDrag', 'mechDrag', 'sliderDrag', 'dragging')]
        self.trace = (before, after, codes, cond0, [o.r32(a + 0x240) for a in self.mechs], list(self.entered))
        self.coverage[(typ, tuple(before), tuple(after), tuple(sorted(set(codes))))] += 1
        if self.heap_overrun():
            raise WorldBroke()
        self.probe.probe_l21_event(bid, typ, x, y, key)
        self.seen['events'] += 1
        self.check(f'event {self.last} before/after/log {self.trace}')

    def heap_overrun(self):
        # a weapon list written past its end (a two-part weapon taken off a mech with no copy of its partner) leaves a block of under
        # 16 bytes in the original's heap: what the freed blocks around it hold then differs between the two sides
        r32 = self.o.r32
        heap = self.lheap[0]
        at, end = r32(heap + 0x1c), r32(heap + 0x20)
        while at < end:
            n = r32(at)
            if n & ~1 == 0:
                return False
            if (n & ~1) < 0x10:
                return True
            at += n & ~1
        return False

    def points_at(self, r, k):
        block, _, i = self.blocks[k]
        o = self.o
        lx, ly, w, h = self.list_box(block)
        gx, gy = self.gxy(block)
        mech_w, mech_h = s32(self.vslot(block, 0xc)), s32(self.vslot(block, 0x10))
        slider = [s32(o.r32(block + off)) for off in (0x508, 0x540, 0x578)]
        where = r.choice(['pilot', 'mech', 'armor', 'internal', 'engine', 'repair', 'refit', 'list', 'list', 'tip', 'any', 'out', 'info'])
        if where == 'pilot':
            return r.randrange(-2, 104), r.randrange(0x1a, 0x70)
        if where == 'mech':
            return r.randrange(-2, 0xea), r.randrange(-2, mech_h + 2)
        if where in ('armor', 'internal', 'engine'):
            n = ('armor', 'internal', 'engine').index(where)
            return slider[n] + r.randrange(-4, 9), (0x36, 0x4b, 0x60)[n] + r.randrange(-1, 9)
        if where == 'repair':
            return r.randrange(0xe8, 0x12e), r.randrange(0x15, 0x28)
        if where == 'refit':
            return r.randrange(0xe8, 0x12e), r.randrange(1, 0x14)
        if where == 'list':
            return lx - gx + r.randrange(-2, w + 3), ly - gy + r.randrange(-2, h + 3)
        if where == 'tip':
            left, top, right, bottom = r.choice(TIPS)
            return r.randrange(left - 1, right + 1), r.randrange(top - 1, bottom + 1)
        if where == 'info':
            return lx - gx - r.randrange(1, 40), r.randrange(0, 0x40)
        if where == 'out':
            return r.randrange(-60, 700), r.randrange(-60, 520)
        return r.randrange(-8, mech_w + 8), r.randrange(-8, mech_h + 8)

    # --- a gesture ---
    def gesture(self, r):
        k = r.randrange(len(self.blocks))
        if r.random() < 0.92:
            self.o.u32(self.lab + 0x4cc, self.mechs[self.blocks[k][2]])
            self.probe.probe_ivb_select(self.blocks[k][2])
        if r.random() < 0.25:
            self.scenario(r, k)
            return
        press = r.choice([1, 3])
        lx, ly = self.points_at(r, k)
        mode = r.random()
        if mode < 0.2:
            n = r.randrange(3)
            slider = s32(self.o.r32(self.blocks[k][0] + (0x508, 0x540, 0x578)[n]))
            lx, ly = slider + r.randrange(-1, 5), (0x36, 0x4b, 0x60)[n] + r.randrange(0, 6)
            press = 1
        elif mode < 0.45:
            box = self.list_box(self.blocks[k][0])
            gx, gy = self.gxy(self.blocks[k][0])
            lx, ly = box[0] - gx + r.randrange(2, max(3, box[2] - 14)), box[1] - gy + r.randrange(0, box[3])
            press = 1
        self.event(k, press, lx, ly)
        self.seen['presses'] += 1
        for _ in range(r.choice([0, 1, 2, 3])):
            if mode < 0.2:
                lx += r.randrange(-12, 13)
            elif r.random() < 0.5:
                lx, ly = self.points_at(r, k)
            else:
                lx, ly = lx + r.randrange(-30, 31), ly + r.randrange(-30, 31)
            self.event(k, 7, lx, ly)
            self.seen['moves'] += 1
        if r.random() < 0.85:
            lx, ly = self.points_at(r, k) if r.random() < 0.6 else (lx, ly)
            self.event(r.choice([k, k, k, r.randrange(len(self.blocks))]), r.choice([6, 4, 6]), lx, ly)
            self.seen['drops'] += 1

    def set_mp(self, v):
        self.mp = v
        self.o.u32(l20.MPLAYER, 0x1000 if v else 0)
        self.probe.probe_l20_mplayer(v)

    def set_deployed(self, i, v):
        o = self.o
        a = self.mechs[i]
        o.u32(a + 0x78, v)
        warrior = o.r32(a + 0x250)
        index = self.pilots.index(warrior) if warrior in self.pilots else -1
        self.probe.probe_l20_pilot(i, s32(o.r32(a + 0xb4)), index, o.r32(a + 0x84), v)

    def set_points(self, v):
        self.points = v
        self.o.u32(bl.RESOURCE, v)
        self.probe.probe_l21_points(v)

    def pane_point(self, r):
        pane = self.o.r32(self.lab + 0x4c4)
        x, y = self.gxy(pane)
        w, h = s32(self.vslot(pane, 0xc)), s32(self.vslot(pane, 0x10))
        return (r.choice([x - 1, x, x + 1, x + w - 0xe, x + w - 0xd, x + w - 0xc, x + w // 2]),
                r.choice([y - 1, y, y + 1, y + h - 1, y + h, y + h + 1, y + h // 2]))

    def drop(self, r, k, lx, ly):
        typ = r.choice([4, 6, 6])
        where = r.choice(['here', 'pane', 'pane', 'other'])
        if where == 'pane':
            self.event(k, typ, 0, 0, absolute=self.pane_point(r))
        elif where == 'other':
            j = r.randrange(len(self.blocks))
            self.event(j, typ, *self.points_at(r, j))
        else:
            self.event(k, typ, lx, ly)
        self.seen['drops'] += 1

    def scenario(self, r, k):
        o, p = self.o, self.probe
        block, bid, i = self.blocks[k]
        a = self.mechs[i]
        what = r.choice(['bar', 'bar', 'edge', 'edge', 'pilot', 'pilot', 'slider', 'slider', 'repair'])
        deploy = r.random() < 0.3
        mp = self.mp
        lx, ly, press = 0, 0, r.choice([1, 3])
        if what in ('slider', 'repair'):
            for at, item in enumerate(self.mech_items(a)):
                if o.read(item, 1)[0] in self.four:
                    for n, stat in enumerate(self.item_stats(item)):
                        hit = r.choice([0, 1, 2, 3])
                        o.write(stat + 1, bytes([hit]))
                        p.probe_l19_hit(i, at, n, hit)
                    # +0x57c: the slider's left end, set by init (0x715f20) from the hits then
                    least = r.choice([0x127, 0x113, 0xff, 0xeb])
                    o.u32(block + 0x57c, least)
                    p.probe_l21_engine_min(bid, least)
                    try:
                        self.op(1, k, -1)
                    except UcError:
                        raise WorldBroke()
                    break
            cost = s32(o.r32(self.logistics + r.choice([0x494, 0x498, 0x49c])))
            self.set_points(r.choice([0, cost - 1, cost, 2 * cost + 1, 3 * cost, 100000]))
        if what == 'bar':
            box = self.list_box(block)
            gx, gy = self.gxy(block)
            lx = box[0] - gx + box[2] - r.randrange(0, 15)
            ly = box[1] - gy + r.choice([-2, -1, 0, 1, box[3] // 2, box[3] - 1, box[3], box[3] + 1, box[3] + 2])
            # the strip forwards to the list's scroll bar (0x71687d), which takes only the left button, on the selected mech
            press = 1 if r.random() < 0.8 else 3
            if r.random() < 0.8:
                o.u32(self.lab + 0x4cc, a)
                p.probe_ivb_select(i)
        elif what == 'edge':
            sliders = [s32(o.r32(block + off)) for off in (0x508, 0x540, 0x578)]
            lx = r.choice(EDGE_X + [s + d for s in sliders for d in (-3, -2, 6, 7)])
            ly = r.choice([-2, -1]) if r.random() < 0.3 else r.choice(EDGE_Y + [0x71, 0x72] * 3)
        elif what == 'pilot':
            lx, ly = r.randrange(1, 100), r.choice([r.randrange(0x1d, 0x6d), 0x6c, 0x6d, 0x6e])
            press = r.choice([1, 3, 3])
        elif what == 'slider':
            n = r.choice([0, 1, 2, 2])
            slider = s32(o.r32(block + (0x508, 0x540, 0x578)[n]))
            lx, ly, press = slider + r.randrange(-1, 5), (0x36, 0x4b, 0x60)[n] + r.randrange(0, 6), 1
        else:
            lx, ly, press = r.randrange(0xea, 300), r.choice([r.randrange(0x17, 0x27), r.randrange(3, 0x13)]), 1
        if deploy:
            self.set_deployed(i, 1)
        self.event(k, press, lx, ly)
        self.seen['presses'] += 1
        if deploy:
            self.set_mp(1)
        if what == 'slider' and r.random() < 0.15:
            v = r.choice([3, -1])
            o.u32(G['lastY'], u(v))
            p.probe_l21_lasty(v)
        for _ in range(r.choice([0, 1, 2, 3])):
            if what == 'slider':
                lx = r.randrange(0xd0, 0x135)
            else:
                lx, ly = lx + r.randrange(-20, 21), ly + r.randrange(-20, 21)
            self.event(k, 7, lx, ly)
            self.seen['moves'] += 1
        if what == 'pilot' and r.random() < 0.2:
            self.assign(i, r)
        self.drop(r, k, lx, ly)
        if deploy:
            self.set_mp(mp)

    def step(self, r, rnd, step):
        o, p = self.o, self.probe
        extra = r.random()
        if extra < 0.03:
            self.parented = not self.parented
            for block, bid, _ in self.blocks:
                o.u32(block + 0x474, self.parent_obj if self.parented else 0)
                p.probe_l21_parent(bid, int(self.parented))
        elif extra < 0.05:
            v = r.choice([0, 1, 2, 3, -1])
            o.u32(G['lastY'], u(v))
            p.probe_l21_lasty(v)
        roll = r.random()
        if roll < 0.04:
            self.mp = 1 - self.mp
            o.u32(l20.MPLAYER, 0x1000 if self.mp else 0)
            p.probe_l20_mplayer(self.mp)
        elif roll < 0.1:
            self.select(r)
        elif roll < 0.14:
            which = r.choice([0, 1, 1, 1, 2])
            o.u32(self.logistics + 0x4b4, [self.purchase, self.lab, self.brief][which])
            p.probe_l20_current(which)
        elif roll < 0.2:
            self.points = r.choice([0, 30, 600, 90000, r.randrange(0, 4000)])
            o.u32(bl.RESOURCE, self.points)
            p.probe_l21_points(self.points)
        elif roll < 0.26:
            self.assign(r.randrange(len(self.blocks)), r)
        elif roll < 0.3:
            k = r.randrange(len(self.blocks))
            self.event(k, r.choice([8, 9]), r.randrange(0, 300), r.randrange(0, 120), r.choice([0, 0, 65]))
            self.seen['keys'] += 1
        elif roll < 0.36:
            k = r.randrange(len(self.blocks))
            lx, ly = self.points_at(r, k)
            self.event(k, 7, lx, ly)
            self.seen['moves'] += 1
        else:
            self.gesture(r)

    def run(self, r, rnd):
        self.round_drags = 0
        self.build(r)
        self.dests = []
        for _ in range(2):
            self.new_dest(r, r.choice([0x19a, 0x1b0]), r.choice([0x70, 0x80]))
        self.select(r)
        self.check(f'round {rnd}: built')
        for step in range(r.randrange(200, 300)):
            self.step(r, rnd, step)
        self.compare_heap(self.lheap, 'logisticsHeap', f'round {rnd}: the end')
        self.seen['heaps'] += 1
        self.seen['rounds'] += 1

    # --- the compare ---
    def orig_l21(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        v = [r(G[k]) for k in ('dragging', 'iconX', 'iconY', 'pressed', 'mechDrag', 'itemDrag', 'sliderDrag', 'selected', 'refitDown',
                               'itemHit', 'itemIndex')]
        v += [o.read(ORDER, 1)[0], o.read(MASTER_ID, 1)[0], r(G['lastX']), r(G['lastY']), r(bl.RESOURCE)]
        o_app = o.r32(l20.bl.tw.APPLICATION)
        v += [int(o_app != 0 and o.r32(o_app + 0xaa0) != 0)]
        icon = o.r32(self.logistics + 0x189c)
        v += [int(icon != 0), r(icon + 0x14) if icon else 0, r(icon + 0x18) if icon else 0]
        v += [self.ids.get(o.r32(GLOBAL_BLOCK), -1) if o.r32(GLOBAL_BLOCK) else -1]
        for a in self.mechs:
            status = o.read(a + 0x2c, 1)[0]
            v += [r(a + 0xa8), r(a + 0xb0), r(a + 0x6c), r(a + 0x74), r(a + 0xb4)]
            warrior = o.r32(a + 0x250)
            v += [r(warrior + 0x8c) if warrior else 0, status - 256 if status > 127 else status]
        return v

    def check(self, what):
        p = self.probe
        out = (I32 * 4000)()
        n = p.probe_l21_dump(out)
        got, want = list(out[:n]), self.orig_l21()
        # the weights are floats: compare their bits
        if got != want:
            k = next((i for i in range(min(len(got), len(want))) if got[i] != want[i]), min(len(got), len(want)))
            self.fail(f'{what}: the drag globals and mechs differ at {k} of {len(got)}/{len(want)}: port {got[max(0, k - 5):k + 5]}, '
                      f'original {want[max(0, k - 5):k + 5]}')
        text = ctypes.create_string_buffer(0x400)
        p.probe_l21_ticker(text)
        want_text = self.o.read(self.ticker + 0x4bc, 0x100).split(b'\0')[0]
        if text.value != want_text:
            self.fail(f'{what}: the ticker says {text.value!r}, the original {want_text!r}')
        super().check(what)

    def compare_heap(self, pair, name, what):
        # test_widgets' compare, but past an 8-byte free sliver or the top's zero header the memory is the heap's untouched, stale tail
        orig, port = self.fields(pair)
        if orig != port:
            self.fail(f'{what}: {name}\'s fields: original {orig}, port {port}')
        r32 = self.o.r32
        heap = pair[0]
        base, size = r32(heap + 4), r32(heap + 0xc)
        a, c = (bytearray(x) for x in self.memory(pair, base, size))
        at, end = r32(heap + 0x1c), r32(heap + 0x20)
        while at < end:
            n = r32(at)
            if n & ~1 == 0:
                tail = at + 4 - base
                a[tail:] = c[tail:] = bytes(len(a) - tail)
                break
            skip = 8 if n & 1 else 16
            if n == 8:
                tail = at + 8 - base
                a[tail:] = c[tail:] = bytes(len(a) - tail)
                break
            lo, hi = at + skip - base, at + (n & ~1) - base
            if hi > lo:
                a[lo:hi] = c[lo:hi] = bytes(hi - lo)
            at += n & ~1
        if a != c:
            k = next(i for i in range(size) if a[i] != c[i])
            self.fail(f'{what}: {name}\'s memory at {base + k:#x}: original {a[k]:#x}, port {c[k]:#x}')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 8
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 252)
    seen = collections.Counter()
    coverage = collections.Counter()
    try:
        for rnd in range(rounds):
            t = L21()
            try:
                t.run(r, rnd)
            except WorldBroke:
                t.seen.update(abandoned=1)
            seen.update(t.seen)
            coverage.update(t.coverage)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = seen
    t.coverage = coverage
    if os.environ.get('L21_COVERAGE'):
        for key, n in sorted(t.coverage.items()):
            print(n, key)
    finish(True, f'OK: the mech lab\'s repair blocks, handleEvent, {rounds} rounds ({s["events"]} events: {s["presses"]} presses, '
                 f'{s["moves"]} moves, {s["drops"]} releases, {s["keys"]} keys; {s["panes"]} pane compares, {s["ports"]} port compares, '
                 f'{s["screens"]} screen compares, {s["heaps"]} heap compares, {s.get("abandoned", 0)} rounds abandoned where the original goes wrong), against the original')


if __name__ == '__main__':
    main()
