"""Logistics' force messages in a network game (logistics\\logmulti.cpp, docs/logistics.md, M2b) against the original x86,
on test_logistics_multi.py's world: SendAddMechMessage (0x006fe1c0), SendAddVehicleMessage (0x006fe330),
SendRemoveForceMessage (0x006fe160), HandleDeployForceMessage (0x006fdbd0) with FindMPMechList (0x006fd5e0),
FindMPVehicleList (0x006fd870), AddMechFromNetworkMessage (0x006fd950) and AddVehicleFromNetworkMessage (0x006fdac0),
HandleRemoveForceMessage (0x006fde30) with RemoveForceAtDropSlot (0x006fde70).

    python3 -I tests/differential/test_logistics_force.py [rounds] [seed]

Each round makes the world and the session (test_logistics_multi.py's), the three name files from the world's mech,
pilot and vehicle profiles, and runs initializeMultiplayer; then random calls on both sides: the three senders on the
world's units (their pilot, name index and variant set, rows and columns from -2 to 5), deploy messages from the other
team's players (a mech or vehicle by its place in the name files, a pilot, up to six components), remove messages for
their slots, from either team (this team's draw on test_logistics_brief.py's briefing screen: the block, the tonnage bar,
the empty slot's picture), and the two list finders for any id (a missing one writes nomechlist.log). After each: the
messages sent (group, size, bytes), the Assert reports and files, MC1-284's Logistics fields, the network lists' units
(the mech and pilot tests' dumps, the commanders, part flags, drop rows and columns, pilots while still in mpWarriors: a
remove from a player not the unit's frees its pilot and leaves the mech in its owner's list, docs/discoveries.md, where
the two heaps' freed bytes differ), the drop slots' units, the sounds and
the briefing screen's pixels, the logistics heap.

Stood in for: as test_logistics_multi.py (playersOnHomeTeam given its ids here), and
SessionManager::SendMessageToGroupGuaranteed (caught on both sides). artPath is the working folder's "./": the
original's picture name for an emptied slot fits 64 bytes. Not here, as the original then crashes: a deploy whose player
has no list or whose name is past the name files, row 3, a component past the probe's master table
(tests/test_logmulti_bounds.cpp).
"""
import ctypes
import random
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn.x86_const import UC_X86_REG_ESP  # noqa: E402
import test_logistics_brief as tbr  # noqa: E402
import test_logistics_inventory as ti  # noqa: E402
import test_widgets as tw  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT, PANE_NEW, PANE_VTABLE, PANE_INIT0, PANE_INIT5  # noqa: E402
from test_widgets import u  # noqa: E402
import test_logistics_multi as tm  # noqa: E402
import test_logistics_pilots as tp  # noqa: E402
from heaps import s32  # noqa: E402
from original import child, finish  # noqa: E402
from test_widgets import Fail  # noqa: E402

I32, U32, P = ctypes.c_int32, ctypes.c_uint32, ctypes.c_char_p
SEND_GROUP = 0x00753470
TRACE = __import__('os').environ.get('FORCE_TRACE') == '1'
REAL_DTORS = (0x006ed3f5, 0x006da9a5, 0x006dd7a5)  # BriefingBox's, ScrollPane's and MechBriefBlock's calls of ~aObject
LAB_PANE_READ = 0x006ed649  # deleteMech: mov ecx, [eax + 0x4c8]
PANE_REMOVE = 0x0071eba0  # BriefingBox::drawVehicleBackground, never called: stands for the lab pane's vtable slot 0x2c
FIND_MECH, FIND_VEHICLE, DEPLOY, REMOVE, SEND_REMOVE, SEND_MECH, SEND_VEHICLE = (
    0x006fd5e0, 0x006fd870, 0x006fdbd0, 0x006fde30, 0x006fe160, 0x006fe1c0, 0x006fe330)
SIGS = {
    'probe_lf_hooks': ([], None), 'probe_lf_blocks': ([], None), 'probe_lf_art': ([ctypes.c_char_p], None), 'probe_lf_sent': ([ctypes.POINTER(I32), I32], I32), 'probe_lf_adopt': ([I32, I32], I32),
    'probe_lf_mech': ([I32] * 5, None), 'probe_lf_vehicle': ([I32] * 3, None),
    'probe_lf_call': ([I32, I32, I32, I32, I32, U32, P, I32, ctypes.POINTER(I32)], I32),
    'probe_lf_units': ([ctypes.POINTER(I32)], I32), 'probe_lf_pane': ([ctypes.POINTER(I32)], I32),
}


