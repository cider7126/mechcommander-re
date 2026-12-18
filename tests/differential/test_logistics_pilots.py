"""The player's pilots and vehicles (logwarrior.cpp, logvehicle.cpp, docs/logistics.md, L7: LogWarrior, LogWarriorList,
LogVehicle, LogVehicleList) against the original x86, on test_logistics_panes.py's logistics heap.

    .venv/bin/python tests/differential/test_logistics_pilots.py [rounds] [seed]

Each of `rounds` (default 20) rounds writes the components' table (test_logistics_mechs.py's), a description file, a
dozen warrior profiles and a dozen vehicle profiles (.fit: every key addWarrior and addVehicle read, the optional
ones dropped at random, a random 0 to 5 items of each kind), two packet files of the same kinds of profiles, a few
mechs (their pilots, for reorder), then makes a few warrior lists and a few vehicle lists and calls, on both:
addWarrior (by name, from a packet, a warrior taken out of another list; sorted or not), replaceWarrior, extractWarrior,
heal, removeWarriorAtIndex, removeWarrior, getWarriorCount, getWarriorSize, getWarriorProfile, getWarriorBrain, getID,
saveWarriorText, getWarriorInfo, getWarriorIndex, exists, setDeployed, reorder, loadDescription, calcRank (the skills
changed between calls, some with the weightings all 0, a 0/0 mean), destroy; addVehicle (by name with the blocks on or off, from a packet), removeVehicle (by
index and by vehicle), getVehicleInfo, getVehicleCount, getVehicleIndex, getVehicleSize, saveVehicleText,
calcVehicleCost, loadDescription, replaceVehicle, then destroy and delete. After each call: its result, every
warrior's or vehicle's fields (texts, numbers, the inventory list with its copies, the blocks), the mechs' pilots, the
log of what the stand-ins were called with, and every 4 calls the logistics heap.

What the port stands in for (docs/fixes.md, LogWarriorHooks and LogVehicleHooks): the blocks the adds make and the
deletes take away (PilotInventoryBlock, VehicleInventoryBlock, VehicleRepairBlock, BriefingBox: their init functions
and destructors' inner calls are stubs on the original, the heap blocks and their sizes are the same on both);
cLoadString's text is the exe's on both; the profile writers (L9) run on both, into data/save/temp of the test's folder
(the mech test's file stubs). The bytes the original's adds leave as they were in the heap
(a warrior's +0x90 and, from a packet, its +0x0 to +0xb; a vehicle's +0x20 and the bytes after its file name) are set
to 0 after each add, where the port does it itself (FIX (A)).
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_logistics_mechs as tm  # noqa: E402
from heaps import s32  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ESP  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from test_logistics_panes import LOBJECT  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
GLOBAL_LOG, WARRIOR_PATH = 0x00808634, 0x007aa924
W_CTOR, W_DESTROY, W_ADD_NAME, W_REPLACE, W_ADD_PAK, W_ADD_NODE = (0x006e8fc0, 0x006e8fd0, 0x006e9000, 0x006e9080,
                                                                     0x006e9620, 0x006ea4a0)
W_EXTRACT, W_HEAL, W_REMOVE_INDEX, W_REMOVE_ID, W_COUNT, W_SIZE = 0x006ea570, 0x006ea5d0, 0x006ea630, 0x006ea660, 0x006ea7c0, 0x006ea7d0
W_PROFILE, W_BRAIN, W_GET_ID, W_SAVE, W_INFO, W_INDEX = 0x006ea800, 0x006ea850, 0x006ea8a0, 0x006ea9f0, 0x006eaa30, 0x006eaa70
W_EXISTS, W_DEPLOYED, W_REORDER, W_LOAD_DESC, W_RANK = 0x006eaaa0, 0x006eac50, 0x006eac90, 0x006fd300, 0x006fd290
SKILL_WEIGHTINGS = 0x007932dc
NAN_RNG = random.Random(7)
WARRIOR_RANK_SCALE = 0x007932ec
WARRIOR_NULLABLE = (0x14, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x40, 0x128)  # deleteWarrior's null tests (0x006ea690)
# A file FitIniFile opens with no General block: addWarrior's saved-pilots read (0x006e9726) takes its first long as
# the count; the FIT header line must hold no 0 byte, so the count is <= 0 (this one) or at least 0x01010101. (The
# header's 11-byte read ends at this '\r': the second '\r' starts an empty line, so [Other] starts its own.)
BINARY_WARRIOR = b'\x80\x80\x80\x80FITini\r\r\n[Other]\r\nl x = 1\r\nFITend\r\n'
# addVehicle's saved-vehicles read (0x006fb779) on a file with no General block takes the first long as the count: the same
# bytes, count <= 0 (a count past 0x01010101 is the only other one a FIT header line allows, and it reads that many records).
BINARY_VEHICLE = BINARY_WARRIOR


def fnv(data):
    h = 0x811c9dc5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xffffffff
    return h
VEHICLE_NULLABLE = (0x18, 0x28, 0x44, 0x8c, 0x90, 0xc0, 0xc4)  # deleteVehicle's null tests (0x006fc400)
V_NEW, V_CTOR, V_DELETE, V_DESTROY = 0x006fb530, 0x006fb520, 0x006fb550, 0x006fb570
V_INDEX, V_ADD_NAME, V_REPLACE, V_ADD_PAK = 0x006fb5a0, 0x006fb5d0, 0x006fb670, 0x006fb680
V_BINARY = 0x006fc5b0
V_REMOVE_INDEX, V_REMOVE, V_INFO, V_COUNT, V_SIZE, V_SAVE = 0x006fc380, 0x006fc3c0, 0x006fc520, 0x006fc560, 0x006fc570, 0x006fc660
V_COST, V_LOAD_DESC, V_ADD_FIT = 0x006eaf90, 0x006fd470, 0x006fb710
FIT_CTOR, FIT_OPEN, FIT_CLOSE = 0x00649090, 0x00649ed0, 0x00649f50
PAK_CTOR, PAK_OPEN = 0x0064d110, 0x0064d170
INIT_PILOT, INIT_V_INV, INIT_V_REPAIR, INIT_BRIEFING = 0x006d5f60, 0x006d7410, 0x0071d4d0, 0x0071e6c0
A_CTOR, A_DTOR = 0x0060e440, 0x0060e4d0
NOOPS = (0x006d46a0, 0x006d6020, 0x006d7620, 0x0071d520)
CALLSIGNS = ['Ace', 'Bear', 'Cat', 'Dingo', 'Eagle', 'Fox', 'Gnat', 'Hawk', 'Ibis', 'Jay', 'Aa', 'Ab', 'Zed', 'Aaa',
             '\xe9clair', '\xc9mile', 'ace', 'Bea']
SIGNATURES = {
    'probe_br_lab': ([I32], None),
    'probe_pil_setup': ([I32, ctypes.POINTER(I32), S, I32, ctypes.POINTER(I32)], None),
    'probe_pil_mech_count': ([I32], None),
    'probe_pil_new_list': ([I32], I32), 'probe_pil_open_pak': ([S], I32), 'probe_pil_clear': ([], None),
    'probe_pil_dump': ([I32, I32, ctypes.POINTER(I32), I32], I32),
    'probe_pil_warrior_op': ([I32] * 5 + [P], I32), 'probe_pil_vehicle_op': ([I32] * 6 + [P], I32),
}


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def sb(x):
    return x - 256 if x > 127 else x


class Pilots(tm.Mechs):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.counter = 0
        o.stub_function(A_CTOR, lambda o_: o_.ecx, 0)
        for addr in NOOPS:
            o.stub_function(addr, lambda o_: 0, 0)

        def dtor(o_):
            # BriefingBox's own vdtor (returns to 0x6ed3f5) is the real one on both sides: not a stood-in block
            if o_.r32(o_.uc.reg_read(UC_X86_REG_ESP)) != 0x006ed3f5:
                self.log.append(100)
            return 0
        o.stub_function(A_DTOR, dtor, 0)

        def init(kind, reads_vehicle):
            def fn(o_):
                this = o_.ecx
                owner = o_.arg(0)
                self.log += [kind, s32(o_.r32(owner + (0x1c if reads_vehicle else 0x18)))]
                if kind in (1, 2):
                    o_.u32(this + 0x4c0, self.counter)
                    self.counter += 1
                return 0
            return fn
        o.stub_function(INIT_PILOT, init(1, False), 4)
        o.stub_function(INIT_V_INV, init(2, True), 4)
        o.stub_function(INIT_V_REPAIR, init(3, True), 4)

        # The lab screen BriefingBox::init takes its port from (Logistics +0x4e8), an lObject of its own on both sides.
        lab = self.make_l(LOBJECT, 0, 0, 64, 64, loose=1)
        o.u32(self.logistics + 0x4e8, self.made[lab])
        p.probe_br_lab(lab)
        self.lists = {0: [], 1: []}
        self.handles = {0: [], 1: []}
        self.wlimbo = 0
        self.dead = set()
        self.opaks = []
        self.seen.update(adds=0, removes=0, moves=0, queries=0, reorders=0, ranks=0, nan_ranks=0, heals=0, saves=0, descriptions=0)

    # --- the world ---
    def make_world(self, r):
        super().make_world(r)
        o, p = self.o, self.probe
        lg = self.logistics
        self.counter = 0
        self.log.clear()
        o.write(WARRIOR_PATH, b'\0')
        o.u32(lg + 0x18a0, 0)
        # The mechs reorder moves the pilots of (+0xb4, next at +0x254; the list at +0x1c4).
        self.nmech = r.randrange(0, 5)
        pilots = [r.randrange(-1, 6) for _ in range(self.nmech)]
        nodes = [o.alloc(0x260) for _ in range(self.nmech)]
        for k, a in enumerate(nodes):
            o.write(a, bytes(0x260))
            o.u32(a + 0xb4, pilots[k] & 0xffffffff)
            o.u32(a + 0x254, nodes[k + 1] if k + 1 < self.nmech else 0)
        ml = o.alloc(16)
        o.u32(ml, nodes[0] if nodes else 0)
        o.u32(ml + 4, self.nmech)
        o.u32(lg + 0x1c4, ml)
        self.mech_list = ml
        self.fake_mechs = nodes
        p.probe_pil_setup(0, (I32 * 1)(0), b'obj.pak', self.nmech, (I32 * max(1, self.nmech))(*pilots))
        self.write_profiles(r)
        self.opaks = []
        for name in (b'wp.pak', b'vp.pak'):
            pf = o.alloc(0x70)
            o.call(PAK_CTOR, ecx=pf)
            if s32(o.call(PAK_OPEN, ecx=pf, stack_args=(self.cstr(name.decode()), 1, 50))) != 0:
                raise SystemExit('FAIL: the original could not open ' + name.decode())
            self.opaks.append(pf)
            if p.probe_pil_open_pak(name) < 0:
                raise SystemExit('FAIL: the port could not open ' + name.decode())
        self.wlimbo = 0

    def warrior_text(self, r, callsign=None):
        def opt(prob):
            return r.random() < prob
        lines = ['[General]', 'st Name = "%s"' % ''.join(r.choice('abcdef ghij') for _ in range(r.randrange(1, 40))),
                 f'l NameIndex = {r.randrange(0, 90)}', 'st Callsign = "%s"' % (callsign or r.choice(CALLSIGNS)),
                 'st Picture = "%s"' % ''.join(r.choice('xyz01') for _ in range(r.randrange(1, 20))),
                 'st pilotVideo = "%s"' % ''.join(r.choice('xyz01') for _ in range(r.randrange(1, 20))),
                 'st pilotAudio = "%s"' % ''.join(r.choice('xyz01') for _ in range(r.randrange(1, 20))),
                 'st Brain = "%s"' % ''.join(r.choice('abc_') for _ in range(r.randrange(1, 60)))]
        if opt(0.8):
            lines.append(f'l DescIndex = {r.choice((0, 5, 40, 100, 159, -1))}')
        lines.append(f'l paintScheme = {r.randrange(0, 12)}')
        for key in ('Assigned', 'Sold', 'NotMineYet', 'Ejected'):
            if opt(0.4):
                lines.append(f'b {key} = {r.choice(("TRUE", "FALSE", "1", "0"))}')
        lines += ['[PersonalityTraits]'] + [f'c {k} = {r.randrange(-5, 100)}'
                                             for k in ('Professionalism', 'Decorum', 'Aggressiveness', 'Courage')]
        skills = [r.choice((r.randrange(-20, 100), r.randrange(40, 100), 127, -128, 0)) for _ in range(4)]
        names = ('Piloting', 'Jumping', 'Sensors', 'Gunnery')
        lines += ['[Skills]'] + [f'c {n} = {s}' for n, s in zip(names, skills)]
        for block in ('OriginalSkills', 'StartingSkills'):
            if opt(0.5):
                lines += [f'[{block}]'] + [f'c {n} = {r.randrange(-20, 100)}' for n in names if opt(0.7)]
        if opt(0.5):
            lines += ['[SkillPoints]'] + [f'f {n} = {f32(r.uniform(0, 30))!r}' for n in names if opt(0.7)]
        if opt(0.5):
            lines += ['[Affinities]', f'c MechClass = {r.randrange(0, 4)}', f'c MechType = {r.randrange(0, 9)}',
                      f'c WeaponClass = {r.randrange(0, 4)}', f'uc[2] WeaponTypes = {r.randrange(0, 20)},{r.randrange(0, 20)}']
        lines += ['[Status]', f'c Wounds = {r.choice((0, 0, 1, 2, 3, 4, 5, 6, 7, -2))}']
        return 'FITini\r\n' + '\r\n'.join(lines) + '\r\nFITend\r\n'

    @staticmethod
    def no_gunnery(text):
        """The warrior's OriginalSkills block, Piloting and Gunnery left out (in place of any it had)."""
        lines = text.split('\r\n')
        out, skip = [], False
        for line in lines:
            if line.startswith('['):
                skip = line == '[OriginalSkills]'
            if not skip:
                out.append(line)
        at = out.index('[Status]')
        return '\r\n'.join(out[:at] + ['[OriginalSkills]', 'c Jumping = 8', 'c Sensors = 9'] + out[at:])

    def vehicle_text(self, r):
        n_other, n_weapons, n_ammo = r.choice((0, 1, 3, 5)), r.choice((0, 1, 2, 4)), r.choice((0, 0, 1, 3))
        lines = ['[Header]', 'st FileType = "GroundVehicleProfile"', '[General]', f'l NameIndex = {r.randrange(0, 24)}',
                 f'f CurTonnage = {f32(r.choice((5.0, 10.0, 20.0, 35.0, 35.0, 55.0, 80.0)))!r}',
                 f'c Status = {r.choice((0, 1, 2, 3))}', f'ul Chassis = {r.randrange(0, 6)}',
                 'st Crew = "%s"' % ''.join(r.choice('abcxyz') for _ in range(r.randrange(1, 9)))]
        if r.random() < 0.7:
            lines.append(f'l ResourcePoints = {r.choice((0, 50, 1000, 3200))}')
        lines.append('st icon = "%s"' % r.choice(('na.gif', 'veh1.tga', 'x' * 18)))
        for key in ('Assigned', 'Deployed', 'Required'):
            if r.random() < 0.5:
                lines.append(f'b {key} = {r.choice(("TRUE", "FALSE", "1", "0"))}')
        if r.random() < 0.8:
            lines.append(f'l DescIndex = {r.choice((0, 5, 40, 100, 159, -1))}')
        lines += ['[Engine]', f'f Tonnage = {f32(r.uniform(0, 20))!r}', f'ul Rating = {r.choice((0, 150, 300))}',
                  f'uc MaxMoveSpeed = {r.choice((0, 3, 17, 54, 200))}', '[Armor]', f'uc Type = {r.choice((0, 1, 3))}',
                  f'f Tonnage = {f32(r.choice((0.0, 1.5, 2.0, 5.0)))!r}', '[InventoryInfo]', f'uc NumOther = {n_other}',
                  f'uc NumWeapons = {n_weapons}', f'uc NumAmmo = {n_ammo}']
        for i in range(n_other):
            lines += [f'[Item:{i}]', f'uc MasterID = {r.randrange(tm.N)}']
        for i in range(n_other, n_other + n_weapons):
            lines += [f'[Item:{i}]', f'uc MasterID = {r.randrange(tm.N)}', f'uc FacesForward = {r.choice((0, 1))}']
        for i in range(n_other + n_weapons, n_other + n_weapons + n_ammo):
            lines += [f'[Item:{i}]', f'uc MasterID = {r.randrange(tm.N)}',
                      r.choice(('l Amount = -1', 'l Amount = 12', 'uc Amount = 7', 'l Amount = 0', 'l Amount = 70000'))]
        for block in ('Front', 'Left', 'Right', 'Rear', 'Turret'):
            lines += [f'[{block}]', f'uc CurInternalStructure = {r.choice((0, 1, 3, 8, 20))}',
                      f'uc MaxArmorPoints = {r.choice((0, 5, 13, 30, 255))}', f'uc CurArmorPoints = {r.choice((0, 5, 13, 30, 255))}']
        return 'FITini\r\n' + '\r\n'.join(lines) + '\r\nFITend\r\n'

    def write_profiles(self, r):
        p = self.probe
        self.wnames, self.vnames = [], []
        for k in range(12):
            (self.dir / f'w{k}.fit').write_bytes(self.warrior_text(r).encode('latin-1'))
            self.wnames.append(f'w{k}')
            (self.dir / f'v{k}.fit').write_bytes(self.vehicle_text(r).encode('latin-1'))
            self.vnames.append(f'v{k}')
        if getattr(self, 'more_cases', False):
            (self.dir / 'wbin.fit').write_bytes(BINARY_WARRIOR)
            (self.dir / 'vbin.fit').write_bytes(BINARY_VEHICLE)
        for name, make in (('wp.pak', self.warrior_text), ('vp.pak', self.vehicle_text)):
            pak = p.probe_pak_new()
            p.probe_pak_create(pak, name.encode())
            p.probe_pak_reserve(pak, 8, 0)
            for c in range(8):
                text = make(r)
                if name == 'wp.pak' and c == 7 and getattr(self, 'more_cases', False):  # replaceWarrior 0x6e93e8, 0x6e9437
                    text = self.no_gunnery(text)
                text = text.encode('latin-1')
                p.probe_pak_write(pak, c, text, len(text), 0)
            p.probe_pak_close(pak)
            p.probe_pak_delete(pak)

    # --- the lists ---
    def new_list(self, kind):
        o = self.o
        if kind == 0:
            lst = o.alloc(16)
            o.write(lst, bytes(16))
            o.call(W_CTOR, ecx=lst)
        else:
            lst = o.call(V_NEW, stack_args=(0xc,))  # (what every caller in the exe asks for)
            o.call(V_CTOR, ecx=lst)
        self.lists[kind].append(lst)
        self.handles[kind].append(self.probe.probe_pil_new_list(kind))
        return len(self.lists[kind]) - 1

    def nodes(self, kind, h):
        o = self.o
        a, out = o.r32(self.lists[kind][h]), []
        while a:
            out.append(a)
            a = o.r32(a + (0xc if kind == 0 else 0xcc))
        return out

    def node_at(self, kind, h, index):
        nodes = self.nodes(kind, h)
        return nodes[index] if 0 <= index < len(nodes) else 0

    def node_index(self, kind, h, addr):
        nodes = self.nodes(kind, h)
        return nodes.index(addr) if addr in nodes else -1

    def g(self, bits):
        return 0x7fc00000 if (bits & 0x7f800000) == 0x7f800000 and bits & 0x7fffff else s32(bits)

    def orig_warrior(self, w):
        o, r32 = self.o, self.o.r32
        by = lambda off: o.read(w + off, 1)[0]
        v = [by(i) for i in range(12)] + [s32(r32(w + 0x10)), s32(r32(w + 0x18))]
        for off in (0x14, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x40):
            ptr = r32(w + off)
            v += [-7] if ptr == 0 else self.text_at(ptr, 0x400) + [-1]
        v += [s32(r32(w + off)) for off in (0x30, 0x34, 0x38, 0x3c, 0x44)]
        v += [sb(by(0x48 + i)) for i in range(16)]
        v += [self.g(r32(w + 0x58 + 4 * i)) for i in range(4)]
        v += [sb(by(0x68)), sb(by(0x69)), sb(by(0x6a)), by(0x6b), by(0x6c), self.g(r32(w + 0x70)), self.g(r32(w + 0x74))]
        v += [s32(r32(w + 0x78)), s32(r32(w + 0x7c)), s32(r32(w + 0x80)), s32(r32(w + 0x84)), by(0x88)]
        v += [s32(r32(w + off)) for off in (0x8c, 0x90, 0x94, 0x98, 0x9c)]
        block = r32(w + 0x128)
        v.append(int(block != 0))
        if block:
            v.append(s32(r32(block + 0x4c0)))
        return v

    def orig_vehicle(self, x):
        o, r32 = self.o, self.o.r32
        by = lambda off: o.read(x + off, 1)[0]
        v = [s32(r32(x))] + [by(0x04 + i) for i in range(9)]
        for off in (0x18, 0x28, 0x44):
            ptr = r32(x + off)
            v += [-7] if ptr == 0 else self.text_at(ptr, 0x400) + [-1]
        v += [s32(r32(x + 0x1c)), s32(r32(x + 0x20)), self.g(r32(x + 0x24)), sb(by(0x2c)), s32(r32(x + 0x30)),
              s32(r32(x + 0x40)), self.g(r32(x + 0x48)), s32(r32(x + 0x4c)), by(0x50), self.g(r32(x + 0x54)), by(0x58),
              by(0x59), by(0x5a), by(0x68), s32(r32(x + 0x74)), s32(r32(x + 0x78)), s32(r32(x + 0x7c)),
              s32(r32(x + 0x80)), s32(r32(x + 0x84))]
        v += self.text_at(x + 0x9c, 9) + [-1]
        v += [by(0xa5)] + [by(0xa6 + i) for i in range(15)]
        v += [s32(r32(x + 0xb8)), s32(r32(x + 0xbc))]
        v += [int(r32(x + off) != 0) for off in (0x90, 0xc0, 0xc4, 0xc8)]
        if r32(x + 0xc4):
            v.append(s32(r32(r32(x + 0xc4) + 0x4c0)))
        inv = r32(x + 0x8c)
        v.append(int(inv != 0))
        if inv:
            v += self.orig_dump(inv)
        return v

    def orig_dump_list(self, kind, h):
        o = self.o
        lst = self.lists[kind][h]
        v = [s32(o.r32(lst + 4))]
        for a in self.nodes(kind, h):
            v += self.orig_warrior(a) if kind == 0 else self.orig_vehicle(a)
        v.append(-98)
        v += [s32(o.r32(a + 0xb4)) for a in self.fake_mechs]
        return v + [-99] + list(self.log)

    def check(self, kind, h, what, heap=False):
        want = self.orig_dump_list(kind, h)
        out = (I32 * 600000)()
        n = self.probe.probe_pil_dump(kind, self.handles[kind][h], out, 600000)
        if n < 0:
            self.fail(f'the port\'s dump is {-n} numbers')
        got = list(out[:n])
        if want != got:
            k = next((i for i in range(min(len(want), len(got))) if want[i] != got[i]), min(len(want), len(got)))
            if os.environ.get('PIL_DEBUG'):
                print('original', want[max(0, k - 20):k + 40], '\nport', got[max(0, k - 20):k + 40])
            self.fail(f'{what}: the {"warriors" if kind == 0 else "vehicles"} differ at number {k} of {len(want)}/{len(got)}: '
                      f'original {want[max(0, k - 6):k + 6]}, port {got[max(0, k - 6):k + 6]}')
        self.seen['dumps'] += 1
        if heap:
            self.compare_heap(self.lheap, 'logisticsHeap', what)
            self.seen['heaps'] += 1

    def zero_new(self, kind, before, packet, by_name):
        o = self.o
        for a in self.all_nodes(kind):
            if a in before:
                continue
            if kind == 0:
                o.u32(a + 0x90, 0)
                if packet:
                    o.write(a, bytes(12))
                else:
                    name = bytes(self.text_at(a, 12))
                    o.write(a, name[:11].ljust(12, b'\0'))
            else:
                o.u32(a + 0x20, 0)
                if packet:
                    o.write(a + 4, bytes(12))
                else:
                    o.write(a + 0xd, bytes(3))

    def all_nodes(self, kind):
        return [a for h in range(len(self.lists[kind])) if (kind, h) not in self.dead for a in self.nodes(kind, h)]

    def reorder_safe(self, h):
        # (the original swaps `first` with the next warrior as if it were the one after it: a list it is not sorted for
        # loses warriors from its chain and then reads a null one; the port stops there: the guards test)
        o = self.o
        items = [(o.r32(a + 0x8c) != 0, s32(o.r32(a + 0x34))) for a in self.nodes(0, h)]
        n = len(items)
        if n < 2:
            return True
        i = 1
        while True:
            outer = i
            first_at, first = i - 1, items[i - 1]
            j = i
            while j < n:
                if first[0] or first[1] < items[j][1]:
                    if j != first_at + 1:
                        return False
                    items[first_at], items[j] = items[j], items[first_at]
                    first_at = j
                j += 1
            i += 1
            if not outer < n - 1:
                return True

    def rank_scale(self, s):
        self.o.write(WARRIOR_RANK_SCALE, struct.pack('<4f', *s))
        ctypes.memmove(ctypes.addressof(ctypes.c_float.in_dll(self.probe, 'WarriorRankScale')), struct.pack('<4f', *s), 16)

    def weightings(self, w):
        self.o.write(SKILL_WEIGHTINGS, struct.pack('<4f', w, w, w, w))
        ctypes.memmove(ctypes.addressof(ctypes.c_float.in_dll(self.probe, 'SkillWeightings')), struct.pack('<4f', w, w, w, w), 16)

    def run_warrior_op(self, h, op, a=0, b=0, c=0, name=b'', what=''):
        o = self.o
        if op == 19 and not self.reorder_safe(h):
            return None
        lst = self.lists[0][h]
        io = ctypes.create_string_buffer(name + b'\0', 512)
        want = None
        out_text = None
        before = set(self.all_nodes(0))
        w = self.node_at(0, h, a)
        if op == 0:
            want = s32(o.call(W_ADD_NAME, ecx=lst, stack_args=(self.cstr(name.decode('latin-1')), u(b))))
            self.zero_new(0, before, False, True)
        elif op == 1:
            want = s32(o.call(W_ADD_PAK, ecx=lst, stack_args=(self.opaks[0], u(a), u(b))))
            self.zero_new(0, before, True, False)
        elif op == 2:
            want = s32(o.call(W_REPLACE, ecx=lst, stack_args=(self.opaks[0], u(a))))
        elif op == 3:
            want = s32(o.call(W_ADD_NODE, ecx=lst, stack_args=(self.wlimbo, u(a)))) if self.wlimbo else -5
            self.wlimbo = 0
        elif op == 4:
            out = o.alloc(8)
            want = s32(o.call(W_EXTRACT, ecx=lst, stack_args=(u(a), out)))
            if want == 0:
                self.wlimbo = o.r32(out)
        elif op == 5:
            o.call(W_HEAL, ecx=lst, stack_args=(u(a),))
            want = 0
        elif op == 6:
            want = s32(o.call(W_REMOVE_INDEX, ecx=lst, stack_args=(u(a),)))
        elif op == 7:
            want = s32(o.call(W_REMOVE_ID, ecx=lst, stack_args=(u(a) & 0xff,)))
        elif op == 8:
            want = s32(o.call(W_COUNT, ecx=lst))
        elif op == 9:
            want = s32(o.call(W_SIZE, ecx=lst, stack_args=(u(a),)))
        elif op in (10, 11):
            buf = o.alloc(512)
            o.write(buf, bytes(512))
            want = s32(o.call(W_PROFILE if op == 10 else W_BRAIN, ecx=lst, stack_args=(u(a), buf)))
            out_text = bytes(self.text_at(buf, 511))
        elif op == 12:
            want = s32(o.call(W_GET_ID, ecx=lst, stack_args=(u(a),)))
        elif op == 14:
            want = s32(o.call(W_SAVE, ecx=lst, stack_args=(self.cstr('save'), u(a))))
        elif op == 15:
            out = o.alloc(8)
            r_ = s32(o.call(W_INFO, ecx=lst, stack_args=(u(a), out)))
            want = -1 if r_ != 0 else self.node_index(0, h, o.r32(out))
        elif op == 16:
            want = s32(o.call(W_INDEX, ecx=lst, stack_args=(w,)))
        elif op == 17:
            want = s32(o.call(W_EXISTS, ecx=lst, stack_args=(self.cstr(name.decode('latin-1')),)))
        elif op == 18:
            o.call(W_DEPLOYED, ecx=lst, stack_args=(u(a), u(b)))
            want = 0
        elif op == 19:
            o.call(W_REORDER, ecx=lst)
            want = 0
        elif op == 20:
            o.call(W_DESTROY, ecx=lst)
            want = 0
        elif op == 21:
            if w:
                o.call(W_LOAD_DESC, ecx=w, stack_args=(u(b),))
                want = 0
            else:
                want = -9
        elif op == 22:
            if w:
                for i, s in enumerate((b, c, b + c, b - c)):
                    o.write(w + 0x4c + i, struct.pack('<b', ((s + 128) & 0xff) - 128))
                o.call(W_RANK, ecx=w)
                want = s32(o.r32(w + 0x34))
            else:
                want = -9
        elif op == 23:
            if w:
                if b == 0x70:
                    o.write(w + 0x70, struct.pack('<f', float(c)))
                else:
                    o.u32(w + b, u(c))
                want = 0
            else:
                want = -9
        got = self.probe.probe_pil_warrior_op(self.handles[0][h], op, a, b, c, ctypes.addressof(io))
        if want != got:
            self.fail(f'{what}: the original gave {want}, the port {got}')
        if out_text is not None and want == 0 and io.value != out_text:
            self.fail(f'{what}: the original gave the text {out_text!r}, the port {io.value!r}')
        return want

    def run_vehicle_op(self, h, op, a=0, b=0, c=0, d=0, name=b'', what=''):
        o = self.o
        lst = self.lists[1][h]
        io = ctypes.create_string_buffer(name + b'\0', 512)
        want = None
        before = set(self.all_nodes(1))
        x = self.node_at(1, h, a)
        if op == 0:
            m = o.call(V_ADD_NAME, ecx=lst, stack_args=(self.cstr(name.decode()), u(a), u(b), u(c)))
            want = int(m != 0)
            self.zero_new(1, before, False, True)
        elif op == 1:
            m = o.call(V_ADD_PAK, ecx=lst, stack_args=(self.opaks[1], u(a)))
            want = int(m != 0)
            self.zero_new(1, before, True, False)
        elif op == 2:
            want = s32(o.call(V_REMOVE_INDEX, ecx=lst, stack_args=(u(a) & 0xff,)))
        elif op == 3:
            want = s32(o.call(V_REMOVE, ecx=lst, stack_args=(x,)))
        elif op == 4:
            out = o.alloc(8)
            r_ = s32(o.call(V_INFO, ecx=lst, stack_args=(u(a), out)))
            want = -1 if r_ != 0 else self.node_index(1, h, o.r32(out))
        elif op == 5:
            want = s32(o.call(V_COUNT, ecx=lst))
        elif op == 6:
            want = s32(o.call(V_INDEX, ecx=lst, stack_args=(x,)))
        elif op == 7:
            want = s32(o.call(V_SIZE, ecx=lst, stack_args=(u(a),)))
        elif op == 8:
            want = s32(o.call(V_SAVE, ecx=lst, stack_args=(self.cstr('save'), u(a))))
        elif op == 9:
            if x:
                o.call(V_COST, ecx=x)
                want = s32(o.r32(x + 0xb8))
            else:
                want = -9
        elif op == 10:
            if x:
                o.call(V_LOAD_DESC, ecx=x, stack_args=(u(b),))
                want = 0
            else:
                want = -9
        elif op == 11:
            o.call(V_DESTROY, ecx=lst)
            want = 0
        elif op == 12:
            o.call(V_DELETE, stack_args=(lst,))
            self.dead.add((1, h))
            want = 0
        elif op == 13:
            if x:
                o.write(x + 0x24, struct.pack('<f', float(b)))
                want = 0
            else:
                want = -9
        elif op == 14:
            want = s32(o.call(V_REPLACE, ecx=lst, stack_args=(0, 0)))
        elif op == 15:
            if x:
                o.u32(x + 0xbc, u(b))
                want = 0
            else:
                want = -9
        elif op == 18:  # getBinaryData(a, buffer): the result and the 4096 bytes it was given
            buf = o.alloc(4096)
            o.write(buf, bytes(4096))
            r_ = o.call(V_BINARY, ecx=lst, stack_args=(u(a), buf))
            want = s32((r_ & 0xff) ^ fnv(bytes(o.read(buf, 4096))))
        elif op == 19:  # the item count of the vehicle's inventory cleared: getBinaryData's empty-list path
            if x and o.r32(x + 0x8c):
                o.u32(o.r32(x + 0x8c) + 4, 0)
                want = 0
            else:
                want = -9
        elif op == 17:
            if x:
                o.u32(x + b, 0)
                want = 0
            else:
                want = -9
        elif op == 16:
            fit = o.alloc(0x70)
            o.call(FIT_CTOR, ecx=fit)
            if s32(o.call(FIT_OPEN, ecx=fit, stack_args=(self.cstr(name.decode()), 1, 50))) != 0:
                self.fail(f'{what}: the original could not open {name!r}')
            m = o.call(V_ADD_FIT, ecx=lst, stack_args=(fit, u(a), u(b), u(c)))
            o.call(FIT_CLOSE, ecx=fit)
            want = int(m != 0)
            self.zero_new(1, before, False, False)
            for a_ in self.all_nodes(1):
                if a_ not in before:
                    o.write(a_ + 4, bytes(12))
        got = self.probe.probe_pil_vehicle_op(self.handles[1][h], op, a, b, c, d, ctypes.addressof(io))
        if want != got:
            self.fail(f'{what}: the original gave {want}, the port {got}')
        return want


