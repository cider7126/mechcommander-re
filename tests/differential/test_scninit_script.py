"""Scenario::init's section E (docs/scenario.md, "Loading a mission", MC1-197) against the original x86: the original's
init run on a mission through sections A to D (test_scninit_world.py's harness) and on to 0x007345a7; the port's
Scenario::initWorldSystems, initTerrain and initScript. Each run in a process of its own (nothing is torn down).

    .venv/bin/python tests/differential/test_scninit_script.py          # a few missions and the blocks' runs
    .venv/bin/python tests/differential/test_scninit_script.py --all    # every mission on the disc

Stand-ins on both sides, beyond test_scninit_world.py's: the game's window (aSystem::window and SetWindowTextA,
the titles recorded; the port's display.setTitle); the tactical map's port, a pane on a window of the test's (the
original's tactical map is terrain.py's stand-in, its +0x560 set). No tactical map GIF is on the disc: one run
writes one there (the palette picture). The bytes the original's pilot blocks hold from the heap before MechWarrior::init
are zeroed (the port's objects start at zero; docs/scenario.md).

Compared after E: everything test_scninit_world.py compares (systemHeap less the blocks of the objects the port
keeps beside them; ABL's globals and heaps, which the libraries, the script and the brains fill), the globals E
writes, the Scenario's fields, the window titles, the tactical map's window, and each pilot field by field
(warrior.py's layout, its pointers as systemHeap's addresses).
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
import test_scninit as si  # noqa: E402
import test_scninit_world as sw  # noqa: E402
from original import RETURN, child  # noqa: E402
from terrain import Fail  # noqa: E402

WARRIOR_PATH, CD_SOUND_PATH = 0x007aa924, 0x007a9e80
STOP_E = 0x007345a7  # the call of UpdateDisplay(0,1,30,1,80)
WARRIOR_MADE = 0x00733d96  # past MechWarrior::operator new
SET_WINDOW_TEXT, SYSTEM_WINDOW, HWND = 0x0077a294, 0x006147c0, 0x00001234
TACTICAL_MAP, MAP_PORT = 0x00809ef4, 0x560
MAP_W, MAP_H = 160, 120
SCENARIO_WARRIORS = 0x218
PILOT_SIZE = 0x1e5c
SCRIPT_FILES = ('.abl', '.abi', '.abx', '.h')
# system.cfg's [ABL] block (the game reads it into 0x007a5464..0x007a547c before a mission; the exe's own values
# are too small for the libraries: "Code segment overflow").
ABL_SIZES, ABL_SIZES_AT = (1023999, 511999, 307199, 20479, 51199, 200, 1000), 0x007a5464
DISPLAYS = sw.DISPLAYS + [(0, 1, 30, 1, 73), (0, 1, 30, 1, 75), (0, 1, 30, 1, 77)]
U32, P, I32 = si.U32, si.P, si.I32
PU64, PI32 = ctypes.POINTER(ctypes.c_uint64), ctypes.POINTER(I32)
SIGNATURES = {
    'probe_se_tacmap': ([ctypes.c_char_p, I32, I32], None), 'probe_se_tacmap_made': ([], I32), 'probe_se_result': ([], I32),
    'probe_se_count': ([], I32), 'probe_se_table': ([ctypes.POINTER(U32), ctypes.POINTER(U32)], None),
    'probe_se_globals': ([ctypes.c_char_p], None), 'probe_se_fields': ([ctypes.POINTER(U32), ctypes.c_char_p], None),
    'probe_se_warrior': ([I32], P), 'probe_se_abl_sizes': ([ctypes.POINTER(U32)], None), 'probe_se_titles': ([ctypes.c_char_p], I32),
    'probe_mw_layout': ([PI32, PI32, PI32], I32), 'probe_mw_get': ([P, ctypes.c_char_p, PU64], None),
    'probe_mw_system_address': ([P], U32), 'probe_mw_block': ([P], U32),
}


class Script(sw.World):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.titles = []

        def set_window_text(o):
            self.titles.append((o.arg(0), o.read(o.arg(1), 0x400).split(b'\0')[0]))
            return 1
        o.stub_import(SET_WINDOW_TEXT, set_window_text, 8)
        o.stub_function(SYSTEM_WINDOW, lambda o: HWND, 0)
        self.e_table = self.read_table(p.probe_se_count, p.probe_se_table)
        o.write(ABL_SIZES_AT, struct.pack('<7I', *ABL_SIZES))
        # system.cfg's paths, as the port's start.
        o.write(WARRIOR_PATH, b'data\\missions\\warriors\\\0')
        o.write(CD_SOUND_PATH, b'data\\sound\\\0')
        p.probe_se_abl_sizes((U32 * 7)(*ABL_SIZES))
        n = 64
        offs, lens, ptrs = (I32 * n)(), (I32 * n)(), (I32 * n)()
        count = p.probe_mw_layout(offs, lens, ptrs)
        self.pilot_runs = [(offs[i], lens[i], ptrs[i]) for i in range(count)]
        self.map_buffer = None
        # The scripts, the libraries and the pilots' files (MISSION.FST's, out where the mission's file is).
        data = Path(sw.archives()['MISSION.FST']).read_bytes()
        for off, packed, size, name in sw.fst_entries(sw.archives()['MISSION.FST']):
            name = name.lower()
            if not (name.endswith(SCRIPT_FILES) or name.startswith('data\\missions\\warriors\\')):
                continue
            if packed != size:
                buf = ctypes.create_string_buffer(size + 16)
                n = p.probe_lzdecomp(buf, data[off:off + packed], packed)
                self.originals[name.replace('\\', '/')] = buf.raw[:n]
            else:
                self.originals[name.replace('\\', '/')] = data[off:off + size]

    def free_made(self):
        o, p = self.o, self.probe
        next_reserve = self.next_reserve
        for offset, size in ((0xd4, 0x50), (0x9d8, 0x10), (0x9c4, 4), (0x188, 4), (0x84, 4), (0x80, 4), (4, 4),
                             (0xf64, 0x64), (0xff4, 0x80)):
            o.write(self.frame - offset, bytes(size))
        o.uc.hook_add(UC_HOOK_CODE, lambda uc, *_: uc.emu_stop(), begin=RETURN, end=RETURN)
        o.uc.emu_start(si.STOP_C, sw.STOP_D, count=2_000_000_000)
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip != sw.STOP_D:
            raise Fail(f'{self.what}: the original stopped at {eip:#x} in section D')
        # The tactical map's port: a pane on a window of random-ish bytes, the same on both sides.
        fill = bytes((i * 7 + 3) & 0xff for i in range(MAP_W * MAP_H))
        tm = o.r32(TACTICAL_MAP)
        if tm:
            buf, window, pane, port = o.alloc(MAP_W * MAP_H), o.alloc(0x14), o.alloc(0x14), o.alloc(0x14)
            o.write(buf, fill)
            o.write(window, struct.pack('<IiiII', buf, MAP_W - 1, MAP_H - 1, 0, 0))
            o.write(pane, struct.pack('<Iiiii', window, 0, 0, MAP_W - 1, MAP_H - 1))
            o.write(port, bytes(0x10) + struct.pack('<I', pane))
            o.u32(tm + MAP_PORT, port)
            self.map_orig = buf
            self.map_buffer = ctypes.create_string_buffer(fill, MAP_W * MAP_H)
        # A pilot's block as the port's object starts (the heap's old bytes there: docs/scenario.md).
        o.uc.hook_add(UC_HOOK_CODE, lambda uc, *_: o.write(uc.reg_read(UC_X86_REG_EAX), bytes(PILOT_SIZE))
                      if uc.reg_read(UC_X86_REG_EAX) else None, begin=WARRIOR_MADE, end=WARRIOR_MADE)
        o.uc.emu_start(sw.STOP_D, STOP_E, count=4_000_000_000)
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip not in (STOP_E, RETURN):
            raise Fail(f'{self.what}: the original stopped at {eip:#x}')
        p.probe_heap_next_address(next_reserve)
        p.probe_si_run(0, 3)
        if p.probe_sd_result() != 0:
            raise Fail(f'{self.what}: the port\'s section D returned {p.probe_sd_result():#x}')
        # (after D: the port's Terrain::init makes terrain.py's stand-in map)
        self.check(f'{self.what}: the tactical map made', bool(tm), p.probe_se_tacmap_made() != 0)
        p.probe_se_tacmap(self.map_buffer, MAP_W - 1, MAP_H - 1) if tm else p.probe_se_tacmap(None, 0, 0)
        p.probe_si_run(0, 4)
        result = p.probe_se_result()
        self.check(f'{self.what}: section E: init returned', eip == RETURN, result != 0)
        if eip == RETURN:
            self.check(f'{self.what}: section E: init\'s result', hex(o.uc.reg_read(UC_X86_REG_EAX)),
                       hex(result & 0xffffffff))
        self.after_e(eip)

    def after_e(self, eip):
        self.compare_script(f'{self.what}: section E')
        raise sw.Done()

    def expected_displays(self, section):
        return DISPLAYS if section == 3 else super().expected_displays(section)

    def compare_script(self, what):
        o, p = self.o, self.probe
        r32, s = o.r32, self.scenario
        self.compare_world(what)
        self.compare_table(f'{what}: E\'s', self.e_table, self.port_bytes(self.e_table, p.probe_se_globals))
        out, script = (U32 * 7)(), ctypes.create_string_buffer(0x50)
        p.probe_se_fields(out, script)
        orig = [r32(s + 0x1b0), r32(s + 0x1b4), int(r32(s + 0x1b8) != 0), r32(s + 0x1bc), r32(s + 0x214),
                r32(s + SCENARIO_WARRIORS), o.read(s + 0x21c, 1)[0]]
        self.check(f'{what}: the Scenario\'s +0x1b0, +0x1b4, +0x1b8, +0x1bc, +0x214, +0x218, +0x21c',
                   [hex(v) for v in orig], [hex(v) for v in out])
        self.check(f'{what}: the Scenario\'s script (+0x160)', o.read(s + 0x160, 0x50), script.raw)
        title = ctypes.create_string_buffer(0x400)
        count = p.probe_se_titles(title)
        self.check(f'{what}: the window titles', [t for _, t in self.titles], [title.value] * count)
        self.check(f'{what}: the window\'s handle', {h for h, _ in self.titles}, {HWND} if self.titles else set())
        if self.map_buffer is not None:
            orig, port = o.read(self.map_orig, MAP_W * MAP_H), self.map_buffer.raw[:MAP_W * MAP_H]
            if orig != port:
                k = next(i for i in range(len(orig)) if orig[i] != port[i])
                raise Fail(f'{what}: the tactical map\'s window: first at ({k % MAP_W}, {k // MAP_W}): original '
                           f'{orig[k]}, port {port[k]}')
        table = r32(s + SCENARIO_WARRIORS)
        count = r32(s + 0x214)
        if table and 0 < count < 0x1000:
            for i in range(1, count + 1):
                self.compare_pilot(f'{what}: warrior {i}', r32(table + 4 * i), p.probe_se_warrior(i))

    def compare_pilot(self, what, a, c):
        if not a or not c:
            self.check(f'{what} made', bool(a), bool(c))
            return
        p = self.probe
        self.check(f'{what}: its block', hex(a), hex(p.probe_mw_block(c)))
        img = ctypes.create_string_buffer(PILOT_SIZE)
        ptrs = (ctypes.c_uint64 * 32)()
        p.probe_mw_get(c, img, ptrs)
        orig = self.o.read(a, PILOT_SIZE)
        k = 0
        for off, size, ptr in self.pilot_runs:
            if ptr:
                x, v = self.o.r32(a + off), ptrs[k]
                k += 1
                y = p.probe_mw_system_address(ctypes.c_void_p(v)) if v else 0
                if (x == 0) != (y == 0) or (x and y and x != y and off != 0x1e44):  # +0x1e44 the radio (its own)
                    raise Fail(f'{what}: +{off:#x}: original {x:#x}, port {y:#x}')
                continue
            if orig[off:off + size] != img.raw[off:off + size]:
                j = next(j for j in range(off, off + size) if orig[j] != img.raw[j])
                f = j - (j - off) % 4
                raise Fail(f'{what}: +{j:#x}: original {orig[f:f + 4].hex()}, port {img.raw[f:f + 4].hex()}')


# E's blocks in a mission file and their keys.
BLOCKS = {
    'ABLibraries': (None, 'Library1'), 'Script': (None, 'ScenarioScript'),
    'Warriors': (None, 'CaptureChance', 'NumWarriors', 'BrainParameterFile'),
    'Warrior1': (None, 'Profile', 'Brain', 'NotMineYet'),
}
# Where the original crashes (docs/scenario.md), the port's guards tested in tests/test_scninit_bounds.cpp: no
# library (the script's "Undefined identifier" Fatal, then the compiler reads through 0 at 0x00621b73), no script
# (a handle of -3: ABLModule::findFunction reads the registry before its start, 0x006229db).
CRASHES = {('ABLibraries', None), ('Script', None), ('Script', 'ScenarioScript')}
# Missions whose scripts don't compile in the original either (docs/scenario.md): no [ABLibraries] for pbrain.abl's
# orders.abx calls (e3_0101, e3_0203, mise303) or for miscfunc.abi's (mis0801), and an include not on the disc
# (mp0304). Each is a Fatal, then the compiler reads or writes through 0.
BROKEN = {'e3_0101', 'e3_0203', 'mise303', 'mis0801', 'mp0304'}


def set_key(text, block, key, value):
    """The mission file with a key's value in a block set (added after the block's line when it isn't there)."""
    lines, inside, out, done = text.split(b'\n'), False, [], False
    for line in lines:
        head = line.strip()
        if head.startswith(b'['):
            if inside and not done:
                out.insert(len(out) - 1 if out and not out[-1].strip() else len(out), value)
                done = True
            inside = head.startswith(b'[' + block.encode() + b']')
            out.append(line)
            continue
        if inside and line.split(b'=')[0].split()[-1:] == [key.encode()]:
            line, done = value, True
        out.append(line)
    return b'\n'.join(out)


