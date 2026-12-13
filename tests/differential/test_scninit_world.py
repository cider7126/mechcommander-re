"""Scenario::init's section D (docs/scenario.md, "Loading a mission", MC1-196) against the original x86: the original's
init run on a mission through sections A to C (test_scninit.py's harness and comparisons) and on to 0x007335eb; the
port's Scenario::initWorldSystems and initTerrain. Each run in a process of its own (nothing is torn down).

    .venv/bin/python tests/differential/test_scninit_world.py          # a few missions and the blocks' runs
    .venv/bin/python tests/differential/test_scninit_world.py --all    # every mission on the disc

The harness is test_scninit.py's with objtypes.py's (the sprite and object files, SHAPES.FST). Stand-ins on both
sides, beyond test_scninit.py's: the interface's windows behind the cameras (test_camera_list.py's, counted),
Terrain::init's object blocks and tactical map (terrain.py's) and ObjectBlockManager::updateAllObjects (counted);
the machine's memory as Windows reports it past 2 GB (memoryStatus).

Compared after D: the reports, UpdateDisplay's calls, A to C's globals and the globals D writes (the pointers as
where they point: an object's block, an address in a heap), the Scenario's fields D reads into, every heap D makes
(systemHeap, objectCache, the object types', the sprite manager's two, the appearances', the cameras', the craters'
two, the smoke's two, the collisions', the terrain's) field by field and byte for byte (less the blocks of objects
the port keeps beside them, and free blocks), the camera list and its cameras (test_camera_list.py's comparison),
and the terrain and the scenario map (terrain.py's).
"""
import ctypes
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP

sys.path.insert(0, str(Path(__file__).parent))
import test_camera_list as tcl  # noqa: E402
import test_scninit as si  # noqa: E402
from original import RETURN, child, load_probe  # noqa: E402
from objtypes import ObjectTypes  # noqa: E402
from fastfiles import archives  # noqa: E402
from winfiles import fst_entries  # noqa: E402
from terrain import Fail  # noqa: E402

STOP_D = 0x007335eb  # past UpdateDisplay(0,1,30,1,70) and the two names' destructors (0x007335d5)
OB_UPDATE_ALL, MEMORY_STATUS, USE_90, FORCE_32MB, FORCE_16MB = 0x0068dc90, 0x007ab1e4, 0x007d8708, 0x0080a870, 0x0080a874
CRATER_MANAGER, CAMERA_LIST, SPRITE_MANAGER, SMOKE_MANAGER, LAND, GAME_MAP = (0x007f09b4, 0x007f0948, 0x007d871c,
                                                                              0x007e3fcc, 0x00809f64, 0x00807fd8)
# probe_sd_pointers' order.
POINTERS = (0x007f09b4, 0x007f0948, 0x007d871c, 0x007f0500, 0x007dd0b4, 0x007dd0b0, 0x007e3fcc, 0x007dd05c,
            0x00809f64, 0x00807fd8, 0x00807fe0, 0x00807fe4, 0x007e36f0, 0x00807fdc, 0x007e373c, 0x007e3730,
            0x007e3718, 0x007e371c, 0x007e3720, 0x007e3724, 0x007e3728, 0x007e3740, 0x007dd0bc, 0x007dd084,
            0x007f091c, 0x00809f54)
POINTER_NAMES = ('craterManager', 'cameraList', 'spriteManager', 'appearanceTypeList', 'sensorSystemManager',
                 'potentialContactManager', 'smokeManager', 'collisionSystem', 'land', 'GameMap', 'GameObjectMap',
                 'PathManager', 'PathFindMap', 'GlobalMoveMap', 'objectTypeManager', 'ObjectTypeManager::objectFile',
                 'objectList', 'clanMechList', 'innerSphereMechList', 'iconList', 'weaponList', 'objectWatchers',
                 'SensorSystem::sortList', 'globalCollisionAlert', 'scaleTable', 'Terrain::terrainName') + \
    tuple(f'sensorShapes[{k}]' for k in range(6))
HEAP_NAMES = ('systemHeap', 'objectCache', 'objectTypeCache', 'the sprite shapes\' heap', 'the sprite data heap',
              'appearanceHeap', 'the cameras\' heap', 'the craters\' heap', 'the crater shapes\' heap',
              'the smoke objects\' heap', 'the smoke puffs\' heap', 'collisionHeap', 'terrainHeap')