def warrior_round(t, r, rnd):
    handles = [t.new_list(0) for _ in range(r.randrange(1, 3))]
    n = 0
    for step in range(r.randrange(50, 110)):
        h = r.choice(handles)
        what = f'round {rnd} warrior call {step}'
        count = s32(t.o.r32(t.lists[0][h] + 4))
        x = r.random()
        more = getattr(t, 'more_cases', False)
        if more and count == 0 and r.random() < 0.3:
            ops = (2, 5, 6, 7, 9, 10, 11, 15, 16, 17, 18, 19, 20)
            t.empty_calls = getattr(t, 'empty_calls', 0) + 1
            op = ops[t.empty_calls % len(ops)]  # (each in turn: one call on an empty list each)
            t.run_warrior_op(h, op, 0 if op == 6 else r.randrange(0, 3), r.choice((0, 1)), name=b'Nobody',  # (6: an index past 0 walks from a null head on both)
                             what=f'{what}: {op} on an empty list')
            t.seen['queries'] += 1
        elif more and count and r.random() < 0.03:
            c = bytes(t.text_at(t.o.r32(t.node_at(0, h, r.randrange(0, count)) + 0x1c), 40))
            near = c[:1] + (b'q' if c[1:2] != b'q' else b'r') + c[2:]  # its first letter, then another (0x006eaac8)
            t.run_warrior_op(h, 17, name=near, what=f'{what}: exists {near!r}, near a callsign')
            t.seen['queries'] += 1
        elif more and count < 8 and r.random() < 0.03:
            t.run_warrior_op(h, 0, 0, r.choice((0, 1)), name=b'wbin', what=f'{what}: addWarrior of a file with no General block')
            t.seen['adds'] += 1
        elif more and count and r.random() < 0.06:
            a = r.randrange(0, count)
            for b in WARRIOR_NULLABLE:
                if r.random() < 0.5:
                    t.run_warrior_op(h, 23, a, b, 0, what=f'{what}: +{b:#x} cleared before the removal')
            t.run_warrior_op(h, 6, a, what=f'{what}: removeWarriorAtIndex of a warrior with cleared pointers')
            t.seen['removes'] += 1
        elif x < 0.25 or count == 0:
            if count >= 8:
                continue
            y = r.random()
            if y < 0.6:
                t.run_warrior_op(h, 0, 0, r.choice((0, 1, 1)), name=r.choice(t.wnames).encode(), what=f'{what}: addWarrior')
            elif y < 0.9:
                t.run_warrior_op(h, 1, r.randrange(0, 8), r.choice((0, 1, 1)), what=f'{what}: addWarrior(packet)')
            elif t.wlimbo:
                t.run_warrior_op(h, 3, r.choice((0, 1)), what=f'{what}: addWarrior(warrior)')
            else:
                t.run_warrior_op(h, 4, r.randrange(0, count + 1), what=f'{what}: extractWarrior')
            t.seen['adds'] += 1
        elif x < 0.32:
            t.run_warrior_op(h, 2, r.randrange(0, 8), what=f'{what}: replaceWarrior')
        elif x < 0.4:
            if t.wlimbo:
                t.run_warrior_op(h, 3, r.choice((0, 1)), what=f'{what}: addWarrior(warrior)')
            else:
                t.run_warrior_op(h, 4, r.randrange(0, count + 1), what=f'{what}: extractWarrior')
            t.seen['moves'] += 1
        elif x < 0.48:
            ids = [s32(t.o.r32(a + 0x18)) for a in t.nodes(0, h)]
            if r.random() < 0.5:
                t.run_warrior_op(h, 6, r.randrange(0, count + 1), what=f'{what}: removeWarriorAtIndex')
            else:
                t.run_warrior_op(h, 7, r.choice(ids + [250]) & 0xff, what=f'{what}: removeWarrior')
            t.seen['removes'] += 1
        elif x < 0.6:
            ids = [s32(t.o.r32(a + 0x18)) for a in t.nodes(0, h)]
            op = r.choice((8, 9, 10, 11, 12, 15, 16, 17))
            a = r.choice(ids + [999]) if op in (9, 10, 11) else r.randrange(0, count + 1)
            t.run_warrior_op(h, op, a, name=r.choice(CALLSIGNS + ['Nobody']).encode('latin-1'), what=f'{what}: query {op}')
            t.seen['queries'] += 1
        elif x < 0.66:
            t.run_warrior_op(h, 14, r.randrange(0, count + 1), name=b'save', what=f'{what}: saveWarriorText')
            t.seen['saves'] += 1
        elif x < 0.74:
            t.run_warrior_op(h, 5, r.choice((0, 1, 2, 3, 7)), what=f'{what}: heal')
            t.seen['heals'] += 1
        elif x < 0.8:
            t.run_warrior_op(h, 18, r.randrange(0, count + 1), r.choice((0, 1, 5)), what=f'{what}: setDeployed')
        elif x < 0.88:
            a = r.randrange(0, count)
            y = r.random()
            if y < 0.4:
                t.run_warrior_op(h, 23, a, 0x8c, r.choice((0, 1)), what=f'{what}: assigned')
            elif y < 0.7:
                t.run_warrior_op(h, 23, a, 0x34, r.randrange(0, 4), what=f'{what}: rank')
            elif y < 0.8:
                t.run_warrior_op(h, 23, a, 0x78, r.choice((0, 4)), what=f'{what}: status')
            elif y < 0.9:
                t.run_warrior_op(h, 23, a, 0x70, r.randrange(0, 8), what=f'{what}: wounds')
            else:
                t.run_warrior_op(h, 21, a, r.randrange(-1, tm.N), what=f'{what}: loadDescription')
                t.seen['descriptions'] += 1
        elif x < 0.94:
            zero = NAN_RNG.random() < 0.3
            low = more and not zero and r.random() < 0.3
            if zero:
                t.weightings(0.0)
            if low:  # every scale below the mean: the scan ends with the rank as it was (0x006fd2ed)
                t.rank_scale((10.0, 20.0, 30.0, 40.0))
            t.run_warrior_op(h, 22, r.randrange(0, count), r.randrange(-30, 120), r.randrange(-30, 120),
                             what=f'{what}: calcRank' + (' (no weightings: 0/0)' if zero else ''))
            if low:
                t.rank_scale((60.0, 75.0, 85.0, 999.0))
            if zero:
                t.weightings(1.0)
                t.seen['nan_ranks'] += 1
            t.seen['ranks'] += 1
        else:
            t.run_warrior_op(h, 19, what=f'{what}: reorder')
            t.seen['reorders'] += 1
        t.check(0, h, what, heap=(n % 4 == 0))
        n += 1
    if getattr(t, 'more_cases', False) and t.nmech and not getattr(t, 'no_mechs_done', False):  # reorder, no mechs (0x006ead18)
        t.no_mechs_done = True
        t.o.u32(t.mech_list + 4, 0)
        t.probe.probe_pil_mech_count(0)
        t.run_warrior_op(handles[0], 19, what=f'round {rnd}: reorder with no mechs')
        t.check(0, handles[0], f'round {rnd}: reordered with no mechs')
        t.o.u32(t.mech_list + 4, t.nmech)
        t.probe.probe_pil_mech_count(t.nmech)
    for h in handles:
        t.run_warrior_op(h, 19, what=f'round {rnd}: reorder')
        t.check(0, h, f'round {rnd}: reordered')
        t.run_warrior_op(h, 20, what=f'round {rnd}: destroy')
        t.check(0, h, f'round {rnd}: destroyed')
    return n


