"""The player's mechs (logmech.cpp, docs/logistics.md, L6: LogMech and LogMechList) against the original x86, on
test_logistics_panes.py's logistics heap.

    .venv/bin/python tests/differential/test_logistics_mechs.py [rounds] [seed]

Each of `rounds` (default 20) rounds writes a table of 160 components (forms, costs, tonnages, battle values, damage and
recycle times), a few warriors, a packet file of internal structures, a description file and a dozen mech profiles
(.fit: every key addMech reads, a few optional ones dropped, a random 0 to 12 items of each kind and the components'
hits), makes a few lists on the logistics heap and calls addMech (by profile name, sorted or not, with the blocks
off), removeMech (by index and by mech), extractMech and addMech(mech), getMechIndex, getMechCount,
getMechPilotIndex, getMechInfo, saveMechText, calcPilotModifier, calcMechCost
(both ways), calcBR, getLargeWeaponCount, getSmallWeaponCount, placeItem, loadDescription, calcStatus (the armor,
the pilot, the warrior and the weapons' hits changed between calls), then destroy and delete. After each call: its
result, every mech's fields (texts, numbers, the armor, structure and critical slots, the inventory list with its
copies) and every 4 calls the logistics heap.

What the port stands in for (docs/fixes.md): the blocks addMech makes with `blocks` set (MechRepairBlock::init,
MechInventoryBlock::init, BriefingBox::init) and deleteMech takes away are not run on either side (blocks 0: the
pointers are 0); cLoadString's text is the exe's on both; saveMechText's writer (L9) runs on both, into data/save/temp of
the test's folder. After each addMech the original's 0x60 bytes past the fifth location's critical slots (the fill covers
0xc0 bytes of the 0x120) are set to 0xff (empty) and the condition (+0x240, which only calcStatus sets) to 0, where the port does both itself
(FIX (A)).
"""
import ctypes
import os
import random
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_logistics_panes as tp  # noqa: E402
import test_logistics_inventory as ti  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
GLOBAL_LOG, OBJECT_PATH, OBJECT_PAK, PROFILE_PATH = 0x00808634, 0x007942ec, 0x007a54fc, 0x007aae88
CLOADSTRING, CFLTCVT_INIT = 0x0075aa30, 0x0075f92b
LIST_NEW, LIST_CTOR, LIST_DELETE, LIST_DESTROY = 0x006eae40, 0x006eae30, 0x006eae60, 0x006eae80
MECH_INDEX, ADD_NAME, ADD_MECH, EXTRACT = 0x006eaeb0, 0x006eb6c0, 0x006ed460, 0x006ed4c0
REMOVE_INDEX, REMOVE_MECH, COUNT, PILOT_INDEX, INFO, SAVE_TEXT = 0x006ed530, 0x006ed570, 0x006ed900, 0x006ed950, 0x006ed990, 0x006eda80
PILOT_MOD, COST, CALC_BR, PLACE, LARGE, SMALL, LOAD_DESC, STATUS = (0x006eaee0, 0x006eafe0, 0x006eb140, 0x006eb1a0,
                                                                    0x006eb610, 0x006eb650, 0x006ed790, 0x0071aa20)
HIT = 0x006e8450
MECH_SIZE, REMOVE_ITEM = 0x006ed910, 0x006e80a0
PAK_CTOR, PAK_OPEN, PAK_CLOSE, PAK_DTOR, REPLACE, ADD_PACKET = 0x0064d110, 0x0064d170, 0x0064d1f0, 0x0064d150, 0x006eb760, 0x006eb920
MECH_REPAIR_INIT, MECH_INV_INIT, SET_INVENTORY = 0x00715f20, 0x006d4720, 0x0071c8b0
NULLABLE = (0x10, 0x14, 0x9c, 0xa0, 0x18, 0x28, 0x44, 0x8c, 0xa4)  # deleteMech's null tests (0x006ed5b0)
LOCATIONS = ('Head', 'CenterTorso', 'LeftTorso', 'RightTorso', 'LeftArm', 'RightArm', 'LeftLeg', 'RightLeg')
PLATES = LOCATIONS + ('RearCenterTorso', 'RearLeftTorso', 'RearRightTorso')
SPACES = (6, 12, 12, 12, 12, 12, 6, 6)
N = 160
FORMS = [0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 0xb, 0xc, 0xd, 0xe, 0x10, 0x11, 0x12]
SIGNATURES = {
    'probe_mech_setup': ([I32, ctypes.POINTER(I32), ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float),
                          ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float), S, I32, ctypes.POINTER(I32),
                          ctypes.POINTER(I32), ctypes.POINTER(ctypes.c_float)], None),
    'probe_mech_new_list': ([], I32), 'probe_mech_dump': ([I32, ctypes.POINTER(I32), I32], I32),
    'probe_mech_op': ([I32] * 6 + [S], I32),
}


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


class KeepFiles(tw.Files):
    last = None

    def __init__(self, o):
        super().__init__(o)
        KeepFiles.last = self


