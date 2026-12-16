"""TacticalMap's part 1 against the original x86 (docs/tacmap.md, MC1-182): the constructor, destroy, resize, enter and
leave, the coordinate conversions (worldToTacMap, tacMapToWorld, positionOnMap), the scroll (scrollMap,
setScrollMapPosition, centerOnObject), toggleZoom, GetVideoRect, HideMe, handleChatMessage, activateArtillery, the
four scroll buttons' callbacks and TMCZoomIn and TMCZoomOut.

    .venv/bin/python tests/differential/test_tacmap.py [steps] [seed]

A map is loaded on both sides (terrain.py's, for the ground's height), then each step sets the same random map on
both: its zoom, scroll, size and scales, its buttons, windows and ports (each present or not), theInterface's step and
edge wait, the eye, the sound system and its radio movie, the turn. The original's map is raw memory over the exe's
own vtable (+0x38, +0x3c and +0xc stood in for with scripted answers, +0x40 logged); each child is a block over a
vtable of stubs that log what the map calls of it (delete, destroy, draw, handleEvent, ShowGUIWindow); the port's
children are spies that log the same. The timers (AddTimer, RemoveTimer) are modelled from the original's calls and
compared with the port's timer table, the samples (0x73a6f0) with the port's, the radio movie's stop and delete and
VideoWindow::SetStar by their logs.

After each call: what the function returned (the vectors and the rectangle), the map's fields, every button's disabled
and pushed words, the artillery buttons' armed words, which pointers are left, the logs, the timers and the samples.
"""
import ctypes
import math
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from fastfiles import FAST_FILES, FF_INIT, MAX_FAST_FILES, archives  # noqa: E402
from winfiles import fst_entries  # noqa: E402
from terrain import RESERVE, SYSTEM_HEAP_SIZE, Fail, Terrains, bits, f32, s32  # noqa: E402

I32, P = ctypes.c_int32, ctypes.c_void_p
PI32 = ctypes.POINTER(I32)

# TacticalMap and the calls it makes.
CTOR, DESTROY, RESIZE, ENTER, LEAVE = 0x007404d0, 0x00742120, 0x00740590, 0x007405a0, 0x007405b0
WORLD_TO_TAC, TAC_TO_WORLD, POSITION_ON_MAP = 0x007436d0, 0x007437d0, 0x00747600
SCROLL_MAP, SET_SCROLL, CENTER, TOGGLE_ZOOM, VIDEO_RECT = 0x00745500, 0x00745600, 0x007454c0, 0x007475e0, 0x00745770
HIDE_ME, CHAT_MESSAGE, ARTILLERY = 0x00745d50, 0x007476e0, 0x00747790
TMC = (0x0073edf0, 0x0073eed0, 0x0073efb0, 0x0073f090)  # Up, Left, Down, Right
ZOOM_IN, ZOOM_OUT = 0x0073f170, 0x0073f340
ADD_TIMER, REMOVE_TIMER, PLAY_SAMPLE, SET_STAR = 0x00615530, 0x006155f0, 0x0073a6f0, 0x007403f0
IS_SELECTED, ANY_SELECTED, JUMPER_SELECTED = 0x006d0790, 0x006d2f70, 0x006d2c00
VIDEO_DRAW, VIDEO_DISPLAY = 0x00740170, 0x00740390
SET_ID, FIND_PART, GUI_HEAP, ART_PATH = 0x007465e0, 0x0068e720, 0x007aae78, 0x007ab080
APORT_VTABLE = 0x0077aa20
SET_DATA_MODE, UPDATE_ORDERS, SCENARIO_TIME = 0x00747570, 0x00747410, 0x007f09c4
CHAT_HANDLE, PORT_DTOR, PORT_DELETE, HEAP_FREE_FN = 0x00618700, 0x0060c460, 0x0060c420, 0x00648230
MAP_VTABLE = 0x00784280
SENTINEL = 0x7a7a7a7a
REMOVE_TIMERS, APPLICATION = 0x00615640, 0x007aae80
# Globals.
THE_INTERFACE, LAND, TURN, EYE, SOUND_SYSTEM, LINE_FONT, MPLAYER = (0x007ab1dc, 0x00809f64, 0x007f09c0, 0x007f0918,
                                                                     0x00809454, 0x007aa824, 0x007a9e2c)
TERRAIN_TACMAP, TYPE_STRING, STATUS_STRING = 0x00809ef4, 0x0080a3c8, 0x0080a3b8

# The children, by id: the offsets in the map (the probe's table), 0..34 objects, 40..49 ports.
OBJECT_OFFSETS = [0x74c + 4 * i for i in range(4)] + [0x760 + 4 * i for i in range(8)] + \
    [0x780 + 4 * i for i in range(4)] + [0x790, 0x794, 0x7b4, 0x7b8, 0x744, 0x7bc, 0x73c, 0x740, 0x75c, 0x798, 0x79c,
                                         0x7a0, 0x7a4, 0x7a8, 0x7ac, 0x7b0, 0x584, 0x588, 0x58c]