def vehicle_round(t, r, rnd):
    handles = [t.new_list(1) for _ in range(r.randrange(1, 3))]
    n = 0
    more = getattr(t, 'more_cases', False)
    for step in range(r.randrange(40, 90)):
        h = r.choice(handles)
        what = f'round {rnd} vehicle call {step}'
        count = s32(t.o.r32(t.lists[1][h] + 4))
        x = r.random()
        if more and count < 8 and r.random() < 0.03:
            t.run_vehicle_op(h, 16, 0, r.choice((0, 1)), r.choice((0, 1)), name=b'vbin.fit', what=f'{what}: addVehicle of a file with no General block')
            t.seen['adds'] += 1
        elif more and r.random() < 0.05:
            a = r.randrange(0, count + 2)
            if a < count:  # (a vehicle with items: the original's InventoryList::getBinaryData copies onto its own frame, FIX (A), so the count goes to 0 first)
                t.run_vehicle_op(h, 19, a, what=f'{what}: inventory count cleared')
            t.run_vehicle_op(h, 18, a, what=f'{what}: getBinaryData')
            t.seen['queries'] += 1
        elif more and count and r.random() < 0.06:
            a = r.randrange(0, count)
            for b in VEHICLE_NULLABLE:
                if r.random() < 0.5:
                    t.run_vehicle_op(h, 17, a, b, what=f'{what}: +{b:#x} cleared before the removal')
            t.run_vehicle_op(h, r.choice((2, 3)), a, what=f'{what}: removeVehicle of a vehicle with cleared pointers')
            t.seen['removes'] += 1
        elif x < 0.3 or count == 0:
            if count >= 8:
                continue
            y = r.random()
            if y < 0.5:
                t.run_vehicle_op(h, 0, r.choice((0, 1)), r.choice((0, 1)), r.choice((0, 1)), name=r.choice(t.vnames).encode(),
                                 what=f'{what}: addVehicle')
            elif y < 0.75:
                t.run_vehicle_op(h, 16, r.choice((0, 1)), r.choice((0, 1)), r.choice((0, 1)),
                                 name=(r.choice(t.vnames) + '.fit').encode(), what=f'{what}: addVehicle(FIT)')
            else:
                t.run_vehicle_op(h, 1, r.randrange(0, 8), d=1, what=f'{what}: addVehicle(packet)')
            t.seen['adds'] += 1
        elif x < 0.45:
            t.run_vehicle_op(h, r.choice((2, 3)), r.randrange(0, count + 1), what=f'{what}: removeVehicle')
            t.seen['removes'] += 1
        elif x < 0.6:
            t.run_vehicle_op(h, r.choice((4, 5, 6, 7)), r.randrange(0, count + 1), what=f'{what}: query')
            t.seen['queries'] += 1
        elif x < 0.67:
            t.run_vehicle_op(h, 8, r.randrange(0, count + 1), name=b'save', what=f'{what}: saveVehicleText')
            t.seen['saves'] += 1
        elif x < 0.77:
            a = r.randrange(0, count)
            if r.random() < 0.5:
                t.run_vehicle_op(h, 15, a, r.choice((0, 100, 4000)), what=f'{what}: baseCost')
            t.run_vehicle_op(h, 9, a, what=f'{what}: calcVehicleCost')
        elif x < 0.87:
            t.run_vehicle_op(h, 13, r.randrange(0, count), r.choice((5, 20, 35, 55, 100)), what=f'{what}: tonnage')
        elif x < 0.95:
            t.run_vehicle_op(h, 10, r.randrange(0, count), r.randrange(-1, tm.N + (4 if more else 0)), what=f'{what}: loadDescription')
            t.seen['descriptions'] += 1
        else:
            t.run_vehicle_op(h, 14, what=f'{what}: replaceVehicle')
        t.check(1, h, what, heap=(n % 4 == 0))
        n += 1
    for h in handles:
        t.run_vehicle_op(h, 11, what=f'round {rnd}: destroy')
        t.check(1, h, f'round {rnd}: destroyed')
        t.run_vehicle_op(h, 12, what=f'round {rnd}: delete')
    return n


def run_round(t, r, rnd, calls):
    t.make_world(r)
    n = warrior_round(t, r, rnd) + vehicle_round(t, r, rnd)
    t.compare_heap(t.lheap, 'logisticsHeap', f'round {rnd}: the end')
    t.lists = {0: [], 1: []}
    t.handles = {0: [], 1: []}
    t.dead = set()
    t.probe.probe_pil_clear()
    return calls + n


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 236)
    t = Pilots()
    t.more_cases = t.long_descriptions = True  # (only this test: the tests that import it keep their streams)
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the pilots and vehicles, {calls} calls in {rounds} rounds ({s["adds"]} added, {s["removes"]} removed, '
                 f'{s["moves"]} moved, {s["queries"]} queries, {s["saves"]} saves, {s["heals"]} heals, {s["reorders"]} '
                 f'reorders, {s["ranks"]} calcRank ({s["nan_ranks"]} with no weightings), {s["descriptions"]} descriptions, {s["dumps"]} state compares, '
                 f'{s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