def runs(every):
    """(what, mission, edits, extra files): the missions, then on mis0101 each of E's blocks renamed, each key
    taken out, and the cases the disc never has (a tactical map GIF, a profile only in the save folder, a
    CaptureChance past 4, a brain parameter file)."""
    names = [m for m in sw.missions() if m not in BROKEN] if every else ('mis0101', 'mcx0101', 'mis0302', 'achilles')
    out = [(m, m, (), ()) for m in names]
    for block, keys in BLOCKS.items():
        out += [(f'mis0101, [{block}] {f"{key} taken out" if key else "renamed"}', 'mis0101', (('edit', block, key),),
                 ()) for key in keys if (block, key) not in CRASHES]
    out += [('achilles, its tactical map GIF', 'achilles', (), ('gif',)),
            ('mis0101, CaptureChance 5', 'mis0101', (('set', 'Warriors', 'CaptureChance', b'uc CaptureChance = 5'),), ()),
            ('mis0101, CaptureChance 4', 'mis0101', (('set', 'Warriors', 'CaptureChance', b'uc CaptureChance = 4'),), ()),
            ('mis0101, Warrior1 NotMineYet', 'mis0101', (('set', 'Warrior1', 'NotMineYet', b'b NotMineYet = TRUE'),), ()),
            ('mis0101, Warrior1\'s profile in the save folder', 'mis0101', (), ('saved',)),
            ('mis0101, a brain parameter file', 'mis0101',
             (('set', 'Warriors', 'BrainParameterFile', b'st BrainParameterFile = "brains"'),), ('brains',))]
    return out