class Mechs(ti.Inventory):
    def __init__(self):
        tw.Files = KeepFiles
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for name, sig in (('probe_pak_new', ([], P)), ('probe_pak_create', ([P, S], I32)), ('probe_pak_close', ([P], None)),
                          ('probe_pak_delete', ([P], None)), ('probe_pak_reserve', ([P, I32, I32], None)),
                          ('probe_pak_write', ([P, I32, S, I32, I32], I32)),
                          ('probe_load_strings', ([S], I32)), ('probe_cloadstring', ([ctypes.c_uint32, P, I32], I32))):
            getattr(p, name).argtypes, getattr(p, name).restype = sig
        exe = next(f for f in (tw.ROOT / 'game' / 'install').iterdir() if f.name.upper() == 'MCX.EXE')
        if not p.probe_load_strings(str(exe).encode()):
            raise SystemExit('FAIL: the port could not read the exe\'s strings')

        def load_string(o_):
            sid, buf, size = o_.arg(1), o_.arg(2), s32(o_.arg(3))
            out = ctypes.create_string_buffer(max(size, 1))
            n = p.probe_cloadstring(sid, out, size)
            if size > 0:
                o_.write(buf, out.raw[:size])
            return n
        o.stub_function(CLOADSTRING, load_string, 0)

        # MissionLogisticsBridge::logisticsMechProfileWriter (and the pilots' and vehicles') runs on both sides, writing
        # into data/save/temp of the test's folder.
        files = KeepFiles.last
        for name, fn in (('WriteFile', files.write), ('DeleteFileA', files.delete),
                         ('GetLastError', lambda o_: files.last_error)):
            slot, pops = tw.IMPORTS[name]
            o.stub_import(slot, fn, pops)
        o.call(CFLTCVT_INIT)
        (self.dir / 'data' / 'save' / 'temp').mkdir(parents=True, exist_ok=True)
        self.log = []
        self.limbo = 0
        self.mlists = []
        self.phandles = []
        self.seen.update(adds=0, removes=0, moves=0, queries=0, costs=0, places=0, statuses=0, descriptions=0, saves=0, packets=0)

    # --- the world ---
    def make_world(self, r):
        o, p = self.o, self.probe
        masters = []
        for i in range(N):
            masters += [i + 100, r.choice(FORMS + [7, 8, 9, 10, 2, 7, 8, 9]), r.choice([2, 7, 8, 9, 0, 3]), 0]
        vary = getattr(self, 'vary_file_type', False)  # (the mechs test's own extra cases: the other tests share this world and keep to its old stream)
        if vary:
            if r.random() < 0.8:
                for i in (4, 0x21):  # placeItem's two special form 3 items
                    masters[i * 4 + 1] = 3
            if r.random() < 0.4:
                for i in (1, 2, 3, 5, 6):  # form 3 items under 10 other than 4: the slots form 0xb's count reads
                    masters[i * 4 + 1] = 3
            if r.random() < 0.5:
                for i in (10, 11, 12, 13):  # form 0xb places into the slots that hold items 10 to 13
                    masters[i * 4 + 1] = 0xb
        self.masters = masters
        self.forms = masters[1::4]
        ranges = [r.choice([1.0, 2.5, 3.0, 10.0, 120.0, 0.5]) for _ in range(N)]
        names = bytearray()
        for i in range(N):
            names += ''.join(r.choice(ti.NAME_LETTERS) for _ in range(r.randrange(1, 31))).encode().ljust(30, b'\0')[:30]
        rp = [r.choice([0, 5, 20, 100, 340]) for _ in range(N)]
        ton = [f32(r.choice([0.5, 1.0, 2.0, 3.5, 7.25])) for _ in range(N)]
        cv = [f32(r.choice([0.0, 2.5, 10.0, 33.3, 120.0])) for _ in range(N)]
        dmg = [f32(r.choice([2.0, 5.0, 7.0, 25.0])) for _ in range(N)]
        rec = [f32(r.choice([1.0, 3.0, 4.5, 8.0])) for _ in range(N)]
        table = o.alloc(0x84 * 256)
        o.write(table, bytes(0x84 * 256))
        for i in range(N):
            e = table + 0x84 * i
            o.u32(e, masters[i * 4])
            o.u32(e + 4, rp[i])
            o.u32(e + 8, masters[i * 4 + 1])
            o.write(e + 0xc, bytes(names[i * 30:(i + 1) * 30]))
            o.write(e + 0x3c, struct.pack('<f', ton[i]))
            o.write(e + 0x50, struct.pack('<f', cv[i]))
            o.write(e + 0x58, struct.pack('<f', dmg[i]))
            o.write(e + 0x5c, struct.pack('<f', rec[i]))
            o.write(e + 0x74, struct.pack('<f', ranges[i]))
            o.write(e + 0x7a, struct.pack('<h', masters[i * 4 + 2]))
        o.u32(ti.MASTER_LIST, table)
        o.u32(ti.NUM_MASTER, N)
        lg = self.logistics
        values = [r.randrange(0, 40) for _ in range(0x100)]
        o.u32(lg + 0x21c, 0)
        o.u32(lg + 0x220, o.alloc(16))
        for k, v in enumerate(values):
            o.u32(lg + 0x149c + 4 * k, v)
        self.dir = Path(self.art_dir.name)
        os.chdir(self.dir)
        lines = ['FITini']
        for i in range(N):
            if r.random() < 0.6:
                lines += ['', f'[Desc{i}]', 'st DescString="%s"' % ''.join(r.choice('abc xyz') for _ in range(r.randrange(1020, 1100) if (vary or getattr(self, 'long_descriptions', False)) and r.random() < 0.25 else r.randrange(0, 40)))]
        (self.dir / 'desc.fit').write_bytes(('\r\n'.join(lines + ['FITend']) + '\r\n').encode())
        o.write(OBJECT_PATH, b'\0')
        o.write(ti.OBJECT_DESC, b'desc.fit\0')
        o.write(OBJECT_PAK, b'obj.pak\0')
        o.write(PROFILE_PATH, b'\0')
        # The warriors: next at +0xc, rank +0x34, the skill +0x4f, the value +0x70.
        self.nw = r.randrange(1, 6)
        ranks = [r.randrange(-1, 5) for _ in range(self.nw)]
        skills = [r.randrange(-30, 100) for _ in range(self.nw)]
        wvals = [f32(r.choice([0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 7.9, 0.5, 2.5])) for _ in range(self.nw)]
        nodes = [o.alloc(0x130) for _ in range(self.nw)]
        for k, a in enumerate(nodes):
            o.write(a, bytes(0x130))
            o.u32(a + 0xc, nodes[k + 1] if k + 1 < self.nw else 0)
            o.u32(a + 0x34, ranks[k] & 0xffffffff)
            o.write(a + 0x4f, struct.pack('<b', skills[k]))
            o.write(a + 0x70, struct.pack('<f', wvals[k]))
        wl = o.alloc(16)
        o.u32(wl, nodes[0])
        o.u32(wl + 4, self.nw)
        o.u32(lg + 0x1c0, wl)
        self.warriors = nodes
        # The packet file of internal structures (written by the port's PacketFile, the same files for both).
        pak = p.probe_pak_new()
        p.probe_pak_create(pak, b'obj.pak')
        p.probe_pak_reserve(pak, 6, 0)
        for c in range(6):
            text = 'FITini\r\n[InternalStructure]\r\n' + ''.join(f'uc {n} = {r.choice([0, 3, 8, 12, 20, 30])}\r\n'
                                                                  for n in LOCATIONS) + 'FITend\r\n'
            p.probe_pak_write(pak, c, text.encode(), len(text), 0)
        p.probe_pak_close(pak)
        p.probe_pak_delete(pak)
        ints = (I32 * len(masters))(*masters)
        p.probe_inv_setup(N, ints, (ctypes.c_float * N)(*ranges), bytes(names), 0, (ctypes.c_uint32 * 1)(0),
                          (I32 * 0x100)(*values), b'', b'desc.fit')
        p.probe_mech_setup(N, (I32 * N)(*rp), (ctypes.c_float * N)(*ton), (ctypes.c_float * N)(*cv),
                           (ctypes.c_float * N)(*dmg), (ctypes.c_float * N)(*rec), b'obj.pak', self.nw,
                           (I32 * self.nw)(*ranks), (I32 * self.nw)(*skills), (ctypes.c_float * self.nw)(*wvals))
        self.log.clear()

    def make_profiles(self, r, count):
        names = []
        for k in range(count):
            n_other, n_weapons, n_ammo = r.choice((0, 1, 3, 8)), r.choice((0, 1, 2, 4, 6)), r.choice((0, 0, 1, 2, 4))
            weapons = [i for i in range(N) if self.forms[i] in (6, 7, 8, 9)]
            ammo = [i for i in range(N) if self.forms[i] == 10]
            lines = ['[Header]', 'st FileType = "%s"' % (r.choice(('MechProfile',) * 6 + ('Mxchprofile', 'M', 'MechProfilf', 'MechProfile2', 'Nechprofile')) if getattr(self, 'vary_file_type', False) else 'MechProfile'), '[General]', 'st Name = "%s"' % r.choice(('COM-A', 'A long mech', 'x')),
                     f'f CurTonnage = {f32(r.choice((20.0, 35.0, 39.0, 40.0, 55.0, 60.0, 75.0, 80.0, 100.0)))!r}',
                     f'c Status = {r.choice((0, 1, 2, 3))}']
            if r.random() < 0.7:
                lines.append(f'l ResourcePoints = {r.choice((0, 50, 1000, 3200))}')
            lines += [f'l NameIndex = {r.randrange(0, 24)}', f'l NameVariant = {r.choice((0, 1, 2))}']
            if r.random() < 0.8:
                lines.append(f'l DescIndex = {r.choice((0, 5, 40, 100, 159, -1))}')
            lines += ['st icon = "%s"' % r.choice(('na.gif', 'mech1.tga', 'x' * 18)), f'ul Chassis = {r.randrange(0, 6)}']
            if r.random() < 0.8:
                lines.append(f'l ChassisBR = {r.choice((0, 25, 100, 900, -5))}')
            for key in ('Assigned', 'Deployed', 'Required', 'NotMineYet'):
                if r.random() < 0.5:
                    lines.append(f'b {key} = {r.choice(("TRUE", "FALSE", "1", "0"))}')
            if r.random() < 0.7:
                lines.append(f'l Pilot = {r.choice((-1, 0, 1, 2, 7))}')
            lines += ['st MechType = "m"', '[Engine]', f'f Tonnage = {f32(r.uniform(0, 20))!r}',
                      f'ul Rating = {r.choice((0, 150, 300))}', f'uc MaxRunSpeed = {r.choice((0, 3, 17, 54, 200))}',
                      '[Armor]', f'uc Type = {r.choice((0, 1, 3))}',
                      f'f Tonnage = {f32(r.choice((0.0, 1.5, 2.0, 5.0, 7.0, 9.0, 12.0, 14.0, 17.0, 18.0)))!r}']
            lines.append('[MaxArmorPoints]')
            if r.random() < 0.7:
                lines.append(f'l SellValue = {r.choice((0, 25, 90))}')
            lines += [f'uc {p_} = {r.choice((0, 5, 13, 30, 255))}' for p_ in PLATES]
            lines.append('[CurArmorPoints]')
            lines += [f'uc {p_} = {r.choice((0, 5, 13, 30, 255))}' for p_ in PLATES]
            lines += ['[InventoryInfo]', f'uc NumOther = {n_other}', f'uc NumWeapons = {n_weapons}', f'uc NumAmmo = {n_ammo}']
            count_items = n_other + n_weapons + n_ammo
            slots = [(i, j) for i in range(8) for j in range(SPACES[i])]
            r.shuffle(slots)
            placed = {}
            for item in range(count_items):
                if r.random() < 0.9 and slots:
                    placed[slots.pop()] = item
                if r.random() < 0.1 and slots:
                    placed[slots.pop()] = item
            jets = [i for i in range(N) if self.forms[i] == 0xb]
            use_jets = bool(getattr(self, 'vary_file_type', False) and n_other and jets and r.random() < 0.5)
            jet_id = r.choice(jets) if use_jets else 0  # (every "other" item the same form 0xb one: its copies are the jump jets addMech's text counts)
            if use_jets:  # a form 0xb item in several slots: the jump jet counts addMech's text picks from
                for _ in range(r.choice((3, 4, 6, 7, 9))):
                    if slots:
                        placed[slots.pop()] = 0
            for i, block in enumerate(LOCATIONS):
                lines += [f'[{block}]', f'uc CASE = {r.choice((0, 1, 1, 2))}',
                          f'uc CurInternalStructure = {r.choice((0, 1, 3, 8, 20))}', f'uc HotSpotNumber = {r.choice((0, 1, 5, 9))}']
                for j in range(SPACES[i]):
                    lines.append(f'uc[2] Component:{j} = {placed.get((i, j), 255)},{r.choice((1, 2)) if use_jets and placed.get((i, j)) == 0 else r.choice((0, 0, 0, 1, 2))}')
            for i in range(n_other):
                lines += [f'[Item:{i}]', f'uc MasterID = {jet_id if use_jets else r.randrange(N)}']
            for i in range(n_other, n_other + n_weapons):
                lines += [f'[Item:{i}]', f'uc MasterID = {r.choice(weapons)}', f'uc FacesForward = {r.choice((0, 1))}']
            for i in range(n_other + n_weapons, count_items):
                lines += [f'[Item:{i}]', f'uc MasterID = {r.choice(ammo or [0])}',
                          r.choice(('l Amount = -1', 'l Amount = 12', 'uc Amount = 7', 'l Amount = 0'))]
            name = f'm{k}'
            (self.dir / f'{name}.fit').write_bytes(('FITini\r\n' + '\r\n'.join(lines) + '\r\nFITend\r\n').encode())
            names.append(name)
        return names

    def block_stubs(self):
        """The stand-ins for the blocks addMech makes with `blocks` set, put in on first use (the purchase tests' subclasses have their own)."""
        if getattr(self, 'lab', None) is not None:
            return
        o, p = self.o, self.probe
        o.stub_function(MECH_REPAIR_INIT, lambda o_: (o_.write(o_.ecx + 4, bytes(0x580)), 0)[1], 4)  # the blocks addMech makes with `blocks` set, as the scenario test
        o.stub_function(MECH_INV_INIT, lambda o_: 0, 4)
        o.stub_function(SET_INVENTORY, lambda o_: 0, 4)
        p.probe_ps_hooks.argtypes, p.probe_ps_hooks.restype = [], None
        p.probe_ps_hooks()
        p.probe_br_lab.argtypes, p.probe_br_lab.restype = [I32], None
        o.stub_function(0x0060e440, lambda o_: o_.ecx, 0)  # aObject's constructor and the four init calls the blocks make, as the pilots test
        for addr in (0x006d46a0, 0x006d6020, 0x006d7620, 0x0071d520):
            o.stub_function(addr, lambda o_: 0, 0)
        o.stub_function(0x0060e4d0, lambda o_: 0, 0)
        # The lab screen BriefingBox::init takes its port from (Logistics +0x4e8), an lObject of its own on both sides.
        lab = self.make_l(tp.LOBJECT, 0, 0, 64, 64, loose=1)
        self.lab = lab
        p.probe_br_lab(lab)  # (the port keeps it: with no repair block its deleteMech does nothing with it)

    def make_packets(self, names):
        """mechs.pak: each profile as a packet, with a Pilot key (replaceMech asserts one), written by the port's PacketFile."""
        p = self.probe
        pak = p.probe_pak_new()
        p.probe_pak_create(pak, b'mechs.pak')
        p.probe_pak_reserve(pak, len(names), 1)
        for k, name in enumerate(names):
            text = (self.dir / f'{name}.fit').read_bytes().decode('latin-1')
            pilot = 5 if k % 4 == 3 else k % 3 - 1  # (5: no mech of the list has it: replaceMech's 5)
            if 'l Pilot' not in text:
                text = text.replace('[General]\r\n', '[General]\r\nl Pilot = %d\r\n' % pilot, 1)
            elif k % 4 == 3:
                text = re.sub(r'l Pilot = -?\d+', 'l Pilot = 5', text)
            p.probe_pak_write(pak, k, text.encode('latin-1'), len(text), 0)
        p.probe_pak_close(pak)
        p.probe_pak_delete(pak)
        self.npackets = len(names)

    # --- the lists ---
    def mech_at(self, h, index):
        a = self.o.r32(self.mlists[h])
        while a and index > 0:
            a = self.o.r32(a + 0x254)
            index -= 1
        return a

    def mech_index(self, h, addr):
        a, k = self.o.r32(self.mlists[h]), 0
        while a:
            if a == addr:
                return k
            a, k = self.o.r32(a + 0x254), k + 1
        return -1

    def orig_mech(self, m):
        o, r32 = self.o, self.o.r32

        def f(off):
            return s32(r32(m + off))

        def b(off):
            return o.read(m + off, 1)[0]
        v = [f(0)] + [b(0x04 + i) for i in range(9)]
        for off in (0x10, 0x14, 0x18, 0x28, 0x44, 0x9c, 0xa0, 0xa4):
            ptr = r32(m + off)
            v += [-7] if ptr == 0 else self.text_at(ptr, 0x400) + [-1]
        def g(off):
            bits = r32(m + off)
            # (a NaN's sign: the x87 makes a negative one, the port's machine a positive one)
            return 0x7fc00000 if (bits & 0x7f800000) == 0x7f800000 and bits & 0x7fffff else s32(bits)
        for off in (0x1c, 0x20, 0x24, 0x30, 0x34, 0x38, 0x40, 0x48, 0x4c, 0x54, 0x6c, 0x74, 0x78, 0x7c, 0x80, 0x84, 0xa8, 0xac,
                    0xb0, 0xb4, 0xb8, 0xbc, 0xc0, 0xc4, 0x238, 0x23c, 0x240):
            v.append(g(off) if off in (0x24, 0x48, 0x54, 0xa8, 0xac, 0xb0, 0x240) else f(off))
        for off in (0x2c, 0x50, 0x58, 0x59, 0x5a, 0x68):
            v.append(o.read(m + off, 1)[0] if off != 0x2c else b(off))
        v += [b(0xc8 + i) for i in range(0x170) if 0xc8 + i != 0xdf]
        for off in (0x8c, 0x90, 0x244, 0x248, 0x24c, 0x250):
            v.append(int(r32(m + off) != 0))
        if r32(m + 0x8c):
            v += self.orig_dump(r32(m + 0x8c))
        return v

    def orig_dump_mechs(self, h):
        lst = self.mlists[h]
        v = [s32(self.o.r32(lst + 4))]
        a = self.o.r32(lst)
        while a:
            v += self.orig_mech(a)
            a = self.o.r32(a + 0x254)
        return v + [-99] + list(self.log)

    def check_mechs(self, h, what, heap=False):
        want = self.orig_dump_mechs(h)
        out = (I32 * 400000)()
        n = self.probe.probe_mech_dump(self.phandles[h], out, 400000)
        if n < 0:
            self.fail(f'the port\'s dump is {-n} numbers')
        got = list(out[:n])
        if want != got:
            k = next((i for i in range(min(len(want), len(got))) if want[i] != got[i]), min(len(want), len(got)))
            if os.environ.get('MECH_DEBUG'):
                print('original', want[:k + 40], '\nport', got[:k + 40])
            self.fail(f'{what}: the mechs differ at number {k}: original {want[max(0, k - 60):k + 40]}, port {got[max(0, k - 60):k + 40]}')
        self.seen['dumps'] += 1
        if heap:
            self.compare_heap(self.lheap, 'logisticsHeap', what)
            self.seen['heaps'] += 1

    def new_mech_list(self):
        o = self.o
        lst = o.call(LIST_NEW, stack_args=(0xc,))  # (what every caller in the exe asks for)
        o.call(LIST_CTOR, ecx=lst)
        self.mlists.append(lst)
        self.phandles.append(self.probe.probe_mech_new_list())
        return len(self.mlists) - 1

    def run_mech_op(self, h, op, a=0, b=0, c=0, d=0, name=b'', what=''):
        if os.environ.get('MECH_TRACE'):
            print('op', what, op, (a, b, c, d), name, flush=True)
        try:
            return self.run_mech_op2(h, op, a, b, c, d, name, what)
        except Exception:
            import unicorn
            print('FAULT', what, 'op', op, (a, b, c, d), 'eip', hex(self.o.uc.reg_read(unicorn.x86_const.UC_X86_REG_EIP)), flush=True)
            try:
                esp = self.o.uc.reg_read(unicorn.x86_const.UC_X86_REG_ESP)
                args = [self.o.r32(esp + 4 * k) for k in range(1, 5)]
                print('  assert args', [hex(x) for x in args], [self.o.read(x, 40).split(b'\0')[0] for x in args[2:] if 0x400000 < x < 0x900000], flush=True)
            except Exception:
                pass
            raise

    def run_mech_op2(self, h, op, a=0, b=0, c=0, d=0, name=b'', what=''):
        o = self.o
        lst = self.mlists[h]
        mech = self.mech_at(h, a) if op >= 10 and op not in (20, 22, 23, 24, 26, 29, 30, 31) else 0
        want = None
        if op == 0:
            text = o.alloc(16)
            o.write(text, name + b'\0')
            m = o.call(ADD_NAME, ecx=lst, stack_args=(text, u(a), u(b), 0))
            o.write(m + 0x1d0, b'\xff' * 0x60)
            o.u32(m + 0x240, 0)
            want = int(m != 0)
        elif op == 1:
            want = s32(o.call(REMOVE_INDEX, ecx=lst, stack_args=(u(a) & 0xff,)))
        elif op == 2:
            m = self.mech_at(h, a)
            want = s32(o.call(REMOVE_MECH, ecx=lst, stack_args=(m,)))
        elif op == 3:
            out = o.alloc(8)
            want = s32(o.call(EXTRACT, ecx=lst, stack_args=(u(a), out)))
            if want == 0:
                self.limbo = o.r32(out)
        elif op == 4:
            want = s32(o.call(ADD_MECH, ecx=lst, stack_args=(self.limbo, u(a)))) if self.limbo else -5
            self.limbo = 0
        elif op == 5:
            want = s32(o.call(MECH_INDEX, ecx=lst, stack_args=(self.mech_at(h, a),)))
        elif op == 6:
            want = s32(o.call(COUNT, ecx=lst))
        elif op == 7:
            want = s32(o.call(PILOT_INDEX, ecx=lst, stack_args=(u(a),)))
        elif op == 8:
            out = o.alloc(8)
            r_ = s32(o.call(INFO, ecx=lst, stack_args=(u(a), out)))
            want = -1 if r_ != 0 else self.mech_index(h, o.r32(out))
        elif op == 9:
            text = o.alloc(16)
            o.write(text, name + b'\0')
            want = s32(o.call(SAVE_TEXT, ecx=lst, stack_args=(text, u(a))))
        elif op == 10:
            want = s32(o.call(PILOT_MOD, ecx=mech)) if mech else -9
        elif op == 11:
            if mech:
                o.call(COST, ecx=mech, stack_args=(u(b),))
                want = s32(o.r32(mech + 0x34))
            else:
                want = -9
        elif op == 12:
            want = s32(o.call(CALC_BR, ecx=mech)) if mech else -9
        elif op == 13:
            want = s32(o.call(LARGE, ecx=mech, stack_args=(u(b),))) if mech else -9
        elif op == 14:
            want = s32(o.call(SMALL, ecx=mech, stack_args=(u(b),))) if mech else -9
        elif op == 15:
            if mech:
                o.call(PLACE, ecx=mech, stack_args=(u(b), u(c), u(d)))
                want = 0
            else:
                want = -9
        elif op == 16:
            if mech:
                o.call(LOAD_DESC, ecx=mech, stack_args=(u(b),))
                want = 0
            else:
                want = -9
        elif op == 17:
            if mech:
                o.call(STATUS, ecx=mech)
                want = struct.unpack('<i', struct.pack('<f', float(o.st0())))[0]
            else:
                want = -9
        elif op == 18:
            if mech:
                o.u32(mech + 0xb4, u(b))
                want = 0
            else:
                want = -9
        elif op == 19:
            if mech:
                o.u32(mech + 0x84, u(b))
                o.u32(mech + 0x250, self.warriors[c] if 0 <= c < self.nw else 0)
                want = 0
            else:
                want = -9
        elif op == 20:
            m = self.mech_at(h, a)
            if m:
                o.write(m + b, bytes([c & 0xff]))
                want = 0
            else:
                want = -9
        elif op == 21:
            want = s32(o.call(HIT, ecx=o.r32(mech + 0x8c), stack_args=(u(b) & 0xff, u(c) & 0xff))) if mech else -9
        elif op == 23:
            o.call(LIST_DESTROY, ecx=lst)
            want = 0
        elif op == 24:
            o.call(LIST_DELETE, stack_args=(lst,))
            want = 0
        elif op in (30, 31):
            self.block_stubs()
            o.u32(self.logistics + 0x4e8, self.made[self.lab])  # (set for the call only: deleteMech takes the lab's pane out when there is one)
            pf = o.alloc(0x6c)
            o.write(pf, bytes(0x6c))
            o.call(PAK_CTOR, ecx=pf)
            path = o.alloc(16)
            o.write(path, b'mechs.pak\0')
            if s32(o.call(PAK_OPEN, ecx=pf, stack_args=(path, 1, 0x32))) != 0:
                want = -7
            else:
                res = o.call(REPLACE if op == 30 else ADD_PACKET, ecx=lst, stack_args=(pf, u(a)))
                want = s32(res) if op == 30 else int(res != 0)
                o.call(PAK_CLOSE, ecx=pf)
            o.call(PAK_DTOR, ecx=pf)
            o.u32(self.logistics + 0x4e8, 0)
            m = o.r32(lst)
            while m:
                if o.r32(m + 0x244):
                    o.write(m + 4, bytes(9))  # (the file name the by-name addMech sets: the original leaves it as the heap held it, the port zeros it: FIX (A))
                    o.write(m + 0x1d0, b'\xff' * 0x60)  # (as op 0)
                    o.u32(m + 0x240, 0)
                    o.u32(m + 0x244, 0)
                    o.u32(m + 0x248, 0)
                    o.u32(m + 0x90, 0)
                m = o.r32(m + 0x254)
        elif op == 29:
            m = self.mech_at(h, a)
            if m and 0 <= b < len(NULLABLE):
                o.u32(m + NULLABLE[b], 0)
                want = 0
            else:
                want = -9 if not m else -1
        elif op == 27:
            if mech:
                for _ in range(12):
                    for mid in range(b):
                        o.call(REMOVE_ITEM, ecx=o.r32(mech + 0x8c), stack_args=(mid, u(-1)))
                want = 0
            else:
                want = -9
        elif op == 26:
            want = s32(o.call(MECH_SIZE, ecx=lst, stack_args=(u(a),)))
        elif op == 25:
            if mech:
                o.write(mech + 0x24, struct.pack('<f', float(b)))
                want = 0
            else:
                want = -9
        got = self.probe.probe_mech_op(self.phandles[h], op, a, b, c, d, name)
        if op == 17 and want != -9:
            want, got = struct.unpack('<f', struct.pack('<i', want))[0], struct.unpack('<f', struct.pack('<i', got))[0]
            if not (want == got or (want != want and got != got)):
                if os.environ.get('MECH_DEBUG'):
                    m = self.mech_at(h, a)
                    print('pilot', s32(self.o.r32(m + 0xb4)), 'f84', self.o.r32(m + 0x84), 'w', hex(self.o.r32(m + 0x250)),
                          'armor', list(self.o.read(m + 0xc8, 0x18)), 'inv', self.orig_dump(self.o.r32(m + 0x8c)))
                self.fail(f'{what}: the original gave {want}, the port {got}')
            return
        if want != got:
            self.fail(f'{what}: the original gave {want}, the port {got}')
        return want


