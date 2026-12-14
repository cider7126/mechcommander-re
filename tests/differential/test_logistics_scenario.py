"""Logistics::prepareScenario's first half (logistics\\logscenario.cpp, docs/logistics.md, L27) against the original x86: the
original's whole function (0x006f6b60) run on a force and a mission and stopped at the end of each section, the port's
prepareScenarioBegin, Forces, Files, Blocks, Parts, Objectives and Teams run to the same points, on test_logistics_bridge.py's world
(the lists of mechs, vehicles and pilots with their profile files).

    python3 -I tests/differential/test_logistics_scenario.py [rounds] [seed]

The stops: A 0x006f6d18 (the master mission file's OpInfo read, the campaign text saved), B 0x006f6e4b (the force's mechs,
vehicles and pilots written to the temp folder), C1 0x006f6f31 (the two files open), C2 0x006f8632 (the fixed blocks copied),
D 0x006f8f30 (the warriors and the parts, the part numbers), E 0x006f94f6 (the elemental carriers and the objectives), F
0x006f9858 (the teams' groups). After each: the Assert reports, every file under the two sides' folders, saveCampaign's text,
and the locals the sections keep (the force's count, the next warrior and part, the part table, the scratch slots).

Each round writes a master mission file and a scenario file at random (every block and key the function reads, the optional ones
left out at random, the lists of warriors, parts, carriers, objectives and groups of random lengths, a part's numbers inside and
outside the table), sets the force's slots (a mech, a vehicle or empty), Solo and the planet, and in some rounds takes a block or
a key out (the Assert reports are then compared too). A multiplayer game (the flag set) ends at the call to prepareMultiplayerScenario.
Stand-ins on both sides: saveCampaign (logged); on the original, cLoadString (the port's, from the exe's string table).
"""
import ctypes
import os
import re
import random
import shutil
import string
import struct
import sys
from pathlib import Path

from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESI,
                               UC_X86_REG_ESP)

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_bridge as tb  # noqa: E402
import test_widgets as tw  # noqa: E402
from original import RETURN, STACK_TOP, child, finish  # noqa: E402
from terrain import ASSERT  # noqa: E402
from test_widgets import Fail  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
ENTRY = 0x006f6b60
STOPS = (0x006f6d18, 0x006f6e4b, 0x006f6f31, 0x006f8632, 0x006f8f30, 0x006f94f6, 0x006f9858, 0x006f9d3e, 0x006f9e6e, 0x006fa1ca,
         0x006fa899, 0x006faa43, 0x006fabee, 0x006fad6c, RETURN)
