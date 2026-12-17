"""Scenario::init section F (MC1-198, docs/scenario.md "Loading a mission"): the parts, the trains, the elemental
carriers and the buses, against the original x86. Sections A to E run as test_scninit_script.py's; the original goes
on to 0x00735822 (the Objectives block's seekBlock) and the port runs Scenario::initParts.

    .venv/bin/python tests/differential/test_scninit_parts.py           # the default missions and cases
    .venv/bin/python tests/differential/test_scninit_parts.py --all     # every mission on the disc
"""
import ctypes
import os
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP

sys.path.insert(0, str(Path(__file__).parent))
import test_effects as fx  # noqa: E402
import test_elementals as el  # noqa: E402
import test_gvehicles as gv  # noqa: E402
import test_mechs as bm  # noqa: E402
import test_trains as tr  # noqa: E402
import test_scninit_script as se  # noqa: E402
import test_scninit_world as sw  # noqa: E402
from fastfiles import scratch  # noqa: E402
from original import RETURN, child, exe_path  # noqa: E402
from test_cloadstring import LOADSTRINGA, table as string_table  # noqa: E402
from terrain import Fail  # noqa: E402

STOP_F = 0x00735822  # push "Objectives"
PART_SIZE, SCENARIO_PARTS, SCENARIO_NUM_PARTS = 0x58, 0x224, 0x220
PROFILE_PATH, TEAMS, UNIT_X = 0x007aae88, 0x007e4938, 0x007d8f30
INFLUENCE_RADIUS, INFLUENCE_TIME, TRAIN_MANAGER = 0x007a1c30, 0x00809414, 0x007e4958
U32, P, I32, PU64, PI32 = se.U32, se.P, se.I32, se.PU64, se.PI32
SIGNATURES = {
    'probe_sf_count': ([], I32), 'probe_sf_part': ([I32, ctypes.c_char_p], P), 'probe_sf_class': ([P], I32),
    'probe_sf_globals': ([ctypes.POINTER(U32)], None), 'probe_sf_mapped': ([P], U32), 'probe_sf_teams': ([ctypes.POINTER(P)], None),
    'probe_mo_layout': ([PI32, PI32, PI32], I32), 'probe_mo_get': ([P, ctypes.c_char_p, PU64], None),
    'probe_ot_block': ([P], U32), 'probe_el_block': ([I32, P], U32),
    'probe_el_tail': ([P, ctypes.c_char_p, PU64], None), 'probe_gv_tail': ([P, ctypes.c_char_p, PU64], None),
    'probe_bm_tail': ([P, ctypes.c_char_p], None), 'probe_tr_get': ([P, ctypes.c_char_p, PU64], None),
    'probe_tr_manager_get': ([PU64], None), 'probe_tr_train_get': ([P, PU64, I32], I32),
}
TRAIN_CAR = 0x1d
MECH, VEHICLE, ELEMENTAL = 2, 3, 4
SIZES = {MECH: bm.SIZE, VEHICLE: gv.SIZE, ELEMENTAL: el.SIZE}
TAIL_FLOATS = {MECH: bm.TAIL_FLOATS, VEHICLE: gv.TAIL_FLOATS, ELEMENTAL: el.TAIL_FLOATS}