USER_HEAPS = {k for k in range(13) if k != 7}  # the craters' is a HeapManager
# C's last (0x00731b50) and D's.
DISPLAYS = si.DISPLAYS + [(0, 1, 30, 1, 15), (0, 1, 30, 1, 20), (0, 1, 20, 1, 25), (0, 1, 30, 1, 35),
                          (0, 1, 30, 1, 37), (0, 1, 30, 1, 50), (0, 1, 30, 1, 60), (0, 1, 30, 1, 65),
                          (0, 1, 30, 1, 70)]
U32, P = si.U32, si.P
SIGNATURES = {
    'probe_sd_setup': ([], None), 'probe_sd_result': ([], si.I32), 'probe_sd_updates': ([], si.I32),
    'probe_sd_objects': ([ctypes.POINTER(U32), si.I32], si.I32), 'probe_sd_heaps': ([ctypes.POINTER(P)], None),
    'probe_sd_count': ([], si.I32), 'probe_sd_table': ([ctypes.POINTER(U32), ctypes.POINTER(U32)], None),
    'probe_sd_globals': ([ctypes.c_char_p], None), 'probe_sd_pointers': ([ctypes.POINTER(U32)], None),
    'probe_sd_fields': ([ctypes.POINTER(U32), ctypes.c_char_p], None), 'probe_sd_land': ([ctypes.POINTER(P)], None),
    'probe_sd_memory': ([si.I32, U32, si.I32, si.I32], None), 'probe_sd_return': ([], None), 'probe_cl_hooks': ([], None),
    'probe_cl_fields': ([ctypes.POINTER(U32)], None), 'probe_cl_camera': ([si.I32, ctypes.POINTER(U32)], si.I32),
    'probe_cl_set_z': ([si.I32, ctypes.c_float], None), 'probe_cl_heap': ([], P),
}


class Done(Exception):
    pass