NAMES = ('A', 'B', 'C1', 'C2', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N')
MECH_REPAIR_INIT, MECH_INV_INIT, SET_INVENTORY = 0x00715f20, 0x006d4720, 0x0071c8b0
SAVE_CAMPAIGN, MP_PREPARE, CLOADSTRING = 0x006f4dc0, 0x006fe6a0, 0x0075aa30
MISSION_PATH, MISSION_NAME, SOLO, LAST_STATE, CUR_PLANET = 0x0079433c, 0x007a54ac, 0x0080865c, 0x00808640, 0x00807fe8
SIGNATURES = {
    'probe_ps_paths': ([S, S], None), 'probe_ps_setup': ([ctypes.POINTER(I32), I32, I32, I32, I32], None),
    'probe_ps_run': ([I32, S, S], I32), 'probe_ps_end': ([], None), 'probe_ps_hooks': ([], None), 'probe_ps_positions': ([ctypes.POINTER(I32)], None),
    'probe_ps_offsets': ([ctypes.POINTER(I32)], None), 'probe_ps_state2': ([ctypes.POINTER(I32)], None), 'probe_ps_flush': ([], None), 'probe_ps_state': ([ctypes.POINTER(I32), ctypes.c_char_p], None),
    'probe_ps_saved': ([I32, ctypes.c_char_p, I32], I32), 'probe_load_strings': ([S], I32),
    'probe_cloadstring': ([ctypes.c_uint32, ctypes.c_void_p, I32], I32),
    'probe_ar_fatal_hooks': ([], None), 'probe_ar_fatals': ([S], I32), 'probe_ar_fatal_report': ([I32, S, I32], I32),
}

# The blocks Section C2 copies as they are: (block, [(type, key, longest string)], keys the function leaves out without an Assert).
BLOCKS = [
    ('ContactManager', [('l', 'MaxContacts', 0)], ()),
    ('PotentialContactManager', [('l', 'MaxPotentialContacts', 0)], ()),
    ('CollisionSystem', [('ul', 'XGridSize', 0), ('ul', 'YGridSize', 0), ('ul', 'GridRadius', 0), ('ul', 'MaxObjects', 0),
                         ('ul', 'MaxCollisions', 0), ('ul', 'MaxPending', 0), ('ul', 'CollisionHeapSize', 0),
                         ('f', 'WarningDist', 0), ('f', 'AlertTime', 0), ('ul', 'NumAlerts', 0)], ()),
    ('PaletteSystem', [('st', 'PaletteSystem', 0xff)], ()),
    ('Music', [('uc', 'scenarioTuneNum', 0)], ()),
    ('GameScale', [('f', 'WorldUnitsPerMeter', 0), ('f', 'MetersPerWorldUnit', 0), ('ul', 'Duration', 0), ('f', 'CycleLength', 0),
                   ('ul', 'SingleStep', 0)], ('SingleStep',)),
    ('ElementSystem', [('ul', 'ElementHeapSize', 0), ('ul', 'MaxElements', 0), ('ul', 'MaxGroups', 0)], ()),
    ('SensorContactShape', [('st', 'shapeName', 0x4f)], ()),
    ('CraterSystem', [('l', 'NumCraters', 0), ('ul', 'CraterShapeSize', 0), ('st', 'CraterFile', 0xf)], ()),
    ('CameraSystem', [('ul', 'CameraHeapSize', 0), ('st', 'CameraFileName', 0x4f)], ()),
    ('ObjectSystem', [('ul', 'ObjectHeapSize', 0), ('ul', 'ObjectTypeHeapSize', 0), ('ul', 'NumObjects', 0),
                      ('st', 'ObjectFileName', 0x4f)], ()),
    ('SpriteSystem', [('ul', 'SpriteHeapSize', 0), ('ul', 'SpriteManagerHeapSize', 0), ('ul', 'SpriteDataHeapSize', 0),
                      ('st', 'SpriteFileName', 0x4f), ('st', 'ShapeFileName', 0x4f)], ()),
    ('SpriteManager', [('ul', 'LegHeapSize', 0), ('ul', 'TorsoHeapSize', 0), ('ul', 'RightArmHeapSize', 0),
                       ('ul', 'LeftArmHeapSize', 0), ('ul', 'TotalMechs', 0), ('ul', 'Use90Pixel', 0)], ('Use90Pixel',)),
    ('TerrainSystem', [('st', 'TerrainFileName', 0x4f), ('st', 'TacMapGifName', 0x4f)], ('TacMapGifName',)),
    ('Script', [('st', 'ScenarioScript', 0x4f)], ()),
]


class Scenario(tb.Bridge):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(rounds=0, mp=0, solo=0, damaged=0, forces=0, parts=0, carriers=0, objectives=0, groups=0, reports=0, inactive=0)
        exe = next(f for f in (tw.ROOT / 'game' / 'install').iterdir() if f.name.upper() == 'MCX.EXE')
        if not p.probe_load_strings(str(exe).encode()):
            raise SystemExit('FAIL: the port could not read the exe\'s strings')
        p.probe_ar_fatal_hooks()
        self.reports, self.saved, self.mp_calls = [], [], []
        self.taken = None

        def load_string(o_):
            sid, buf, size = o_.arg(1), o_.arg(2), tb.s32(o_.arg(3))
            out = ctypes.create_string_buffer(max(size, 1))
            n = p.probe_cloadstring(sid, out, size)
            if size > 0:
                o_.write(buf, out.raw[:size])
            return n
        o.stub_function(CLOADSTRING, load_string, 0)
        # The blocks addMech makes with `blocks` set: stood in on both sides (the heap blocks the original's `new` makes stay).
        o.stub_function(MECH_REPAIR_INIT, lambda o_: (o_.write(o_.ecx + 4, bytes(0x580)), 0)[1], 4)

        def mech_inv_init(o_):
            o_.u32(o_.ecx + 0x4c0, self.counter)
            self.counter += 1
            return 0
        o.stub_function(MECH_INV_INIT, mech_inv_init, 4)
        o.stub_function(SET_INVENTORY, lambda o_: 0, 4)  # (BriefingBox::init's call; the port's hook is unset)
        o.stub_function(ASSERT, self.assert_report)
        o.stub_function(SAVE_CAMPAIGN, lambda o_: self.saved.append(self.ctext(o_.arg(0))) or 0, 4)
        o.stub_function(MP_PREPARE, lambda o_: self.mp_calls.append((o_.ecx, self.ctext(o_.arg(0)), self.ctext(o_.arg(1)))) or 77, 8)

    def assert_report(self, o):
        if o.arg(0) == 0:
            m1, m2 = o.arg(2), o.arg(3)
            self.reports.append((o.arg(1) & 0xffffffff, self.ctext(m1) if m1 else None, self.ctext(m2) if m2 else None))
        return 0

    def compare_files(self, what, clear=True):
        for f in tb.tm.KeepFiles.last.handles.values():  # (the original's files are Python's, buffered)
            f.flush()
        self.probe.probe_ps_flush()
        a, b = self.tree('orig'), self.tree('port')
        for name in sorted(set(a) | set(b)):
            x, y = a.get(name), b.get(name)
            if x is not None and y is not None and x != y and (y.startswith(x) or x.startswith(y)):
                self.fail(f'{what}: {name}: the original has {len(x)} bytes, the port {len(y)}; the longer one goes on: '
                          f'{(x if len(x) > len(y) else y)[min(len(x), len(y)) - 60:]!r}')
        super().compare_files(what, clear)

    def ctext(self, address):
        out = bytearray()
        while True:
            b = self.o.read(address + len(out), 1)[0]
            if b == 0:
                return out.decode('latin-1')
            out.append(b)

    def new_folders(self):
        super().new_folders()
        for side in ('orig', 'port'):
            (self.dir / side / 'mission').mkdir(parents=True, exist_ok=True)
            for f in (self.dir / side / 'mission').glob('*'):
                try:
                    f.unlink()
                except PermissionError:  # (a file the original left open: mpscen.fit, written again each round; MC1-323)
                    pass

    # --- the files ---
    def fword(self, r, longest):
        n = r.randrange(1, min(longest + 2, 100) if longest > 1 else 12)
        return ''.join(r.choice(string.ascii_lowercase + string.digits + '_') for _ in range(n))

    def fvalue(self, r, kind, longest):
        if kind == 'ul':
            return str(r.choice((0, 1, 7, r.randrange(0, 100000), 4000000000)))
        if kind == 'l':
            return str(r.choice((0, 1, -1, r.randrange(-5000, 5000))))
        if kind == 'f':
            return r.choice(('0', '1.5', '-2.25', f'{r.uniform(-500, 500):.3f}', '1e3'))
        if kind == 'uc':
            return str(r.randrange(0, 256))
        if kind == 'c':
            return str(r.randrange(0, 10))
        if kind == 'b':
            return r.choice(('TRUE', 'FALSE', '0', '1', 'true'))
        return f'"{self.fword(r, longest)}"'

    def fline(self, kind, key, value):
        return f'{kind} {key} = {value}'

    def fblock(self, r, name, entries, skip=()):
        lines = [f'[{name}]']
        for kind, key, longest in entries:
            if key not in skip:
                lines.append(self.fline(kind, key, self.fvalue(r, kind, longest)))
        return lines

    def fscenario(self, r, damage):
        """The scenario file: every block the first half reads; `damage` names one thing taken out."""
        lines = ['FITini']
        for name, entries, optional in BLOCKS:
            skip = tuple(k for k in optional if r.random() < 0.4)
            lines += self.fblock(r, name, entries, skip)
            if name == 'ContactManager':
                pass
        # ABLibraries: Library0 .. a few
        lines.append('[ABLibraries]')
        for i in range(r.randrange(0, 5)):
            lines.append(self.fline('st', f'Library{i}', self.fvalue(r, 'st', 0xff)))
        lines.append('[Smoke Manager]')
        types = r.randrange(0, 4)
        lines += [self.fline('l', 'NumSmokeTypes', types), self.fline('l', 'MaxSmokesPerType', r.randrange(0, 50)),
                  self.fline('ul', 'SmokeSphereHeapSize', r.randrange(0, 5000))]
        for i in range(types):
            lines += [f'[Smoke{i}]', self.fline('l', 'SmokeType', r.randrange(0, 9))]
        if r.random() < 0.6:
            lines += self.fblock(r, 'StatusWindow', [('ul', k, 0) for k in ('PosX', 'PosY', 'Width', 'Height')])
        lines.append('[Artillery]')
        if r.random() < 0.5:
            lines.append(self.fline('ul', 'NumStrikes', r.randrange(0, 9)))
        else:
            for k in ('NumLargeStrikes', 'NumSmallStrikes', 'NumSensorStrikes', 'NumCameraStrikes'):
                if k == 'NumLargeStrikes' or r.random() < 0.8:
                    lines.append(self.fline('l', k, r.randrange(0, 9)))
        # the pilots, the parts
        warriors = r.choice((0, 1, 2, 4, 7))
        parts = r.choice((0, 1, 3, 6, 10))
        lines += ['[Warriors]', self.fline('ul', 'NumWarriors', warriors)]
        protect = set()
        for w in range(1, warriors + 1):
            protect.update(range(len(lines), len(lines) + 3))
            lines += [f'[Warrior{w}]', self.fline('st', 'Profile', f'"{r.choice(self.wnames)}"'), self.fline('st', 'Brain', f'"{self.fword(r, 40)}"')]
        lines += ['[Parts]', self.fline('ul', 'NumParts', parts)]
        player = []
        inactive = 0
        for n in range(1, parts + 1):
            is_player = warriors == 0 or r.random() < 0.3
            player.append(is_player)
            lines.append(f'[Part{n}]')
            protect.add(len(lines) - 1)
            vehicle = r.random() < 0.4
            idle = inactive < 4 and r.random() < 0.35 and (warriors > 0 or vehicle)
            first = len(lines)
            if warriors == 0 or r.random() < 0.8:  # (with no warriors the original writes a pilot's number through NumSmallStrikes)
                lines.append(self.fline('b', 'PlayerPart', 'TRUE' if is_player else r.choice(('FALSE', '0'))))
            elif is_player:
                is_player = False
                player[-1] = False
            lines += [self.fline('ul', 'Pilot', r.randrange(1, warriors + 1) if warriors else 0)]
            for kind, key, longest in (('ul', 'ObjectNumber', 0), ('ul', 'ControlType', 0), ('ul', 'ControlDataType', 0),
                                       ('st', 'ObjectProfile', 8), ('f', 'PositionX', 0), ('f', 'PositionY', 0), ('f', 'PositionZ', 0),
                                       ('f', 'Rotation', 0), ('c', 'TeamId', 0), ('c', 'CommanderId', 0), ('ul', 'Gesture', 0),
                                       ('f', 'Velocity', 0), ('l', 'Active', 0), ('l', 'Exists', 0), ('c', 'MyIcon', 0)):
                if key == 'TeamId':
                    value = '0' if idle else str(r.randrange(1, 10))
                elif key == 'Active':
                    value = '0' if idle and r.random() < 0.6 else r.choice(('1', '-1', '7')) if not idle else '1'
                elif key == 'ObjectProfile':
                    value = '"%s"' % (r.choice(self.vnames if vehicle else self.mnames) if idle else self.fword(r, 8)[:8])
                else:
                    value = self.fvalue(r, kind, longest)
                lines.append(self.fline(kind, key, value))
            if idle:
                if any(l == 'l Active = 1' for l in lines[first:]):
                    lines.append(self.fline('b', 'Capturable', 'TRUE'))
                inactive += 1
                protect.update(range(first, len(lines)))
            elif r.random() < 0.3:
                lines.append(self.fline('b', 'Capturable', r.choice(('FALSE', '0'))))
        carriers = 0
        if r.random() < 0.5:
            carriers = r.randrange(0, 4)
            lines += ['[Elemental Carriers]', self.fline('l', 'Carriers', carriers)]
            for c in range(carriers):
                lines += [f'[ECarrier{c}]', self.fline('l', 'Carrier', r.randrange(0, parts + 1) if r.random() < 0.9 else parts + 3)]
                for e in range(r.randrange(0, 11)):
                    lines.append(self.fline('l', f'Elemental{e}', r.randrange(0, 40)))
        lines.append('[Objectives]')
        if r.random() < 0.7:
            lines.append(self.fline('l', 'TimeLeft', r.choice((-1, 0, 300, 9000))))
        objectives = r.choice((0, 1, 2, 5, 8))
        lines.append(self.fline('ul', 'NumObjectives', objectives))
        if r.random() < 0.4:
            lines.append(self.fline('ul', 'NumInnerSphereObjectives', r.randrange(0, 4)))
        if r.random() < 0.4:
            lines.append(self.fline('ul', 'NumClanObjectives', r.randrange(0, 4)))
        for i in range(objectives):
            lines += [f'[Objective{i}]', self.fline('st', 'Name', f'"{self.fword(r, 60)}"'), self.fline('ul', 'Type', r.randrange(0, 10)),
                      self.fline('f', 'TimeLeft', r.choice(('-1', '0', '120.5'))), self.fline('ul', 'Status', r.randrange(0, 4))]
            if r.random() < 0.6:
                lines.append(self.fline('l', 'Points', r.randrange(0, 900)))
            if r.random() < 0.6:
                lines.append(self.fline('f', 'Radius', '25.5'))
        lines += ['[Teams]', self.fline('b', 'AlliedTeam', r.choice(('TRUE', 'FALSE', '1', '0')))]
        groups = 0
        for side in (1, 2):
            for g in range(r.randrange(0, 4)):
                mates = [r.choice((0, 0, -1, r.randrange(1, parts + 1) if parts else 0, r.randrange(11, 64))) for _ in range(12)]
                lines += [f'[Commander{side}Group:{g}]', f'l[12] Mates = ' + ', '.join(str(m) for m in mates)]
                groups += 1
        if r.random() < 0.6:
            trains = r.randrange(0, 4)
            lines += ['[Trains]', self.fline('l', 'NumTrains', trains)]
            for k in range(trains):
                cars = r.randrange(0, 5)
                lines += [f'[Train{k}]', self.fline('l', 'NumCars', cars)]
                lines += [self.fline('l', f'Car{c}', r.randrange(0, 60)) for c in range(cars)]
        lines.append('FITend')
        self.seen['parts'] += parts
        self.seen['carriers'] += carriers
        self.seen['objectives'] += objectives
        self.seen['groups'] += groups
        return lines, {'warriors': warriors, 'parts': sum(1 for x in player if not x), 'carriers': carriers, 'objectives': objectives,
                       'inactive': inactive, 'protect': protect}

    def fdamage(self, r, lines):
        """One block or one key line taken out (not the file's first or last line)."""
        body = list(range(1, len(lines) - 1))
        keep = self.protect

        def blocked(i):
            end = next((j for j in range(i + 1, len(lines) - 1) if lines[j].startswith('[')), len(lines) - 1) if lines[i].startswith('[') else i + 1
            return any(j in keep for j in range(i, end))
        k = r.choice([i for i in body if not blocked(i)])
        self.taken = lines[k]
        if lines[k].startswith('['):
            end = next((j for j in range(k + 1, len(lines) - 1) if lines[j].startswith('[')), len(lines) - 1)
            return lines[:k] + lines[end:]
        return lines[:k] + lines[k + 1:]

    def write_mission_files(self, r, missions, damage):
        master = ['FITini', '[OpInfo]']
        for m in range(missions):
            master += [f'l Scenario{m}Operation = {r.randrange(1, 9)}', f'l Scenario{m}Mission = {r.randrange(1, 9)}']
        master.append('FITend')
        lines, info = self.fscenario(r, damage)
        self.protect = info['protect']
        if damage:
            lines = self.fdamage(r, lines)
        for side in ('orig', 'port'):
            (self.dir / side / 'mission' / 'master.fit').write_text('\r\n'.join(master) + '\r\n')
            (self.dir / side / 'mission' / 'scen.fit').write_text('\r\n'.join(lines) + '\r\n')
        return info

    # --- the world ---
    def prepare_world(self, r, rnd, damage):
        o, p, lg = self.o, self.probe, self.logistics
        self.new_folders()
        self.make_force(r, rnd)
        self.seen['forces'] += 1
        self.mnames = [f'm{k}' for k in range(12)]
        # A vehicle's crew is a pilot file with a brain: for every crew name the vehicle files carry.
        crews = set()
        for k in range(12):
            crews.update(re.findall(r'st Crew = "([^"]*)"', (self.dir / f'v{k}.fit').read_text('latin-1')))
        for crew in crews:
            text = '[General]\r\nst Brain = "%s"\r\n' % self.fword(r, 20) if r.random() < 0.95 else '[Other]\r\nl X = 1\r\n'
            (self.dir / f'{crew}.fit').write_text('FITini\r\n' + text + 'FITend\r\n')
        missions = 6
        info = self.write_mission_files(r, missions, damage)
        mechs = tb.s32(o.r32(self.mlists[self.mech_handles[1]] + 4))
        vehicles = tb.s32(o.r32(self.lists[1][self.vehicle_handles[1]] + 4))
        warriors = tb.s32(o.r32(self.lists[0][self.warrior_handles[1]] + 4))
        # (a deployed mech's pilot is a pilot of the list: the original reads the pilot through address 0 when it is not)
        for i in range(mechs):
            self.poke(2, self.mech_handles[1], i, 3, r.randrange(0, warriors) if warriors else 0)
        slots = []
        for _ in range(12):
            x = r.random()
            if x < 0.4 and mechs:
                slots += [r.randrange(0, mechs), -1]
            elif x < 0.6 and vehicles:
                slots += [-1, r.randrange(0, vehicles)]
            else:
                slots += [-1, -1]
        if info['inactive'] or r.random() < 0.2:
            slots[16:24] = [-1] * 8  # the third lance is the open one
        # (the original reads the fields from +0x2a0: the slots' two indexes)
        for i, v in enumerate(slots):
            o.u32(lg + 0x2a0 + 4 * i, v & 0xffffffff)
        number = r.randrange(0, missions)
        o.u32(lg + 0xc, number)
        solo = r.choice((0, 1))
        planet = r.choice((0, 1))
        o.u32(SOLO, solo)
        o.u32(CUR_PLANET, planet)
        o.u32(lg + 0x18f4, 0)
        self.seen['solo'] += solo
        self.seen['inactive'] += info['inactive']
        o.write(MISSION_PATH, b'orig/mission/\0')
        o.write(MISSION_NAME, b'master\0')
        p.probe_ps_paths(b'port/mission/', b'master')
        p.probe_ps_setup((I32 * 24)(*slots), number, solo, 0, planet)
        p.probe_ps_hooks()
        bits = [struct.unpack('<i', struct.pack('<f', r.choice((0.0, 12.5, -3.25, r.uniform(-900, 900)))))[0] for _ in range(6)]
        for i, v in enumerate(bits):
            o.u32(lg + 0x270 + 4 * i, v & 0xffffffff)
        p.probe_ps_positions((I32 * 6)(*bits))
        offsets = [struct.unpack('<i', struct.pack('<f', r.choice((0.0, 1.5, -7.25, r.uniform(-300, 300)))))[0] for _ in range(36)]
        for i, v in enumerate(offsets):
            o.u32(lg + 0x300 + 4 * i, v & 0xffffffff)
        p.probe_ps_offsets((I32 * 36)(*offsets))
        return info

    # --- comparing ---
    def compare_stop(self, what, got_files=True):
        p = self.probe
        port, k, buf = [], 0, ctypes.create_string_buffer(512)
        while p.probe_ar_fatal_report(k, buf, 512) >= 0:
            port.append(buf.value.decode('latin-1'))
            k += 1
        if len(port) != len(self.reports):
            self.fail(f'{what}: reports: original {self.reports}, port {port}')
        for (code, m1, m2), report in zip(self.reports, port):
            line = f'{code:08X} - {m1}' + (m2 or '') if m1 is not None else f'Fatal Error: {code:08X} '
            if line not in report:
                self.fail(f'{what}: report: original {line!r}, port {report!r}')
        self.seen['reports'] += len(port)
        buf = ctypes.create_string_buffer(512)
        saved = []
        k = 0
        while p.probe_ps_saved(k, buf, 512) >= 0:
            saved.append(buf.value.decode('latin-1'))
            k += 1
        if saved != self.saved:
            self.fail(f'{what}: saveCampaign: original {self.saved}, port {saved}')
        self.compare_files(what, clear=False)

    def locals(self, frame):
        # (Ghidra's local_N is at ebp - (N - 4): local_2c at ebp - 0x28)
        o = self.o
        return {'forces': o.r32(frame - 0x28), 'warrior': o.r32(frame - 0x40), 'part': o.r32(frame - 0x44),
                'v8': o.r32(frame - 4), 'v14': o.r32(frame - 0x10), 'f1c': o.r32(frame - 0x18),
                'u78': o.read(frame - 0x74, 1)[0], 'c4c': o.read(frame - 0x48, 1)[0],
                'buf': self.ctext(frame - 0x1f4), 'table': [tb.s32(o.r32(frame - 0xa04 + 4 * i)) for i in range(64)]}

    def second(self, frame):
        o = self.o
        s32 = tb.s32
        v = {'inactiveParts': o.r32(frame - 0x2c), 'inactiveMechs': o.r32(frame - 0x28), 'inactiveVehicles': o.r32(frame - 0x34),
             'openLance': s32(o.r32(frame + 0xc)), 'writeWarrior': o.r32(frame - 0x14), 'writePart': o.r32(frame - 0x20),
             'writtenParts': o.r32(frame - 0xc), 'firstLance': s32(o.r32(frame + 8)),
             'inactivePart': [s32(o.r32(frame - 0xe0 + 4 * i)) for i in range(4)],
             'flags': [s32(o.r32(frame - 0x5c + 4 * i)) for i in range(4)],
             'mechPos': [[o.r32(frame - 0x2f8 + 12 * i + 4 * j) for j in range(3)] for i in range(4)],
             'vehPos': [[o.r32(frame - 0x328 + 12 * i + 4 * j) for j in range(3)] for i in range(4)],
             'deployed': [s32(o.r32(self.logistics + 0x2a0 + 4 * i)) for i in range(24)]}
        return v

    def compare_second(self, what, index, frame):
        out = (I32 * 100)()
        self.probe.probe_ps_state2(out)
        got = {'inactiveParts': out[0] & 0xffffffff, 'inactiveMechs': out[1] & 0xffffffff, 'inactiveVehicles': out[2] & 0xffffffff,
               'openLance': out[3], 'writeWarrior': out[4] & 0xffffffff, 'writePart': out[5] & 0xffffffff,
               'writtenParts': out[6] & 0xffffffff, 'firstLance': out[7], 'inactivePart': list(out[8:12]), 'flags': list(out[12:16]),
               'mechPos': [[out[16 + 3 * i + j] & 0xffffffff for j in range(3)] for i in range(4)],
               'vehPos': [[out[28 + 3 * i + j] & 0xffffffff for j in range(3)] for i in range(4)], 'deployed': list(out[40:64])}
        want = self.second(frame)
        keys = {7: ['inactiveParts', 'inactiveMechs', 'inactiveVehicles', 'inactivePart', 'flags', 'mechPos', 'vehPos'],
                8: ['openLance', 'deployed'], 9: ['writeWarrior'], 10: ['writePart', 'writtenParts', 'deployed'], 11: ['firstLance']}.get(index, [])
        for k in keys:
            g, w = got[k], want[k]
            if k in ('inactivePart', 'flags'):
                n = min(want['inactiveParts'], 4) if k == 'inactivePart' else 4
                g, w = g[:max(n, 1)], w[:max(n, 1)]
            elif k == 'mechPos':
                g, w = g[:min(want['inactiveMechs'], 4)], w[:min(want['inactiveMechs'], 4)]
            elif k == 'vehPos':
                g, w = g[:min(want['inactiveVehicles'], 4)], w[:min(want['inactiveVehicles'], 4)]
            if g != w:
                self.fail(f'{what}: {k}: original {w}, port {g}')

    def mech_nodes(self):
        out = []
        for lst in self.mlists:
            a = self.o.r32(lst)
            while a:
                out.append(a)
                a = self.o.r32(a + 0x254)
        return out

    def compare_lists(self, what):
        if os.environ.get('PS_DEBUG'):
            out = (I32 * 600000)()
            n = self.probe.probe_pil_dump(0, self.handles[0][self.warrior_handles[1]], out, 600000)
            tail = list(out[:n])
            print('LOG original', self.log, '\nLOG port', tail[tail.index(-98):] if -98 in tail else tail[-40:])
        self.check(0, self.warrior_handles[1], what)
        self.check(1, self.vehicle_handles[1], what)
        saved, self.log = self.log, []  # (the block log is the L7 dumps'; the mech dump has none)
        self.check_mechs(self.mech_handles[1], what)
        self.log = saved

    def compare_locals(self, what, index, frame, damaged, parts):
        if index >= 7:
            self.compare_second(what, index, frame)
            if index == 7:  # (what the original leaves unset in the nodes it made, the port zeroes: as the lists' tests do)
                self.zero_new(0, self.before[0], False, True)
                self.zero_new(1, self.before[1], False, True)
                for a in self.mech_nodes():
                    if a not in self.before[2]:
                        self.o.write(a + 0x1d0, b'\xff' * 0x60)
                        self.o.u32(a + 0x240, 0)
            if index in (7, 8):
                self.compare_lists(what)
            return
        out = (I32 * 80)()
        text = ctypes.create_string_buffer(256)
        self.probe.probe_ps_state(out, text)
        want = self.locals(frame)
        got = {'forces': out[0] & 0xffffffff, 'warrior': out[1] & 0xffffffff, 'part': out[2] & 0xffffffff, 'v8': out[6] & 0xffffffff,
               'v14': out[7] & 0xffffffff, 'f1c': out[8] & 0xffffffff, 'u78': out[9] & 0xff, 'c4c': out[10] & 0xff,
               'buf': text.value.decode('latin-1'), 'table': list(out[11:75])}
        keys = {0: [], 1: ['forces'], 2: ['forces'], 3: ['forces', 'v8', 'v14', 'f1c', 'u78'],
                4: ['forces', 'warrior', 'part', 'table', 'v8', 'v14', 'f1c'], 5: ['forces', 'warrior', 'part', 'v8', 'v14', 'f1c'],
                6: ['forces', 'warrior', 'part']}[index]
        if not damaged:
            keys = keys + (['buf'] if index >= 3 else []) + (['c4c'] if index >= 4 and parts else [])
        for k in keys:
            if got[k] != want[k]:
                self.fail(f'{what}: {k}: original {want[k]}, port {got[k]}')

    def end_round(self, what):
        self.compare_heap(self.lheap, 'logisticsHeap', f'{what}: the end')
        self.lists = {0: [], 1: []}
        self.handles = {0: [], 1: []}
        self.dead = set()
        self.probe.probe_pil_clear()

    # --- the run ---
    def run_original_to(self, start, stop, what):
        o = self.o
        # A code hook on the stop's address only: without it, a block translated in an earlier round runs through the stop.
        from unicorn import UC_HOOK_CODE
        hook = o.uc.hook_add(UC_HOOK_CODE, lambda uc, address, size, user: uc.emu_stop(), begin=stop, end=stop)
        try:
            o.uc.emu_start(start, RETURN, count=600_000_000)
            o.uc.hook_del(hook)
        except Exception as e:  # noqa: BLE001
            regs = {n: hex(o.uc.reg_read(v)) for n, v in (('esp', UC_X86_REG_ESP), ('ebp', UC_X86_REG_EBP), ('ebx', UC_X86_REG_EBX),
                                                          ('esi', UC_X86_REG_ESI), ('ecx', UC_X86_REG_ECX))}
            esp = o.uc.reg_read(UC_X86_REG_ESP)
            near = [hex(w) for w in (o.r32(esp + 4 * k) for k in range(40)) if 0x600000 <= w < 0x780000]
            raise Fail(f'{what}: the original faulted at {o.uc.reg_read(UC_X86_REG_EIP):#x} ({e}) {regs}, stack {near[:10]}; taken out: {self.taken}')
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip != stop:
            raise Fail(f'{what}: the original stopped at {eip:#x}')

    def start_original(self, name, bridge):
        o = self.o
        esp = STACK_TOP - 0x10000
        o.write(esp - 0x2000, bytes(0x2000))  # (the frame's leftovers from the last round are the port's zeros)
        for arg in reversed((name, bridge)):
            esp -= 4
            o.u32(esp, arg)
        esp -= 4
        o.u32(esp, RETURN)
        o.uc.reg_write(UC_X86_REG_ESP, esp)
        o.uc.reg_write(UC_X86_REG_ECX, self.logistics)

    def run_round(self, r, rnd, damage):
        o, p = self.o, self.probe
        info = self.prepare_world(r, rnd, damage)
        what = f'round {rnd}'
        self.reports, self.saved, self.mp_calls = [], [], []
        p.probe_ar_fatals(ctypes.create_string_buffer(512))
        name, bridge = self.cstr('scen'), self.cstr('bridge')
        self.start_original(name, bridge)
        self.before = {0: set(self.all_nodes(0)), 1: set(self.all_nodes(1)), 2: set(self.mech_nodes())}
        pos = ENTRY
        for index, stop in enumerate(STOPS):
            self.run_original_to(pos, stop, f'{what}: section {NAMES[index]}')
            pos = stop
            if index == 0:
                got = p.probe_ps_run(0, b'scen', b'bridge')
                if got != 0:
                    self.fail(f'{what}: the port took the multiplayer branch')
            else:
                p.probe_ps_run(index, b'scen', b'bridge')
            self.compare_stop(f'{what}: section {NAMES[index]}')
            if index < len(STOPS) - 1:
                self.compare_locals(f'{what}: section {NAMES[index]}', index, o.uc.reg_read(UC_X86_REG_EBP), damage, info['parts'])
        p.probe_ps_end()
        if damage:
            self.seen['damaged'] += 1
        self.seen['rounds'] += 1
        self.compare_files(f'{what}: the end')
        self.end_round(what)
        return info

    def run_multiplayer(self, r, rnd):
        o, p, lg = self.o, self.probe, self.logistics
        self.prepare_world(r, rnd, False)
        o.u32(lg + 0x18f4, 1)
        p.probe_ps_setup((I32 * 24)(*([-1] * 24)), tb.s32(o.r32(lg + 0xc)), 0, 1, 0)
        self.reports, self.saved, self.mp_calls = [], [], []
        name, bridge = self.cstr('scen'), self.cstr('bridge')
        self.start_original(name, bridge)
        o.uc.emu_start(ENTRY, RETURN, count=100_000_000)
        want = o.uc.reg_read(UC_X86_REG_EAX)  # (the stand-in's 77)
        got = p.probe_ps_run(0, b'scen', b'bridge')
        state = (ctypes.c_int32 * 80)()
        p.probe_ps_state(state, ctypes.create_string_buffer(256))
        if got != 1 or tb.s32(want & 0xffffffff) != 77 or len(self.mp_calls) != 1:
            self.fail(f'round {rnd}: multiplayer: the original gave {want} after {self.mp_calls}, the port {got}')
        if tb.s32(o.r32(LAST_STATE)) != state[5]:
            self.fail(f'round {rnd}: multiplayer: LastLogisticsMissionState {o.r32(LAST_STATE)} / {state[5]}')
        p.probe_ps_end()
        self.compare_files(f'round {rnd}: multiplayer')
        self.end_round(f'round {rnd}: multiplayer')
        self.seen['mp'] += 1


def run_chunk(rounds, seed):
    r = random.Random(seed)
    t = Scenario()
    try:
        for rnd in range(rounds):
            if rnd % 5 == 4:
                t.run_multiplayer(r, rnd)
            else:
                t.run_round(r, rnd, rnd % 5 == 3)
    except Fail as e:
        print('FOLDER', t.dir)
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: {s["rounds"]} rounds, {s["damaged"]} with a block or key taken out, {s["mp"]} multiplayer, {s["solo"]} solo, '
                 f'{s["forces"]} forces, {s["parts"]} parts, {s["carriers"]} carriers, {s["objectives"]} objectives, {s["groups"]} '
                 f'groups, {s["inactive"]} inactive parts, {s["reports"]} reports, {s["files"]} files')


def main():
    if len(sys.argv) > 3 and sys.argv[1] == 'chunk':
        return run_chunk(int(sys.argv[2]), int(sys.argv[3]))
    import re
    import subprocess
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 243
    total, done_rounds, k = {}, 0, 0
    while done_rounds < rounds:
        n = min(10, rounds - done_rounds)
        cmd, env = child(__file__, ['chunk', str(n), str(seed + k)])
        done = subprocess.run(cmd, capture_output=True, text=True, env=env)
        line = next((ln for ln in reversed(done.stdout.splitlines()) if ln.startswith(('OK', 'FAIL'))), '')
        if done.returncode != 0 or not line.startswith('OK'):
            finish(False, f'chunk {k} (seed {seed + k}): {line or done.stderr.strip()[-400:]}')
        for count, name in re.findall(r'(\d+) ([a-z ]+?)(?:,|$)', line[4:]):
            total[name] = total.get(name, 0) + int(count)
        done_rounds += n
        k += 1
    finish(True, f'OK: Logistics::prepareScenario against the original ({", ".join(f"{v} {kk}" for kk, v in total.items())})')


if __name__ == '__main__':
    main()