class Force(tm.Multi):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.force_sent = []

        def send(o_):
            size = o_.arg(2)
            self.force_sent += [o_.arg(0), size] + list(o_.read(o_.arg(1), size))
            return 0
        o.stub_function(SEND_GROUP, send, 12)
        self.pane_log = []
        o.stub_function(PANE_REMOVE, lambda o_: self.pane_log.append(int(o_.arg(0) != 0)) or 0, 4)
        self.pane = o.alloc(8)
        table = o.alloc(0x40)
        o.u32(table + 0x2c, PANE_REMOVE)
        o.u32(self.pane, table)

        def pane(uc, address, size, data):  # (deleteMech's lab screen pane, +0x4c8 past the world's lObject: the logged one)
            from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_EIP
            uc.reg_write(UC_X86_REG_ECX, self.pane)
            uc.reg_write(UC_X86_REG_EIP, LAB_PANE_READ + 6)
        from unicorn import UC_HOOK_CODE
        o.uc.hook_add(UC_HOOK_CODE, pane, begin=LAB_PANE_READ, end=LAB_PANE_READ)
        p.probe_lf_pane((I32 * 1)())
        self.make_briefing()
        o.stub_function(tm.HOME, lambda o_: self.home_list(), 0)
        # (aObject's destructor: the pilots test's no-op, logged for the stood-in blocks only; this team's briefing boxes'
        # panes and MechBriefBlocks are real on both sides)
        o.stub_function(tp.A_DTOR, lambda o_: (o_.r32(o_.uc.reg_read(UC_X86_REG_ESP)) not in REAL_DTORS and self.log.append(100), 0)[1], 0)
        # (the art folder is the working folder: RemoveForceAtDropSlot's name is in 64 bytes, docs/fixes.md)
        o.write(0x7ab080, b'./\0')
        p.probe_lf_art(b'./')
        p.probe_lf_hooks()
        self.seen.update(teammates=0, sends=0, deploys=0, removes=0, removed=0, finds=0, missing=0, items=0)

    def tga(self, path, w, h):
        head = bytearray(18)
        head[1], head[2], head[16] = 1, 1, 8
        struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, w, h)
        path.write_bytes(bytes(head) + bytes(self.made.randrange(256) for _ in range(768 + w * h)))

    # --- the briefing screen this team's deploys and removes draw on (test_logistics_brief.py's) ---
    def make_briefing(self):
        o, p, lg = self.o, self.probe, self.logistics
        for name, (args, res) in (('probe_bs_setup', ([ctypes.POINTER(I32), I32], None)), ('probe_lab_shapes', ([I32, I32, P, I32], None)),
                                  ('probe_bs_fade', ([P], None)), ('probe_br_font', ([], None)),
                                  ('probe_bs_log', ([ctypes.POINTER(I32), I32, I32], I32)), ('probe_bs_pixels', ([I32, P], I32))):
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        art = Path(self.art_dir.name)
        made = self.made = random.Random(285)
        tga = self.tga
        (art / 'logart').mkdir(exist_ok=True)
        for name in ('lscupm00', 'lscupv00'):
            tga(art / 'logart' / f'{name}.tga', 0x34, 0x2e)
        for k in range(-1, 12):
            tga(art / f'pilot{k:02d}.tga', 0x19, 0x1e)
        for kind in range(2):
            for t in range(24):
                data = tbr.shape_table(made)
                a = o.alloc(len(data) + 8)
                o.write(a, data)
                o.u32(lg + (0x5fc if kind == 0 else 0x65c) + 4 * t, a)
                p.probe_lab_shapes(kind, t, data, len(data))
        for name, (aw, ah) in (('lsbdf00', (60, 20)), ('lsbdf00a', (60, 20)), ('lsbdf01', (60, 20)), ('lsbdf02', (100, 28)),
                               ('lsbdf03', (100, 28)), ('lsbdf04', (100, 28)), ('lsbdf05', (149, 14)), ('lsbdf06', (0x34, 0x2e)),
                               ('lsbdf07', (130, 30))):
            tga(art / 'logart' / f'{name}.tga', aw, ah)
        for addr, k in ((0x7ab170, 0), (0x7ab17c, 1), (0x7ab188, 1), (0x7ab190, 0)):
            o.u32(addr, self.fonts_at[k])
        fade = list(range(256))
        made.shuffle(fade)
        table = o.alloc(256)
        o.write(table, bytes(fade))
        o.u32(tbr.FADE_TABLE, table)
        p.probe_bs_fade(bytes(fade))
        o.u32(tbr.SOUND_SYSTEM, o.alloc(0x100))
        o.u32(tbr.GREEN_FONT, self.fonts_at[0])
        p.probe_br_font()
        self.blog = []
        o.stub_function(tbr.PLAY_SAMPLE, lambda o_: (self.blog.extend([7, s32(o_.arg(0))]), 0xffffffff)[1], 0x14)
        scr = o.call(LOBJ_NEW, stack_args=(0x5c8,))
        o.call(tw.OBJ_CTOR, ecx=scr)
        o.u32(scr, LOBJ_VTABLE)
        o.write(scr + 0x4bc, bytes(0x5c8 - 0x4bc))
        if s32(o.call(LOBJ_INIT, ecx=scr, stack_args=(0, 0, 0x380, 0x1e0, 0, 0))) != 0:
            raise SystemExit('FAIL: the original could not make the briefing screen')
        slot = self.new_lport()
        o.call(tbr.LPORT_INIT, ecx=slot, stack_args=(0x34, 0x2e, u(-1)))
        o.call(tbr.WIPE, stack_args=(o.call(tbr.FRAME, ecx=slot), 0x2a))
        o.u32(scr + 0x4e8, slot)
        pane = o.call(PANE_NEW, stack_args=(0x508,))
        o.call(tw.OBJ_CTOR, ecx=pane)
        o.u32(pane, PANE_VTABLE)
        o.call(PANE_INIT0, ecx=pane)
        o.call(PANE_INIT5, ecx=pane, stack_args=(0xd0, 0x100, 0x10, 0x20, 0))
        o.call(o.r32(o.r32(scr) + 0x28), ecx=scr, stack_args=[pane])
        o.u32(scr + 0x5c0, pane)
        for k, rect in enumerate(tbr.SLOT_RECTS):
            for j, v in enumerate(rect):
                o.u32(scr + 0x500 + 16 * k + 4 * j, v)
        o.u32(lg + 0x4e0, scr)
        self.scr = scr
        p.probe_bs_setup((I32 * 48)(*[v for rect in tbr.SLOT_RECTS for v in rect]), 0x2a)

    def compare_briefing(self, what):
        o, p = self.o, self.probe
        out = (I32 * 4096)()
        n = p.probe_bs_log(out, 4096, 1)
        got, want, self.blog = list(out[:n]), self.blog, []
        if got != want:
            self.fail(f'{what}: the sounds: original {want}, port {got}')
        port = o.r32(self.scr + 0x4ac)  # (the screen's lPort: +4 width, +8 height, +0xc its bitmap, whose +0 the pixels)
        w, h = s32(o.r32(port + 4)), s32(o.r32(port + 8))
        want = bytes(o.read(o.r32(o.r32(port + 0xc)), w * h))
        buf = ctypes.create_string_buffer(w * h)
        n = p.probe_bs_pixels(0, buf)
        if n != len(want) or buf.raw[:n] != want:
            k = next((i for i in range(min(n, len(want))) if buf.raw[i] != want[i]), -1)
            self.fail(f'{what}: the briefing screen\'s pixels differ ({len(want)}/{n} bytes, first at {k})')

    def name_files(self, r):
        for side in ('orig', 'port'):  # (addMech, addVehicle and addWarrior read the profiles under profilePath)
            (self.dir / side / 'prof').mkdir(parents=True, exist_ok=True)
            for f in self.dir.glob('*.fit'):
                (self.dir / side / 'prof' / f.name).write_bytes(f.read_bytes())
        for w in self.dir.glob('w*.fit'):  # (this team's blocks draw their pilot's picture)
            for picture in re.findall(r'st Picture = "([^"]*)"', w.read_text('latin-1')):
                self.tga(self.dir / picture, 0x19, 0x1e)
        self.lines = {}
        for name, pool in (('netmechs', self.mnames), ('netwars', self.wnames), ('netvhcls', self.vnames)):
            lines = [r.choice(pool) for _ in range(r.randrange(2, 10))]
            self.lines[name] = lines[:-1]  # (the last line read is dropped)
            data = ('\r\n'.join(lines) + '\r\n').encode()
            for side in ('orig', 'port'):
                (self.dir / side / 'prof').mkdir(parents=True, exist_ok=True)
                (self.dir / side / 'prof' / f'{name}.rsp').write_bytes(data)

    def orig_dump(self, inventory=None):
        # (Multi's state dump hides the inventory test's, which the mech dump calls with an inventory)
        if inventory is None:
            return tm.Multi.orig_dump(self)
        return ti.Inventory.orig_dump(self, inventory)

    # --- the units ---
    def orig_units(self):
        o, lg = self.o, self.logistics
        v, lists = [], [o.r32(lg + 0x1d4 + 4 * i) for i in range(12)]
        warriors, w = set(), o.r32(o.r32(lg + 0x204)) if o.r32(lg + 0x204) else 0  # (mpWarriors' pilots)
        while w:
            warriors.add(w)
            w = o.r32(w + 0xc)
        for i, a in enumerate(lists):
            if not a:
                continue
            node = o.r32(a)
            while node:
                v += [s32(o.r32(node + off)) for off in (0x88, 0x84, 0x94, 0x98)]
                if i < 6:
                    w = o.r32(node + 0x250)
                    v.append(s32(o.r32(w + 0x18)) if w in warriors else -2 if w else -1)
                node = o.r32(node + (0x254 if i < 6 else 0xcc))
            v.append(-5)
        for base in (0x420, 0x450):
            for k in range(12):
                s = o.r32(lg + base + 4 * k)
                unit = o.r32(s + 8) if s else 0
                where, at = -1, -1
                if unit:
                    for i, a in enumerate(lists):
                        node, n = (o.r32(a) if a else 0), 0
                        while node and where < 0:
                            if node == unit:
                                where, at = i, n
                            node, n = o.r32(node + (0x254 if i < 6 else 0xcc)), n + 1
                        if where >= 0:
                            break
                    if where < 0:
                        where = 99
                v += [where, at]
        return v

    def compare_force(self, what):
        out = (I32 * 0x4000)()
        n = self.probe.probe_lf_sent(out, 0x4000)
        got, want, self.force_sent = list(out[:n]), self.force_sent, []
        if got != want:
            self.fail(f'{what}: sent: original {want[:80]}, port {got[:80]}')
        n = self.probe.probe_lf_units(out)
        got, want = list(out[:n]), self.orig_units()
        if got != want:
            k = next((i for i in range(min(len(want), len(got))) if want[i] != got[i]), min(len(want), len(got)))
            self.fail(f'{what}: the units at {k}: original {want[max(0, k - 6):k + 8]}, port {got[max(0, k - 6):k + 8]}' + (f' (all: {want} / {got})' if TRACE else ''))
        saved, self.log = self.log, []  # (the block log is the L7 dumps'; the mech dump has none)
        for h in self.adopted[0]:
            self.check_mechs(h, what)
        self.log = saved
        for h in self.adopted[1]:
            self.check(1, h, what)
        self.check(0, self.adopted[2], what)
        self.compare_pane(what)
        self.compare_state(what)

    def compare_pane(self, what):
        out = (I32 * 256)()
        n = self.probe.probe_lf_pane(out)
        got, want, self.pane_log = list(out[:n]), self.pane_log, []
        if got != want:
            self.fail(f'{what}: the lab pane\'s removes: original {want}, port {got}')

    def adopt(self):
        o, p, lg = self.o, self.probe, self.logistics
        self.adopted = ([], [], None)
        seen = set()
        for i in range(12):
            a = o.r32(lg + 0x1d4 + 4 * i)
            if not a or a in seen:
                continue
            seen.add(a)
            mech = i < 6 or i in self.enemy_mechs
            h = p.probe_lf_adopt(i, 0 if mech else 1)
            if mech:
                self.mlists.append(a)
                self.phandles.append(h)
                self.adopted[0].append(len(self.mlists) - 1)
            else:
                self.lists[1].append(a)
                self.handles[1].append(h)
                self.adopted[1].append(len(self.lists[1]) - 1)
        self.lists[0].append(o.r32(lg + 0x204))
        self.handles[0].append(p.probe_lf_adopt(12, 2))
        self.adopted = (self.adopted[0], self.adopted[1], len(self.lists[0]) - 1)

    def unadopt(self):
        for _ in self.adopted[0]:
            self.mlists.pop()
            self.phandles.pop()
        for _ in self.adopted[1]:
            self.lists[1].pop()
            self.handles[1].pop()
        self.lists[0].pop()
        self.handles[0].pop()

    # --- the calls ---
    def call_op(self, op, what, args=(), port=()):
        o, p, lg = self.o, self.probe, self.logistics
        self.reports = []
        p.probe_ar_fatals(ctypes.create_string_buffer(512))
        address = {0: SEND_MECH, 1: SEND_VEHICLE, 2: SEND_REMOVE, 3: DEPLOY, 4: REMOVE, 5: FIND_MECH, 6: FIND_VEHICLE}[op]
        try:
            want = o.call(address, ecx=lg, stack_args=args, count=200_000_000)
        except Exception as e:  # noqa: BLE001
            from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP
            esp = o.uc.reg_read(UC_X86_REG_ESP)
            near = [hex(w) for w in (o.r32(esp + 4 * k) for k in range(60)) if 0x600000 <= w < 0x780000]
            raise Fail(f'{what}: the original faulted at {o.uc.reg_read(UC_X86_REG_EIP):#x} ({e}), stack {near[:10]}, reports {self.reports}, message {self.fatal_text()}')
        found = I32(-7)
        got = p.probe_lf_call(op, *port, ctypes.byref(found))
        return want, got, found.value

    def home_list(self):
        """playersOnHomeTeam with its ids (isMyTeammate walks them): the multi test's list has only the count."""
        o = self.o
        lst = self.team_list(self.net['team'])
        links = []
        for who in self.net['dpid'][1]:
            data, link = o.alloc(4), o.alloc(16)
            o.u32(data, who)
            o.write(link, bytes(16))
            o.u32(link + 8, data)
            links.append(link)
        for k, link in enumerate(links):
            o.u32(link + 4, links[k + 1] if k + 1 < len(links) else 0)
        o.u32(lst + 0xc, links[0] if links else 0)
        return lst

    def fatal_text(self):
        return bytes(self.o.read(0x7d8724, 200)).split(b'\0')[0]  # (McMsg1, FatalMsg's text)

    def place(self, address):
        lg = self.logistics
        return next((i for i in range(12) if address and self.o.r32(lg + 0x1d4 + 4 * i) == address), -1)

    def has_list(self, mech, teammate, who):
        o, lg = self.o, self.logistics
        first = (0 if teammate else 3) + (0 if mech else 6)
        return any(o.r32(lg + 0x1d4 + 4 * k) and o.r32(o.r32(lg + 0x1d4 + 4 * k) + 8) == who for k in range(first, first + 3))

    def deploy_message(self, r, mech, teammate):
        group = self.net['team' if teammate else 'enemy']
        clan = group >= 1000  # (make_net's Clan groups are 1000 to 1999)
        names = self.lines['netmechs' if mech else 'netvhcls']
        index = r.randrange(len(names))
        variant = index % 3 if mech else r.randrange(4)
        b9 = index // 3 if mech else index
        row, column = r.randrange(3), r.randrange(4)
        flags = (1 if mech else 0) | (2 if clan else 0) | variant << 2 | row << 4 | column << 6
        count = r.randrange(0, 7)
        # (ids inside the probe's master table: past it the port reads past probe_inv_setup's 160, the original its zeros)
        ids = [i for i in self.ids if i < tbr.tb.tm.N]
        items = b''.join(bytes((r.choice(ids), r.randrange(256))) for _ in range(count))
        self.seen['items'] += count
        return bytes([0x20, 0x10, 0, 0, 0, 0, 0, 0, flags, b9, r.randrange(len(self.lines['netwars'])), 0xff, count]) + items

    def run_round(self, r, rnd):
        o, p, lg = self.o, self.probe, self.logistics
        self.prepare_world(r, rnd, False)
        p.probe_lf_blocks()
        what = f'round {rnd}'
        self.make_net(r)
        o.u32(o.r32(self.net['mp'] + 4) + 0x30, o.r32(self.net['list'] + 0xc))  # (GetPlayer's list: the session's players)
        self.name_files(r)
        for off in list(range(0x1d4, 0x208, 4)) + list(range(0x420, 0x480, 4)) + list(range(0x18c4, 0x18f4, 4)) + [0x18f4, 0x18f8, 0x1904]:
            o.u32(lg + off, 0)
        p.probe_lm_fresh(0)
        self.call_both(0, f'{what}: initializeMultiplayer')
        enemies = self.net['dpid'][0]
        self.enemy_mechs = {3 + i for i in range(len(enemies)) if 3 + i >= 6}
        self.adopt()
        self.seen['inits'] += 1
        local = o.r32(o.r32(o.r32(self.net['mp'] + 4) + 0xc8) + 0x184)
        warriors = s32(o.r32(o.r32(lg + 0x1c0) + 4))
        for k in range(r.randrange(4, 16)):
            op = r.choice((0, 1, 2, 3, 3, 3, 4, 4, 5, 6))
            step = f'{what}: call {k} ({op})'
            if op in (0, 1):
                kind = op
                hs = self.mech_handles if op == 0 else self.vehicle_handles
                h = r.choice(hs)
                count = s32(o.r32((self.mlists[h] if op == 0 else self.lists[1][h]) + 4))
                if count == 0:
                    continue
                i = r.randrange(count)
                a = self.mech_at(h, i) if op == 0 else self.node_at(1, h, i)
                name_index = r.randrange(0, 300)
                if op == 0:
                    if warriors == 0:
                        continue
                    pilot, variant = r.randrange(warriors), r.choice((0, 1, 2, 3, 4, 7, -1))
                    o.u32(a + 0xb4, pilot)
                    o.u32(a + 0xbc, variant & 0xffffffff)
                    o.u32(a + 0x1c, name_index)
                    p.probe_lf_mech(self.phandles[h], i, pilot, variant, name_index)
                    handle = self.phandles[h]
                else:
                    if o.r32(a + 0x8c) == 0:
                        continue
                    o.u32(a + 0x1c, name_index)
                    p.probe_lf_vehicle(self.handles[1][h], i, name_index)
                    handle = self.handles[1][h]
                row, column = r.randrange(-2, 6), r.randrange(-2, 6)
                self.call_op(kind, step, (a, row & 0xffffffff, column & 0xffffffff), (handle, i, row, column, 0, None, 0))
                self.seen['sends'] += 1
            elif op == 2:
                row, column = r.randrange(-300, 300), r.randrange(-300, 300)
                self.call_op(2, step, (row & 0xffffffff, column & 0xffffffff), (0, 0, row, column, 0, None, 0))
                self.seen['sends'] += 1
            elif op == 3:
                teammate = int(r.random() < 0.4)
                mech = r.random() < 0.6
                senders = [x for x in self.net['dpid'][teammate] if x != local and self.has_list(mech, teammate, x)]
                if not senders:
                    continue
                sender = r.choice(senders)
                message = self.deploy_message(r, mech, teammate)
                self.seen['teammates'] += teammate
                at = o.alloc(len(message))
                o.write(at, message)
                before = [set(self.all_nodes(kind)) for kind in (0, 1)] + [set(self.mech_nodes())]
                self.call_op(3, step, (sender, at), (0, 0, 0, 0, sender, message, 0))
                for kind in (0, 1):  # (the fields the original leaves as the heap had them: docs/fixes.md, LogVehicle, LogWarrior)
                    self.zero_new(kind, before[kind], False, True)
                for a in set(self.mech_nodes()) - before[2]:  # (addMech leaves these as the heap had them: docs/fixes.md, LogMech)
                    o.write(a + 0x1d0, b'\xff' * 0x60)
                    if not teammate:  # (this team's: calcStatus sets it)
                        o.u32(a + 0x240, 0)
                self.seen['deploys'] += 1
            elif op == 4:
                teammate = int(r.random() < 0.4)
                base = 0x420 if teammate else 0x450
                senders = [x for x in self.net['dpid'][teammate] if x != local and self.has_list(True, teammate, x) and self.has_list(False, teammate, x)]
                if not senders:
                    continue
                sender = r.choice(senders)
                taken = [k2 for k2 in range(12) if o.r32(lg + base + 4 * k2) and o.r32(o.r32(lg + base + 4 * k2) + 8)]
                k2 = r.choice(taken) if taken and r.random() < 0.7 else r.randrange(12)
                message = bytes([0x21, 0x10, 0, 0, 0, 0, 0, 0, k2 % 4, k2 // 4])
                at = o.alloc(len(message))
                o.write(at, message)
                before = len(taken)
                self.call_op(4, step, (sender, at), (0, 0, 0, 0, sender, message, 0))
                after = sum(1 for k2 in range(12) if o.r32(lg + base + 4 * k2) and o.r32(o.r32(lg + base + 4 * k2) + 8))
                self.seen['removes'] += 1
                self.seen['removed'] += before - after
            else:
                ids = enemies + self.net['dpid'][1]
                if not ids:
                    continue
                who = r.choice(ids)  # (an id of no player: GetPlayer's null in the log, guarded: test_logmulti_bounds)
                teammate = r.choice((0, 1))
                if op == 5:
                    slot = o.alloc(4)
                    o.u32(slot, 0x5a5a5a5a)
                    want, got, found = self.call_op(5, step, (who, teammate, slot), (0, 0, 0, 0, who, None, teammate))
                    want_found = s32(o.r32(slot))
                else:
                    want, got, found = self.call_op(6, step, (who, teammate), (0, 0, 0, 0, who, None, teammate))
                    want_found = found
                if self.place(want) != got or want_found != found:
                    self.fail(f'{step}: found list {self.place(want)} ({want_found}) / {got} ({found})')
                self.seen['finds'] += 1
                self.seen['missing'] += int(got < 0)
            self.compare_force(step)
            self.compare_briefing(step)
        self.unadopt()
        self.call_both(1, f'{what}: destroyMultiplayer')
        self.compare_pane(f'{what}: destroyMultiplayer')
        self.end_round(what)


def run_chunk(rounds, seed):
    r = random.Random(seed)
    t = Force()
    try:
        for rnd in range(rounds):
            t.run_round(r, rnd)
    except Fail as e:
        print('FOLDER', t.dir)
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: {s["inits"]} rounds, {s["sends"]} sends, {s["deploys"]} deploys ({s["teammates"]} of this team), {s["items"]} items, {s["removes"]} removes, '
                 f'{s["removed"]} units removed, {s["finds"]} finds, {s["missing"]} missing, {s["reports"]} reports, {s["files"]} files')


def main():
    if len(sys.argv) > 3 and sys.argv[1] == 'chunk':
        return run_chunk(int(sys.argv[2]), int(sys.argv[3]))
    import subprocess
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 285
    total, done_rounds, k = {}, 0, 0
    while done_rounds < rounds:
        n = min(10, rounds - done_rounds)
        cmd, env = child(__file__, ['chunk', str(n), str(seed + k)])
        done = subprocess.run(cmd, capture_output=True, text=True, env=env)
        line = next((ln for ln in reversed(done.stdout.splitlines()) if ln.startswith(('OK', 'FAIL'))), '')
        if done.returncode != 0 or not line.startswith('OK'):
            finish(False, f'chunk {k} (seed {seed + k}): {line or done.stderr.strip()[-600:]}')
        for count, name in re.findall(r'(\d+) ([a-z -]+?)(?:,|$)', line[4:]):
            total[name] = total.get(name, 0) + int(count)
        done_rounds += n
        k += 1
    finish(True, f'OK: Logistics\' force messages against the original ({", ".join(f"{v} {kk}" for kk, v in total.items())})')


if __name__ == '__main__':
    main()
