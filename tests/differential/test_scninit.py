"""Scenario::init's sections A, B and C (docs/scenario.md, "Loading a mission", MC1-186, MC1-195) against the original
x86: the original's whole init (0x0072ff50) run on a mission and stopped at 0x00730bae (B's runs) or 0x00731b50 (C's);
the port's Scenario::initPrelude, initGameSystem and initMissionFile. Section D is test_scninit_world.py's, on this
harness.

    .venv/bin/python tests/differential/test_scninit.py

Stand-ins on both sides: UpdateDisplay and the static noise (the original's logged; the port's return at once, an
aSystem with no movie and the mouse section taken, useSound 0); aSystem::activatePalette (the original's logged; the
port's aSystem has no screen, so it returns at once). The files read from the scratch folder on both
sides (connect.shp, waypoints.shp and gamesys.fit taken from the disc's archives), compbas.csv through MISC.FST.

The runs: the disc's files at each GameDifficulty; each key that has a fallback taken out, then all of them, then
those the disc's file leaves out written in; each shape file missing; each block name changed; each key line of the
blocks B reads taken out in turn (the mover's blocks are diff_mover_gs's); gamesys.fit missing (every read fails,
the parts list made with 0/0's NaN) and the disc's files again, each with the parts list made again. C's runs, on
the disc's gamesys.fit: missions with and without a [Planet] block (Garrote's zeroes part of OverlayWeightTable) and
an allied team; the mission only in the save folder; a network game as each side and a third, and as the last
commander; each of C's blocks renamed and each of its key lines taken out (not PaletteSystem's: with no palette
both sides read address 0); SingleStep and a VisualRangeTable written in.
After each section: the Assert and Fatal reports, UpdateDisplay's calls, every global A, B and C write (and the
mover's from loadMoverGameSystem), the Scenario's fields and its object queue, the two shapes' bytes, the parts
list, systemHeap, and ABL's globals and heaps; after C, also the palette, the teams, the commanders and the element
list. Between runs what C made is freed as Scenario::destroy frees it, the open files are closed and ABLi_close
runs, on both sides.
"""
import ctypes
import re
import sys
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP

sys.path.insert(0, str(Path(__file__).parent))
import test_abl  # noqa: E402
from fastfiles import archives, s32  # noqa: E402
from original import RETURN, STACK_TOP, finish  # noqa: E402
from packfiles import FATAL  # noqa: E402
from terrain import ASSERT, Fail  # noqa: E402
from test_cmponent import SIZE, Parts  # noqa: E402
from winfiles import fst_entries  # noqa: E402

# A ends at 0x0073031d, where the static noise's stand-in returns to, which emu_start's until misses: A's stop is the
# next instruction (B's FullPathFileName's constructor, 0x0073031d, run with it).
INIT, STOP_A, STOP, STOP_C = 0x0072ff50, 0x00730324, 0x00730bae, 0x00731b50
UPDATE_DISPLAY, STATIC_NOISE, ABLI_CLOSE = 0x0061e2e0, 0x00739390, 0x00624ab0
FIT_DTOR, FILE_DELETE, PATH_DTOR = 0x006490d0, 0x006453d0, 0x006448f0
EXIT, PRINTF = 0x00760c4e, 0x00760d41
SHAPES_PATH, OBJECT_PATH, MISSION_PATH = 0x007944cc, 0x007942ec, 0x0079433c
CONNECT, WAYPOINTS, COMPONENTS = 0x0080943c, 0x00809440, 0x007dd054
GAME_DIFFICULTY = 0x007a5510
MPLAYER, GAME_PALETTE, ELEMENT_LIST, ACTIVATE_PALETTE, CFLTCVT_INIT = 0x007a9e2c, 0x007f09a8, 0x007f094c, 0x006151c0, 0x0075f92b
PALETTE_PATH, SAVE_TEMP_PATH = 0x007aaf3c, 0x0079451c
CLAN, ALLIED, INNER_SPHERE, HOME_TEAM, TEAM_TABLE = 0x007e4938, 0x007e493c, 0x007e4940, 0x007e4944, 0x007e4948
NUM_COMMANDERS, COMMANDERS, HOME_COMMANDER = 0x007dd08c, 0x007dd090, 0x007dd0a8
PALETTE_DESTROY, PALETTE_DELETE, COMMANDER_DESTROY, COMMANDER_DELETE = 0x006b2d00, 0x006b2160, 0x00658430, 0x00658320
BUFFER_FREE, BUFFER_DELETE, POOL_FREE = 0x006b1770, 0x006b1590, 0x006b1a30
MISSION_NAME_LOCAL = 0xd8  # ebp-0xd8: the mission's FullPathFileName
TEAM_WORDS = (0x04, 0x08, 0x0c, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x410, 0x7fc, 0x800, 0x804, 0x808, 0x80c)
# C's blocks (PaletteSystem's aside) and the missions C runs on.
C_BLOCKS = ('Planet', 'Teams', 'Artillery', 'Music', 'GameScale', 'ElementSystem')
DISPLAYS = [(0, 1, 100, 1, 0), (0, 1, 30, 1, 2), (0, 1, 30, 1, 5), (0, 1, 20, 1, 7), (0, 1, 30, 1, 10),
            (0, 1, 30, 1, 13)]