class World(si.Init, ObjectTypes):
    # test_camera_list.py's comparison of the list and its cameras.
    compare_cameras = tcl.CameraLists.compare
    camera_blocks = tcl.CameraLists.camera_blocks
    free_headers = tcl.CameraLists.free_headers
    orig_cameras = tcl.CameraLists.orig_cameras

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        # The interface's windows behind the cameras (test_camera_list.py's stand-ins), counted.
        self.windows = {'made': 0, 'gone': 0, 'main made': 0, 'main gone': 0}

        def count(what, result=0):
            def f(o):
                self.windows[what] += 1
                return result
            return f
        o.write(tcl.CAMERA_PATH, b'data\\cameras\\\0')
        o.stub_function(tcl.AOBJECT_CTOR, lambda o: o.ecx, 0)
        o.stub_function(tcl.TITLE_CTOR, lambda o: o.ecx, 0)
        empty_vt = o.alloc(0x200)

        def empty_ctor(o):
            o.u32(o.ecx, empty_vt)
            return o.ecx
        o.stub_function(tcl.EMPTY_CTOR, empty_ctor, 0)
        o.stub_import(empty_vt + 4, lambda o: 0, 0x14)
        o.stub_import(empty_vt + 0x148, lambda o: 0, 4)
        o.stub_function(tcl.MAIN_INIT, count('main made'), 0)
        o.stub_function(tcl.SET_WINDOW_CAMERA, lambda o: 0, 4)
        o.stub_import(tcl.VIEW_VTABLE + 4, count('made'), 0x14)
        o.stub_import(tcl.VIEW_VTABLE + 0x1c, lambda o: 0, 0xc)
        o.stub_import(tcl.VIEW_VTABLE + 0x40, lambda o: 0, 0)
        o.stub_import(tcl.VIEW_VTABLE + 8, count('gone'), 0)
        o.stub_import(tcl.VIEW_VTABLE + 0, lambda o: 0, 4)
        o.stub_import(tcl.MAIN_VTABLE + 0x148, lambda o: 0, 4)
        o.stub_import(tcl.MAIN_VTABLE + 8, count('main gone'), 0)
        o.stub_import(tcl.MAIN_VTABLE + 0, lambda o: 0, 4)
        o.stub_function(tcl.FIND_ID, lambda o: 0, 4)
        o.stub_function(tcl.FIND_PART, lambda o: 0, 4)
        p.probe_cl_hooks()
        # ObjectBlockManager::updateAllObjects (its blocks never made: terrain.py's stand-in for their init).
        self.updates = 0

        def update_all(o):
            self.updates += 1
            return 0
        o.stub_function(OB_UPDATE_ALL, update_all, 0)
        # GlobalMemoryStatus's MEMORYSTATUS: dwTotalPhys (+0x8) as the port's memoryTotalPhys.
        status = o.alloc(0x20)
        o.write(status, bytes(0x20))
        o.u32(status, 0x20)
        o.u32(status + 8, 0x7fffffff)
        o.u32(MEMORY_STATUS, status)
        p.probe_sd_setup()
        self.d_table = self.read_table(p.probe_sd_count, p.probe_sd_table)
        self.what = None

    # After C's comparisons, D (the run ends there: nothing of A to D is let go).
    def free_made(self):
        o, p = self.o, self.probe
        # D's heaps at the original's addresses (C's element pool and list are larger on the port: docs/fixes.md).
        next_reserve = self.next_reserve
        # The locals D reads unset when a key is missing, at 0 as the port's (docs/fixes.md): the sensor shape's name,
        # the crater file's, the four part sizes and TotalMechs.
        for offset, size in ((0xd4, 0x50), (0x9d8, 0x10), (0x9c4, 4), (0x188, 4), (0x84, 4), (0x80, 4), (4, 4)):
            o.write(self.frame - offset, bytes(size))
        # A smoke manager that could not start ends init (0x00732a19, 0x00732a70): its result returned.
        o.uc.hook_add(UC_HOOK_CODE, lambda uc, *_: uc.emu_stop(), begin=RETURN, end=RETURN)
        o.uc.emu_start(si.STOP_C, STOP_D, count=2_000_000_000)
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip not in (STOP_D, RETURN):
            raise Fail(f'{self.what}: the original stopped at {eip:#x}')
        p.probe_heap_next_address(next_reserve)
        p.probe_si_run(0, 3)
        result = p.probe_sd_result()
        self.check(f'{self.what}: section D: init returned', eip == RETURN, result != 0)
        if eip == RETURN:
            self.check(f'{self.what}: section D: init\'s result', hex(o.uc.reg_read(UC_X86_REG_EAX)),
                       hex(result & 0xffffffff))
            p.probe_sd_return()  # init's locals let go, as its return
        self.compare_world(f'{self.what}: section D')
        raise Done()

    def extra_masks(self, heap=None):
        """The blocks of the objects the port keeps beside them (heapObjectNew's), live or let go, in a heap
        (systemHeap's): the original's objects wrote there, a later block's slack and unwritten bytes show them."""
        heap = heap or self.sys_orig
        start, size = self.o.r32(heap + 4), self.o.r32(heap + 0xc)
        n = self.probe.probe_sd_objects(None, 0)
        out = (U32 * (2 * n))()
        self.probe.probe_sd_objects(out, n)
        return [(out[2 * k], out[2 * k + 1]) for k in range(n) if start <= out[2 * k] < start + size]

    def heaps(self):
        r32 = self.o.r32
        sm, cl, cm, smk = (r32(a) for a in (SPRITE_MANAGER, CAMERA_LIST, CRATER_MANAGER, SMOKE_MANAGER))
        orig = [self.sys_orig, r32(0x007e3738), r32(0x007e3734), r32(sm) if sm else 0, r32(sm + 4) if sm else 0,
                r32(0x007f04fc), r32(cl + 0x1c) if cl else 0, r32(cm) if cm else 0, r32(cm + 4) if cm else 0,
                r32(smk + 0x18) if smk else 0, r32(smk + 0x1c) if smk else 0, r32(0x007dd060), r32(0x00809f48)]
        out = (P * 13)()
        self.probe.probe_sd_heaps(out)
        port = [v or 0 for v in out]
        if self.probe.probe_sd_result() != 0:  # a smoke manager that could not start: its unset fields are leftovers
            orig[9:11] = [a if c else 0 for a, c in zip(orig[9:11], port[9:11])]
        return list(zip(orig, port))

    def mapped(self, value, regions):
        if value == 0:
            return 0
        return value if any(a <= value < a + n for a, n in regions) else 1

    def compare_world(self, what):
        o, p = self.o, self.probe
        r32 = o.r32
        result = p.probe_sd_result()
        self.compare(what, 3 if result == 0 else 4)
        self.check(f'{what}: ObjectBlockManager::updateAllObjects', self.updates, p.probe_sd_updates())
        port = self.port_bytes(self.d_table, p.probe_sd_globals)
        self.compare_table(what, self.d_table, port)
        heaps = self.heaps()
        regions = [(r32(a + 4), r32(a + 0xc)) for a, _ in heaps if a]
        out = (U32 * len(POINTER_NAMES))()
        p.probe_sd_pointers(out)
        s = self.scenario
        orig = [self.mapped(r32(a), regions) for a in POINTERS] + \
            [self.mapped(r32(s + 0x260 + 4 * k), regions) for k in range(6)]
        for k, name in enumerate(POINTER_NAMES):
            self.check(f'{what}: {name}', hex(orig[k]), hex(out[k]))
        out, names = (U32 * 5)(), ctypes.create_string_buffer(0x140)
        p.probe_sd_fields(out, names)
        self.check(f'{what}: the Scenario\'s +0xc, +0x60, +0x64, +0x68, +0xbc',
                   [r32(s + k) for k in (0xc, 0x60, 0x64, 0x68, 0xbc)], list(out))
        self.check(f'{what}: the Scenario\'s names (+0x10, +0x6c, +0xc0, +0x110)',
                   b''.join(o.read(s + k, 0x50) for k in (0x10, 0x6c, 0xc0, 0x110)), names.raw[:0x140])
        for k, (a, c) in enumerate(heaps):
            self.check(f'{what}: {HEAP_NAMES[k]} made', bool(a), bool(c))
            if not a or k == 0:  # systemHeap: compare()'s
                continue
            if k in USER_HEAPS:
                self.compare_user_heap(f'{what}: {HEAP_NAMES[k]}', a, c)
            self.heap_memory(f'{what}: {HEAP_NAMES[k]}', a, c,
                             self.extra_masks(a) + (self.free_blocks(a) if k in USER_HEAPS else []))
        # The cameras: test_camera_list.py's comparison of the list, its cameras and their heap.
        # A camera file that could not be read leaves the count the list's block's leftovers (test_camera_list.py's).
        failed = any(' could start CameraSystem ' in (r[2] or '') for r in self.reports)
        self.list, self.count_unread, self.blocks, self.height_aligned_cl = r32(CAMERA_LIST), failed, set(), 0
        if self.list:
            self.compare_cameras(what)
        # The terrain and the scenario map: terrain.py's.
        self.land, self.gamemap = r32(LAND), r32(GAME_MAP)
        self.port_land = self.port_land_pointer()
        if self.land and self.gamemap:
            if any(' could not start Terrain System ' in (r[2] or '') for r in self.reports):
                # A terrain that could not load: its fields and the statics; +0x1c, +0x24, +0x28 and +0x2c are the
                # objectCache block's leftovers (Terrain::init() sets the rest), the port's its own (docs/scenario.md).
                out = (U32 * 64)()
                p.probe_ter_fields(self.port_land, out)
                orig = self.words(self.land + 4, 4) + self.words(self.land + 0x18, 6) + self.words(0x00809f08, 16)
                for k in (5, 7, 8, 9):
                    orig[k] = out[k]
                self.check(f'{what}: the terrain\'s fields and statics', [hex(v) for v in orig],
                           [hex(v) for v in out[:len(orig)]])
            else:
                self.compare_load(what)

    def port_land_pointer(self):
        out = (P * 1)()
        self.probe.probe_sd_land(out)
        return out[0]

    def set_memory(self, use90, total, force32, force16):
        o = self.o
        o.u32(USE_90, use90)
        o.u32(o.r32(MEMORY_STATUS) + 8, total)
        o.u32(FORCE_32MB, force32)
        o.u32(FORCE_16MB, force16)
        self.probe.probe_sd_memory(use90, total, force32, force16)

    def expected_displays(self, section):
        return DISPLAYS[:{0: 1, 1: 2, 2: 6, 3: 15, 4: 9}[section]]

    def compare_system_heap(self, name):
        pass  # compare()'s, with every object's block left out


