"""A mission's start and end against the original x86 (MC1-212, docs/mission.md): Mission::StartScenario (Scenario::init
straight through), run's state 7 (the results screen's setup and activate), the results screen's timer 10 (its destroy)
and Mission::EndScenario with Scenario::destroy, on both sides, in a world that has the interface's screens (guiHeap,
art.pak, the fonts, the application, the screen) and test_scninit_finish.py's loading world.

    .venv/bin/python tests/differential/test_mission_flow.py           # every case, each in a process of its own
    .venv/bin/python tests/differential/test_mission_flow.py --run K   # case K

After each step Mission's words, the names, the globals, the application's callbacks and the logged hooks are compared
(test_mission.py's comparison), and the globals the end writes. Scenario::init's sections run on the original without
stops: what the stepped runs (test_scninit_*.py) do between the sections is done at the section's address by a code
hook (the locals init leaves unset, the tactical map's port, a new pilot's block).
"""
import ctypes
import os
import random
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from unicorn import UC_HOOK_CODE, UcError
from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_ESP

sys.path.insert(0, str(Path(__file__).parent))
import objtypes  # noqa: E402
import terrain  # noqa: E402
import test_camera_list as tcl  # noqa: E402
import test_mission as tm  # noqa: E402
import test_mission_run as mrun  # noqa: E402
import test_missionres as mr  # noqa: E402
import test_scninit as si  # noqa: E402
import test_scninit_finish as tf  # noqa: E402
import test_scninit_parts as tp  # noqa: E402
import test_scninit_script as se  # noqa: E402
import test_scninit_world as sw  # noqa: E402
import test_widgets as tw
import test_widget_boxes as wb  # noqa: E402
from test_widget_boxes import STUBS  # noqa: E402,F401
from fastfiles import archives, scratch  # noqa: E402
from heaps import CTOR as HEAP_CTOR, INIT as HEAP_INIT, s32  # noqa: E402
from original import ROOT, finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32 = ctypes.c_int32
START_SCENARIO, END_SCENARIO = 0x0072b720, 0x0072bc20
PREPARE_SCENARIO, LOAD_CAMPAIGN, SET_UP_BRIEFING, WRITE_BRIDGE = 0x006f6b60, 0x006f4de0, 0x006f3dc0, 0x007111e0
MAIN_HOLDER, LINE_FONT, GAME_PAUSED = 0x007f0924, 0x007aa824, 0x007ab160
SYSTEM_TO_FILE_TIME, FILE_TO_SYSTEM_TIME = 0x0077a100, 0x0077a0fc
MPLAYER_DESTROY, MPLAYER_DELETE = 0x00609400, 0x00604e80
INTERFACE_START, INTERFACE_END = 0x006d01c0, 0x006d0320
MRS_HANDLE_EVENT = 0x0072cc10
WAIT = struct.unpack('<i', struct.pack('<f', 37.5))[0]
PLANET_ID, SENTINEL_NEXT = 3, 0x55
# (what, Solo, result, ScenarioId, LastScenario, game segment, InDemo, network: None or held)
CASES = [('a solo mission won', 1, 4, 2, 9, 0, 0, None),
         ('a solo mission lost', 1, 2, 2, 9, 0, 0, None),
         ('a solo mission neither won nor lost (3)', 1, 3, 2, 9, 0, 0, None),
         ('a campaign mission won', 0, 5, 2, 9, 0, 0, None),
         ('a campaign mission lost', 0, 1, 2, 9, 0, 0, None),
         ('the campaign\'s last mission won', 0, 4, 9, 9, 0, 0, None),
         ('the demo\'s last mission won', 0, 4, 9, 9, 0, 1, None),
         ('a game segment', 0, 4, 2, 9, 1, 0, None),
         ('a network game', 0, 4, 2, 9, 0, 0, 0),
         ('a network game held', 0, 4, 2, 9, 0, 0, 1)]