class Parts(se.Script):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        o.write(PROFILE_PATH, b'data\\missions\\profiles\\\0')  # system.cfg's, as the port's
        # UnitX, UnitY, UnitZ: a static initializer's (not run here; the port's constants).
        o.write(UNIT_X, struct.pack('<12f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0))
        # cLoadString's text: LoadStringA's stand-in (test_cloadstring.py's) on the original's side, the exe's table
        # on the port's.
        here = os.getcwd()
        strings = string_table(scratch('test_scninit_parts'))  # (scratch makes its folder the current one)
        os.chdir(here)

        def load_string(o):
            sid, buf, size = o.arg(1), o.arg(2), o.arg(3)
            text = strings.get(sid & 0xffff, b'') if sid < 0x10000 else b''
            n = min(len(text), max(size - 1, 0))
            if size:
                o.write(buf, text[:n] + b'\0')
            return n
        o.stub_import(LOADSTRINGA, load_string, 16)
        p.probe_ag_strings.argtypes, p.probe_ag_strings.restype = [ctypes.c_char_p], I32
        if not p.probe_ag_strings(str(exe_path()).encode()):
            raise Fail('the port could not read the exe\'s strings')
        # The objects' profiles (MISSION.FST's, out where they're read).
        fst = sw.archives()['MISSION.FST']
        data = Path(fst).read_bytes()
        for off, packed, size, name in sw.fst_entries(fst):
            name = name.lower()
            if not name.startswith('data\\missions\\profiles\\'):
                continue
            if packed != size:
                buf = ctypes.create_string_buffer(size + 16)
                n = self.probe.probe_lzdecomp(buf, data[off:off + packed], packed)
                self.originals[name.replace('\\', '/')] = buf.raw[:n]
            else:
                self.originals[name.replace('\\', '/')] = data[off:off + size]
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        self.in_f = False
        # A new mech's, vehicle's or elemental's block as the port's object starts (zeroed: the heap's old bytes there
        # are the fields init leaves; test_mechs.py's, test_gvehicles.py's, test_elementals.py's).
        for kind, at in ((MECH, bm.CREATE_RETURN), (VEHICLE, gv.CREATE_RETURN), (ELEMENTAL, el.CREATE_RETURN)):
            def fresh(uc, address, size, user_data, n=SIZES[kind]):
                block = uc.reg_read(UC_X86_REG_EAX)
                if block:
                    uc.mem_write(block, bytes(n))
                    if n == el.SIZE:  # +0xe4: the port's block's fill (0x0065b4b0 never writes it)
                        uc.mem_write(block + 0xe4, b'\xff' * 4)
            self.o.uc.hook_add(UC_HOOK_CODE, fresh, begin=at, end=at)
        n = 160
        offs, sizes, kinds = (I32 * n)(), (I32 * n)(), (I32 * n)()
        count = self.probe.probe_mo_layout(offs, sizes, kinds)
        self.layout = [(offs[i], sizes[i], kinds[i]) for i in range(count)]

    def after_e(self, eip):
        o, p = self.o, self.probe
        if eip == RETURN or p.probe_se_result() != 0:
            raise Fail(f'{self.what}: init ended in section E')
        o.uc.emu_start(se.STOP_E, STOP_F, count=4_000_000_000)
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip != STOP_F:
            raise Fail(f'{self.what}: the original stopped at {eip:#x} in section F')
        p.probe_si_run(0, 5)
        self.in_f = True
        self.compare_parts(f'{self.what}: section F')
        self.after_f()

    def after_f(self):
        raise sw.Done()

    def expected_displays(self, section):
        """E's, its last (80, the call E's stop is at), then F's (0x73475b: 80 + 10 * i / NumParts, truncated,
        before each part; 90, 92 and 93 after the parts, the trains and the carriers)."""
        if not self.in_f:
            return super().expected_displays(section)
        n = s32(self.o.r32(self.scenario + SCENARIO_NUM_PARTS))
        table = self.o.r32(self.scenario + SCENARIO_PARTS)
        parts = [(0, 1, 30, 1, int(i / n * 10.0 + 80.0)) for i in range(1, n + 1)] if table and n > 0 else []
        return super().expected_displays(section) + [(0, 1, 30, 1, 80)] + parts + [(0, 1, 20, 1, 90), (0, 1, 20, 1, 92), (0, 1, 20, 1, 93)]

    def port_extra(self, section):
        return -1 if self.in_f else super().port_extra(section)

    def compare_parts(self, what):
        o, p = self.o, self.probe
        r32, s = o.r32, self.scenario
        self.compare_world(what)
        count = r32(s + SCENARIO_NUM_PARTS)
        self.check(f'{what}: NumParts (+0x220)', count, p.probe_sf_count())
        out = (U32 * 4)()
        p.probe_sf_globals(out)
        table = r32(s + SCENARIO_PARTS)
        self.check(f'{what}: the parts\' table (+0x224)', hex(table), hex(out[0]))
        self.check(f'{what}: InfluenceRadius, InfluenceTime', (r32(INFLUENCE_RADIUS), r32(INFLUENCE_TIME)),
                   (out[1], out[2]))
        self.check(f'{what}: trainManager made', bool(r32(TRAIN_MANAGER)), bool(out[3]))
        image = ctypes.create_string_buffer(PART_SIZE)
        self.objects = []
        for i in range(1, count + 1 if table else 1):
            obj = p.probe_sf_part(i, image)
            a = o.read(table + PART_SIZE * i, PART_SIZE)
            if a[4:] != image.raw[4:]:
                k = next(j for j in range(4, PART_SIZE) if a[j] != image.raw[j])
                raise Fail(f'{what}: part {i} at +{k:#x}: original {a[k - k % 4:k - k % 4 + 4].hex()}, port '
                           f'{image.raw[k - k % 4:k - k % 4 + 4].hex()}')
            ao = struct.unpack_from('<I', a, 0)[0]
            self.check(f'{what}: part {i} made', bool(ao), bool(obj))
            if ao:
                self.check(f'{what}: part {i}\'s object\'s class', s32(r32(ao + 4)), p.probe_sf_class(obj))
                self.objects.append((i, ao, obj))

        self.p2o = {c: a for _, a, c in self.objects}
        for i, a, c in self.objects:
            if s32(r32(a + 4)) == TRAIN_CAR:
                self.compare_car(f'{what}: part {i}\'s object', a, c)
            else:
                self.compare_mover(f'{what}: part {i}\'s object', a, c)
        self.compare_trains(what)

    def compare_car(self, what, a, c):
        """A train car (test_trains.py's comparison)."""
        orig = self.o.read(a, 0xd4)
        img, ptrs = ctypes.create_string_buffer(0xe0), (ctypes.c_uint64 * 12)()
        self.probe.probe_tr_get(c, img, ptrs)
        pointers = {**fx.POINTERS, **tr.CAR_POINTERS}
        floats = set(fx.FLOATS + tr.CAR_FLOATS)
        for off in range(4, 0xd4, 4):
            if off in tr.UNSET:
                continue
            x = struct.unpack_from('<I', orig, off)[0]
            if off in pointers:
                k = pointers[off]
                y = ptrs[k]
                y = (self.probe.probe_ot_block(y) if y else 0) if k == 0 else y if k in (7, 8, 9) else self.name(y, f'+{off:#x}')
                if x != y:
                    raise Fail(f'{what}: +{off:#x} (a pointer): original {x:#x}, port {y:#x}')
                continue
            if off in floats:
                if not fx.close(fx.fl(x), fx.fl(struct.unpack_from('<I', img.raw, off)[0])):
                    raise Fail(f'{what}: +{off:#x}: original {fx.fl(x)!r}, port '
                               f'{fx.fl(struct.unpack_from("<I", img.raw, off)[0])!r}')
                continue
            if any(b not in fx.PADDING and orig[b] != img.raw[b] for b in range(off, off + 4)):
                raise Fail(f'{what}: +{off:#x}: original {orig[off:off + 4].hex()}, port {img.raw[off:off + 4].hex()}')

    def compare_trains(self, what):
        """The manager and its trains, each with its cars in order (test_trains.py's comparison)."""
        o, p = self.o, self.probe
        m = o.r32(TRAIN_MANAGER)
        slots = (ctypes.c_uint64 * 130)()
        p.probe_tr_manager_get(slots)
        self.check(f'{what}: the train manager\'s block', hex(m), hex(slots[0]))
        if not m:
            return
        self.check(f'{what}: the manager\'s count', s32(o.r32(m + 0x100)), s32(slots[129]))
        self.check(f'{what}: the manager\'s slots', [hex(o.r32(m + 4 * k)) for k in range(64)],
                   [hex(slots[2 + 2 * k]) for k in range(64)])
        for k in range(64):
            a, c = o.r32(m + 4 * k), slots[1 + 2 * k]
            if not a:
                continue
            name = f'{what}: train {k}'
            out = (ctypes.c_uint64 * 600)()
            n = p.probe_tr_train_get(c, out, 600)
            w = list(out)[:n]
            orig = struct.unpack('<2I5fi3f', o.read(a, 0x2c))
            self.check(f'{name}: its head\'s place, count, direction', [hex(orig[0]), orig[1], orig[7]],
                       [hex(w[0]), s32(w[1]), s32(w[7])])
            for j, f in enumerate(orig[2:7] + orig[8:11]):
                g = fx.fl(w[2 + j] if j < 5 else w[3 + j])
                if not fx.close(f, g):
                    raise Fail(f'{name}: field {j} (speed, accel, decel, top, target, x, y, z): original {f!r}, '
                               f'port {g!r}')
            e, j, seen = orig[0], 11, set()
            while e and e not in seen:
                seen.add(e)
                car, nxt, prv = struct.unpack('<3I', o.read(e, 12))
                if j + 4 > n:
                    raise Fail(f'{name}: the original has more cars')
                self.check(f'{name}: a car\'s place (block, car, next, prev)', [hex(e), hex(car), hex(nxt), hex(prv)],
                           [hex(w[j]), hex(self.p2o.get(w[j + 1], 0xbad)), hex(w[j + 2]), hex(w[j + 3])])
                e, j = nxt, j + 4
            if j != n:
                raise Fail(f'{name}: the port has more cars')

    def name(self, v, what):
        """A port pointer in the original's terms."""
        if not v:
            return 0
        a = self.probe.probe_sf_mapped(v)
        if a == 1:
            teams = (P * 3)()
            self.probe.probe_sf_teams(teams)
            for k in range(3):
                if teams[k] == v:
                    return self.o.r32(TEAMS + 4 * k)  # (C's: compared there)
        if a == 1:
            raise Fail(f'{what}: the port names {v:#x}, nowhere the test knows')
        return a

    def port_mover(self, kind, c):
        """A mech, vehicle or elemental in the original's layout, its pointers in the original's terms."""
        p, size = self.probe, SIZES[kind]
        img, ptrs = ctypes.create_string_buffer(0x8a0), (ctypes.c_uint64 * 64)()
        p.probe_mo_get(c, img, ptrs)
        out = bytearray(img.raw) + bytearray(size - 0x8a0)
        names = {}
        for off, k in fx.POINTERS.items():
            v = ptrs[k]
            names[off] = (p.probe_ot_block(v) if v else 0) if k == 0 else self.name(v, f'+{off:#x}')
        k = 7
        for off, _, kd in self.layout:
            if kd != 2:
                continue
            v = ptrs[k]
            k += 1
            how = el.MOVER_POINTERS.get(off)
            if how is None:
                raise Fail(f'+{off:#x}: a pointer the test doesn\'t name (test bug)')
            names[off] = p.probe_el_block(how, v) if how else self.name(v, f'+{off:#x}')
        for off, v in names.items():
            struct.pack_into('<I', out, off, v)
        if kind == MECH:
            tail = ctypes.create_string_buffer(0xb8)
            p.probe_bm_tail(c, tail)
            out[0x8a0:size] = tail.raw[:size - 0x8a0]
        elif kind == VEHICLE:
            tail, tp = ctypes.create_string_buffer(0xa8), (ctypes.c_uint64 * 16)()
            p.probe_gv_tail(c, tail, tp)
            out[0x8a0:size] = tail.raw[:size - 0x8a0]
            for off, k in gv.TAIL_POINTERS.items():
                struct.pack_into('<I', out, off, self.name(tp[k], f'+{off:#x}'))
        else:
            tail, car = ctypes.create_string_buffer(0x38), ctypes.c_uint64()
            p.probe_el_tail(c, tail, ctypes.byref(car))
            out[0x8a0:size] = tail.raw[:0x38]
            struct.pack_into('<I', out, 0x8d4, self.name(car.value, 'the carrier'))
        return bytes(out)

    def compare_mover(self, what, a, c):
        kind = s32(self.o.r32(a + 4))
        if kind not in SIZES:
            raise Fail(f'{what}: class {kind}, not a mover (test bug)')
        size = SIZES[kind]
        orig = bytearray(self.o.read(a, size))
        img = self.port_mover(kind, c)
        covered = set(range(4, 0x84)) | set(range(0x8a0, size))
        floats = set(fx.FLOATS) | set(TAIL_FLOATS[kind])
        for off, n, kd in self.layout:
            covered.update(range(off, off + n))
            if kd == 1:
                floats.update(range(off, off + n, 4))
        if kind == MECH:  # (the status window: the port's word says whether it has one)
            struct.pack_into('<I', orig, bm.STATUS_WINDOW, int(struct.unpack_from('<I', orig, bm.STATUS_WINDOW)[0] != 0))
        bad = []
        for off in range(4, size, 4):
            if off in floats:
                x, y = fx.fl(struct.unpack_from('<I', orig, off)[0]), fx.fl(struct.unpack_from('<I', img, off)[0])
                if not fx.close(x, y):
                    bad.append(f'+{off:#x}: original {x!r}, port {y!r}')
                continue
            if any(b in covered and b not in fx.PADDING and orig[b] != img[b] for b in range(off, off + 4)):
                bad.append(f'+{off:#x}: original {orig[off:off + 4].hex()}, port {img[off:off + 4].hex()}')
        if bad:
            raise Fail(f'{what} (class {kind}): ' + '; '.join(bad[:12]) + (f' ({len(bad)} words)' if len(bad) > 12 else ''))


def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v


# [Part1]'s keys, as mis0101 spells them; the runs where the original crashes, in createPartObject (docs/scenario.md):
# no object made (number 0) and read through, Mover::setPilot given pilot 0's 0 (0x00687557), Mover::setTeam the
# allied team mis0101 doesn't have or a bad TeamId's none (0x0068743a).
PART_KEYS = ('ObjectNumber', 'ControlType', 'ControlDataType', 'MyIcon', 'TeamID', 'CommanderID', 'ObjectProfile',
             'Pilot', 'PositionX', 'PositionY', 'PositionZ', 'Rotation', 'Gesture', 'Velocity', 'Active', 'Exists')
CRASHES = {('Part1', 'ObjectNumber'), ('Part1', 'Pilot'), ('Part1', None)}


def blocks(*lines):
    return ('append', '\r\n'.join(lines).encode())


def setk(block, key, line):
    return ('set', block, key, line.encode() + b'\r')


# The missions F doesn't load in the original (docs/scenario.md): e3_0101a's objects 733 and 734 aren't on the disc,
# testmis1's global map didn't fit; each a Fatal, then createPartObject reads through 0.
BROKEN = {'e3_0101a', 'testmis1'}
# mcx0101's part 24 an elemental carrier (object type 419), 23 a Light Transport (415, 2 seats), 25 an HBAPC (402, 4).
CARRIER, TRANSPORT, APC = setk('Part24', 'ObjectNumber', 'ul ObjectNumber = 419'), \
    setk('Part23', 'ObjectNumber', 'ul ObjectNumber = 415'), setk('Part25', 'ObjectNumber', 'ul ObjectNumber = 402')


def runs(every):
    """(what, mission, edits, extra files): the missions (mis0205 has the disc's one train), then the cases the disc
    never has: elemental carriers, buses, a train's speeds and rotations."""
    names = [m for m in sw.missions() if m not in se.BROKEN | BROKEN] if every else ('mis0101', 'mcx0101', 'mis0302', 'mis0205')
    out = [(m, m, (), ()) for m in names]
    out += [
        ('mcx0101, carriers', 'mcx0101', (CARRIER, blocks(
            '[Elemental Carriers]', 'l Carriers = 2',
            '[ECarrier0]', 'l Carrier = 24', *[f'l Elemental{e} = {26 + e}' for e in range(10)],
            '[ECarrier1]', 'l Carrier = 25', 'l Elemental0 = 26', 'l Elemental1 = 27')), ()),
        ('mcx0101, buses', 'mcx0101', (TRANSPORT, APC, blocks(
            '[BusBlock]', 'l Buses = 3',
            '[Bus0]', 'l Bus = 23', *[f'l Passenger{k} = {1 + k}' for k in range(4)],
            '[Bus1]', 'l Bus = 25', 'l Passenger0 = 5', 'l Passenger1 = 6',
            '[Bus2]', 'l Bus = 24', 'l Passenger0 = 7')), ('seats',)),
        ('mcx0101, buses with the disc\'s types (no seats)', 'mcx0101', (TRANSPORT, APC, blocks(
            '[BusBlock]', 'l Buses = 1', '[Bus0]', 'l Bus = 23', 'l Passenger0 = 1')), ()),
        ('mcx0101, a bus\'s passengers 0 (no pilot), 42 (the last), 8', 'mcx0101', (APC, blocks(
            '[BusBlock]', 'l Buses = 1', '[Bus0]', 'l Bus = 25', 'l Passenger0 = 0', 'l Passenger1 = 42',
            'l Passenger2 = 8')), ('seats',)),
    ]
    for v in ('1000', '-1000', '5', '-0.5'):
        out.append((f'mis0205, the train\'s speed {v}', 'mis0205',
                    (setk('Part1', 'Velocity', f'f Velocity = {v}'),), ()))
    for r in ('135', '-135', '45', '30'):
        out.append((f'mis0205, the train\'s rotation {r}', 'mis0205',
                    (setk('Part1', 'Rotation', f'f Rotation = {r}'),), ()))
    out.append(('mis0205, a train of no cars', 'mis0205', (setk('Train0', 'Numcars', 'l Numcars = 0'),), ()))
    out += [(f'mis0101, [Part1] {key} taken out', 'mis0101', (('edit', 'Part1', key),), ())
            for key in PART_KEYS if ('Part1', key) not in CRASHES]
    out += [(f'{m}, [{b}] renamed', m, (('edit', b, None),), ())
            for m, b in (('mis0101', 'Parts'), ('mis0101', 'Part1'), ('mis0205', 'Trains'), ('mis0205', 'Train0'))
            if (b, None) not in CRASHES]
    out += [(f'mis0101, {line}', 'mis0101', (setk('Part1', line.split()[1], line),), ()) for line in (
        'c TeamID = 0', 'l CommanderID = 1', 'l PaintScheme = 3', 'b Captureable = TRUE', 'c MyIcon = 5')]
    return out


def run_one(k, every, cls=None, table=None):
    w = (cls or Parts)()
    what, mission, edits, extras, *net = (table or runs)(every)[k]
    files = dict(w.originals)
    text = w.mission_file(mission)
    for e in edits:
        if e[0] == 'append':
            text = text.replace(b'FITend', e[1] + b'\r\n\r\nFITend')
        else:
            text = sw.edit(text, e[1], e[2]) if e[0] == 'edit' else se.set_key(text, *e[1:])
    files[f'data/missions/{mission}.fit'] = text
    if 'seats' in extras:  # OBJECT2.PAK with its two "c Seats" lines as GroundVehicleType::init reads them ("uc")
        pak = w.folder / 'data' / 'objects' / 'object2.pak'
        data = pak.read_bytes()
        line = b'\nc Seats' + b'\t' * 8 + b'='
        if data.count(line) != 2:
            raise Fail('OBJECT2.PAK: not the two Seats lines (test bug)')
        pak.unlink()
        pak.write_bytes(data.replace(line, b'\nuc Seats' + b'\t' * 7 + b'='))
    w.last_files = files
    w.what = what
    w.server = net[0][2] if net else None
    try:
        w.run(what, files, 1, mission=(mission, net[0][:2] if net else None))
    except sw.Done:
        return
    raise Fail(f'{what}: the last section never ran')


def main():
    every = '--all' in sys.argv
    if '--run' in sys.argv:
        try:
            run_one(int(sys.argv[sys.argv.index('--run') + 1]), every)
        except Fail as e:
            print(f'FAIL {e}')
            sys.exit(1)
        print('ok')
        return
    names = runs(every)

    def one(k):
        cmd, env = child(__file__, ['--run', str(k)] + (['--all'] if every else []))
        r = subprocess.run(cmd, capture_output=True, text=True, env=env)
        return r.returncode, (r.stdout.strip().splitlines() or [r.stderr.strip()[-500:]])[-1]
    failed = []
    with ThreadPoolExecutor(max(1, min(6, (os.cpu_count() or 2) // 2))) as pool:
        for (what, *_), (code, line) in zip(names, pool.map(one, range(len(names)))):
            print(f'{what}: {line}', flush=True)
            if code != 0:
                failed.append(what)
    if failed:
        raise SystemExit(f'FAIL: {len(failed)} of {len(names)} runs: {failed}')
    print(f'Scenario::init section F: {len(names)} runs from 0x0072ff50 to 0x00735822: the port matched the original')


if __name__ == '__main__':
    main()