# D's blocks in a mission file and their keys (the subsystems' inits' too).
BLOCKS = {
    'SensorContactShape': ('shapeName',), 'CraterSystem': ('NumCraters', 'CraterShapeSize', 'CraterFile'),
    'CameraSystem': ('CameraHeapSize', 'CameraFileName'),
    'ObjectSystem': ('ObjectHeapSize', 'ObjectTypeHeapSize', 'NumObjects', 'ObjectFileName'),
    'SpriteSystem': ('SpriteHeapSize', 'SpriteFileName', 'SpriteManagerHeapSize', 'SpriteDataHeapSize',
                     'ShapeFileName'),
    'SpriteManager': ('LegHeapSize', 'TorsoHeapSize', 'RightArmHeapSize', 'LeftArmHeapSize', 'TotalMechs'),
    'TerrainSystem': ('TerrainFileName',), 'PotentialContactManager': ('MaxPotentialContacts',),
    'Smoke Manager': ('NumSmokeTypes', 'MaxSmokesPerType', 'SmokeSphereHeapSize'), 'Smoke0': ('SmokeType',),
    'CollisionSystem': ('XGridSize', 'YGridSize', 'GridRadius', 'MaxObjects', 'MaxCollisions', 'MaxPending',
                        'WarningDist', 'AlertTime', 'NumAlerts', 'CollisionHeapSize'),
}
# Where the original crashes (docs/scenario.md), the port's guards tested in tests/test_scninit_bounds.cpp: no object
# heap (UserHeap::malloc 0x0064803d, SensorSystemManager::init 0x00659812), no sprite shape file
# (PacketFile::readPacketOffset 0x0064d217).
CRASHES = {('ObjectSystem', None), ('ObjectSystem', 'ObjectHeapSize'), ('ObjectSystem', 'ObjectFileName'),
           ('SpriteSystem', None), ('SpriteSystem', 'SpriteHeapSize')}