GAME_SYS_LOCAL = 0x9e0  # ebp-0x9e0: the open GameSys.fit (ebp-0x74: its name)
MISSION = 'mis0101'
FILES = {'SHAPES.FST': (('data\\sprites\\connect.shp', 'data/sprites/connect.shp'),
                        ('data\\sprites\\waypoints.shp', 'data/sprites/waypoints.shp')),
         'MISSION.FST': (('data\\missions\\gamesys.fit', 'data/missions/gamesys.fit'),)}
# The blocks section B reads (the mover's are diff_mover_gs's).
BLOCKS = ('General', 'DifficultySettings', 'Multiplayer', 'Mech:Class', 'Mech:Movement', 'Mech:FireWeapon',
          'Mech:Damage', 'Mech:Collision', 'GroundVehicle:FireWeapon', 'GroundVehicle:Damage',
          'GroundVehicle:Collision', 'GroundVehicle:Movement', 'Mine', 'Smoke', 'Fire')
FALLBACKS = ('DefaultAttackRange', 'GodMode', 'AlwaysDraw', 'RevealTacMap', 'FootPrints', 'MineLayThrottle',
             'MineSweepThrottle', 'JumpCost', 'CrashAvoidSelf', 'CrashAvoidPath', 'CrashBlockSelf', 'CrashBlockPath',
             'CrashYieldTime')
ADDED = {'General': b'uc GodMode = 1\r\nuc AlwaysDraw = 1\r\nuc RevealTacMap = 3\r\nuc FootPrints = 0\r\n',
         'Mech:Movement': b'l JumpCost = 1234\r\nl CrashAvoidSelf = 7\r\nl CrashAvoidPath = 8\r\nl CrashBlockSelf = 9\r\n'
                          b'l CrashBlockPath = 10\r\nf CrashYieldTime = 2.5\r\n',
         'GroundVehicle:Movement': b'l CrashAvoidSelf = 11\r\nl CrashAvoidPath = 12\r\nl CrashBlockSelf = 13\r\n'
                                   b'l CrashBlockPath = 14\r\nf CrashYieldTime = 3.5\r\n'}
KEY = re.compile(rb'^\s*(ul|us|uc|st|f|l|b|s|c|ch)(\[[^\]]*\])?\s+([^=\s]+)\s*=')

I32, U32, U8, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_uint8, ctypes.c_void_p, ctypes.c_char_p
SIGNATURES = {
    'probe_si_count': ([], I32), 'probe_si_table': ([ctypes.POINTER(U32), ctypes.POINTER(U32)], None),
    'probe_si_globals': ([S, I32], U32), 'probe_si_setup': ([S, S, S], None), 'probe_si_displays': ([], I32),
    'probe_si_pointers': ([I32, ctypes.POINTER(P)], None), 'probe_si_run': ([U32, I32], None),
    'probe_si_end': ([], None), 'probe_si_fields': ([ctypes.POINTER(U32), S], None),
    'probe_mgs_count': ([], I32), 'probe_mgs_table': ([ctypes.POINTER(U32), ctypes.POINTER(U32)], None),
    'probe_mgs_dump': ([S], U32), 'probe_ar_fatal_hooks': ([], None), 'probe_ar_fatals': ([S], I32),
    'probe_ar_fatal_report': ([I32, S, I32], I32), 'probe_si_mission': ([S, I32, I32, I32], None),
    'probe_si_made': ([ctypes.POINTER(U32), S], None),
}