class Flow(tf.Finish):
    # test_mission.py's stand-ins for what Mission calls, and its comparison.
    mission_stubs = tm.MissionTest.mission_stubs
    SCENARIO = tm.SCENARIO
    stub = wb.Boxes.stub
    ms_start = tm.MissionTest.ms_start
    put_global = tm.MissionTest.put_global
    next_logistics = tm.MissionTest.next_logistics
    ms_results = tm.MissionTest.ms_results
    ms_set = tm.MissionTest.ms_set
    orig_words = tm.MissionTest.orig_words
    orig_names = tm.MissionTest.orig_names
    orig_globals = tm.MissionTest.orig_globals
    orig_callbacks = tm.MissionTest.orig_callbacks
    ms_compare = tm.MissionTest.ms_compare
    fake_scenario = tm.MissionTest.fake_scenario

    def cstr_at(self, addr):
        return self.text(addr)

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in {**mr.SIGNATURES, **mrun.SIGNATURES, 'probe_res_palette_rgb': ([ctypes.c_char_p], None), 'probe_mrun_text_window': ([I32], None), **tm.SIGNATURES}.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.mission_stubs()
        # The cameras' windows stand in for aObject's own only inside Scenario::init (Scenario::init's world);
        # the interface's windows made around it are real.
        self.in_init = False
        for addr in (tcl.AOBJECT_CTOR, tcl.TITLE_CTOR, tcl.EMPTY_CTOR, tcl.MAIN_INIT, tcl.SET_WINDOW_CAMERA,
                     terrain.AOBJECT_NEW):
            o.stub_when[addr] = lambda o_: self.in_init
        o.uc.hook_add(UC_HOOK_CODE, self.init_entered, begin=si.INIT, end=si.INIT)
        self.gui_world()
        # What StartScenario and EndScenario call besides test_mission.py's: Logistics' unported functions and the
        # interface's, logged as the port's hooks (probe_mission.cpp's hooks).
        def log(*v):
            self.mlog.extend(s32(x) for x in v)

        def named(*addrs):
            self.mtext.extend(self.cstr_at(a) for a in addrs)
            return 0
        o.stub_function(PREPARE_SCENARIO, lambda o_: (log(5), named(o_.arg(0), o_.arg(1)))[1], 8)
        o.stub_function(LOAD_CAMPAIGN, lambda o_: (log(6, o_.arg(2), o_.arg(3)), named(o_.arg(0), o_.arg(1)))[1], 0x10)
        o.stub_function(SET_UP_BRIEFING, lambda o_: (log(7, o_.arg(0)), 0)[1], 4)
        o.stub_function(WRITE_BRIDGE, lambda o_: (log(9), named(o_.arg(0)), self.bridge)[2], 4)
        # The network's delete (EndScenario 0x72c099, 0x72c09f): MultiPlayer::destroy and its operator delete, the port's one hook.
        o.stub_function(MPLAYER_DESTROY, lambda o_: log(13) or 0, 0)
        o.stub_function(MPLAYER_DELETE, lambda o_: 0, 0)
        o.stub_function(INTERFACE_START, lambda o_: log(10) or 0, 0)
        o.stub_function(INTERFACE_END, lambda o_: log(11) or 0, 0)
        def system_to_file_time(o_):  # Win32's: a date it refuses gives 0
            t = tm.file_time(struct.unpack('<8H', o_.read(o_.arg(0), 16)))
            if t is None:
                return 0
            o_.write(o_.arg(1), struct.pack('<Q', t))
            return 1
        o.stub_import(SYSTEM_TO_FILE_TIME, system_to_file_time, 8)

        def file_to_system_time(o_):
            import datetime
            ticks = struct.unpack('<Q', o_.read(o_.arg(0), 8))[0]
            t = datetime.datetime(1601, 1, 1) + datetime.timedelta(microseconds=ticks // 10)
            o_.write(o_.arg(1), struct.pack('<8H', t.year, t.month, (t.weekday() + 1) % 7, t.day, t.hour, t.minute,
                                            t.second, t.microsecond // 1000))
            return 1
        o.stub_import(FILE_TO_SYSTEM_TIME, file_to_system_time, 8)
        self.in_activate = False
        self.hook_log = []
        self.players = {}
        self.section_hooks()

    # --- the original's interface, as test_widgets.py's setup makes it, on this world's heaps ---
    def gui_world(self):
        o, p = self.o, self.probe
        for name, (args, res) in tw.FF_SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for slot, fn, pops in ((tw.IS_BAD_READ_PTR, lambda o_: 0, 8), (tw.GET_MESSAGE_POS, lambda o_: 0, 0),
                               (tw.MAP_WINDOW_POINTS, lambda o_: 0, 16), (tw.SET_CAPTURE, lambda o_: 0, 4),
                               (tw.RELEASE_CAPTURE, lambda o_: 1, 0), (tw.CLIENT_TO_SCREEN, lambda o_: 1, 8),
                               (tw.SET_CURSOR_POS, lambda o_: 1, 8)):
            o.stub_import(slot, fn, pops)
        self.tick = 0
        o.stub_import(tw.GET_TICK_COUNT, lambda o_: self.tick, 0)
        o.u32(tw.MOUSE_THREAD, 0)
        self.stub_window = o.r32(tw.SCREEN_WINDOW)  # terrain.py's, behind the cameras and the tactical map
        self.gui_orig = o.alloc(0x40)
        self.call(HEAP_CTOR, ecx=self.gui_orig)
        a = s32(self.call(HEAP_INIT, ecx=self.gui_orig, args=(tw.GUI_HEAP_SIZE, self.cstr('GuiHeap'))))
        if a != 0:
            raise Fail(f'guiHeap init: {a}')
        o.u32(tw.GUI_HEAP, self.gui_orig)
        art = str(next(f for f in (ROOT / 'game' / 'install' / 'data' / 'art').iterdir() if f.name.upper() == 'ART.PAK'))
        pak = o.call(tw.FILE_NEW, stack_args=(0x6c,))
        o.call(tw.PAK_CTOR, ecx=pak)
        a = s32(o.call(tw.PAK_OPEN, ecx=pak, stack_args=(self.cstr(art), 1, 50)))
        if a != 0:
            raise Fail(f'open art.pak: {a}')
        o.u32(tw.ART_FILE, pak)
        fonts = tw.Widgets.fonts(self)
        at = []
        for data in fonts:
            f, d = o.alloc(0x104), o.alloc(len(data) + 0x10000)
            o.write(d, data)
            o.u32(f, d)
            o.write(f + 4, bytes(range(256)))
            at.append(f)
        o.u32(tw.BLACK_FONT, at[0])
        o.u32(tw.WHITE_FONT, at[1])
        self.app = app = o.alloc(0xb0c)
        o.u32(app, tw.APP_VTABLE)
        o.u32(app + 0x8fc, 640)
        o.u32(app + 0x900, 480)
        o.u32(tw.APPLICATION, app)
        m = o.call(tw.TM_NEW, stack_args=(0x4b8,))
        o.call(tw.TM_CTOR, ecx=m)
        o.u32(app + 0xae4, m)
        o.call(tw.TM_INIT, ecx=m)
        port = o.call(tw.PORT_NEW, stack_args=(0x14,))
        o.call(tw.PORT_CTOR, ecx=port)
        o.u32(tw.SCREEN_PORT, port)
        o.call(tw.PORT_INIT, ecx=port, stack_args=(640, 480))
        self.screen_buffer = o.alloc(640 * 480)
        o.u32(o.r32(port + 0xc), self.screen_buffer)
        screen = o.call(tw.OBJ_NEW, stack_args=(0x4ac,))
        o.call(tw.OBJ_CTOR, ecx=screen)
        o.call(o.r32(o.r32(screen) + tw.SLOT['init']), ecx=screen, stack_args=[0, 0, 640, 480, 0])
        o.u32(tw.SCREEN_WINDOW, screen)
        self.real_window = screen
        line_font = o.alloc(0x1000)
        o.write(line_font, bytes(0x1000))
        o.write(line_font + 0xc, bytes([8]))
        o.u32(LINE_FONT, line_font)
        # The tactical map's text window: a plain window the same on both sides (its scroll text is test_missionres.py's).
        _, vtable, size, ctor = tw.CLASSES[0]
        text = o.call(tw.OBJ_NEW, stack_args=(size,))
        if ctor:
            o.call(ctor, ecx=text)
        else:
            o.call(tw.OBJ_CTOR, ecx=text)
            o.u32(text, vtable)
        self.call_big(o.r32(vtable + tw.SLOT['init']), text, 10, 0x15b, 0xc4, 0x59, 0)
        self.text_window = text
        # The main window the interface makes (aMainWindow, 0x6ae19f).
        main = o.call(tw.OBJ_NEW, stack_args=(0x4c8,))
        o.call(tw.OBJ_CTOR, ecx=main)
        o.u32(main, 0x007803e4)
        o.u32(MAIN_HOLDER, main)
        if s32(self.call_big(tcl.MAIN_INIT, main)) != 0:
            raise Fail('the main window\'s init')
        # The results screen's calls into the game (test_missionres.py's stand-ins).
        o.stub_function(mr.PLAY_SAMPLE, lambda o_: 0, 20)
        o.stub_function(mr.PLAY_BETTY, lambda o_: 0, 4)
        live = lambda o_: self.in_activate  # noqa: E731
        o.stub_function(mr.HIDE_TAGS, lambda o_: self.hook_log.append(2) or 0, 0, live)
        o.stub_function(mr.GET_PLAYER, lambda o_: self.players.get(s32(o_.arg(0)), 0), 4, live)
        art_dir = self.folder / 'data' / 'art'
        art_dir.mkdir(parents=True, exist_ok=True)
        made = random.Random(188)
        for name, (pw, ph) in mr.PICTURES.items():
            head = bytearray(18)
            head[1], head[2], head[16] = 1, 1, 8
            struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, pw, ph)
            (art_dir / name).write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + pw * ph)))
        o.write(mr.ART_PATH, b'data\\art\\\0')
        # The game's palette as the logistics left it (test_missionres.py's).
        pal, table = o.alloc(0x100), bytes(random.Random(5).randrange(256) for _ in range(0x2000))
        tables = o.alloc(0x2000)
        o.write(pal, bytes(0x100))
        o.write(tables, table)
        colors = o.alloc(0x300)
        self.rgb = bytes(random.Random(6).randrange(64) for _ in range(0x300))
        o.write(colors, self.rgb)
        o.u32(pal + 4, colors)
        o.u32(pal + 0x7c, 6)
        o.u32(pal + 0x94, tables)
        o.u32(pal + 0x3c, 0x300)
        o.u32(si.GAME_PALETTE, pal)
        self.game_palette = (6, 0x300, table)

    # --- what the stepped runs do between Scenario::init's sections, at the sections' addresses ---
    def section_hooks(self):
        o = self.o
        state = {}

        def zero_locals(offsets):
            def hook(uc, address, size, ud):
                frame = uc.reg_read(UC_X86_REG_EBP)
                state['frame'] = frame
                for offset, n in offsets:
                    o.write(frame - offset, bytes(n))
            return hook
        o.uc.hook_add(UC_HOOK_CODE, zero_locals(((tf.MATES, 0x30),)), begin=si.STOP, end=si.STOP)
        o.uc.hook_add(UC_HOOK_CODE, zero_locals(((0xd4, 0x50), (0x9d8, 0x10), (0x9c4, 4), (0x188, 4), (0x84, 4),
                                                  (0x80, 4), (4, 4), (0xf64, 0x64), (0xff4, 0x80))),
                      begin=si.STOP_C, end=si.STOP_C)

        def tactical_port(uc, address, size, ud):
            fill = bytes((i * 7 + 3) & 0xff for i in range(se.MAP_W * se.MAP_H))
            t = o.r32(se.TACTICAL_MAP)
            if t:
                buf, window, pane, port = o.alloc(se.MAP_W * se.MAP_H), o.alloc(0x14), o.alloc(0x14), o.alloc(0x14)
                o.write(buf, fill)
                o.write(window, struct.pack('<IiiII', buf, se.MAP_W - 1, se.MAP_H - 1, 0, 0))
                o.write(pane, struct.pack('<Iiiii', window, 0, 0, se.MAP_W - 1, se.MAP_H - 1))
                o.write(port, bytes(0x10) + struct.pack('<I', pane))
                o.u32(t + se.MAP_PORT, port)
        o.uc.hook_add(UC_HOOK_CODE, tactical_port, begin=sw.STOP_D, end=sw.STOP_D)
        o.uc.hook_add(UC_HOOK_CODE, lambda uc, *_: o.write(uc.reg_read(UC_X86_REG_EAX), bytes(se.PILOT_SIZE))
                      if uc.reg_read(UC_X86_REG_EAX) else None, begin=se.WARRIOR_MADE, end=se.WARRIOR_MADE)

    def init_entered(self, uc, address, size, ud):
        self.in_init = True
        self.o.u32(tw.SCREEN_WINDOW, self.stub_window)
        back = self.o.r32(uc.reg_read(UC_X86_REG_ESP))
        if back not in self.init_returns:
            self.init_returns.add(back)
            uc.hook_add(UC_HOOK_CODE, self.init_left, begin=back, end=back)

    def init_left(self, uc, address, size, ud):
        o = self.o
        self.in_init = False
        o.u32(tw.SCREEN_WINDOW, self.real_window)
        t = o.r32(se.TACTICAL_MAP)
        if t and o.r32(t) != self.tactical_vtable:  # terrain.py's stand-in map, its vtable given the slots StartScenario calls
            old = o.r32(t)
            if self.tactical_vtable == 0:
                self.tactical_vtable = o.alloc(0x400)
                o.write(self.tactical_vtable, o.read(old, 0x48))
                for slot in (0xfc, 0x108):
                    o.stub_import(self.tactical_vtable + slot, lambda o_: 0, 4)
                # removeChild (+0x2c, 0x72ee4d): the text window out of the map, logged while the screen is made.
                o.u32(self.tactical_vtable + 0x2c, self.stub(lambda o_: self.hook_log.append(5) or 0
                                                             if self.in_activate else 0, 4))
            o.u32(t, self.tactical_vtable)
            big = o.alloc(0x800)  # the map's text window (+0x73c) the results screen's init takes
            o.write(big, o.read(t, 0x600))
            o.u32(big + 0x73c, self.text_window)
            o.u32(se.TACTICAL_MAP, big)

    tactical_vtable = 0

    def let_go(self, uc, address, size, data):
        # objtypes.py's copy of the port's block into the original's is for a block of the type heap; EndScenario also lets
        # go blocks that are not (the copy read past the port's heap and died with a bus error now and then).
        o = self.o
        block, out = o.arg(0), (ctypes.c_uint32 * 4)()
        heap = self.probe.probe_otm_type_heap()
        self.probe.probe_heapmanager_fields(heap, out)
        n = (o.r32(block - 8) & ~1) - 8 if block else 0
        if block and o.r32(objtypes.TYPE_CACHE) and (not out[0] <= block - 8 or n <= 0 or block - out[0] + n > out[2]):
            return
        super().let_go(uc, address, size, data)

    init_returns = set()

    def call_big(self, addr, ecx, *args):
        o = self.o
        try:
            return o.call(addr, ecx=ecx, stack_args=args, count=4_000_000_000)
        except UcError as e:
            from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_EBX
            esp = o.uc.reg_read(UC_X86_REG_ESP)
            words = struct.unpack('<256I', o.read(esp, 1024))
            code = [hex(w) for w in words if 0x600000 <= w < 0x780000][:12]
            raise Fail(f'the original stopped at {o.uc.reg_read(UC_X86_REG_EIP):#x} ({e}); ebx {o.uc.reg_read(UC_X86_REG_EBX):#x} esp {o.uc.reg_read(UC_X86_REG_ESP):#x}; stack code words {code}; reports {self.reports}, displays {self.displays[-3:]}, asserts {self.asserts[-3:]}')


    def prepare(self):
        o, p = self.o, self.probe
        files = dict(self.originals)
        text = self.mission_file('mis0101')
        files['data/missions/mis0101.fit'] = text
        files['data/missions/bridge.fit'] = text
        self.write_files(files)
        self.last_files = files
        self.set_difficulty(1)
        p.probe_si_setup(b'data\\sprites\\', b'data\\objects\\', b'data\\missions\\')
        p.probe_si_mission(b'mis0101', 0, 0, 0)
        p.probe_ar_fatals(ctypes.create_string_buffer(512))
        self.displays, self.noises, self.reports, self.shown = [], 0, [], []
        # The port's side of the world: the application, the GUI and the art.
        p.probe_si_env(1)
        p.probe_mrun_text_window(1)
        art = next(f for f in (ROOT / 'game' / 'install' / 'data' / 'art').iterdir() if f.name.upper() == 'ART.PAK')
        r = p.probe_mrun_gui(str(art).encode(), str(self.folder).encode())
        if r != 0:
            raise Fail(f'the port\'s screen and its windows: {r}')
        p.probe_ot_fastfile_slot()  # ART.FST, the results screen's pictures (the game opens every .fst)
        if p.probe_fastfile_init(str(archives()['ART.FST']).encode()) != 1:
            raise Fail('ART.FST')
        p.probe_res_artpath(b'data\\art\\')

    def case(self, what, solo, result, sid, last, segment, demo, net):
        o, p = self.o, self.probe
        self.mr_case = what
        self.ms_start()
        self.put_global(17, 0)
        self.next_logistics(0, 0, sid, b'')
        self.ms_results(0, 0, 0)
        for k, v in ((0, solo), (2, 0), (3, SENTINEL_NEXT), (4, segment), (5, demo), (7, last), (8, 0), (19, 1),
                     (22, PLANET_ID)):
            self.put_global(k, v)
        self.ms_set(0, 11), self.ms_set(2, sid), self.ms_set(4, WAIT), self.ms_set(1, 7)
        # The logistics init made (the original's block and the port's).
        log = o.alloc(0x2000)
        o.write(log, bytes(0x2000))
        o.u32(self.mblock + 0x40, log)
        o.u32(tm.LOG_PTR, log)
        o.call(tm.LOG_INIT, ecx=log)
        p.probe_ms_make_logistics()
        self.mlog, self.mtext = [], []
        p.probe_ms_clear_log()
        # StartScenario.
        p.probe_res_palette(self.game_palette[0], self.game_palette[1], self.game_palette[2], len(self.game_palette[2]))
        p.probe_res_palette_rgb(self.rgb)
        a = self.call_big(START_SCENARIO, self.mblock, self.cstr('mis0101'))
        if p.probe_mrun_start(b'mis0101') != 1:
            raise Fail(f'{what}: StartScenario: no scenario on the port')
        self.check_reports(f'{what}: StartScenario')
        self.ms_compare(f'{what}: StartScenario', 0, 0)
        self.compare_state(f'{what}: StartScenario')
        scenario = o.r32(tm.SCENARIO)
        noise = s32(o.r32(scenario + 0x29c))
        port_noise = p.probe_mrun_scenario(ctypes.create_string_buffer(0x50))
        if noise != port_noise:
            raise Fail(f'{what}: the scenario\'s noise: original {noise}, port {port_noise}')

        # run's state 7: no result yet, then the result, then the noise off.
        self.ms_call(5, what=f'{what}: run with no result')
        self.put_global(8, result)
        self.in_activate = True
        self.ms_call(5, what=f'{what}: run with result {result} (the noise {noise})')
        self.in_activate = False
        self.compare_state(f'{what}: run 7')
        o.u32(scenario + 0x29c, 0)
        p.probe_mrun_noise(0)
        self.in_activate = True
        self.ms_call(5, what=f'{what}: run with result {result}, the noise off')
        self.in_activate = False
        self.compare_state(f'{what}: run 7, noise off')

        # The results screen's timer 10: its destroy and EndScenario.
        if net is not None:
            self.put_global(1, 1)
            self.put_global(21, net)
        self.put_global(0, solo)
        o.u32(GAME_PAUSED, 1)
        p.probe_mrun_paused(1)
        screen = o.r32(self.mblock + 8)
        if screen == 0:
            raise Fail(f'{what}: no results screen on the original')
        event = o.alloc(0x28)
        o.write(event, bytes(0x28))
        o.u32(event, mr.EV_TIMER)
        o.u32(event + 0x1c, 10)
        self.call_big(o.r32(o.r32(screen) + tw.SLOT['handleEvent']), screen, event)
        if p.probe_mrun_timer10() != 1:
            raise Fail(f'{what}: no results screen on the port')
        self.check_reports(f'{what}: the end')
        self.ms_compare(f'{what}: the end', 0, 0)
        self.compare_state(f'{what}: the end')

    def orig_state(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        app = o.r32(tw.APPLICATION)
        net = o.r32(0x007a9e2c)
        return [int(r(0x808784) != 0), int(r(0x808788) != 0), int(r(tm.SCENARIO) != 0), r(GAME_PAUSED), r(0x808790),
                r(0x80865c), r(0x808794), r(0x808640), int(r(0x80863c) == r(0x808638)), r(0x809408), r(0x80878c),
                int(o.r32(self.netblock + 0x408) == 0x6fe650), int(net != 0), r(app + 0x4c8), r(app + 0xae0),
                int(o.r32(MAIN_HOLDER) != 0)]

    def compare_state(self, what):
        out = (I32 * 32)()
        n = self.probe.probe_mrun_state(out)
        want = self.orig_state()
        if list(out[:n]) != want:
            names = ('scenarioCallback', 'interfaceUpdateCallback', 'a scenario', 'gamePaused', 'nextGameState', 'Solo',
                     'gameOver', 'LastLogisticsMissionState', 'StartingResourcePoints == ResourcePoints',
                     'scenarioResult', 'EventsToMissionResultsScreen', 'MPlayer\'s chat callback', 'MPlayer',
                     'application +0x4c8', 'application +0xae0', 'the main window')
            bad = [(names[k], want[k], out[k]) for k in range(n) if out[k] != want[k]]
            raise Fail(f'{what}: (name, original, port) {bad}')

    def ms_call(self, which, name='', segment=0, what=''):
        o, p = self.o, self.probe
        a = s32(self.call_big((tm.SMALL_INIT, tm.DESTROY, tm.RUN)[which - 3], self.mblock))
        a = a if which != 4 else 0
        c = p.probe_ms_call(which, name.encode(), segment)
        self.ms_compare(what, 0 if which == 4 else a, 0 if which == 4 else c)

    def check_reports(self, what):
        p, buf, k, out = self.probe, ctypes.create_string_buffer(512), 0, []
        while p.probe_ar_fatal_report(k, buf, 512) >= 0:
            out.append(buf.value.decode('latin-1'))
            k += 1
        if out or self.reports:
            raise Fail(f'{what}: reported: port {out}, original {self.reports}')


def main():
    if os.environ.get('MCG_FLOW_CHILD') and '--run' not in sys.argv:
        raise SystemExit('FAIL: a case process was started without --run')
    if '--run' in sys.argv:
        k = int(sys.argv[sys.argv.index('--run') + 1])
        try:
            w = Flow()
            w.prepare()
            w.case(*CASES[k])
        except Fail as e:
            print(f'FAIL {e}')
            sys.exit(1)
        print('ok')
        return

    def one(k):  # (a world is spent by its case: one process each)
        cmd = [sys.executable, '-I', __file__, '--run', str(k)]
        site = os.environ.get('MCG_SITE_PACKAGES')
        if site:
            cmd = [os.environ.get('MCG_ASAN_PYTHON', sys.executable), '-I', '-c', 'import runpy, sys; sys.path.insert(0, {!r}); sys.argv = {!r}; '
                   'runpy.run_path({!r}, run_name="__main__")'.format(site, cmd[2:], __file__)]
        r = subprocess.run(cmd, capture_output=True, text=True,
                           env=dict(os.environ, MCG_FLOW_CHILD='1',
                                    **({'DYLD_INSERT_LIBRARIES': os.environ['MCG_ASAN_RUNTIME']} if 'MCG_ASAN_RUNTIME' in os.environ else {})))
        return r.returncode, (r.stdout.strip().splitlines() or [f'exit {r.returncode}: ' + r.stderr.strip()[-500:]])[-1]
    failed = []
    with ThreadPoolExecutor(max(1, min(5, (os.cpu_count() or 2) // 2))) as pool:
        for (what, *_), (code, line) in zip(CASES, pool.map(one, range(len(CASES)))):
            print(f'{what}: {line}', flush=True)
            if code != 0:
                failed.append(what)
    if failed:
        raise SystemExit(f'FAIL: {len(failed)} of {len(CASES)} runs: {failed}')
    print(f'Mission::StartScenario, run, the results screen and EndScenario: {len(CASES)} runs, the port matched the original')


if __name__ == '__main__':
    main()