# The sprite shapes' heap (0x0073270c): use90PixelSprite, the machine's memory, force32MB, force16MB.
MEMORY = ((1, 0x7fffffff, 0, 0), (1, 60_000_000, 0, 0), (1, 59_999_999, 0, 0), (1, 32_000_000, 0, 0),
          (1, 31_999_999, 0, 0), (1, 0x7fffffff, 1, 0), (1, 0x7fffffff, 0, 1))


def edit(text, block, key=None):
    """The mission file with a block renamed, or a key's line in it taken out."""
    lines, inside, out = text.split(b'\n'), False, []
    for line in lines:
        head = line.strip()
        if head.startswith(b'['):
            inside = head.startswith(b'[' + block.encode() + b']')
            if inside and key is None:
                line = line.replace(b'[' + block.encode() + b']', b'[' + block.encode() + b'Gone]')
        elif inside and key is not None and re.match(rb'\s*\w+\s+' + key.encode() + rb'\s*=', line):
            continue
        out.append(line)
    return b'\n'.join(out)


def missions():
    """Every mission file on the disc: MISSION.FST's .fit files with a SensorContactShape and a TerrainSystem block."""
    probe = load_probe()
    probe.probe_lzdecomp.argtypes, probe.probe_lzdecomp.restype = [ctypes.c_char_p, ctypes.c_char_p, U32], si.I32
    data = Path(archives()['MISSION.FST']).read_bytes()
    out = []
    for off, packed, size, name in fst_entries(archives()['MISSION.FST']):
        name = name.lower()
        if not (name.startswith('data\\missions\\') and name.endswith('.fit')):
            continue
        text = data[off:off + size]
        if packed != size:
            buf = ctypes.create_string_buffer(size + 16)
            n = probe.probe_lzdecomp(buf, data[off:off + packed], packed)
            text = buf.raw[:n]
        # mis0506: its terrain's m0506.gmm is the older format ("Bad version number in Global Map", a Fatal), and the
        # original goes on to write through address 0 in GlobalMap::init (docs/scenario.md).
        if b'[SensorContactShape]' in text and b'[TerrainSystem]' in text and name != 'data\\missions\\mis0506.fit':
            out.append(name[len('data\\missions\\'):-len('.fit')])
    return sorted(out)


def runs(every):
    """(what, mission, (block, key) or None, memory or None): the missions, then on mis0101 the sprite heap's
    memory cases, each of D's blocks renamed and each of its keys taken out."""
    names = missions() if every else ('mis0101', 'mcx0101', 'paredux', 'mis0302')
    out = [(m, m, None, None) for m in names]
    out += [(f'mis0101, use90PixelSprite {m[0]}, {m[1]:,} bytes, force32MB {m[2]}, force16MB {m[3]}', 'mis0101',
             None, m) for m in MEMORY]
    for block, keys in BLOCKS.items():
        out += [(f'mis0101, [{block}] {f"{key} taken out" if key else "renamed"}', 'mis0101', (block, key), None)
                for key in (None,) + keys if (block, key) not in CRASHES]
    return out


def run_one(k, every):
    w = World()
    what, mission, change, memory = runs(every)[k]
    files = dict(w.originals)
    text = w.mission_file(mission)
    files[f'data/missions/{mission}.fit'] = edit(text, *change) if change else text
    if memory:
        w.set_memory(*memory)
    w.last_files = files
    w.what = what
    try:
        w.run(what, files, 1, mission=(mission, None))
    except Done:
        return
    raise Fail(f'{what}: section D never ran')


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
    print(f'Scenario::init section D: {len(names)} runs from 0x0072ff50 to 0x007335eb: the port matched the original')


if __name__ == '__main__':
    main()