class Init(Parts):
    def __init__(self):
        self.reservations = []
        super().__init__()
        for name, (args, res) in {**test_abl.SIGNATURES, **SIGNATURES}.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        p.probe_abl_hooks()
        self.globals_abl = []
        for i in range(p.probe_abl_global_count()):
            name, address = S(), U32()
            p.probe_abl_global(i, ctypes.byref(name), ctypes.byref(address))
            self.globals_abl.append((i, name.value.decode(), address.value))
        self.areas = []
        for i in range(p.probe_abl_area_count()):
            name, address, size = S(), U32(), U32()
            p.probe_abl_area(i, ctypes.byref(name), ctypes.byref(address), ctypes.byref(size))
            self.areas.append((i, name.value.decode(), address.value, size.value))
        self.table = self.read_table(p.probe_si_count, p.probe_si_table)
        self.mover_table = self.read_table(p.probe_mgs_count, p.probe_mgs_table)
        # The stand-ins and the reports.
        self.displays, self.noises, self.reports = [], 0, []
        o.stub_function(UPDATE_DISPLAY, lambda o: self.displays.append(tuple(s32(o.arg(k)) for k in range(5))) or 0)

        def noise(o):
            self.noises += 1
            return 0
        o.stub_function(STATIC_NOISE, noise)
        self.shown = []
        o.stub_function(ACTIVATE_PALETTE, lambda o: self.shown.append((o.arg(0), s32(o.arg(1)), s32(o.arg(2)))) or 0,
                        12)
        self.call(CFLTCVT_INIT)  # the runtime's startup sets up sscanf's %f (InitAlphaLookup's)
        o.stub_function(FATAL, lambda o: self.record('F', o.arg(0), o.arg(1), o.arg(2)))
        o.stub_function(ASSERT, lambda o: 0 if o.arg(0) else self.record('A', o.arg(1), o.arg(2), o.arg(3)))

        def stop(o):
            raise Fail(f'the original called _exit or printf at {o.uc.reg_read(UC_X86_REG_EIP):#x}')
        o.stub_function(EXIT, stop)
        o.stub_function(PRINTF, stop)
        p.probe_ar_fatal_hooks()
        # The paths and the files.
        for addr, text in ((SHAPES_PATH, b'data\\sprites\\'), (OBJECT_PATH, b'data\\objects\\'),
                           (MISSION_PATH, b'data\\missions\\'), (PALETTE_PATH, b'data\\palette\\'),
                           (SAVE_TEMP_PATH, b'data\\temp\\')):
            o.write(addr, text + b'\0')
        self.originals = {}
        for fst, names in FILES.items():
            entries = {e[3].lower(): e for e in fst_entries(archives()[fst])}
            data = Path(archives()[fst]).read_bytes()
            for inside, outside in names:
                off, packed, size, _ = entries[inside]
                if packed != size:
                    buf = ctypes.create_string_buffer(size + 16)
                    n = p.probe_lzdecomp(buf, data[off:off + packed], packed)
                    self.originals[outside] = buf.raw[:n]
                else:
                    self.originals[outside] = data[off:off + size]
        self.missions = {e[3].lower(): e for e in fst_entries(archives()['MISSION.FST'])}
        self.mission = o.alloc(0x20)
        o.write(self.mission, MISSION.encode() + b'\0')
        self.net = o.alloc(0x1000)
        self.scenario = None
        self.written = set()
        self.runs = 0

    def virtual_alloc(self, o):
        a = super().virtual_alloc(o)
        if o.arg(2) == 0x2000:
            self.reservations.append((a, o.arg(1)))
        return a

    def read_table(self, count, table):
        n = count()
        addresses, sizes = (U32 * n)(), (U32 * n)()
        table(addresses, sizes)
        return list(zip(addresses, sizes))

    def mission_file(self, name):
        off, packed, size, _ = self.missions[f'data\\missions\\{name}.fit']
        data = Path(archives()['MISSION.FST']).read_bytes()
        if packed == size:
            return data[off:off + size]
        buf = ctypes.create_string_buffer(size + 16)
        n = self.probe.probe_lzdecomp(buf, data[off:off + packed], packed)
        return buf.raw[:n]

    def record(self, kind, code, m1, m2):
        text = lambda a: self.text(a) if a else None  # noqa: E731
        self.reports.append((kind, code & 0xffffffff, text(m1), text(m2)))
        return 0

    # ABL's comparison: test_abl.py's, on this world (its self.globals is ABL's table, not Parts.globals).
    bytes = test_abl.Abl.bytes

    def compare_abl(self, what):
        self.globals = self.globals_abl
        try:
            test_abl.Abl.compare_all(self, what)
        finally:
            del self.globals

    def write_files(self, files):
        for outside in set(self.originals) | self.written | set(files):
            path = self.folder / outside
            path.parent.mkdir(parents=True, exist_ok=True)
            if outside in files:
                path.write_bytes(files[outside])
            elif path.exists():
                path.unlink()
        self.written = set(files)

    def port_bytes(self, table, dump):
        buf = ctypes.create_string_buffer(sum(s for _, s in table) + 1)
        dump(buf)
        out, k = [], 0
        for _, s in table:
            out.append(buf.raw[k:k + s])
            k += s
        return out

    def compare_table(self, what, table, port):
        for (a, s), y in zip(table, port):
            x = self.o.read(a, s)
            if x != y:
                at = next(i for i in range(s) if x[i] != y[i])
                raise Fail(f'{what}: the global at {a:#x}, byte {at}: original {x[at:at + 8].hex()}, port '
                           f'{y[at:at + 8].hex()}')

    def set_difficulty(self, d):
        self.o.u32(GAME_DIFFICULTY, d)
        port = self.port_bytes(self.table, lambda b: self.probe.probe_si_globals(b, 0))
        k = next(i for i, (a, _) in enumerate(self.table) if a == GAME_DIFFICULTY)
        port[k] = d.to_bytes(4, 'little')
        self.probe.probe_si_globals(b''.join(port), 1)

    # One run.
    def run(self, what, files, difficulty=1, reload=False, mission=None):
        """mission: None stops after B; else (name, net) runs on through C, net (team, player) a network game."""
        o, p = self.o, self.probe
        self.write_files(files)
        if reload:  # the parts list made again (the old one left in systemHeap on both sides)
            o.u32(COMPONENTS, 0)
            ptrs = (P * 3)()
            p.probe_si_pointers(0, ptrs)
            ptrs[2] = None
            p.probe_si_pointers(1, ptrs)
        self.set_difficulty(difficulty)
        if self.scenario is None:
            self.scenario = o.alloc(0x1000)
        o.write(self.scenario, bytes(0x1000))
        p.probe_si_setup(b'data\\sprites\\', b'data\\objects\\', b'data\\missions\\')
        self.displays, self.noises, self.reports, self.shown = [], 0, [], []
        p.probe_ar_fatals(ctypes.create_string_buffer(512))
        name, net = mission or (MISSION, None)
        o.write(self.mission, name.encode() + b'\0')
        p.probe_si_mission(name.encode(), int(net is not None), *(net or (0, 0)))
        if net is not None:
            o.u32(self.net + 0x2f4, net[1])
            o.u32(self.net + 0x2f8, net[0])
        o.u32(MPLAYER, self.net if net is not None else 0)
        o.write(HOME_TEAM, bytes(16))  # homeTeam and TeamTable, as probe_si_mission clears them
        self.reservations.clear()
        abl_address = self.next_reserve
        esp = STACK_TOP - 0x10000  # below the helper calls' stack (STACK_TOP - 0x1000), which would overwrite init's locals
        for arg in reversed((self.mission, 0)):
            esp -= 4
            o.u32(esp, arg)
        esp -= 4
        o.u32(esp, RETURN)
        o.uc.reg_write(UC_X86_REG_ESP, esp)
        o.uc.reg_write(UC_X86_REG_ECX, self.scenario)
        self.game_sys = 0
        o.uc.emu_start(INIT, STOP_A, count=200_000_000)
        if o.uc.reg_read(UC_X86_REG_EIP) != STOP_A:
            raise Fail(f'{what}: the original stopped at {o.uc.reg_read(UC_X86_REG_EIP):#x}')
        p.probe_si_run(abl_address, 0)
        self.compare(f'{what}: section A', 0)
        o.uc.emu_start(STOP_A, STOP, count=200_000_000)
        if o.uc.reg_read(UC_X86_REG_EIP) != STOP:
            raise Fail(f'{what}: the original stopped at {o.uc.reg_read(UC_X86_REG_EIP):#x}')
        self.frame = o.uc.reg_read(UC_X86_REG_EBP)
        self.game_sys = o.r32(self.frame - GAME_SYS_LOCAL)
        p.probe_si_run(0, 1)
        self.compare(f'{what}: section B', 1)
        if mission is not None:
            o.uc.emu_start(STOP, STOP_C, count=400_000_000)
            if o.uc.reg_read(UC_X86_REG_EIP) != STOP_C:
                raise Fail(f'{what}: the original stopped at {o.uc.reg_read(UC_X86_REG_EIP):#x}')
            p.probe_si_run(0, 2)
            self.compare(f'{what}: section C', 2)
            self.compare_made(f'{what}: section C')
            self.free_made()
        o.u32(MPLAYER, 0)
        if self.game_sys:  # as the original's init ends with them, 0x0073646f
            self.call(o.r32(o.r32(self.game_sys) + 0xc), ecx=self.game_sys)
            self.call(FIT_DTOR, ecx=self.game_sys)
            self.call(FILE_DELETE, args=(self.game_sys,))
        self.call(PATH_DTOR, ecx=self.frame - 0x74)
        self.call(ABLI_CLOSE)
        p.probe_si_end()
        self.compare_user_heap(f'{what}: after the end: systemHeap', self.sys_orig, self.sys_port)
        # systemHeap's free memory zeroed on both sides: the original's freed objects (files, commanders) left their
        # bytes where the port's, kept beside their blocks, left none, and a later block's unwritten bytes show them.
        out = (U32 * 4)()
        p.probe_heapmanager_fields(self.sys_port, out)
        memory = p.probe_heapmanager_memory(self.sys_port)
        for at, n in self.free_blocks(self.sys_orig):
            o.write(at, bytes(n))
            ctypes.memset(memory + at - out[0], 0, n)
        self.runs += 1

    def compare(self, what, section):
        o, p = self.o, self.probe
        port, k, buf = [], 0, ctypes.create_string_buffer(512)
        while p.probe_ar_fatal_report(k, buf, 512) >= 0:
            port.append(buf.value.decode('latin-1'))
            k += 1
        if len(port) != len(self.reports):
            raise Fail(f'{what}: reports: original {self.reports}, port {port}')
        for (kind, code, m1, m2), report in zip(self.reports, port):
            line = f'{code:08X} - {m1}' + (m2 or '') if m1 is not None or m2 is not None else f'Fatal Error: {code:08X} '
            if line not in report:
                raise Fail(f'{what}: report: original {kind} {line!r}, port {report!r}')
        self.check(f'{what}: UpdateDisplay', self.displays, self.expected_displays(section))
        self.check(f'{what}: the port\'s UpdateDisplay calls', len(self.displays) + self.port_extra(section), p.probe_si_displays())
        self.check(f'{what}: playStaticNoise', self.noises, 1)
        self.compare_table(what, self.table, self.port_bytes(self.table, lambda b: p.probe_si_globals(b, 0)))
        self.compare_table(f'{what}: the mover\'s', self.mover_table, self.port_bytes(self.mover_table,
                                                                                      p.probe_mgs_dump))
        # The Scenario.
        s = self.scenario
        orig = [o.r32(s + off) for off in (0x238, 0x278, 0x27c, 0x280, 0x284)] + [o.read(s + 0x288, 1)[0],
                                                                                 o.read(s + 0x289, 1)[0]]
        q = o.r32(s + 0x23c)
        orig.append(int(q != 0))
        oid = b''
        if q:
            head, tail = o.r32(q), o.r32(q + 4)
            orig.append(int(head == tail))
            orig.append(int(head != 0))
            if head:
                oid = o.read(head, 8)
                orig += [int(o.r32(head + off) != 0) for off in (8, 0xc, 0x10)] + [o.r32(head + 0x14)]
        out, pid = (U32 * 14)(), ctypes.create_string_buffer(8)
        p.probe_si_fields(out, pid)
        self.check(f'{what}: the Scenario\'s +0x238, +0x278..+0x289, its queue', orig, list(out)[:len(orig)])
        self.check(f'{what}: the queue\'s list id', oid, pid.raw if oid else b'')
        # The shapes.
        ptrs = (P * 3)()
        p.probe_si_pointers(0, ptrs)
        for k, (addr, name) in enumerate(((CONNECT, 'data/sprites/connect.shp'),
                                          (WAYPOINTS, 'data/sprites/waypoints.shp'))):
            a, c = o.r32(addr), ptrs[k]
            self.check(f'{what}: {name} read', int(a != 0), int(bool(c)))
            if a and name in self.last_files:
                n = len(self.last_files[name])
                self.check(f'{what}: {name}\'s bytes', o.read(a, n), ctypes.string_at(c, n))
        # The parts list and systemHeap, less the open GameSys.fit (the original's FitIniFile; the port's object
        # lives beside its block).
        a, c = self.globals()
        self.check(f'{what}: count, list, arm, leg, Clan AMS, IS AMS', a, c)
        count, at = a[0], a[1]
        masks = [(self.game_sys, 0x60)] if self.game_sys else []
        if section >= 2:  # the objects C made in systemHeap: the port's live beside their blocks
            r32 = o.r32
            made = [(r32(s), 0x60), (r32(GAME_PALETTE), 0xb8), (r32(ELEMENT_LIST), 0x24)]
            for c in (r32(COMMANDERS + 4 * i) for i in range(6)):
                made += [(c, 0x9c)] + ([(r32(c + 0xc + 4 * g), 0x44) for g in range(32)] if c else [])
            masks += [m for m in made if m[0]] + self.extra_masks()
        # Each team's sensor table (the teams outlive a run): never written, its bytes whatever the heap held there.
        masks += [(o.r32(o.r32(t) + 0x804), 0x200) for t in (CLAN, ALLIED, INNER_SPHERE) if o.r32(t)]
        if at and count > 0:
            port = ctypes.string_at(p.probe_mc_list(), count * SIZE)
            orig = o.read(at, count * SIZE)
            for i in range(count):
                self.compare_part(f'{what}: part {i}', orig[i * SIZE:(i + 1) * SIZE], port[i * SIZE:(i + 1) * SIZE])
            masks.append((at, count * SIZE))
        self.compare_user_heap(f'{what}: systemHeap', self.sys_orig, self.sys_port)
        self.heap_memory(f'{what}: systemHeap', self.sys_orig, self.sys_port, masks + self.free_blocks(self.sys_orig))
        self.compare_abl(what)

    def expected_displays(self, section):
        return DISPLAYS[:(1, 2, 6)[section]]

    def port_extra(self, section):
        """The port's calls past the original's list (its sections end a call after the original's stops)."""
        return {0: 0, 1: 1, 2: 1}.get(section, 0)

    def extra_masks(self):
        return []

    # What C made: the Scenario's fields, the palette, the teams, the commanders and the element list.
    def compare_made(self, what):
        o, p = self.o, self.probe
        r32, s = o.r32, self.scenario
        out, name = (U32 * 180)(), ctypes.create_string_buffer(0x50)
        p.probe_si_made(out, name)
        port = list(out)
        self.check(f'{what}: the palette\'s name', o.read(s + 0x1c0, 0x50), name.raw)
        orig = [int(r32(s) != 0), r32(s + 0x210), r32(s + 0x244)] + [r32(s + k) for k in (0x24c, 0x250, 0x254, 0x258)]
        orig += [o.read(s + 0x25c, 1)[0], r32(s + 0x28c)]
        self.check(f'{what}: the Scenario\'s file, +0x210, +0x244, +0x24c..+0x25c, +0x28c', orig, port[:9])
        gp = r32(GAME_PALETTE)
        self.check(f'{what}: gamePalette', gp, port[9])
        if gp:
            words = [r32(gp + 4 * k) for k in range(46)]
            words[9] &= 0xffffff  # +0x27, and +0x18 (maxFadeDelta) below: never set, the heap's leftovers
            words[6] = port[10 + 6]
            words[34], port[10 + 34] = int(words[34] != 0), int(port[10 + 34] != 0)
            for k in range(46):
                if words[k] != port[10 + k]:
                    raise Fail(f'{what}: gamePalette\'s word {k} (+{4 * k:#x}): original {words[k]:#x}, port '
                               f'{port[10 + k]:#x}')
            self.check(f'{what}: activatePalette (colors, first, count)', self.shown, [(r32(gp + 4), 10, 0xf6)])
        teams = [r32(a) for a in (CLAN, ALLIED, INNER_SPHERE)]

        def index(t):
            return 3 if t == 0 else teams.index(t) if t in teams else 4
        orig = []
        for t in teams:
            orig += [int(t != 0)] + ([r32(t + k) for k in TEAM_WORDS] if t else [0] * len(TEAM_WORDS))
        self.check(f'{what}: the clan, allied and Inner Sphere teams', orig, port[60:105])
        orig = [index(r32(HOME_TEAM))] + [index(r32(TEAM_TABLE + 4 * k)) for k in range(3)]
        self.check(f'{what}: homeTeam, TeamTable', orig, port[105:109])
        orig, table = [], [r32(COMMANDERS + 4 * i) for i in range(6)]
        for c in table:
            orig += [c] + ([r32(c + 4), index(r32(c + 8))] + [r32(c + k) for k in (0x8c, 0x90, 0x94, 0x98)] +
                           [sum(r32(c + 0xc + 4 * g) != 0 for g in range(32))] if c else [0] * 7)
        self.check(f'{what}: the commanders', orig, port[109:157])
        hc = r32(HOME_COMMANDER)
        self.check(f'{what}: HomeCommander', 6 if hc == 0 else table.index(hc) if hc in table else 7, port[157])
        e = r32(ELEMENT_LIST)
        orig = [e]
        if e and r32(e + 4):
            groups, current, last, max_groups = r32(e + 0x18), r32(e + 0x1c), r32(e + 0x20), r32(e + 0x10)
            orig += [int(r32(e) != 0), 1] + [r32(e + k) for k in (8, 0xc, 0x10, 0x14)]
            orig += [int(groups != 0), (current - groups) // 0x2c if groups else 0xffffffff]
            if groups and last and max_groups:
                orig.append((last - groups - max_groups * 0x2c) // 4)
            else:  # no groups: the port's list holds one (docs/fixes.md, ElementBuffer::init)
                orig.append(port[167])
        elif e:  # its heap not made: the rest of its block never written (the heap's leftovers)
            orig += [int(r32(e) != 0), 0, r32(e + 8), 0, r32(e + 0x10)]
            port[158:168] = port[158:161] + [port[161], 0, port[163]] + [0] * 4
            orig += [0] * 4
        else:
            orig += [0] * 9
        self.check(f'{what}: ElementList', orig, port[158:168])

    # As Scenario::destroy frees them: the palette (the saved one put back), the commanders, the element list and
    # its pool; the mission's file closed and its name freed.
    def free_made(self):
        o, r32, s = self.o, self.o.r32, self.scenario
        f = r32(s)
        if f:
            self.call(r32(r32(f) + 0xc), ecx=f)
            self.call(FIT_DTOR, ecx=f)
            self.call(FILE_DELETE, args=(f,))
            o.u32(s, 0)
        gp, saved = r32(GAME_PALETTE), r32(s + 0x210)
        if gp and gp != saved:
            self.call(PALETTE_DESTROY, ecx=gp)
            self.call(PALETTE_DELETE, args=(gp,))
        o.u32(GAME_PALETTE, saved)
        o.u32(s + 0x210, 0)
        for i in range(r32(NUM_COMMANDERS)):
            c = r32(COMMANDERS + 4 * i)
            if c:
                self.call(COMMANDER_DESTROY, ecx=c)
                self.call(COMMANDER_DELETE, args=(c,))
            o.u32(COMMANDERS + 4 * i, 0)
        e = r32(ELEMENT_LIST)
        if e:
            self.call(BUFFER_FREE, ecx=e)
            self.call(BUFFER_DELETE, args=(e,))
            o.u32(ELEMENT_LIST, 0)
        self.call(POOL_FREE)
        self.call(PATH_DTOR, ecx=self.frame - MISSION_NAME_LOCAL)

    def file_runs(self):
        files = dict(self.originals)
        game_sys = files['data/missions/gamesys.fit']
        lines = game_sys.split(b'\n')
        runs = [(f'the disc\'s files, GameDifficulty {d}', files, d) for d in (1, 0, 2)]
        for name in ('data/sprites/connect.shp', 'data/sprites/waypoints.shp'):
            runs.append((f'{name} missing', {k: v for k, v in files.items() if k != name}, 1))

        def without(keys):
            out = [ln for ln in lines if not ((m := KEY.match(ln)) and m.group(3).decode('latin-1') in keys)]
            return {**files, 'data/missions/gamesys.fit': b'\n'.join(out)}
        for key in FALLBACKS:
            runs.append((f'gamesys.fit without {key}', without({key}), 1))
        runs.append(('gamesys.fit without every key that has a fallback', without(set(FALLBACKS)), 0))
        # The keys with a fallback the disc's file leaves out, written in.
        text = game_sys
        for block, added in ADDED.items():
            if f'[{block}]\r\n'.encode() not in text:
                raise Fail(f'gamesys.fit has no [{block}] line')
            text = text.replace(f'[{block}]\r\n'.encode(), f'[{block}]\r\n'.encode() + added, 1)
        runs.append(('gamesys.fit with every key that has a fallback', {**files, 'data/missions/gamesys.fit': text}, 2))
        for block in BLOCKS:
            text = game_sys.replace(f'[{block}]'.encode(), f'[{block}X]'.encode(), 1)
            if text == game_sys:
                raise Fail(f'gamesys.fit has no [{block}]')
            runs.append((f'gamesys.fit with [{block}] renamed', {**files, 'data/missions/gamesys.fit': text}, 2))
        block = None
        for i, ln in enumerate(lines):
            head = ln.strip()
            if head.startswith(b'['):
                block = head.strip(b'[]').decode('latin-1')
            elif block in BLOCKS and KEY.match(ln):
                text = b'\n'.join(lines[:i] + lines[i + 1:])
                runs.append((f'gamesys.fit without line {i + 1} ([{block}] {KEY.match(ln).group(3).decode()})',
                             {**files, 'data/missions/gamesys.fit': text}, i % 3))
        runs.append(('gamesys.fit missing, the parts list made again', {k: v for k, v in files.items()
                                                                     if not k.endswith('gamesys.fit')}, 1, True))
        runs.append(('the disc\'s files, the parts list made again', files, 1, True))
        return runs

    def mission_runs(self):
        """C's runs: (what, files, difficulty, reload, (mission, net))."""
        files = dict(self.originals)

        def on(name, text=None, folder='missions'):
            return {**files, f'data/{folder}/{name}.fit': self.mission_file(name) if text is None else text}
        runs = [(f'{m}{note}', on(m), 1, False, (m, None)) for m, note in (
            ('mis0101', ''), ('mcx0101', ' (Garrote)'), ('paredux', ' (Port Arthur)'), ('mcx0102', ' (allies)'),
            ('mis0302', ' (allies)'))]
        runs.append(('mis0101 in the save folder only', on('mis0101', folder='temp'), 1, False, ('mis0101', None)))
        # Garrote with every overlay cost set (the disc's are 0 at the cleared range's ends).
        game_sys = files['data/missions/gamesys.fit']
        start = game_sys.index(b'l[3375] OverlayCellCosts')
        end = next(m.start() for m in re.finditer(rb'^\s*(\[|[a-z]+(\[[^\]]*\])?\s+\w+\s*=)', game_sys[start + 1:], re.M)) + start + 1
        costs = [str(1 + k % 7) for k in range(3375)]
        text = b'l[3375] OverlayCellCosts = ' + b',\r\n'.join(', '.join(costs[k:k + 9]).encode()
                                                              for k in range(0, 3375, 9)) + b'\r\n'
        runs.append(('mcx0101 (Garrote), every overlay cost set',
                     {**on('mcx0101'), 'data/missions/gamesys.fit': game_sys[:start] + text + game_sys[end:]}, 1, False,
                     ('mcx0101', None)))
        for team, player in ((0, 0), (1, 5), (0, 3), (2, 2)):
            runs.append((f'caldera, a network game: team {team}, player {player}', on('caldera'), 1, False,
                         ('caldera', (team, player))))
        for m in ('mis0101', 'mcx0101'):
            text = self.mission_file(m)
            lines, block = text.split(b'\n'), None
            for b in C_BLOCKS:
                head = re.search(rf'^\[{b}\]'.encode(), text, re.M)
                if head:
                    changed = text[:head.start()] + f'[{b}X]'.encode() + text[head.end():]
                    runs.append((f'{m} with [{b}] renamed', on(m, changed), 1, False, (m, None)))
            for i, ln in enumerate(lines):
                head = ln.strip()
                if head.startswith(b'['):
                    block = head.split(b']')[0].strip(b'[').decode('latin-1')
                elif block in C_BLOCKS and KEY.match(ln):
                    changed = b'\n'.join(lines[:i] + lines[i + 1:])
                    runs.append((f'{m} without line {i + 1} ([{block}] {KEY.match(ln).group(3).decode()})',
                                 on(m, changed), 1, False, (m, None)))
        # SingleStep and a whole VisualRangeTable written in (no mission on the disc has either).
        text = self.mission_file('mis0101')
        head = re.search(rb'^\[GameScale\][^\n]*\n', text, re.M)
        values = [str(7 * k % 997) for k in range(256)]
        table = b'l[256] VisualRangeTable = ' + b',\r\n'.join(', '.join(values[k:k + 9]).encode()
                                                              for k in range(0, 256, 9)) + b'\r\n'
        added = text[:head.end()] + b'ul SingleStep = 1\r\n' + table + text[head.end():]
        runs.append(('mis0101 with SingleStep and a VisualRangeTable', on('mis0101', added), 1, False,
                     ('mis0101', None)))
        return runs


def main():
    t = Init()
    runs = t.file_runs() + t.mission_runs()
    try:
        # Before any run every global holds the exe's value (GameDifficulty, set by each run, aside: docs/scenario.md).
        start = [(a, n) for a, n in t.table if a != GAME_DIFFICULTY]
        port = [y for (a, _), y in zip(t.table, t.port_bytes(t.table, lambda b: t.probe.probe_si_globals(b, 0)))
                if a != GAME_DIFFICULTY]
        t.compare_table('before the first run', start, port)
        for what, files, difficulty, *rest in runs:
            t.last_files = files
            t.run(what, files, difficulty, *rest)
    except (Fail, test_abl.Fail) as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'Scenario::init sections A to C: {t.runs} runs from 0x0072ff50 to 0x00730bae or 0x00731b50 (the '
           f'disc\'s files at each difficulty, the keys with a fallback taken out and written in, each block renamed, '
           f'each key line of B and C taken out, the shapes missing, missions with a planet, allies, a network '
           f'game): reports, globals, the Scenario, the shapes, the parts list, the palette, the teams, the '
           f'commanders, the element list, systemHeap and ABL alike ({t.calls} calls)')


if __name__ == '__main__':
    main()