def shipped_gif(w):
    """MISC.FST's GIF (the palette picture, the archives' one GIF)."""
    path = sw.archives()['MISC.FST']
    data = Path(path).read_bytes()
    for off, packed, size, name in sorted(sw.fst_entries(path), key=lambda e: e[3].lower()):
        if not name.lower().endswith('.gif'):
            continue
        if packed == size:
            return data[off:off + size]
        buf = ctypes.create_string_buffer(size + 16)
        n = w.probe.probe_lzdecomp(buf, data[off:off + packed], packed)
        return buf.raw[:n]
    raise Fail('no GIF in MISC.FST')


def run_one(k, every):
    w = Script()
    what, mission, edits, extras = runs(every)[k]
    files = dict(w.originals)
    text = w.mission_file(mission)
    for e in edits:
        text = sw.edit(text, e[1], e[2]) if e[0] == 'edit' else set_key(text, *e[1:])
    files[f'data/missions/{mission}.fit'] = text
    if 'gif' in extras:
        files['data/terrain/achilles.gif'] = shipped_gif(w)
    if 'saved' in extras:
        files['data/temp/pmw00031.fit'] = files.pop('data/missions/warriors/pmw00031.fit')
    if 'brains' in extras:
        files['data/missions/warriors/brains.fit'] = (
            b'[Warrior1]\r\nl NumCells = 1\r\nl NumStaticVars = 0\r\n\r\n'
            b'[Warrior1Cell0]\r\nl Cell = 3\r\nl MemType = 0\r\nl Value = 77\r\n\r\n'
            b'[Warrior2]\r\nl NumCells = 1\r\nl NumStaticVars = 0\r\n\r\n'
            b'[Warrior2Cell0]\r\nl Cell = 5\r\nl MemType = 1\r\nf Value = 2.5\r\n')
    w.last_files = files
    w.what = what
    try:
        w.run(what, files, 1, mission=(mission, None))
    except sw.Done:
        return
    raise Fail(f'{what}: section E never ran')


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
    print(f'Scenario::init section E: {len(names)} runs from 0x0072ff50 to 0x007345a7: the port matched the original')


if __name__ == '__main__':
    main()