PORT_OFFSETS = [0x55c, 0x560, 0x564, 0x568, 0x56c, 0x570, 0x574, 0x578, 0x57c, 0x580]
N_OBJECTS, N_PORTS = len(OBJECT_OFFSETS), len(PORT_OFFSETS)
EDGE_RNG = random.Random(412)  # (its own, so the main sequence's draws stay as they were)
BUTTONS = 18   # ids 0..17 are aButtons, 0..11 aToolButtons
SIGNATURES = {
    'probe_tmap_stop_clears': ([I32], None), 'probe_tmap_iface': ([I32, I32], None), 'probe_tmap_answers': ([I32, I32, I32, I32, ctypes.c_float], None),
    'probe_tmap_btn': ([I32, I32, I32, I32], None),
    'probe_tmap_art_fast': ([ctypes.c_char_p], I32), 'probe_tmap_artpath': ([ctypes.c_char_p], None),
    'probe_tmap_setid_world': ([I32, I32, I32, I32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_tmap_setid_call': ([I32], None), 'probe_tmap_setid_release': ([], None),
    'probe_tmap_setid_out': ([PI32, I32, ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_tmap_video_setup': ([PI32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, I32, ctypes.c_char_p], None),
    'probe_tmap_video': ([I32], None), 'probe_tmap_video_out': ([PI32, ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_tmap_setup': ([PI32, PI32, PI32, I32, I32, PI32, I32, I32], None),
    'probe_tmap_script': ([I32] * 5, None), 'probe_tmap_state': ([PI32], I32), 'probe_tmap_strings': ([I32], None),
    'probe_tmap_log': ([PI32], I32), 'probe_tmap_pilot_icon': ([], I32), 'probe_tmap_timers': ([PI32], I32), 'probe_tmap_clear_timers': ([], None),
    'probe_tmap_vector': ([I32, PI32, PI32], None), 'probe_tmap_call': ([I32, I32, I32, PI32], None),
    'probe_tmap_font': ([I32, I32, I32, PI32], None), 'probe_tmap_samples': ([PI32], I32),
    'probe_tmap_release': ([], None), 'probe_tmap_ctor': ([PI32], I32), 'probe_tmap_arm': ([I32, I32], None),
}


def fbits(v):
    return struct.unpack('<i', struct.pack('<f', v))[0]


class Tac(Terrains):
    def __init__(self, rng):
        super().__init__()
        self.rng = rng
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen = {}
        self.log, self.samples, self.timers = [], [], []
        self.ids = {}
        self.pool = {}  # (the children's blocks, made once)
        # The vtables: the map's (the exe's, with five slots stood in for) and the children's (all stubs).
        self.map_vt = o.alloc(0x180)
        o.write(self.map_vt, o.read(MAP_VTABLE, 0x180))
        self.child_vt, self.movie_vt = o.alloc(0x180), o.alloc(0x180)
        self.scripts = {}
        self.fill(self.child_vt, 0x180)
        self.fill(self.movie_vt, 0x180)
        o.stub_import(self.child_vt + 0x0, lambda o_: self.note(0), 4)
        o.stub_import(self.child_vt + 0x4, lambda o_: self.note(4), 0)
        o.stub_import(self.child_vt + 0x8, lambda o_: self.note(8), 0)
        o.stub_import(self.child_vt + 0xc, lambda o_: self.script('w'), 0)
        o.stub_import(self.child_vt + 0x10, lambda o_: self.script('h'), 0)
        o.stub_import(self.child_vt + 0x38, lambda o_: self.script('gx'), 0)
        o.stub_import(self.child_vt + 0x3c, lambda o_: self.script('gy'), 0)
        o.stub_import(self.child_vt + 0x1c, lambda o_: self.note(0x1c, s32(o_.arg(0)), s32(o_.arg(1))), 12)
        o.stub_import(self.child_vt + 0x20, lambda o_: self.note(0x20, s32(o_.arg(0)), s32(o_.arg(1))), 8)
        o.stub_import(self.child_vt + 0x40, lambda o_: self.note(0x40), 0)
        o.stub_import(self.child_vt + 0x54, lambda o_: self.note(0x54, o.r32(o.arg(0)), o.read(o.arg(0) + 0xe, 1)[0]), 4)
        o.stub_import(self.child_vt + 0xfc, lambda o_: self.note(0xfc, s32(o.arg(0))), 4)
        # The movie's: stop (+0x134) and delete (+0).
        def stop(o_):
            self.log.append((0x134, 98, 0, 0))
            if self.stop_clears:
                o.u32(self.radio + 0x98, 0)
            return 0
        o.stub_import(self.movie_vt + 0x134, stop, 0)
        o.stub_import(self.movie_vt + 0x0, lambda o_: self.log.append((0, 98, 0, 0)) or 0, 4)
        o.stub_import(self.map_vt + 0x38, lambda o_: self.map_script['gx'], 0)
        o.stub_import(self.map_vt + 0x3c, lambda o_: self.map_script['gy'], 0)
        o.stub_import(self.map_vt + 0xc, lambda o_: self.map_script['w'], 0)
        o.stub_import(self.map_vt + 0x40, lambda o_: self.log.append((0x40, 99, 0, 0)) or 0, 0)
        o.stub_function(ADD_TIMER, self.add_timer, 0x18)
        o.stub_function(REMOVE_TIMER, self.remove_timer, 8)
        o.stub_function(PLAY_SAMPLE, lambda o_: self.samples.append(o.arg(0)) or 0, 0x14)
        # The star's world: the pilot (+4 callsign, +0x64 vehicle), the vehicle (+0xc part id; setSelected +0xfc and
        # getPosition +0x6c stubs) and the interface the original writes the pilot's icon slot through (+0x30).
        self.answers = dict(selected=0, any=0, jumper=0)
        o.stub_function(IS_SELECTED, lambda o_: self.answers['selected'], 4)
        o.stub_function(ANY_SELECTED, lambda o_: self.answers['any'], 4)
        o.stub_function(JUMPER_SELECTED, lambda o_: self.answers['jumper'], 0)
        self.vehicle_vt = o.alloc(0x200)
        self.fill(self.vehicle_vt, 0x200)
        o.stub_import(self.vehicle_vt + 0xfc, lambda o_: self.log.append((0xfc, 60, s32(o_.arg(0)), 0)) or 0, 4)
        self.star_position = o.alloc(16)
        o.stub_import(self.vehicle_vt + 0x6c, lambda o_: self.star_position, 4)
        self.vehicle, self.pilot, self.callsign = o.alloc(0x40), o.alloc(0x80), o.alloc(8)
        o.write(self.callsign, bytes(8))
        o.u32(self.vehicle, self.vehicle_vt)
        o.u32(self.pilot + 4, self.callsign)
        o.u32(self.pilot + 0x64, self.vehicle)
        self.icon_obj, self.icon_idx = o.alloc(0x540), o.alloc(8)
        o.u32(self.icon_idx + 4, 0x40)  # (the slot: the object's +0x4b8, then this offset)
        o.u32(self.icon_obj + 0x4ac, self.icon_idx)
        o.stub_function(CHAT_HANDLE, lambda o_: 0, 8)
        o.stub_function(REMOVE_TIMERS, lambda o_: 0, 4)
        self.app = o.alloc(0x1000)
        o.u32(APPLICATION, self.app)
        o.stub_function(PORT_DTOR, lambda o_: self.log.append((0, self.ids[o_.ecx], 0, 0)) or 0)
        o.stub_function(PORT_DELETE, lambda o_: 0, 0)  # (cdecl: the caller pops)
        self.port_vt = o.alloc(0x20)
        o.stub_import(self.port_vt + 4, lambda o_: self.log.append((4, self.ids[o_.ecx], 0, 0)) or 0, 0)
        self.map_script = dict(gx=0, gy=0, w=0)
        self.map = o.alloc(0x940)
        self.interface = o.alloc(0x100)
        self.eye_block = o.alloc(0x100)
        self.sound, self.radio = o.alloc(0x300), o.alloc(0xb0)
        self.font = o.alloc(0x40)
        self.pane, self.window, self.object = o.alloc(0x20), o.alloc(0x20), o.alloc(0x40)
        self.position = o.alloc(0x40)
        self.object_vt = o.alloc(0x200)
        self.fill(self.object_vt, 0x200)
        o.stub_import(self.object_vt + 0x16c, lambda o_: self.position, 0)
        o.u32(self.object, self.object_vt)
        self.movie = o.alloc(0x40)
        o.u32(self.movie, self.movie_vt)

    def call(self, addr, ecx=0, args=()):
        try:
            return super().call(addr, ecx=ecx, args=args)
        except Exception as e:
            from unicorn.x86_const import UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EIP, UC_X86_REG_ESI
            eip = self.o.uc.reg_read(UC_X86_REG_EIP)
            edi, esi = self.o.uc.reg_read(UC_X86_REG_EDI), self.o.uc.reg_read(UC_X86_REG_ESI)
            raise Fail(f'calling {addr:#x}: {e} at eip {eip:#x} (edi {edi:#x}, esi {esi:#x}, ebx {self.o.uc.reg_read(UC_X86_REG_EBX):#x}, map {self.map:#x}, +0x570: {[hex(self.o.r32(self.map + 0x570 + 4 * i)) for i in range(8)]})')

    def block(self, key, size):
        if key not in self.pool:
            self.pool[key] = self.o.alloc(size)
        return self.pool[key]

    def fill(self, vtable, size):
        """A vtable of one stub that fails: a virtual the map should not call."""
        def fn(o):
            raise Fail(f'the original called a virtual of {self.ids.get(o.ecx, hex(o.ecx))} it should not')
        slot = self.o.alloc(4)
        self.o.stub_import(slot, fn, 0)
        stub = self.o.r32(slot)
        for at in range(0, size, 4):
            self.o.u32(vtable + at, stub)

    def note(self, code, a=0, b=0):
        self.log.append((code, self.ids[self.o.ecx], a, b))
        return 0

    def script(self, name):
        return self.scripts[self.ids[self.o.ecx]][name]

    def add_timer(self, o):
        obj, ident, interval, event, param, scenario = (o.arg(i) for i in range(6))
        self.timers.append((int(obj == self.map), ident & 0xffff, interval, event, param, scenario))
        return 0

    def remove_timer(self, o):
        obj, ident = o.arg(0), o.arg(1) & 0xffff
        self.timers = [t for t in self.timers if not (t[0] == int(obj == self.map) and t[1] == ident)]
        return 0

    # One random map on both sides.
    def make(self, rng, fresh_strings):
        o, p = self.o, self.probe
        self.log.clear()
        self.samples.clear()
        self.timers.clear()
        zoom = rng.choice((1, 1, 2, 4, 8))
        width = rng.choice((100000, 4000, 640, 300, rng.randrange(150, 3000)))
        height = rng.choice((100000, 3000, 480, 300, rng.randrange(150, 3000)))
        self.fields = dict(
            scale=f32(rng.choice((1.0, 0.5, 2.0, 7.3, rng.uniform(0.1, 60.0)))),
            f510=rng.choice((0, 100, 128, 300, rng.randrange(0, 2000))),
            base=f32(rng.choice((130.0, 260.0, 1.0, rng.uniform(1, 500)))),
            zoom=zoom, sx=rng.choice((0, 5, 50, -20, rng.randrange(-300, 3000))),
            sy=rng.choice((0, 5, 50, -20, rng.randrange(-300, 3000))), f530=rng.choice((0, 20, 100, -5)),
            w=width, h=height, hidden=rng.choice((0, 0, -1, 1)), slide=rng.choice((0, 0, 0, 7, -30)),
            savedx=rng.choice((0, -50, 20, 200)), savedy=rng.choice((0, 15, -40)),
            f7c0=rng.choice((0, -1)), f7c4=rng.choice((0, 1, 3, 3, 5)),
            gx=rng.choice((0, 10, -90, 300, rng.randrange(-200, 700))), gy=rng.choice((0, 50, -20, rng.randrange(-100, 500))),
            gw=rng.choice((0, 160, 200, rng.randrange(1, 400))), turn=rng.choice((0, 1, 2, 5, 40)),
            mplayer=rng.choice((0, 1)), step=rng.choice((1, 4, 8, 16, rng.randrange(-20, 40))),
            edge=rng.choice((0, 100, 250, 17, rng.randrange(-100, 1000))))
        f = self.fields
        self.map_script = dict(gx=f['gx'], gy=f['gy'], w=f['gw'])
        present = [int(rng.random() < 0.9) for _ in range(N_OBJECTS)]
        ports = [int(rng.random() < 0.8) for _ in range(N_PORTS)]
        if rng.random() < 0.5:
            present = [1] * N_OBJECTS
        if rng.random() < 0.5:
            ports = [1] * N_PORTS
        self.present, self.ports = present, ports
        self.with_eye = rng.random() < 0.85
        reach = 150 * f['scale']  # (so the map point is near the map, and setScrollMapPosition's loop short)
        self.eye = [f32(rng.uniform(-reach, reach)), f32(rng.uniform(-reach, reach)), f32(rng.uniform(0, 800))]
        self.with_sound = int(rng.random() < 0.9)
        self.movie_bits = rng.choice((0, 1, 3, 3))  # (the video window's movie without the radio's is a null read)
        if getattr(self, 'star_alone', False) and EDGE_RNG.random() < 0.4:
            self.movie_bits = 2  # (a star without the radio's movie: only the switches' releaseVideoStar reads it so safely)
        self.stop_clears = EDGE_RNG.random() < 0.25  # (the movie's stop leaves the radio's movie word 0: the tests after it)
        self.strings_on = fresh_strings
        self.scripts = {}
        # The original's map.
        o.write(self.map, bytes(0x940))
        o.u32(self.map, self.map_vt)
        self.ids = {self.map: 99}
        o.write(self.map + 0x50c, struct.pack('<f', f['scale']) + struct.pack('<i', f['f510']) +
                struct.pack('<f', f['base']) + struct.pack('<i', zoom) + bytes(4))
        o.write(self.map + 0x520, struct.pack('<ii', f['sx'], f['sy']))
        o.u32(self.map + 0x530, f['f530'] & 0xffffffff)
        o.write(self.map + 0x534, struct.pack('<ii', width, height))
        o.write(self.map + 0x5c, struct.pack('<ii', f['hidden'], f['slide']))
        o.write(self.map + 0x68, struct.pack('<ii', f['savedx'], f['savedy']))
        o.write(self.map + 0x7c0, struct.pack('<ii', f['f7c0'], f['f7c4']))
        for ident, (off, here) in enumerate(zip(OBJECT_OFFSETS, present)):
            addr = 0
            if here:
                addr = self.block(('o', ident), 0x540)
                o.write(addr, bytes(0x540))
                o.u32(addr, self.child_vt)
                self.ids[addr] = ident
                self.scripts[ident] = dict(gx=0, gy=0, w=0, h=0)
            o.u32(self.map + off, addr)
        for k, (off, here) in enumerate(zip(PORT_OFFSETS, ports)):
            addr = 0
            if here:
                addr = self.block(('p', k), 0x20)
                o.write(addr, bytes(0x20))
                o.u32(addr, self.port_vt)
                self.ids[addr] = 40 + k
                if k == 1:
                    o.u32(addr + 0x10, self.pane)
                    o.write(self.pane, struct.pack('<Iiiii', self.window, 0, 0, 1, 1))
                    o.write(self.window, struct.pack('<Iiiii', self.window, 1, 1, 0, 0))
            o.u32(self.map + off, addr)
        # +0x744's (the video window) movie word at +0x4ac, then each button's disabled, pushed, armed words as zero.
        vw = o.r32(self.map + 0x744)
        if vw:
            o.u32(vw + 0x4ac, self.pilot if self.movie_bits & 2 else 0)
        o.write(self.interface, bytes(0x100))
        o.write(self.interface + 0xac, struct.pack('<hh', f['step'], f['edge']))
        o.u32(self.interface + 0x9c, 0x5a5a5a5a)
        o.u32(self.interface + 0x30, self.icon_obj)
        o.u32(self.icon_obj + 0x4b8 + 0x40, SENTINEL)
        o.u32(THE_INTERFACE, self.interface)
        o.u32(TURN, f['turn'])
        o.u32(MPLAYER, self.interface if f['mplayer'] else 0)
        if self.with_eye:
            o.write(self.eye_block + 0xbc, struct.pack('<3f', *self.eye))
        o.u32(EYE, self.eye_block if self.with_eye else 0)
        o.write(self.radio, bytes(0xb0))
        o.write(self.sound, bytes(0x300))
        o.u32(self.sound + 0x264, self.radio)
        o.u32(self.radio + 0x98, self.movie if self.movie_bits & 1 else 0)
        o.u32(self.radio + 0x9c, self.movie if self.movie_bits & 1 else 0)
        o.u32(SOUND_SYSTEM, self.sound if self.with_sound else 0)
        o.u32(TERRAIN_TACMAP, self.map)
        for i in range(5):
            o.u32(TYPE_STRING + 4 * i, 0x1000 + i if fresh_strings else 0)
        for i in range(4):
            o.u32(STATUS_STRING + 4 * i, 0x2000 + i if fresh_strings else 0)
        o.u32(self.map + 0x7cc, 0x3000 if fresh_strings else 0)
        # The port's.
        vals = (I32 * 20)(fbits(f['scale']), f['f510'], fbits(f['base']), zoom, f['sx'], f['sy'], f['f530'], width,
                          height, f['hidden'], f['slide'], f['savedx'], f['savedy'], f['f7c0'], f['f7c4'], f['gx'],
                          f['gy'], f['gw'], f['turn'], f['mplayer'])
        eye = (I32 * 3)(*(fbits(v) for v in self.eye)) if self.with_eye else None
        p.probe_tmap_setup(vals, (I32 * N_OBJECTS)(*present), (I32 * N_PORTS)(*ports), f['step'], f['edge'], eye,
                           self.with_sound, self.movie_bits)
        p.probe_tmap_strings(int(fresh_strings))
        p.probe_tmap_stop_clears(int(self.stop_clears))
        p.probe_tmap_clear_timers()
        self.answer(0, 0, 0, 0x1234, 0.0)

    def answer(self, selected, any_, jumper, part, time):
        """The interface's selection (the port's real, set by probe_tmap_answers; the original's stubbed), the star's part
        id and scenarioTime, on both sides. A unit chosen, or a jumper, is something chosen."""
        any_ = 1 if selected or jumper else any_
        self.answers = dict(selected=selected, any=any_, jumper=jumper)
        self.o.u32(self.vehicle + 0xc, part & 0xffffffff)
        self.o.write(SCENARIO_TIME, struct.pack('<f', time))
        self.probe.probe_tmap_answers(selected, any_, jumper, part, time)

    def script_object(self, ident, rng):
        if ident not in self.scripts:
            return
        s = dict(gx=rng.randrange(-100, 400), gy=rng.randrange(-100, 400), w=rng.randrange(0, 300),
                 h=rng.randrange(0, 300))
        self.scripts[ident] = s
        self.probe.probe_tmap_script(ident, s['gx'], s['gy'], s['w'], s['h'])

    # What the map and its children hold.
    def orig_state(self):
        o = self.o
        m = self.map
        out = []
        out += [o.r32(m + 0x50c), o.r32(m + 0x510), o.r32(m + 0x514)]
        out += [s32(o.r32(m + off)) for off in (0x518, 0x520, 0x524, 0x530, 0x534, 0x538, 0x5c, 0x60, 0x68, 0x6c, 0x7c0,
                                                  0x7c4)]
        for i in range(4):
            a = o.r32(m + 0x74c + 4 * i)
            out.append(s32(o.r32(a + 0x500)) if a else -7)
        for ident in range(BUTTONS):
            a = o.r32(m + OBJECT_OFFSETS[ident])
            if not a:
                out += [-7, -7]
            else:
                out += [s32(o.r32(a + 0x4c0)), s32(o.r32(a + 0x4c8)) if ident < 12 else 0]
        out.append(s32(o.r32(m + 0x808)))
        out += [int(o.r32(TYPE_STRING + 4 * i) != 0) for i in range(5)]
        out += [int(o.r32(STATUS_STRING + 4 * i) != 0) for i in range(4)]
        out.append(s32(o.r32(self.interface + 0x9c)))
        mp = o.r32(m + 0x560)
        out.append(int(o.r32(self.window) != 0) if mp else -7)
        out += [int(o.r32(m + off) != 0) for off in OBJECT_OFFSETS]
        out += [int(o.r32(m + off) != 0) for off in PORT_OFFSETS]
        out.append(int(o.r32(m + 0x7cc) != 0))
        out.append(int(o.r32(self.radio + 0x98) != 0))
        out.append(int(o.r32(self.radio + 0x9c) != 0))
        for ident in (27, 28, 29):
            a = o.r32(m + OBJECT_OFFSETS[ident])
            out.append(s32(o.r32(a + 0x4c8)) if a else -7)
        mode = o.read(m + 0x800, 1)[0]
        out.append(mode - 256 if mode >= 128 else mode)
        out.append(s32(o.r32(m + 0x804)))
        vw = o.r32(m + 0x744)
        out.append(int(o.r32(vw + 0x4ac) != 0) if vw else -7)
        out.append(s32(o.r32(vw + 0x4c4)) if vw else -7)
        out.append(s32(o.r32(self.interface + 0xa0)))
        out.append(s32(o.r32(self.interface + 0x18)))
        out.append(int(o.r32(m + 0x748) != 0))
        out.append(s32(o.r32(vw + 0x4c0)) if vw else -7)
        return out

    def port_state(self):
        out = (I32 * 256)()
        n = self.probe.probe_tmap_state(out)
        return [v & 0xffffffff if i < 3 else v for i, v in enumerate(out[:n])]

    def compare(self, what):
        orig = [v & 0xffffffff if i < 3 else v for i, v in enumerate(self.orig_state())]
        port = self.port_state()
        if orig != port:
            k = next(i for i in range(len(orig)) if orig[i] != port[i])
            raise Fail(f'{what}: the state differs at word {k}: original {orig[k]:#x}, port {port[k]:#x}\n'
                       f'  original {orig}\n  port     {port}')
        out = (I32 * 4096)()
        n = self.probe.probe_tmap_log(out)
        plog = [tuple(out[i:i + 4]) for i in range(0, n, 4)]
        plog = [e for e in plog if not (getattr(self, 'drop_port_destroys', False) and e[0] == 4 and 46 <= e[1] <= 49)]
        slot = s32(self.o.r32(self.icon_obj + 0x4b8 + 0x40))
        if slot != self.probe.probe_tmap_pilot_icon():
            raise Fail(f'{what}: the pilot icon slot: original {slot:#x}, port {self.probe.probe_tmap_pilot_icon():#x}')
        if plog != self.log:
            raise Fail(f'{what}: the virtual calls: original {self.log}, port {plog}')
        out = (I32 * 64)()
        n = self.probe.probe_tmap_samples(out)
        if list(out[:n]) != [s32(v) for v in self.samples]:
            raise Fail(f'{what}: the samples: original {self.samples}, port {list(out[:n])}')
        out = (I32 * 256)()
        n = self.probe.probe_tmap_timers(out)
        count = out[0]
        port_timers = [tuple(out[1 + 6 * i:7 + 6 * i]) for i in range(count)]
        model = [(a, b, s32(c), s32(d), s32(e), s32(f)) for a, b, c, d, e, f in self.timers]
        if sorted(port_timers) != sorted(model):
            raise Fail(f'{what}: the timers: original {model}, port {port_timers}')

    def vector(self, fn, addr, args, what):
        o, p = self.o, self.probe
        v = o.alloc(12)
        o.write(v, struct.pack('<3f', *args[:3]))
        keep = args[3] if len(args) > 3 else 0
        res = o.alloc(12)
        if fn == 3:
            self.call(POSITION_ON_MAP, ecx=self.map, args=(res, *(bits(a) for a in args[:3])))
        else:
            self.call(addr, ecx=self.map, args=(v, keep & 0xffffffff))
        orig = struct.unpack('<3I', o.read(res if fn == 3 else v, 12))
        out = (I32 * 3)()
        p.probe_tmap_vector(fn, (I32 * 4)(*(fbits(a) for a in args[:3]), keep), out)
        port = tuple(v & 0xffffffff for v in out)
        return orig, port


def terminates(f, x, y):
    """Whether setScrollMapPosition's loop (0x74565b) ends: both scrolls in range within a bound, the step as
    the original's (toward the point from the old scroll)."""
    w, h, zoom, step = f['w'], f['h'], f['zoom'], f['step']
    old_x, old_y = f['sx'], f['sy']
    sx = -step if x > old_x else step
    sy = -step if y > old_y else step
    a, b = x, y
    done_x = done_y = False
    for _ in range(5000):
        if done_x and done_y:
            return True
        hw, hh = w >> 1, h >> 1
        qw, qh = int(hw / zoom), int(hh / zoom)
        left, right = a - qw + hw, qw - hw + w + a
        top, bottom = b - qh + hh, qh - hh + h + b
        if 0 <= left <= w - 1 and 0 <= right <= w - 1:
            done_x = True
        else:
            a += sx
        if 0 <= top <= h - 1 and 0 <= bottom <= h - 1:
            done_y = True
        else:
            b += sy
    return False


def run_ctor(t):
    o, p = t.o, t.probe
    o.write(t.map, bytes([0xcc]) * 0x940)
    heap = (o.read(t.sys_orig, 0x40), o.read(RESERVE, SYSTEM_HEAP_SIZE))  # (the constructor's strings are the heap's)
    saved = o.stubs.pop(CTOR)  # (terrain.py stands in for the constructor: Terrain::init's)
    t.call(CTOR, ecx=t.map)
    o.stubs[CTOR] = saved
    snapshot = [o.r32(t.map + off) for off in (0x7cc,)]
    out = (I32 * 64)()
    n = p.probe_tmap_ctor(out)
    r = o.r32
    m = t.map
    nz = lambda off: int(r(m + off) != 0)  # noqa: E731
    orig = [s32(r(m + 0x558))] + [nz(off) for off in (0x55c, 0x560, 0x564, 0x568, 0x56c, 0x570, 0x744, 0x798, 0x79c)] + \
        [nz(0x760 + 4 * i) for i in range(8)] + [nz(0x780 + 4 * i) for i in range(6)] + \
        [nz(0x7e8), nz(0x73c), nz(0x740), nz(0x7f4), nz(0x7ac), nz(0x7b0), s32(r(m + 0x7fc)), s32(r(m + 0x808)),
         s32(r(m + 0x80c)), nz(0x7b4), nz(0x7b8), nz(0x7bc), s32(r(m + 0x7f8))]
    if orig != list(out[:n]):
        raise Fail(f'the constructor: original {orig}, port {list(out[:n])}')
    o.write(t.sys_orig, heap[0])
    o.write(RESERVE, heap[1])


def video_font(rng):
    """A font table in the line font's format: the letters A to H, each with strokes of both kinds (0 ends the table)."""
    data = bytearray()
    for letter in b'ABCDEFGH':
        data += bytes([letter, 8, 10])
        for _ in range(rng.randrange(1, 4)):
            data += bytes([rng.choice((1, 2))]) + bytes(rng.randrange(0, 12 if True else 256) for _ in range(4))
        data += b'\0'
    data += b'\0'
    return bytes(data)


def video_round(t, rng, fn):
    """VideoWindow::draw (0x740170) and display (0x740390) on both sides over a 32 by 32 canvas (random bytes), the
    map's 64 by 64 frame, the star (or none) at a random world point, and the line font in the font's format: the
    state words, the font's fields, the pixels and the pilot icon slot compared."""
    o, p = t.o, t.probe
    f = t.fields
    if not t.with_sound:
        return
    if not hasattr(t, 'vw'):
        t.vw_vt = o.alloc(0x180)
        t.fill(t.vw_vt, 0x180)
        t.vscript = dict(gx=0, gy=0, w=0)
        o.stub_import(t.vw_vt + 0x0c, lambda o_: t.vscript['w'], 0)
        o.stub_import(t.vw_vt + 0x38, lambda o_: t.vscript['gx'], 0)
        o.stub_import(t.vw_vt + 0x3c, lambda o_: t.vscript['gy'], 0)
        t.vw, t.vcanvas, t.vbg = o.alloc(0x4d0), o.alloc(32 * 32), o.alloc(32 * 32)
        t.vwin, t.vpane, t.vport = o.alloc(0x20), o.alloc(0x20), o.alloc(0x40)
        t.bwin, t.bpane, t.bport = o.alloc(0x20), o.alloc(0x20), o.alloc(0x40)
        t.mframe, t.mwin, t.mpane = o.alloc(64 * 64), o.alloc(0x20), o.alloc(0x20)
        t.vfont, t.vfont_data, t.vcallsign = o.alloc(0x440), o.alloc(0x2000), o.alloc(16)
        o.write(t.vwin, struct.pack('<IiiII', t.vcanvas, 31, 31, 0, 0))
        o.write(t.vpane, struct.pack('<Iiiii', t.vwin, 0, 0, 31, 31))
        o.u32(t.vport + 0x10, t.vpane)
        o.write(t.bwin, struct.pack('<IiiII', t.vbg, 31, 31, 0, 0))
        o.write(t.bpane, struct.pack('<Iiiii', t.bwin, 0, 0, 31, 31))
        o.u32(t.bport + 0x10, t.bpane)
        o.write(t.mwin, struct.pack('<IiiII', t.mframe, 63, 63, 0, 0))
        o.write(t.mpane, struct.pack('<Iiiii', t.mwin, 0, 0, 63, 63))
        o.stub_import(t.map_vt + 0x24, lambda o_: t.mpane, 0)
        o.u32(t.pilot + 4, t.vcallsign)
    star, background = rng.choice((0, 1, 1)), rng.choice((0, 1))
    half = t.half()
    pos = [f32(rng.uniform(-half, half)), f32(rng.uniform(-half, half)), f32(rng.uniform(-50, 600))]
    now = f32(rng.choice((0.0, 1.5, rng.uniform(0, 100))))
    shown = f32(now - rng.choice((0.0, 0.3, 0.5, 0.51, 0.7, 2.0, -1.0)))
    blink = rng.choice((0, -1))
    if NAN_RNG.random() < 0.1:  # the blink timer and the box take a NaN as past and outside (0x7401a3, 0x7402da, 0x7402fd)
        shown = math.nan
    if NAN_RNG.random() < 0.1:
        pos[NAN_RNG.randrange(2)] = math.nan
    anchor = [f32(rng.uniform(0, 200)), f32(rng.uniform(0, 200))]
    pilot_xy = [f32(rng.uniform(0, 200)), f32(rng.uniform(0, 200))]
    gx, gy, w = rng.randrange(-20, 200), rng.randrange(-20, 200), rng.choice((0, 5, 20, 31, 32, 60, 200))
    canvas = bytes(rng.randrange(256) for _ in range(32 * 32))
    bg = bytes(rng.randrange(256) for _ in range(32 * 32))
    mframe = bytes(rng.randrange(256) for _ in range(64 * 64))
    font = video_font(rng)
    text = bytes(rng.choice(b'ABCDEFGH') for _ in range(rng.randrange(0, 6)))
    scale, scaled, color, fx, fy = f32(rng.uniform(0.5, 3)), rng.choice((0, 1)), rng.randrange(256), rng.randrange(-5, 40), rng.randrange(-5, 40)
    part = rng.randrange(0, 400)
    t.answer(0, 0, 0, part, now)
    t.vscript.update(gx=gx, gy=gy, w=w)
    # The original's side.
    o.write(t.vcanvas, canvas)
    o.write(t.vbg, bg)
    o.write(t.mframe, mframe)
    o.write(t.vfont_data, font + bytes(0x2000 - len(font)))
    o.write(t.vfont, struct.pack('<iiIBxxxfiiI', fx, fy, color, 0, scale, 0, scaled, t.vfont_data) + b'\xff' * 0x400)
    o.write(t.vcallsign, text + bytes(16 - len(text)))
    o.write(t.star_position, struct.pack('<fff', *pos))
    o.write(t.vw, bytes(0x4d0))
    o.u32(t.vw, t.vw_vt)
    o.u32(t.vw + 0x478, t.bport if background else 0)
    o.u32(t.vw + 0x498, t.vport)
    o.u32(t.vw + 0x4ac, t.pilot if star else 0)
    o.write(t.vw + 0x4b0, struct.pack('<ffffI', *pilot_xy, *anchor, 0))
    o.write(t.vw + 0x4c0, struct.pack('<fi', shown, blink))
    prev_font = o.r32(LINE_FONT)
    o.u32(LINE_FONT, t.vfont)
    o.u32(t.icon_obj + 0x4b8 + 0x40, SENTINEL)
    t.log.clear()
    t.asserts.clear()
    t.call(VIDEO_DRAW if fn == 'vdraw' else VIDEO_DISPLAY, ecx=t.vw)
    asserted = bool(t.asserts)
    out = (I32 * 16)()
    if not asserted:
        o_icon = s32(o.r32(t.icon_obj + 0x4b8 + 0x40))
        o_state = struct.unpack('<iIIIIIi', o.read(t.vw + 0x4ac, 4) + o.read(t.vw + 0x4b0, 24))
        o_font = struct.unpack('<iiIB', o.read(t.vfont, 13)) + struct.unpack('<f', o.read(t.vfont + 0x10, 4)) + \
            struct.unpack('<i', o.read(t.vfont + 0x18, 4))
        o_canvas, o_frame = o.read(t.vcanvas, 1024), o.read(t.mframe, 4096)
    o.u32(LINE_FONT, prev_font)
    if asserted:
        t.seen['video off the map'] = t.seen.get('video off the map', 0) + 1
        return
    v = (I32 * 20)(star, struct.unpack('<I', struct.pack('<f', shown))[0], blink, *(struct.unpack('<I', struct.pack('<f', a))[0] for a in anchor + pilot_xy),
                   gx, gy, w, background, *(struct.unpack('<I', struct.pack('<f', a))[0] for a in pos),
                   struct.unpack('<I', struct.pack('<f', scale))[0], scaled, color, fx, fy)
    p.probe_tmap_video_setup(v, canvas, bg, mframe, font, len(font), text)
    p.probe_tmap_video(0 if fn == 'vdraw' else 1)
    p_state = (I32 * 16)()
    pcanvas, pframe = ctypes.create_string_buffer(1024), ctypes.create_string_buffer(4096)
    p.probe_tmap_video_out(p_state, pcanvas, pframe)
    p_icon = p.probe_tmap_pilot_icon()
    where = f'{fn} star {star} background {background} text {text!r} shown {shown} now {now} blink {blink} gx {gx} gy {gy} w {w}'
    # The port's state words by the original's order: star, pilotX, pilotY, anchorX, anchorY, shownAt, blink.
    port_state = (p_state[0], *(p_state[k] & 0xffffffff for k in range(1, 6)), p_state[6])
    orig_state = (int(o_state[0] != 0), *o_state[1:6], s32(o_state[6]))
    if tuple(port_state) != tuple(orig_state):
        raise Fail(f'{where}: the window\'s state: original {orig_state}, port {tuple(port_state)}')
    port_font = (p_state[7], p_state[8], p_state[9] & 0xffffffff, p_state[10], p_state[11] & 0xffffffff)
    orig_font = (o_font[0], o_font[1], o_font[2], o_font[5], struct.unpack('<I', struct.pack('<f', o_font[4]))[0])
    if port_font != orig_font:
        raise Fail(f'{where}: the font after: original {orig_font}, port {port_font}')
    if pcanvas.raw != o_canvas:
        k = next(i for i in range(1024) if pcanvas.raw[i] != o_canvas[i])
        raise Fail(f'{where}: the canvas differs at {k % 32},{k // 32}: original {o_canvas[k]}, port {pcanvas.raw[k]}')
    if pframe.raw != o_frame:
        k = next(i for i in range(4096) if pframe.raw[i] != o_frame[i])
        raise Fail(f'{where}: the map frame differs at {k % 64},{k // 64}: original {o_frame[k]}, port {pframe.raw[k]}')
    if o_icon != p_icon:
        raise Fail(f'{where}: the pilot icon slot: original {o_icon:#x}, port {p_icon:#x}')
    t.seen[fn + (' star' if star else '')] = t.seen.get(fn + (' star' if star else ''), 0) + 1
    t.answer(0, 0, 0, 0x1234, 0.0)


def setid_round(t, rng):
    """TacticalMap::SetID (0x7465e0) on the game's real files: ART.FST in a second fast file slot on both sides, the
    object (a mech, or a ground vehicle with seats' pilots) found by its part id, the pictures of the first button and
    the pilot ports loaded, the damage shape read into the map's heap block. Compared: the map's state, the virtual
    calls, the four pilot ports' and the button's three pictures (size and a checksum of the bits), the canvas the
    background is copied onto, and the shape's bytes."""
    o, p = t.o, t.probe
    f = t.fields
    if not t.with_sound or not (t.ports[3] and all(t.ports[6:10]) and t.present[27] and t.present[28] and t.present[29]):
        return
    if not hasattr(t, 'art'):
        art_fst = str(archives()['ART.FST'])
        slots = o.alloc(8)
        o.u32(slots, o.r32(o.r32(FAST_FILES)))
        o.u32(FAST_FILES, slots)
        o.u32(MAX_FAST_FILES, 2)
        a, c = s32(t.call(FF_INIT, args=(t.cstr(art_fst),))), p.probe_tmap_art_fast(art_fst.encode())
        if a != c:
            raise SystemExit(f'FAIL: FastFileInit ART.FST: original {a}, port {c}')
        o.write(ART_PATH, b'data\\art\\\0')
        entries = {e[3].lower(): e[2] for e in fst_entries(art_fst)}
        t.art = dict(sizes=entries)
        t.id_obj, t.id_part, t.id_pilot0 = 0, 0, 0
        o.stub_function(FIND_PART, lambda o_: t.id_obj if s32(o_.arg(0)) == t.id_part else 0, 4)
        t.obj_vt = o.alloc(0x200)
        t.fill(t.obj_vt, 0x200)
        o.stub_import(t.obj_vt + 0x10, lambda o_: t.id_type, 0)
        o.stub_import(t.obj_vt + 0x110, lambda o_: t.id_pilot0, 0)
        t.id_type, t.id_pilots, t.id_strings = o.alloc(0x40), [o.alloc(0x20) for _ in range(4)], [o.alloc(16) for _ in range(4)]
        t.id_object, t.id_mapport, t.id_p568 = o.alloc(0x940), o.alloc(0x20), o.alloc(0x20)
        t.id_canvas, t.id_canvas568 = o.alloc(1024), o.alloc(1024)
        t.id_windows = [o.alloc(0x20) for _ in range(4)]
        t.id_ports = [o.alloc(0x20) for _ in range(4)]
        for k in range(4):
            o.u32(t.id_pilots[k] + 8, t.id_strings[k])
    sizes = t.art['sizes']
    kind = rng.choice((2, 3))
    icons = sorted({int(n.split('\\')[-1][7:9]) for n in sizes if n.startswith('data\\art\\mechrep')} if kind == 2 else
                   {0} | {int(n.split('\\')[-1][2:5]) for n in sizes if n.startswith('data\\art\\vr') and n.endswith('.shp')})
    icon = rng.choice(icons)
    shape = (f'mechrep{icon:02d}.shp' if kind == 2 else ('vr106.shp' if icon == 0 else f'vr{icon}.shp'))
    length = sizes.get('data\\art\\' + shape)
    if length is None:
        return
    seats = rng.randrange(0, 5)
    pictures = [f'pilot{rng.randrange(0, 10):02d}.tga' for _ in range(4)]
    part = rng.randrange(0x200, 0x1000)
    mode = rng.choice((0, 1, 2))
    canvas = bytes(rng.randrange(256) for _ in range(1024))
    canvas568 = bytes(rng.randrange(256) for _ in range(1024))
    # Both sides' worlds.
    t.id_part = part
    o.write(t.id_type, bytes(0x40))
    o.u32(t.id_type + 0x28, icon & 0xffffffff)
    for k in range(4):
        o.write(t.id_strings[k], pictures[k].encode() + bytes(16 - len(pictures[k])))
    o.write(t.id_object, bytes(0x940))
    o.u32(t.id_object, t.obj_vt)
    o.u32(t.id_object + 4, kind)
    for k in range(4):
        o.u32(t.id_object + 0x914 + 4 * k, t.id_pilots[k] if kind == 3 and k < seats else 0)
    o.write(t.id_object + 0x924, bytes([seats]))
    t.id_obj, t.id_pilot0 = t.id_object, t.id_pilots[0]
    o.write(t.id_canvas, canvas)
    o.write(t.id_canvas568, canvas568)
    o.write(t.id_mapport + 0x0, bytes(0x20))
    for ptr, buf, win_at in ((t.id_mapport, t.id_canvas, t.id_windows[0]), (t.id_p568, t.id_canvas568, t.id_windows[1])):
        o.write(win_at, struct.pack('<IiiII', buf, 31, 31, 0, 0))
        pane = o.alloc(0x20)
        o.write(pane, struct.pack('<Iiiii', win_at, 0, 0, 31, 31))
        o.write(ptr, bytes(0x20))
        o.u32(ptr + 0x10, pane)
    for k in range(4):
        o.write(t.id_ports[k], bytes(0x20))
        o.u32(t.id_ports[k], APORT_VTABLE)
        o.u32(t.map + 0x574 + 4 * k, t.id_ports[k])
    o.u32(t.map + 0x568, t.id_p568)
    o.u32(t.map + 0x498, t.id_mapport)
    o.u32(t.map + 0x7cc, 0)
    o.u32(t.map + 0x7c4, 1)
    o.write(t.map + 0x800, bytes([mode]))
    buttons = o.r32(t.map + 0x7a0)
    o.write(buttons + 0x4ac, bytes(12))
    packed = b''.join(x.encode() + bytes(16 - len(x)) for x in pictures)
    p.probe_tmap_setid_world(kind, icon, seats, part, packed, canvas, canvas568)
    p.probe_tmap_call(26, mode, 0, (I32 * 8)())
    saved_heap = o.r32(GUI_HEAP)
    o.u32(GUI_HEAP, t.sys_orig)
    heap = (o.read(t.sys_orig, 0x40), o.read(RESERVE, SYSTEM_HEAP_SIZE))
    t.log.clear()
    t.drop_port_destroys = True
    t.call(SET_ID, ecx=t.map, args=(part,))
    p.probe_tmap_setid_call(part)
    out, pcanvas, pshape = (I32 * 32)(), ctypes.create_string_buffer(1024), ctypes.create_string_buffer(length)
    p.probe_tmap_setid_out(out, length, pcanvas, pshape)

    def picture(ptr):
        bitmap = o.r32(ptr + 0xc) if ptr else 0
        if not bitmap:
            return [-1, -1, 0]
        w, h = s32(o.r32(ptr + 4)), s32(o.r32(ptr + 8))
        buf = o.r32(bitmap)
        bits = o.read(buf, w * h)
        digest = 2166136261
        for b in bits:
            digest = ((digest ^ b) * 16777619) & 0xffffffff
        return [w, h, s32(digest)]
    expected = []
    for k in range(4):
        expected += picture(o.r32(t.map + 0x574 + 4 * k))
    for off in (0x4ac, 0x4b0, 0x4b4):
        expected += picture(o.r32(buttons + off))
    where = f'setid kind {kind} icon {icon} seats {seats} pictures {pictures[:max(seats, 1)]} mode {mode} shape {shape}'
    if expected != list(out[:21]):
        raise Fail(f'{where}: the pictures: original {expected}, port {list(out[:21])}')
    block = o.r32(t.map + 0x7cc)
    if not block or o.read(block, length) != pshape.raw:
        raise Fail(f'{where}: the damage shape differs ({length} bytes)')
    if o.read(t.id_canvas, 1024) != pcanvas.raw:
        raise Fail(f'{where}: the copied background differs')
    t.compare(where)
    t.drop_port_destroys = False
    o.write(t.sys_orig, heap[0])
    o.write(RESERVE, heap[1])
    o.u32(GUI_HEAP, saved_heap)
    o.u32(t.map + 0x498, 0)
    p.probe_tmap_setid_release()
    t.seen[f'setid class {kind}'] = t.seen.get(f'setid class {kind}', 0) + 1


def step_call(t, rng, fn):
    f = t.fields
    o, p = t.o, t.probe
    out = (I32 * 8)()
    t.log.clear()
    where = f'{fn} {f}'
    if fn in ('world', 'tac', 'pos'):
        half = t.half()
        if fn == 'world':
            args = (f32(rng.uniform(-half, half)), f32(rng.uniform(-half, half)), f32(rng.uniform(-50, 600)),
                    rng.choice((0, -1)))
            fn_id, addr = 1, WORLD_TO_TAC
        elif fn == 'tac':
            # A map point whose world point is on the map: a scale small enough for the 130 by 130 map.
            args = (f32(rng.uniform(-10, 140)), f32(rng.uniform(-10, 140)), f32(rng.uniform(-50, 600)),
                    rng.choice((0, -1)))
            fn_id, addr = 2, TAC_TO_WORLD
        else:
            args = (f32(rng.uniform(-half, half)), f32(rng.uniform(-half, half)), f32(rng.uniform(-50, 600)), 0)
            if NAN_RNG.random() < 0.15:  # a NaN goes to the map's edge 0 (0x747638, 0x747667)
                k = NAN_RNG.randrange(3)
                args = tuple(math.nan if i == k or k == 2 and i < 2 else a for i, a in enumerate(args))
            fn_id, addr = 3, POSITION_ON_MAP
        t.asserts.clear()
        orig, port = t.vector(fn_id, addr, args, where)
        if t.asserts:
            t.seen['off the map'] = t.seen.get('off the map', 0) + 1
            return
        if orig != port:
            raise Fail(f'{fn} {args}, {where}: original {[struct.unpack("<f", struct.pack("<I", v))[0] for v in orig]},'
                       f' port {[struct.unpack("<f", struct.pack("<I", v))[0] for v in port]}')
        t.seen[fn] = t.seen.get(fn, 0) + 1
        return
    if fn == 'scroll':
        dx, dy = rng.choice((0, 1, -1, 5, -40, rng.randrange(-300, 300))), rng.choice((0, 1, -1, 5, -40, rng.randrange(-300, 300)))
        t.call(SCROLL_MAP, ecx=t.map, args=(dx & 0xffffffff, dy & 0xffffffff))
        p.probe_tmap_call(4, dx, dy, out)
    elif fn == 'setscroll':
        dx = rng.choice((0, f['sx'], rng.randrange(-300, 3000)))
        dy = rng.choice((0, f['sy'], rng.randrange(-300, 3000)))
        if not terminates(f, dx, dy):
            return
        t.call(SET_SCROLL, ecx=t.map, args=(dx & 0xffffffff, dy & 0xffffffff))
        p.probe_tmap_call(5, dx, dy, out)
    elif fn == 'center':
        row, col = rng.randrange(-500, 3000), rng.randrange(-500, 3000)
        o.write(t.position, struct.pack('<9i', 0, row, col, 0, 0, 0, 0, 0, 0))
        t.call(CENTER, ecx=t.map, args=(t.object,))
        p.probe_tmap_call(6, row, col, out)
    elif fn == 'toggle':
        if not t.present[11]:
            return
        t.call(TOGGLE_ZOOM, ecx=t.map)
        p.probe_tmap_call(7, 0, 0, out)
    elif fn == 'videorect':
        if not t.present[20]:
            return
        for ident in (20,):
            t.script_object(ident, rng)
        height, scale, scaled = rng.randrange(0, 40), f32(rng.choice((1.0, 2.0, 0.5))), rng.choice((0, 1))
        o.write(t.font, bytes(0x40))
        o.write(t.font + 0xc, bytes([height]))
        o.write(t.font + 0x10, struct.pack('<f', scale))
        o.u32(t.font + 0x18, scaled)
        o.u32(LINE_FONT, t.font)
        p.probe_tmap_font(height, fbits(scale), scaled, out)
        r = o.alloc(16)
        t.call(VIDEO_RECT, ecx=t.map, args=(r,))
        p.probe_tmap_call(8, 0, 0, out)
        orig = list(struct.unpack('<4i', o.read(r, 16)))
        if orig != list(out[:4]):
            raise Fail(f'GetVideoRect {where}: original {orig}, port {list(out[:4])}')
        fo = (I32 * 4)()
        p.probe_tmap_font(-1, 0, 0, fo)
        orig_font = [o.read(t.font + 0xc, 1)[0], o.r32(t.font + 0x10), o.r32(t.font + 0x18)]
        if orig_font != [fo[0], fo[1] & 0xffffffff, fo[2]]:
            raise Fail(f'GetVideoRect {where}: the font: original {orig_font}, port {list(fo[:3])}')
    elif fn == 'artillery':
        index, on = rng.choice((0, 1, 2, 3, -1, 4, 7)), rng.choice((0, -1, 1))
        for i in range(4):
            if t.present[i]:
                if rng.random() < 0.4:
                    armed = rng.choice((0, -1))
                    o.u32(o.r32(t.map + 0x74c + 4 * i) + 0x500, armed & 0xffffffff)
                    p.probe_tmap_arm(i, armed)
        if 0 <= index <= 3 and not t.present[index]:
            return
        t.call(ARTILLERY, ecx=t.map, args=(index & 0xffffffff, on & 0xffffffff))
        p.probe_tmap_call(9, index, on, out)
    elif fn.startswith('tmc'):
        which = int(fn[3:])
        event = rng.choice((1, 4, 0x13, 0x13, 7, 0))
        wparam = rng.choice((4, 5, 0, 4))
        e = o.alloc(0x30)
        o.write(e, bytes(0x30))
        o.u32(e, event)
        o.u32(e + 0x1c, wparam)
        t.call(TMC[which], args=(t.map, e))
        p.probe_tmap_call(10 + which, event, wparam, out)
        t.compare(f'{fn} {where}')
        t.seen[fn] = t.seen.get(fn, 0) + 1
        return
    elif fn in ('zoomin', 'zoomout'):
        if not (all(t.present[i] for i in (12, 13, 14, 15, 16, 17))) or not t.with_sound or f['zoom'] > 8:
            return
        if not (0 < f['step'] <= 8) or f['w'] < 400 or f['h'] < 400:
            return  # (setScrollMapPosition's loop needs a step that fits the range)
        try:
            t.call(ZOOM_IN if fn == 'zoomin' else ZOOM_OUT)
        except Fail as e:
            if 'did not return' not in str(e):
                raise
            t.seen['zoomloop'] = t.seen.get('zoomloop', 0) + 1  # (the eye's point the scroll loop never reaches)
            return
        p.probe_tmap_call(14 if fn == 'zoomin' else 15, 0, 0, out)
    elif fn == 'hide':
        hide = rng.choice((0, -1, 1))
        if not t.with_sound or (hide != 0 and not t.present[20]):
            return
        t.call(HIDE_ME, ecx=t.map, args=(hide & 0xffffffff,))
        p.probe_tmap_call(16, hide, 0, out)
    elif fn == 'chat':
        if not t.present[21]:
            return
        m = o.alloc(16)
        o.write(m, bytes(16))
        sender = rng.randrange(0, 5)
        t.call(CHAT_MESSAGE, ecx=t.map, args=(sender, m))
        p.probe_tmap_call(17, sender, 0, out)
    elif fn == 'destroy':
        if not t.with_sound and False:
            return
        t.call(DESTROY, ecx=t.map)
        p.probe_tmap_call(18, 0, 0, out)
        if rng.random() < 0.5:  # again, on a map whose parts are gone (the null tests of 0x742120)
            t.call(DESTROY, ecx=t.map)
            p.probe_tmap_call(18, 0, 0, out)
    elif fn == 'setid':
        setid_round(t, rng)
        return
    elif fn in ('vdraw', 'vdisplay'):
        video_round(t, rng, fn)
        return
    elif fn == 'setstar':
        if not (t.present[20]):
            return
        part, selected = rng.randrange(-5, 400), rng.choice((0, 1, -1))
        t.answer(selected, 0, 0, part, f32(rng.choice((0.0, 1.5, 10.0, rng.uniform(0, 5000)))))
        o.u32(t.icon_obj + 0x4b8 + 0x40, SENTINEL)
        star = rng.choice((0, 1))
        vw = o.r32(t.map + 0x744)
        t.call(SET_STAR, ecx=vw, args=(t.pilot if star else 0,))
        p.probe_tmap_call(23, star, 0, out)
        t.answer(0, 0, 0, 0x1234, 0.0)  # (the later steps run at time 0, as part 1's)
    elif fn == 'datamode':
        if not (t.present[27] and t.present[28] and t.present[29]) or not t.with_sound:
            return
        mode, quiet = rng.choice((-1, 0, 1, 2, 3)), rng.choice((0, 1, -1))
        o.write(t.map + 0x800, bytes([rng.choice((0, 1, 2, 255, mode & 0xff))]))
        p.probe_tmap_call(26, o.read(t.map + 0x800, 1)[0], 0, out)  # (the port's mode byte, as set)
        t.call(SET_DATA_MODE, ecx=t.map, args=(mode & 0xff, quiet & 0xffffffff))
        p.probe_tmap_call(24, mode, quiet, out)
    elif fn == 'orders':
        if not all(t.present[i] for i in range(4, 12)):
            return
        picked = rng.choice((0, 0, 3, 0x11, 7))
        orders = [rng.choice((0, 1, 3, 0x11, 7, 9)) for _ in range(8)]
        any_, jumper = rng.choice((0, 1)), rng.choice((0, 1))
        t.answer(0, any_, jumper, 0x1234, 0.0)
        o.u32(t.interface + 0xa0, picked)
        o.u32(t.interface + 0x18, 5)
        p.probe_tmap_iface(0xa0, picked)
        p.probe_tmap_iface(0x18, 5)
        for k in range(8):
            ident = 4 + k
            disabled, pushed = rng.choice((0, 1, -1)), rng.choice((0, 1, -1))
            a = o.r32(t.map + OBJECT_OFFSETS[ident])
            o.u32(a + 0x4c0, disabled & 0xffffffff)
            o.u32(a + 0x4c8, pushed & 0xffffffff)
            o.u32(a + 0x4d8, orders[k])
            p.probe_tmap_btn(ident, disabled, pushed, orders[k])
        t.call(UPDATE_ORDERS, ecx=t.map)
        p.probe_tmap_call(25, 0, 0, out)
        for at in (0xa0, 0x18):  # (the later steps run on part 1's interface: these words zero)
            o.u32(t.interface + at, 0)
            p.probe_tmap_iface(at, 0)
    elif fn == 'misc':
        t.call(RESIZE, ecx=t.map, args=(rng.randrange(0, 100), rng.randrange(0, 100)))
        p.probe_tmap_call(20, 5, 6, out)
        t.call(ENTER, ecx=t.map)
        p.probe_tmap_call(21, 0, 0, out)
        t.compare(f'enter {where}')
        t.call(LEAVE, ecx=t.map)
        p.probe_tmap_call(22, 0, 0, out)
    t.compare(f'{fn} {where}')
    t.seen[fn] = t.seen.get(fn, 0) + 1


NAN_RNG = random.Random(5)  # (its own, so the main sequence's draws stay as they were)
FUNCS = ('world', 'tac', 'pos', 'scroll', 'setscroll', 'center', 'toggle', 'videorect', 'artillery', 'tmc0', 'tmc1',
         'tmc2', 'tmc3', 'zoomin', 'zoomout', 'hide', 'chat', 'misc', 'destroy', 'setstar', 'datamode', 'orders', 'vdraw', 'vdisplay', 'setid')


def main():
    steps = int(sys.argv[1]) if len(sys.argv) > 1 else 2500
    rng = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 182)
    try:
        t = Tac(rng)
        for name in ('Achilles', 'm0506'):
            r = t.load(name)
            if r != 0:
                raise Fail(f'{name}: the map would not load ({r})')
            iface = t.o.r32(THE_INTERFACE)
            made = t.o.r32(TERRAIN_TACMAP)  # (the one Terrain::init made, which Terrain::destroy takes down)
            run_ctor(t)
            for k in range(steps // 2):
                fn = FUNCS[k % len(FUNCS)]
                t.make(rng, False)
                step_call(t, rng, fn)
            t.probe.probe_tmap_release()
            o = t.o
            o.u32(TERRAIN_TACMAP, made)
            o.u32(THE_INTERFACE, iface)
            t.unload(name, True)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    seen = ', '.join(f'{v} {k}' for k, v in sorted(t.seen.items()))
    finish(True, f'OK: {steps} steps ({seen}): the port matched the original')


if __name__ == '__main__':
    main()