def run_round(t, r, rnd, calls):
    t.vary_file_type = True  # (the cases only this test takes: other file types, which the original asserts on, and the rest of 2b; the purchase tests' stop on any assert)
    t.make_world(r)
    names = t.make_profiles(r, 12)
    t.make_packets(names)
    handles = [t.new_mech_list() for _ in range(r.randrange(1, 3))]
    n = 0
    for step in range(r.randrange(60, 140)):
        h = r.choice(handles)
        what = f'round {rnd} call {step}'
        x = r.random()
        count = s32(t.o.r32(t.mlists[h] + 4))
        if r.random() < 0.07:
            if count and r.random() < 0.4:
                t.run_mech_op(h, 29, r.randrange(0, count), r.choice((4, 5)), what=f'{what}: a pointer cleared before replaceMech')
            t.run_mech_op(h, r.choice((30, 30, 31)), r.choice((3, 7, 11)) if t.npackets > 11 and r.random() < 0.3 else r.randrange(0, t.npackets), what=f'{what}: replaceMech or addMech from the packet file')
            t.seen['packets'] += 1
        elif count == 0 and t.limbo and r.random() < 0.5:
            t.run_mech_op(h, 4, 1, what=f'{what}: addMech(mech) sorted into an empty list')
            t.seen['moves'] += 1
        elif count == 0 and r.random() < 0.25:
            t.run_mech_op(h, r.choice((1, 2, 5, 6, 7, 8, 26)), r.randrange(0, 4), what=f'{what}: on an empty list')
            t.seen['queries'] += 1
        elif x < 0.2 or count == 0:
            if count >= 10:
                continue
            t.run_mech_op(h, 0, r.choice((0, 1, 2)), r.choice((0, 1)), name=r.choice(names).encode(), what=f'{what}: addMech')
            t.seen['adds'] += 1
        elif x < 0.28 and r.random() < 0.3:
            a = r.randrange(0, count)
            for b in range(len(NULLABLE)):
                if r.random() < 0.4:
                    t.run_mech_op(h, 29, a, b, what=f'{what}: a pointer cleared before the removal')
            t.run_mech_op(h, 2, a, what=f'{what}: removeMech of a mech with cleared pointers')
            t.seen['removes'] += 1
        elif x < 0.28:
            t.run_mech_op(h, r.choice((1, 2)), r.randrange(0, count + 1) if r.random() < 0.2 else r.randrange(0, count),
                          what=f'{what}: removeMech')
            t.seen['removes'] += 1
        elif x < 0.34:
            if t.limbo:
                t.run_mech_op(h, 4, r.choice((0, 1)), what=f'{what}: addMech(mech)')
            else:
                t.run_mech_op(h, 3, r.randrange(0, count + 1), what=f'{what}: extractMech')
            t.seen['moves'] += 1
        elif x < 0.42:
            t.run_mech_op(h, r.choice((5, 6, 7, 8, 26)), count + r.randrange(0, 4) if r.random() < 0.25 else r.randrange(0, count),
                          what=f'{what}: query')
            t.seen['queries'] += 1
        elif x < 0.44:
            a = r.randrange(0, count)
            t.run_mech_op(h, 27, a, N, what=f'{what}: every item removed')
            t.run_mech_op(h, r.choice((11, 12)), a, r.choice((0, 1)), what=f'{what}: calc on an empty inventory')
        elif x < 0.47:
            t.run_mech_op(h, 9, r.randrange(0, count + 1), name=b'save', what=f'{what}: saveMechText')
            t.seen['saves'] += 1
        elif x < 0.55:
            a = r.randrange(0, count)
            t.run_mech_op(h, r.choice((10, 11, 12)), a, r.choice((0, 1)), what=f'{what}: calc')
            t.seen['costs'] += 1
        elif x < 0.7:
            a = r.randrange(0, count)
            if r.random() < 0.2:  # directed: the second list of a low form 3 item and then a form 0xb item; the special items twice; 56 of one small weapon
                kind = r.randrange(0, 3)
                if kind == 0:
                    low = r.choice((1, 2, 3, 5, 6))
                    sequence = [low, low, low, r.choice((10, 11, 12, 13)), r.choice((10, 11, 12, 13))]
                elif kind == 1:
                    sequence = [0x21, 4, 0x21, 4, 0x21]
                else:
                    large = {0x64, 0x65, 0x66, 0x67, 0x68, 0x6e, 0x6f, 0x70, 0x71, 0x79, 0x7a, 0x83, 0x84, 0x8d, 0x8e, 0x91, 0x92, 0x96, 0x97, 0x9a}
                    small = [i for i in range(100, N) if i not in large]
                    sequence = [r.choice(small)] * 56 if r.random() < 0.7 else [r.choice([i for i in range(100) if t.forms[i] in (4, 0xe)] or [0])] * 14
                for item in sequence:
                    t.run_mech_op(h, 15, a, item, r.randrange(0, 12), r.randrange(0, 4), what=f'{what}: placeItem {item} (directed)')
                    t.seen['places'] += 1
            elif r.random() < 0.15:  # the same item until every slot of its kind is taken (placeItem's full lists)
                slotted = [i for i in range(100) if t.forms[i] in (1, 2, 0xd, 0x10, 0x11)] or [0]
                item = r.choice((r.choice(slotted), 1, 2, 3, 5, 6, 4, 0x21, 4, 0x21, 100, 101, 0x6e, 0x79, 0x83, 1, 2, 3, 5, 6, 4, 0x21, 10, 11, 12, 13, r.randrange(0, 100), r.randrange(100, N), r.randrange(100, N)))
                if item < 100 and item not in (1, 2, 3, 5, 6) and r.random() < 0.3:  # a low form 3 item, then a form 0xb item: the slots form 0xb counts
                    low = r.choice((1, 2, 3, 5, 6))
                    for _ in range(2):
                        t.run_mech_op(h, 15, a, low, r.randrange(0, 12), r.randrange(0, 4), what=f'{what}: placeItem low form 3')
                    item = r.choice((10, 11, 12, 13))
                for _ in range(14):
                    t.run_mech_op(h, 15, a, item, r.randrange(0, 12), r.randrange(0, 4), what=f'{what}: placeItem {item} until full')
                    t.seen['places'] += 1
            elif r.random() < 0.7:
                item = r.choice([r.randrange(0, 100), r.randrange(100, N)])
                t.run_mech_op(h, 15, a, item, r.randrange(0, 12), r.randrange(0, 4), what=f'{what}: placeItem {item}')
                t.seen['places'] += 1
            else:
                t.run_mech_op(h, r.choice((13, 14)), a, r.randrange(0, 8), what=f'{what}: weapon count')
        elif x < 0.9:
            a = r.randrange(0, count)
            y = r.random()
            if y < 0.3:
                t.run_mech_op(h, 18, a, r.randrange(-1, t.nw + 2), what=f'{what}: pilot')
            elif y < 0.4:
                t.run_mech_op(h, 19, a, r.choice((0, 1)), r.randrange(-1, t.nw + 1), what=f'{what}: warrior')
            elif y < 0.65:
                t.run_mech_op(h, 20, a, r.choice((0xc9, 0xca, 0xcb, 0xcc, 0xd1, 0xd2, 0xd3, 0xd4, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde,
                                                  0xcd, 0xce, 0xcf, 0xd0)), r.choice((0, 1, 5, 20, 50, 255)), what=f'{what}: armor')
            elif y < 0.8:
                inv = t.o.r32(t.mech_at(h, a) + 0x8c)
                stats = t.o.read(inv + 8, 1)[0] if inv else 0
                if stats and inv and t.o.r32(inv):  # 0x006e8450 reads the first item with no test: the original faults on an empty list
                    t.run_mech_op(h, 21, a, r.randrange(0, stats), r.randrange(1, 4), what=f'{what}: hit')
            elif y < 0.9:
                t.run_mech_op(h, 25, a, r.choice((10, 30, 40, 55, 60, 79, 80, 100)), what=f'{what}: tonnage')
            else:
                t.run_mech_op(h, 16, a, r.randrange(-1, N), what=f'{what}: loadDescription')
                t.seen['descriptions'] += 1
        else:
            t.run_mech_op(h, 17, r.randrange(0, count), what=f'{what}: calcStatus')
            t.seen['statuses'] += 1
        t.check_mechs(h, what, heap=(n % 4 == 0))
        n += 1
    for h in handles:
        if r.random() < 0.3:
            for _ in range(s32(t.o.r32(t.mlists[h] + 4))):
                t.run_mech_op(h, 1, 0, what=f'round {rnd}: removed before the destroy')
        t.run_mech_op(h, 23, what=f'round {rnd}: destroy')
        t.check_mechs(h, f'round {rnd}: destroyed')
        t.run_mech_op(h, 24, what=f'round {rnd}: delete')
    t.compare_heap(t.lheap, 'logisticsHeap', f'round {rnd}: the end')
    t.mlists.clear()
    t.phandles.clear()
    return calls + n


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 235)
    t = Mechs()
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the mechs, {calls} calls in {rounds} rounds ({s["adds"]} added, {s["removes"]} removed, {s["moves"]} moved, '
                 f'{s["queries"]} queries, {s["saves"]} saves, {s["costs"]} calcs, {s["places"]} placeItems, {s["statuses"]} '
                 f'calcStatus, {s["descriptions"]} descriptions, {s["dumps"]} state compares, {s["heaps"]} heap compares), '
                 f'against the original')


if __name__ == '__main__':
    main()
