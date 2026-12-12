"""The mission results screen (MC1-188, docs/missionres.md) against the original x86: the drawing calls and what they
write, on test_widget_boxes.py's heaps, fonts, application and screen.

    .venv/bin/python tests/differential/test_missionres.py [rounds] [seed]

Each of `rounds` (default 40) rounds makes the screen on both sides (aObject::init's window, as Mission::StartScenario
makes it, its pictures left to the test), sets the globals the drawing reads (the scenario's result, Solo, the network
game, the ticks, the pilots' skill range, the home team, the scenario with up to nine objectives and its warriors),
fills the pilots' table with random pilots (random ranks, kills, skills, names up to 16 characters, status codes,
wounds), then makes random calls: drawRPs, drawStats, drawObjectives (both stages), drawPilots, drawMPPilots (both
teams), drawMPObjectives, display (the stage machine, with the ticks and the skip flag), handleEvent (the timer's
scroll ids and another: its 10, the mission's end, is test_mission_run.py's; the mouse buttons over the arrows and
the tab, the escape key), and the two sort callbacks. After each call: the screen's fields, its pilots' table, the pixels of its window and of the screen under it, the samples
played (their order and numbers), and the application's timers.

Stood in for the same way on both sides: the strings (the exe's table), the samples (logged), the interface's icons
(a table of icon objects by the mover's id, two TGAs for the done and failed marks), the scroll text window.
Left out: activate (it reads the mech lists, the mission's warriors and the network's session; MC1-188's bounds tests
cover the draws it does), what crashes the original (guarded in the port, docs/fixes.md: no scenario, no
objectives, no pilots, no home team, a pilot with no mover).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
from original import exe_path, finish  # noqa: E402
from test_cloadstring import LOADSTRINGA, table as string_table  # noqa: E402
from test_widget_boxes import Boxes, SCROLL_TEXT  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from netsession import make_manager, set_players  # noqa: E402
from heaps import s32  # noqa: E402
from fastfiles import scratch  # noqa: E402

I32, P = ctypes.c_int32, ctypes.c_void_p
PI32 = ctypes.POINTER(I32)
PU8 = ctypes.POINTER(ctypes.c_uint8)
DBL = ctypes.POINTER(ctypes.c_double)

# The original's: the screen's vtable and size, the functions, the globals.
VTABLE, SIZE = 0x00784058, 0x55c
DRAW_RPS, DRAW_STATS, DRAW_OBJECTIVES, DRAW_PILOTS = 0x0072d140, 0x0072d280, 0x0072d450, 0x0072d900
DRAW_MP_PILOTS, DRAW_MP_OBJECTIVES = 0x0072e190, 0x0072f800
COMPARE_PILOTS, COMPARE_COMMANDERS = 0x0072c4c0, 0x0072c500
PORT_INIT_NAME, THE_INTERFACE = 0x0060c6e0, 0x007ab1dc
PLAY_SAMPLE, PLAY_BETTY = 0x0073a6f0, 0x0073a5d0
G = dict(result=0x00809408, solo=0x0080865c, ticks=0x007bbbac, mplayer=0x007a9e2c, time=0x008093f8,
         scenario=0x00809404, home=0x007e4944, mission=0x008087a8, max=0x0080877c, min=0x00808750,
         sensor=0x007dfe34, game_over=0x00808794, in_demo=0x00808798, next_state=0x00808790, segment=0x007ab15c,
         paused=0x007ab160, is_mp=0x007a9e0c, sound=0x00809454)
# The screen's int fields (probe_res_set's offsets), in probe_res_state's order.
FIELDS = [0x4ac, 0x4b0, 0x4b4, 0x4d4, 0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4e8, 0x4ec, 0x4f0, 0x4f4, 0x4f8, 0x4fc, 0x500,
          0x504, 0x508, 0x50c, 0x510, 0x514, 0x518, 0x51c, 0x550, 0x554, 0x558]
SIGNATURES = {
    'probe_wg_made_object': ([I32], P), 'probe_res_make': ([], I32), 'probe_res_free': ([], None), 'probe_res_set': ([I32, I32], None),
    'probe_res_state': ([PI32], I32), 'probe_res_pixels': ([PU8], I32), 'probe_res_sounds': ([PI32], I32),
    'probe_res_ports': ([ctypes.c_char_p, ctypes.c_char_p], None), 'probe_res_global': ([I32, I32], None),
    'probe_res_scenario': ([I32, ctypes.c_char_p, I32], None), 'probe_res_no_scenario': ([], None),
    'probe_res_team': ([I32, I32, I32], None), 'probe_res_no_team': ([], None),
    'probe_res_warrior': ([I32, DBL, ctypes.POINTER(ctypes.c_char_p)], None),
    'probe_res_pilots': ([I32, PI32], None),
    'probe_res_icon': ([I32, I32, I32, ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_res_forget_icons': ([], None), 'probe_res_scroll_text': ([P], None), 'probe_res_arrows': ([P, P], None), 'probe_res_detach': ([], None), 'probe_res_interface': ([I32], None), 'probe_wg_forget': ([I32], None),
    'probe_res_artpath': ([ctypes.c_char_p], None), 'probe_res_make_init': ([I32], I32),
    'probe_res_player': ([I32, ctypes.c_char_p], None), 'probe_res_session': ([I32], None),
    'probe_res_tactical_text': ([P], None),
    'probe_res_mover': ([I32, I32, I32, I32, I32, I32, I32, I32, ctypes.POINTER(ctypes.c_float), I32,
                         ctypes.POINTER(ctypes.c_float)], None),
    'probe_res_callsign': ([I32, I32], None), 'probe_res_lists': ([PI32, PI32], None),
    'probe_res_hook_log': ([PI32], I32), 'probe_res_activate': ([], I32), 'probe_res_misc': ([PI32], I32),
    'probe_res_mission_over': ([I32], None), 'probe_res_free_init': ([], None), 'probe_res_callbacks': ([I32, I32], None), 'probe_res_calc_rank': ([I32], None), 'probe_res_warrior_state': ([I32, PI32], None), 'probe_res_warrior_info': ([I32, PI32], None),
    'probe_res_call': ([I32] * 6, I32), 'probe_res_compare': ([I32] * 3, I32), 'probe_res_palette': ([I32, I32, ctypes.c_char_p, I32], None),
}
EV_LEFT_DOWN, EV_LEFT_UP, EV_CHAR, EV_TIMER = 1, 4, 10, 19
INIT, ACTIVATE = 0x0072c5b0, 0x0072e820
REMOVE_CALLBACK, HIDE_TAGS, GET_PLAYER, LEAVE_SESSION = 0x00614840, 0x006d2ba0, 0x00754f20, 0x00608fc0
TACTICAL_MAP, CLAN_LIST, INNER_LIST, FIRE, ART_PATH = 0x00809ef4, 0x007e371c, 0x007e3720, 0x00809470, 0x007ab080
# The pictures init and activate read by name, with their sizes.
PICTURES = {'mr_bkgd.tga': (560, 444), 'mrm_bkgd.tga': (560, 444), 'mr_ms00.tga': (120, 30), 'mr_ms01.tga': (107, 18),
            'mr_ms02.tga': (107, 18), 'mr_mf00.tga': (120, 30), 'mr_mf01.tga': (107, 18), 'mr_mf02.tga': (107, 18),
            'mrm_ms00.tga': (120, 30), 'mrm_bkgd00.tga': (328, 11), 'mrm_bkgd01.tga': (328, 11),
            'guimr08.tga': (16, 16), 'guimr07.tga': (16, 16), 'mfddbg04.tga': (11, 11), 'mfddbg05.tga': (11, 11)}
tw.SLOT.setdefault('removeChild', 0x2c)


def ecx(o_):
    from unicorn.x86_const import UC_X86_REG_ECX
    return o_.uc.reg_read(UC_X86_REG_ECX)


def f32(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


class Results(Boxes):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        here = __import__('os').getcwd()
        strings = string_table(scratch('test_missionres'))
        __import__('os').chdir(here)

        def load_string(o_):
            sid, buf, size = o_.arg(1), o_.arg(2), o_.arg(3)
            text = strings.get(sid & 0xffff, b'') if sid < 0x10000 else b''
            n = min(len(text), max(size - 1, 0))
            if size:
                o_.write(buf, text[:n] + b'\0')
            return n
        o.stub_import(LOADSTRINGA, load_string, 16)
        p.probe_ag_strings.argtypes, p.probe_ag_strings.restype = [ctypes.c_char_p], I32
        if not p.probe_ag_strings(str(exe_path()).encode()):
            raise Fail('the port could not read the exe\'s strings')
        self.sounds, self.movers = [], {}
        o.stub_function(PLAY_SAMPLE, lambda o_: self.sounds.extend([0, o_.arg(0)]) or 0, 20)
        o.stub_function(PLAY_BETTY, lambda o_: self.sounds.extend([1, o_.arg(0)]) or 0, 4)
        pal, table = o.alloc(0x100), bytes(random.Random(5).randrange(256) for _ in range(0x2000))
        o.write(pal, bytes(0x100))
        tables = o.alloc(0x2000)
        o.write(tables, table)
        o.u32(pal + 0x7c, 6)
        o.u32(pal + 0x94, tables)
        o.u32(pal + 0x3c, 0x300)
        o.u32(0x007f09a8, pal)
        p.probe_res_palette(6, 0x300, table, len(table))
        def assert_text(o_):
            if o_.arg(0):
                return 0
            at, text = o_.arg(2), b''
            while at and len(text) < 100 and o_.read(at, 1) != b'\0':
                text += o_.read(at, 1)
                at += 1
            self.fail(f'the original asserted ({o_.arg(1):#x}) {text!r}')
        o.stub_function(tw.ASSERT, assert_text)
        self.hook_log, self.removes, self.players, self.in_activate = [], 0, {}, False
        self.mover_vt = 0
        live = lambda o_: self.in_activate  # noqa: E731 (the stand-ins are for activate's calls only)
        o.stub_function(HIDE_TAGS, lambda o_: self.hook_log.append(2) or 0, 0, live)
        o.stub_function(LEAVE_SESSION, lambda o_: self.hook_log.append(4) or 0, 0, live)
        # No session manager: no player (FIX (A), docs/fixes.md (networkSessionManager): the original reads through 0).
        o.stub_function(GET_PLAYER, lambda o_: 0, 4, lambda o_: self.in_activate and o_.ecx == 0)
        self.manager = make_manager(o)
        # The pictures by name (artPath empty: the folder is the current one).
        art = scratch('test_missionres_art')
        made = random.Random(188)
        for name, (pw, ph) in PICTURES.items():
            head = bytearray(18)
            head[1], head[2], head[16] = 1, 1, 8
            struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, pw, ph)
            (art / name).write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + pw * ph)))
        self.screen = 0
        self.warriors = {}

    # --- both sides ---
    def put(self, key, value):
        self.o.u32(G[key], u(value))
        code = {'result': 0, 'solo': 1, 'ticks': 2, 'time': 4, 'game_over': 5, 'in_demo': 6, 'next_state': 7,
                'segment': 8, 'paused': 9, 'is_mp': 10, 'max': 12, 'min': 13, 'sensor': 14}.get(key)
        if code is not None:
            self.probe.probe_res_global(code, s32(value))

    def make_screen(self, solo):
        o, p = self.o, self.probe
        k = self.make(SCROLL_TEXT, 10, 0x15b, 0xc4, 0x59, None, True, False)
        self.text = self.made[k]
        self.text_made = k
        self.arrow_made = [self.make(0, 0xcf, 0x15b, 0xb, 0xb, None, True, False),
                           self.make(0, 0xcf, 0x1a7, 0xb, 0xb, None, True, False)] if solo else []
        a = o.call(tw.OBJ_NEW, stack_args=(SIZE,))
        o.call(tw.OBJ_CTOR, ecx=a)
        o.u32(a, VTABLE)
        want = s32(self.vcall(a, 'init', 0x28, 0xf, 0x230, 0x1bc, 0))
        self.vcall(self.objs[0], 'addChild', a)
        o.write(a + 0x4ac, bytes(SIZE - 0x4ac))
        got = p.probe_res_make()
        if got != want:
            self.fail(f'make: init gave {got}, the original {want}')
        self.screen = a
        self.pressed = False
        self.detached = False
        o.u32(a + 0x4b8, self.text)
        p.probe_res_scroll_text(p.probe_wg_made_object(self.text_made))
        # The arrows and the scroll rectangles (Mission's init, solo only), and some lines of text to scroll.
        self.solo_rects = False
        for k in range(1, 16):
            self.op(62, self.index(self.text), 0x1f, text=f'Line {k} of the briefing'.encode())
        self.mission = o.alloc(0x100)
        o.u32(self.mission + 8, a)
        o.u32(G['mission'], self.mission)
        o.u32(G['mplayer'], 0)
        self.sounds = []
        self.put('result', 3)
        self.put('solo', 0)
        self.put('ticks', 0)
        self.put('segment', 0)
        self.put('max', f32(10.0))
        self.put('min', f32(1.0))
        self.put('sensor', f32(1.0))

    def make_screen_init(self, add):
        """The screen made by its own init on both sides (its pictures, buttons, arrows), the text window the tactical map
        holds, and the mission block."""
        o, p = self.o, self.probe
        k = self.make(SCROLL_TEXT, 10, 0x15b, 0xc4, 0x59, None, True, False)
        self.text, self.text_made = self.made[k], k
        for j in range(1, 16):
            self.op(62, self.index(self.text), 0x1f, text=f'Line {j} of the briefing'.encode())
        tm, vt = o.alloc(0x800), o.alloc(0x100)
        o.write(tm, bytes(0x800))
        o.u32(tm, vt)
        o.u32(vt + 0x2c, self.stub(lambda o_: self.hook_log.append(5) or 0 if self.in_activate else 0, 4))
        o.u32(tm + 0x73c, self.text)
        o.u32(TACTICAL_MAP, tm)
        p.probe_res_tactical_text(p.probe_wg_made_object(k))
        a = o.call(tw.OBJ_NEW, stack_args=(SIZE,))
        o.call(tw.OBJ_CTOR, ecx=a)
        o.u32(a, VTABLE)
        o.write(a + 0x4ac, bytes(SIZE - 0x4ac))
        want = s32(o.call(INIT, ecx=a))
        got = p.probe_res_make_init(1 if add else 0)
        if got != want:
            self.fail(f'init: port {got}, original {want}')
        if add:
            self.vcall(self.objs[0], 'addChild', a)
        self.screen = a
        self.detached = not add
        self.solo_rects = False
        self.pressed = False
        self.mission = o.alloc(0x100)
        o.write(self.mission, bytes(0x100))
        o.u32(self.mission + 8, a)
        o.u32(G['mission'], self.mission)
        self.sounds = []
        self.before = [0] * 26

    def set_callbacks(self, interface_on, scenario_on):
        """interfaceUpdateCallback and scenarioCallback: callbacks the application holds (or none)."""
        o = self.o
        for glob, on in ((0x00808788, interface_on), (0x00808784, scenario_on)):
            cb = 0
            if on:
                cb = o.call(0x00615770, stack_args=(0x10,))
                o.call(0x006157c0, ecx=cb)
                o.call(0x006147f0, ecx=o.r32(tw.APPLICATION), stack_args=(cb,))
            o.u32(glob, cb)
        self.probe.probe_res_callbacks(1 if interface_on else 0, 1 if scenario_on else 0)

    def set_mission_over(self, over):
        self.o.u32(self.mission + 0x44, over)
        self.probe.probe_res_mission_over(over)

    def activate(self, what):
        o, p = self.o, self.probe
        self.hook_log, self.removes = [], 0
        self.before = self.orig_screen()[:26]
        pre = {k: struct.unpack('<8f', o.read(w + 0xf4, 16) + o.read(w + 0x104, 16)) for w, k in self.warriors.items()}
        self.in_activate = True
        try:
            want = s32(o.call(ACTIVATE, ecx=self.screen))
        finally:
            self.in_activate = False
        got = p.probe_res_activate()
        if got != want:
            self.fail(f'{what}: port {got}, original {want}')
        buf = (I32 * 64)()
        n = p.probe_res_hook_log(buf)
        if list(buf[:n]) != self.hook_log:
            self.fail(f'{what}: the hooks called: port {list(buf[:n])}, original {self.hook_log}')
        misc = (I32 * 5)()
        p.probe_res_misc(misc)
        want = [s32(o.r32(FIRE)), s32(o.r32(0x0080878c)), int(o.r32(0x00808788) != 0), int(o.r32(0x00808784) != 0)]
        want.append(s32(o.r32(self.mplayer + 0x3d0)))
        if list(misc[:5]) != want:
            self.fail(f'{what}: somethingOnFire, EventsToMissionResultsScreen and the two callbacks: port '
                      f'{list(misc[:5])}, original {want}')
        for w, k in self.warriors.items():
            buf = (I32 * 9)()
            self.probe.probe_res_warrior_state(k, buf)
            want = [s32(x) for x in struct.unpack('<8i', o.read(w + 0xf4, 16) + o.read(w + 0x104, 16))] + \
                   [struct.unpack('<b', o.read(w + 0x20, 1))[0]]
            if list(buf) != want:
                ib = (I32 * 9)()
                self.probe.probe_res_warrior_info(k, ib)
                sb = (I32 * 4096)()
                n = self.probe.probe_res_state(sb)
                self.fail(f'{what}: info {list(ib)} port pilots {sb[3]} stats {list(sb[4:9])}, warrior {k}\'s skills, points and rank: port {list(buf)}, original {want}; before {pre[k]}, orig pilots {s32(o.r32(self.screen + 0x4d4))} sensor skill {o.r32(G["sensor"]):#x} max {o.r32(G["max"]):#x} result {s32(o.r32(G["result"]))} contacts {s32(o.r32(o.r32(o.r32(w + 0x64) + 0x128) + 0x1e0)) if o.r32(w + 0x64) and o.r32(o.r32(w + 0x64) + 0x128) else None}')
        if __import__('os').environ.get('MR_DBG'):
            port = o.r32(self.screen + 0x498)
            w_, h_ = s32(o.r32(port + 4)), s32(o.r32(port + 8))
            px = o.read(o.r32(o.r32(port + 0xc)), w_ * h_)
            rows = [sum(1 for x in range(0x1a, 0xc0) if px[y * w_ + x] != px[0]) for y in range(0xbe, 0xbe + 6 * 12, 12)]
            print('  list rows', rows, 'mp', o.r32(G['mplayer']) != 0, 'size', w_, h_, flush=True)
        self.walk()
        self.check(what)
        self.compare(what, heaps=True)

    def add_mover(self, k, status, awake, cls, commander, contacts, has_sensor, armor, body):
        """Warrior k's mover as the screen reads it (its vtable's answers, class, sensor, armor and body)."""
        o = self.o
        w = o.r32(self.warrior_table + 4 * k)
        m = o.r32(w + 0x64)
        if m == 0:
            return False
        if not self.mover_vt:
            vt = self.mover_vt = o.alloc(0x200)
            for slot, fn in ((0xb8, lambda o_: int(self.movers[ecx(o_)]['status'] in (1, 2))),
                             (0xbc, lambda o_: int(self.movers[ecx(o_)]['status'] == 2)),
                             (0xd0, lambda o_: u(self.movers[ecx(o_)]['commander'])),
                             (0x128, lambda o_: self.movers[ecx(o_)]['awake']),
                             (0x1ac, lambda o_: 0)):
                o.u32(vt + slot, self.stub(fn, 0))
        self.movers[m] = dict(status=status, awake=awake, commander=commander)
        o.u32(m, self.mover_vt)
        o.u32(m + 4, cls)
        sensor = o.alloc(0x200)
        o.write(sensor, bytes(0x200))
        o.u32(sensor + 0x1e0, contacts)
        o.u32(m + 0x128, sensor if has_sensor else 0)
        a = o.alloc(8 * len(armor) + 8)
        for i, (cur, mx) in enumerate(armor):
            o.write(a + 8 * i, struct.pack('<fB3x', cur, mx))
        o.u32(m + 0x10c, a)
        o.write(m + 0x110, bytes([len(armor)]))
        b = o.alloc(0x14 * len(body) + 0x14)
        for i, (cur, mx) in enumerate(body):
            o.write(b + 0x14 * i, bytes(0x14))
            o.write(b + 0x14 * i + 0xc, struct.pack('<f', cur))
            o.write(b + 0x14 * i + 0x11, bytes([mx]))
        o.u32(m + 0xf8, b)
        o.write(m + 0xfc, bytes([len(body)]))
        pa = (ctypes.c_float * (2 * len(armor) + 2))(*[x for pair in armor for x in pair])
        pb = (ctypes.c_float * (2 * len(body) + 2))(*[x for pair in body for x in pair])
        self.probe.probe_res_mover(k, status, awake, cls, commander, contacts, 1 if has_sensor else 0, len(armor), pa,
                                   len(body), pb)
        return True

    def set_lists(self, clan, inner):
        """The two mech lists: warrior indexes whose movers are chained (the original: node +0xc the head, each +0x10)."""
        o = self.o
        for glob, ks in ((CLAN_LIST, clan), (INNER_LIST, inner)):
            node = o.alloc(0x20)
            o.write(node, bytes(0x20))
            prev = 0
            for k in ks:
                m = o.r32(o.r32(self.warrior_table + 4 * k) + 0x64)
                o.u32(m + 0x10, 0)
                if prev:
                    o.u32(prev + 0x10, m)
                else:
                    o.u32(node + 0xc, m)
                prev = m
            o.u32(glob, node)
        a, b = (I32 * 20)(*(clan + [-1])), (I32 * 20)(*(inner + [-1]))
        self.probe.probe_res_lists(a, b)

    def set_callsign(self, k, on):
        o = self.o
        w = o.r32(self.warrior_table + 4 * k)
        m = o.r32(w + 0x64)
        name = o.r32(m + 0x1d4) if m else 0
        o.u32(w + 4, name if on else 0)
        self.probe.probe_res_callsign(k, 1 if on else 0)

    def arrows(self, solo):
        """The up and down arrows and the three rectangles, as init makes them for a solo screen."""
        o, p = self.o, self.probe
        if solo:
            ups = self.arrow_made
            for off, k in ((0x520, ups[0]), (0x524, ups[1])):
                o.u32(self.screen + off, self.made[k])
            p.probe_res_arrows(p.probe_wg_made_object(ups[0]), p.probe_wg_made_object(ups[1]))
        for off, v in zip(range(0x4f0, 0x520, 4), (0xcf, 0x15b, 0xda, 0x166, 0xcf, 0x1a7, 0xda, 0x1b2, 0xcf, 0x169, 0xda, 0x1a4)):
            self.set(off, v)
        self.solo_rects = True

    def detach(self):
        if not self.detached:
            self.vcall(self.objs[0], 'removeChild', self.screen)
            self.probe.probe_res_detach()
            self.detached = True

    def free(self):
        o = self.o
        if self.screen:
            o.u32(self.screen + 0x4d0, 0)  # (the table is the test's, not the C library's)
            o.u32(self.screen + 0x520, 0)  # (the arrows are the test's: destroy would delete them)
            o.u32(self.screen + 0x524, 0)
            o.u32(self.screen + 0x558, 1)
            self.detach()
            self.vcall(self.screen, 'destroy')
            o.call(o.r32(o.r32(self.screen)), ecx=self.screen, stack_args=(1,))
            self.probe.probe_res_free()
        o.u32(G['mission'], 0)
        self.screen = 0

    def free_init(self):
        o = self.o
        o.u32(self.screen + 0x558, 1)
        self.vcall(self.objs[0], 'removeChild', self.screen)
        self.vcall(self.screen, 'destroy')
        o.call(o.r32(o.r32(self.screen)), ecx=self.screen, stack_args=(1,))
        self.probe.probe_res_free_init()
        o.u32(G['mission'], 0)
        self.made[self.text_made] = 0
        self.probe.probe_wg_forget(self.text_made)
        self.screen = 0

    def network(self, on):
        self.o.u32(G['mplayer'], self.mplayer if on else 0)
        self.probe.probe_res_global(3, 1 if on else 0)

    def set_home(self, alignment, first, count):
        o = self.o
        team = o.alloc(0x40)
        o.u32(team + 8, u(alignment))
        o.u32(team + 0x14, u(first))
        o.u32(team + 0x18, u(count))
        o.u32(G['home'], team)
        self.home_block = team
        self.probe.probe_res_team(alignment, first, count)

    def no_home(self):
        self.o.u32(G['home'], 0)
        self.probe.probe_res_no_team()

    def set_scenario(self, objectives, warriors, count=None):
        """objectives: up to 9 (name, type, status, resource); warriors: how many the scenario says."""
        o = self.o
        table = o.alloc(9 * 0x70)
        blob = bytearray(9 * 0x70)
        for k, (name, typ, status, points) in enumerate(objectives):
            struct.pack_into('<80sIfIfffii', blob, 0x70 * k, name.encode('latin-1'), typ, 0.0, status, 0, 0, 0,
                             points, 0)
        o.write(table, bytes(blob))
        self.table = alloc = o.alloc(0x300)
        o.write(alloc, bytes(0x300))
        self.warrior_table = o.alloc(4 * 17)
        o.write(self.warrior_table, bytes(4 * 17))
        o.u32(alloc + 0x214, warriors)
        o.u32(alloc + 0x218, self.warrior_table)
        count = len(objectives) if count is None else count
        o.u32(alloc + 0x240, count)
        o.u32(alloc + 0x248, table)
        o.u32(G['scenario'], alloc)
        self.probe.probe_res_scenario(count, bytes(blob), warriors)

    def set_ports(self, done, failed):
        o = self.o
        for off, name in ((0x4bc, done), (0x4c0, failed)):
            port = o.call(tw.PORT_NEW, stack_args=(0x14,))
            o.call(tw.PORT_CTOR, ecx=port)
            o.call(PORT_INIT_NAME, ecx=port, stack_args=(self.cstr(name.decode()),))
            o.u32(self.screen + off, port)
        self.probe.probe_res_ports(done, failed)

    def set_interface(self, icons):
        """The interface the icons come from: (mover id, width, height, seed) each; its mech bar has none."""
        o, r = self.o, random.Random(sum(i[0] * 31 + i[3] for i in icons))
        ifc = o.alloc(0x400)
        o.write(ifc, bytes(0x400))
        bar, vb = o.alloc(0x800), o.alloc(16)
        o.write(bar, bytes(0x800))
        o.u32(vb + 4, 0x40)
        o.u32(bar + 0x4ac, vb)
        o.u32(ifc + 0x30, bar)
        self.probe.probe_res_forget_icons()
        for k, (ident, w, h, seed) in enumerate(icons):
            icon = o.call(tw.OBJ_NEW, stack_args=(0x540,))
            o.call(tw.OBJ_CTOR, ecx=icon)
            self.vcall(icon, 'init', 0, 0, w, h, 0)
            port = o.r32(icon + 0x498)
            pixels = bytes(random.Random(seed).randrange(256) for _ in range(w * h))
            o.write(o.r32(o.r32(port + 0xc)), pixels)
            pic = o.call(tw.PORT_NEW, stack_args=(0x14,))
            o.call(tw.PORT_CTOR, ecx=pic)
            o.u32(icon + 0x4ac, u(ident))
            o.u32(icon + 0x52c, pic)
            o.u32(ifc + 0x34 + 4 * k, icon)
            self.probe.probe_res_icon(ident, w, h, pixels, None)
        rate = 1 + random.Random(len(icons) + 7 * sum(i[0] for i in icons)).randrange(90)
        o.write(ifc + 0xae, struct.pack('<h', rate))
        self.probe.probe_res_interface(rate)
        o.u32(ifc + 0x94, len(icons))
        o.u32(THE_INTERFACE, ifc)

    def no_scenario(self):
        self.o.u32(G['scenario'], 0)
        self.probe.probe_res_no_scenario()

    def add_warrior(self, k, v):
        """Warrior k from v (probe_res_warrior's numbers)."""
        o = self.o
        w, m, name = o.alloc(0x400), o.alloc(0x300), o.alloc(0x20)
        o.write(w, bytes(0x400))
        o.write(m, bytes(0x300))
        text = bytes(int(x) for x in v[24:40]).split(b'\0')[0]
        o.write(name, bytes(int(x) & 0xff for x in v[24:40]) + b'\0')
        pic = self.pics[int(v[22]) - 1] if int(v[22]) else None
        pic_at = 0
        if pic:
            pic_at = o.alloc(len(pic) + 1)
            o.write(pic_at, pic + b'\0')
        o.write(w + 0x20, struct.pack('<b', int(v[0])))
        o.u32(w + 0x34, u(int(v[1])))
        o.write(w + 0x68, struct.pack('<b', int(v[2])))
        o.u32(w + 0x60, self.home_block if v[3] else 0)
        o.u32(w + 0x64, m if v[5] else 0)
        o.write(w + 0x2c, struct.pack('<f', v[6]))
        o.u32(w + 8, pic_at)
        for i in range(7):
            o.u32(w + 0xb0 + 8 * i, u(int(v[7 + i])))
        o.write(w + 0xf4, struct.pack('<4f', *v[14:18]))
        o.write(w + 0x104, struct.pack('<4f', *v[18:22]))
        o.u32(m + 4, 2)
        o.u32(m + 0xc, u(int(v[4])))
        o.u32(m + 0x1d4, name)
        o.u32(m + 0x1d8, u(int(v[23])))
        o.u32(self.warrior_table + 4 * k, w)
        self.warriors[w] = k
        arr = (ctypes.c_double * 40)(*v)
        pics = (ctypes.c_char_p * max(len(self.pics), 1))(*self.pics)
        self.probe.probe_res_warrior(k, arr, pics)
        del text
        return w

    def set_pilots(self, rows):
        """rows: (warrior index or -1, skills[4], rank, score); count = len(rows) (the table and the port's)."""
        o = self.o
        table = o.alloc(0x1c * max(len(rows), 1))
        for k, (w, skills, rank, score) in enumerate(rows):
            ptr = o.r32(self.warrior_table + 4 * w) if w >= 0 else 0
            o.write(table + 0x1c * k, struct.pack('<I4iii', ptr, *skills, rank, score))
        o.u32(self.screen + 0x4d0, table)
        o.u32(self.screen + 0x4d4, len(rows))
        flat = (I32 * (7 * max(len(rows), 1) + 1))()
        for k, (w, skills, rank, score) in enumerate(rows):
            flat[7 * k:7 * k + 7] = [w, *skills, rank, score]
        self.probe.probe_res_pilots(len(rows), flat)
        self.pilot_table = table

    def set(self, off, value):
        self.o.u32(self.screen + off, u(value))
        self.probe.probe_res_set(off, s32(value))

    # --- comparing ---
    def orig_screen(self):
        o, a = self.o, self.screen
        v = [s32(o.r32(a + off)) for off in FIELDS]
        v.append(s32(o.r32(a + 0x54c)))
        v += [1 if o.r32(a + off) else 0 for off in (0x4bc, 0x4c0, 0x4c4, 0x4b8, 0x4d0)]
        count = s32(o.r32(a + 0x4d4))
        table = o.r32(a + 0x4d0)
        if table:
            for k in range(count):
                ptr, *rest = struct.unpack('<I4iii', o.read(table + 0x1c * k, 0x1c))
                v += [self.warriors.get(ptr, -1), *rest]
        v.append(s32(o.r32(self.mission)))
        return v

    def check(self, what):
        o, p = self.o, self.probe
        buf = (I32 * 4096)()
        n = p.probe_res_state(buf)
        got, want = list(buf[:n]), self.orig_screen()
        if got != want:
            at = next((k for k in range(min(len(got), len(want))) if got[k] != want[k]), min(len(got), len(want)))
            self.fail(f'{what}: (before {self.before}, globals result {s32(o.r32(G["result"]))} solo {s32(o.r32(G["solo"]))} ticks {s32(o.r32(G["ticks"]))} mplayer {o.r32(G["mplayer"])}) the screen differs at {at}: port {got[max(at - 3, 0):at + 5]}, '
                      f'original {want[max(at - 3, 0):at + 5]}')
        port = o.r32(self.screen + 0x498)
        size = s32(o.r32(port + 4)) * s32(o.r32(port + 8))
        pixels = o.read(o.r32(o.r32(port + 0xc)), size)
        out = (ctypes.c_uint8 * (size + 16))()
        n = p.probe_res_pixels(out)
        if bytes(out[:n]) != pixels:
            at = next((k for k in range(min(n, size)) if out[k] != pixels[k]), min(n, size))
            bad = [k for k in range(min(n, size)) if out[k] != pixels[k]]
            xs, ys = [k % 0x230 for k in bad], [k // 0x230 for k in bad]
            self.fail(f'{what}: the screen\'s pixels differ at {at} (x {at % 0x230}, y {at // 0x230}; {len(bad)} pixels, x {min(xs)}-{max(xs)}, y {min(ys)}-{max(ys)}; before {self.before[:3]}, {self.before[3]} pilots)')
        sbuf = (I32 * 2048)()
        n = p.probe_res_sounds(sbuf)
        if list(sbuf[:n]) != self.sounds:
            self.fail(f'{what}: the samples: port {list(sbuf[:n])}, original {self.sounds}')
        self.sounds = []
        abuf = (I32 * 8192)()
        n = p.probe_wg_app(abuf, 8192)
        got, want = list(abuf[:n]), self.orig_app()
        if got != want:
            at = next((k for k in range(min(len(got), len(want))) if got[k] != want[k]), min(len(got), len(want)))
            self.fail(f'{what}: the application differs at {at}: port {got[max(at - 6, 0):at + 10]}, '
                      f'original {want[max(at - 6, 0):at + 10]}')
        self.compare_screen(what)
        for a in [self.text] + [o.r32(self.screen + off) for off in (0x520, 0x524) if o.r32(self.screen + off)]:
            i = self.index(a)
            want = self.orig_state(a)
            sbuf = (I32 * 8192)()
            n = p.probe_wg_state(i, sbuf)
            if list(sbuf[:n]) != want:
                at = next((k for k in range(min(n, len(want))) if sbuf[k] != want[k]), min(n, len(want)))
                self.fail(f'{what}: the object at {a:#x} differs at {at}: port {list(sbuf[max(at - 3, 0):at + 5])}, '
                          f'original {want[max(at - 3, 0):at + 5]}')
        self.calls += 1

    def compare_screen(self, what):
        out = ctypes.create_string_buffer(tw.W * tw.H + 16)
        n = self.probe.probe_wg_pixels(-1, out)
        if out.raw[:n] != self.o.read(self.screen_buffer, tw.W * tw.H):
            self.fail(f'{what}: the screen window\'s pixels differ')

    # --- calls ---
    def do_call(self, which, a=0, b=0, c=0, d=0, e=0, what='', check=True):
        o = self.o
        self.before = self.orig_screen()[:26]
        if which == 6:
            self.vcall(self.screen, 'display')
        elif which == 7:
            ev = o.alloc(0x28)
            blob = bytearray(0x28)
            struct.pack_into('<i', blob, 0, a)
            blob[0x0e] = d & 0xff
            struct.pack_into('<ii', blob, 0x14, b, c)
            struct.pack_into('<I', blob, 0x1c, u(e))
            o.write(ev, bytes(blob))
            self.vcall(self.screen, 'handleEvent', ev)
        else:
            addr = {0: DRAW_RPS, 1: DRAW_STATS, 2: DRAW_OBJECTIVES, 3: DRAW_PILOTS, 4: DRAW_MP_PILOTS,
                    5: DRAW_MP_OBJECTIVES}[which]
            o.call(addr, ecx=self.screen, stack_args=(u(a),) if which == 4 else ())
        self.probe.probe_res_call(which, a, b, c, d, e)
        if check:
            self.check(f'{what or which}')


NAMES = ['Ace', 'Kowalski-Van-Der-Meer', 'Z', 'Marauder Prime', 'Hammer', '', 'O\'Brien', 'ABCDEFGHIJKLMNOPQRSTUV']


def random_pilot(r, k, mp):
    v = [0.0] * 40
    v[0] = r.randrange(-1, 5)          # rank (the strings 0x70-0x73 are 0 to 3)
    v[1] = r.choice([0, 1, 2, 3, 4, 3, 4, 5])  # status (3 and 4 are read)
    v[2] = r.choice([1, -1])           # alignment
    v[3] = r.choice([0, 1])            # team
    v[4] = r.randrange(0, 40)          # the mover's id
    v[5] = 1                           # a mover
    v[6] = r.choice([0.0, 1.5, -2.0, 7.0])
    for i in range(7):
        v[7 + i] = r.choice([0, 0, 1, 3, 7, 12, 100, -4])
    lo, hi = 1.0, 10.0
    for i in range(4):
        v[14 + i] = r.choice([0.0, 1.0, 4.5, 9.0, 10.0, 11.5, 2.2, 7.0])
        v[18 + i] = r.choice([0.0, 3.0, 12.0, 40.0, 130.0])
    v[22] = r.randrange(1, 3)
    v[23] = r.choice([0, 1, 2, -1])
    text = r.choice(NAMES)[:15].encode('latin-1')
    for i, ch in enumerate(text):
        v[24 + i] = ch
    return v


def guarded(t, fn):
    from unicorn import UcError
    from unicorn.x86_const import UC_X86_REG_EIP
    try:
        return fn()
    except UcError as e:
        raise Fail(f'the original faulted at {t.o.uc.reg_read(UC_X86_REG_EIP):#x} ({e}) with {t.before}')


def run_round(t, r, rnd):
    o = t.o
    mp = r.random() < 0.4
    t.make_screen(not mp)
    t.put('result', r.choice([0, 1, 2, 3, 4, 5, 6]))
    t.put('solo', r.choice([0, 0, 1]))
    t.put('ticks', r.randrange(0, 1000))
    t.put('time', f32(r.choice([0.0, 61.5, 3599.0, 7261.9])))
    t.put('max', f32(r.choice([10.0, 5.0, 100.0])))
    t.put('min', f32(r.choice([1.0, 0.0, 2.5])))
    t.put('sensor', f32(r.choice([1.0, 0.5, 2.0])))
    t.network(mp)
    t.set_home(r.choice([1, -1]), r.randrange(0, 5), r.randrange(0, 6))
    objectives = []
    for k in range(r.randrange(0, 10)):
        name = r.choice(['Destroy the base', 'Capture the depot', 'Protect the convoy', 'X', 'A very long objective name '
                         'that runs on past the end of the line, and on', ''])[:79]
        objectives.append((name, r.choice([0, 1, 2, 3]), r.choice([0, 1, 2, 1, 0, 3]), r.choice([0, 0, 500, 1500, 20000])))
    count = r.randrange(0, 7)
    reported = max(len(objectives) - 1, 0) if r.random() < 0.5 else len(objectives)
    t.set_scenario(objectives, count, reported)
    t.probe.probe_res_forget_icons()
    rows = []
    for k in range(1, count + 1):
        t.add_warrior(k, random_pilot(r, k, mp))
        rows.append((k, [r.randrange(0, 12) for _ in range(4)], r.randrange(0, 4), r.randrange(-30000, 30000)))
    r.shuffle(rows)
    t.set_pilots(rows)
    # The marks: TGAs the framework made (the same on both sides).
    t.arrows(not mp)  # (the rectangles are set either way: a click in one with MPlayer set does nothing)
    t.set_ports(t.pics[0], t.pics[1])
    t.set_interface([(r.randrange(0, 40), r.choice([8, 16, 40]), r.choice([8, 30, 47]), r.randrange(1000))
                 for _ in range(r.randrange(0, 5))])
    for _ in range(r.randrange(8, 30)):
        which = r.choice([0, 1, 2, 2, 3, 3, 4, 4, 5, 6, 6, 7, 7])
        if which == 0:
            t.set(0x4b0, r.randrange(0, 6))
            t.set(0x4ec, r.choice([0, 800, 5000, 123456]))
        elif which == 1:
            t.set(0x4b0, r.randrange(0, 5))
            for off in (0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4e8):
                t.set(off, r.randrange(0, 200))
        elif which == 2:
            t.set(0x4ac, r.choice([2, 3]))
            t.set(0x4b0, r.choice([reported, r.randrange(0, reported + 1)]))
            t.set(0x4b4, r.randrange(0, 450))
            t.set(0x550, r.choice([0, 1]))
        elif which == 3:
            t.set(0x4ac, 4)
            t.set(0x4b0, r.randrange(0, len(rows) + 1))
        elif which in (4, 5):
            t.set(0x4b4, r.randrange(0, 450))
        elif which == 6:
            stage = r.randrange(0, 7)
            t.set(0x4ac, stage)
            t.set(0x4b0, 0)
            t.set(0x54c, 0 if stage == 6 else r.choice([0, 1, 500, 2000]))
            t.set(0x554, r.choice([0, 1]))
        if which == 7:
            r.random()  # (the timer's 10, which ends the mission: test_mission_run.py)
            ex, ey = r.randrange(0, 600), r.randrange(0, 450)
            if t.solo_rects and r.random() < 0.8:
                ex = 0x28 + r.choice([0xcf, 0xd2, 0xd9]) + r.choice([0, 1])
                ey = 0xf + r.choice([0x15b, 0x160, 0x169, 0x180, 0x1a7, 0x1b1, 0x1b2, 0x1a4])
            kind = EV_LEFT_UP if t.pressed and r.random() < 0.7 else r.choice([EV_LEFT_DOWN, EV_LEFT_DOWN, EV_LEFT_UP, EV_CHAR, EV_TIMER, 2, 3])
            t.pressed = kind == EV_LEFT_DOWN
            if kind == EV_LEFT_DOWN and t.solo_rects and r.random() < 0.5:
                ex, ey = 0x28 + 0xd0, 0xf + r.choice([0x15c, 0x1a8])
            guarded(t, lambda: t.do_call(7, kind,
                   ex, ey, r.choice([0x1b, 0x20, 0x41]),
                   r.choice([4, 5, 7]), what='handleEvent'))
        else:
            guarded(t, lambda: t.do_call(which, r.randrange(0, 2), what=f'call {which}'))
    t.free()


def run_init_round(t, r, rnd):
    mp = r.random() < 0.5
    t.put('result', r.choice([0, 3]))
    t.network(mp)
    t.put('is_mp', 0)
    t.make_screen_init(True)
    t.walk()
    t.check('init')
    t.compare('init', heaps=True)
    t.free_init()


def run_activate_round(t, r, rnd):
    t.warriors = {}
    mp = r.random() < 0.45
    t.put('result', r.choice([0, 1, 2, 3, 4, 5, 6]))
    t.put('solo', 0 if mp else r.choice([0, 0, 1]))
    t.put('ticks', r.randrange(0, 1000))
    t.put('max', f32(r.choice([10.0, 5.0, 100.0])))
    t.put('min', f32(r.choice([1.0, 0.0, 2.5])))
    t.put('sensor', f32(r.choice([1.0, 0.5, 2.0])))
    t.put('is_mp', r.choice([0, 1]) if mp else 0)
    t.network(mp)
    home = r.choice([1, -1])
    t.set_home(home, r.randrange(0, 5), r.randrange(0, 6))
    objectives = []
    for k in range(r.randrange(0, 10)):
        name = r.choice(['Destroy the base', 'Capture the depot', 'X', 'A very long objective name that runs on'])[:79]
        objectives.append((name, r.choice([0, 1, 2, 3]), r.choice([0, 1, 2, 3]), r.choice([0, 500, 1500, 20000])))
    count = r.randrange(1 if mp else 0, 9)  # (the original reads the first record of an empty table in a network game)
    t.set_scenario(objectives, count, len(objectives))
    t.probe.probe_res_forget_icons()
    clan, inner = [], []
    for k in range(1, count + 1):
        v = random_pilot(r, k, mp)
        # (the second pass takes the home team's pilots, the first counted them by alignment and mover id: the
        # original writes past its table where they differ, which the bounds test takes)
        if v[3]:
            v[2] = home
        if v[3] and not mp:
            v[23] = r.choice([0, 1, 2])
        elif not mp:
            v[23] = r.choice([-1, -1, 0, 1])
        if r.random() < 0.12 and not (mp and k == 1):
            v[5] = 0
        w = t.add_warrior(k, v)
        o_rank = t.o.call(0x006ab190, ecx=w)  # calcRank: the rank the skills give (activate asserts it never drops)
        t.probe.probe_res_calc_rank(k)
        armor = [(r.choice([0.0, 5.5, 20.0, 31.0]), r.choice([0, 20, 31, 40])) for _ in range(r.randrange(0, 5))]
        body = [(r.choice([0.0, 4.0, 9.5]), r.choice([0, 9, 12])) for _ in range(r.randrange(0, 4))]
        if t.add_mover(k, r.choice([0, 1, 2, 1, 2]), 1 if (mp and k == 1) else r.choice([1, 1, 0]), r.choice([2, 2, 2, 3]), r.randrange(0, 6),
                       r.randrange(0, 40), r.random() < 0.8, armor, body):
            r.choice([clan, inner, inner, clan]).append(k)
        t.set_callsign(k, True)
    t.set_lists(clan, inner)
    set_players(t.o, t.manager, [(n + 1, n, b'Player %d' % n) for n in range(16)])
    for n in range(16):
        t.probe.probe_res_player(n, b'Player %d' % n)
    t.o.u32(t.mplayer + 4, r.choice([0, t.manager]))
    t.o.u32(t.mplayer + 0x3d0, 0)
    t.probe.probe_res_session(t.o.r32(t.mplayer + 4) != 0)
    t.set_interface([(r.randrange(0, 40), r.choice([8, 16, 40]), r.choice([8, 30, 47]), r.randrange(1000))
                     for _ in range(r.randrange(0, 5))])
    if __import__('os').environ.get('MR_DBG'):
        print('round', rnd, 'mp', mp, 'movers', {k: t.movers[t.o.r32(w + 0x64)]['commander'] for w, k in t.warriors.items() if t.o.r32(w + 0x64)}, flush=True)
    t.make_screen_init(False)
    t.set_callbacks(r.random() < 0.6, r.random() < 0.6)
    t.set_mission_over(r.choice([0, 1]))
    guarded(t, lambda: t.activate('activate'))
    for _ in range(r.randrange(0, 4)):
        t.put('ticks', r.randrange(1000, 3000))
        guarded(t, lambda: t.do_call(6, what='display after activate'))
    t.free_init()
    if __import__('os').environ.get('MR_DBG'):
        print('  heap', hex(t.o.heap_next - 0x10000000), flush=True)


def compare_callbacks(t, r):
    o = t.o
    a, b = o.alloc(0x1c), o.alloc(0x1c)
    for kind, addr, off in ((0, COMPARE_PILOTS, 0x18), (1, COMPARE_COMMANDERS, 4)):
        for x, y in [(0, 0), (1, 2), (2, 1), (-5, 3), (7, -7), (2 ** 31 - 1, -2 ** 31)] + \
                [(r.randrange(-100, 100), r.randrange(-100, 100)) for _ in range(20)]:
            o.write(a, bytes(0x1c))
            o.write(b, bytes(0x1c))
            o.u32(a + off, u(x))
            o.u32(b + off, u(y))
            want = s32(o.call(addr, stack_args=(a, b)))
            got = t.probe.probe_res_compare(kind, x, y)
            if got != want:
                raise Fail(f'{"ComparePilots" if kind == 0 else "CompareCommanders"}({x}, {y}): port {got}, original {want}')
            t.calls += 1


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    activate = '--activate' in sys.argv
    rounds = int(args[0]) if args else (18 if activate else 40)  # (the original's heap is 16 MB; a round of init takes 0.6)
    r = random.Random(int(args[1]) if len(args) > 1 else 188)
    t = Results()
    t.calls = 0
    try:
        if activate:
            for rnd in range(3):
                run_init_round(t, r, rnd)
            for rnd in range(rounds):
                run_activate_round(t, r, rnd)
        else:
            compare_callbacks(t, r)
            for rnd in range(rounds):
                run_round(t, r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    what = 'init and activate' if activate else 'the drawing and events'
    finish(True, f'OK: the mission results screen ({what}), {t.calls} calls in {rounds} rounds, against the original')


if __name__ == '__main__':
    main()
