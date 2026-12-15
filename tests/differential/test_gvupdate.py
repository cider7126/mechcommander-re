"""The ground vehicles, part 4 (docs/vehicles.md, MC1-121): GroundVehicle::update (several turns running), onScreen,
render (the draw list compared), closeStatusWindow, getVitalInfo, the two functions they reach, Mover::getProbeEffect
and MechWarrior::getTacOrderQueue, and the title GroundVehicleStatusWindow's draw and display set, against the original x86.

    .venv/bin/python tests/differential/test_gvupdate.py [worlds [steps]]

test_gvnet.py's world (the real map, real pilots with their paths, the vehicles with a type, an appearance, a control
with orders and the vehicle's own dynamics) with test_effects.py's screen (the camera, the draw list). Each round
draws a vehicle's place, flags, status, pilot and way points as test_gvnet.py does, then the world the three read (the
frame, the clock, the hill and warp factors, the mission's sensor shapes and way point markers, the old projection,
drawExtents, the home team) and the vehicle's own fields (the state it is in: disabled, destroyed, ejected, selected,
laying mines, a status chunk to take). Both sides run it, update for 1 to 4 turns, and compare the answer, the mover
(its chunks too), what the appearance was asked (logged), the screen position onScreen leaves, the map's cells, the Fatal
reports, the windows' calls (logged) and everything else the world compares. A round of the title sets a callsign, an
interface name and a side, runs the window's draw or display and compares the title set (and, for display, the color the
port is wiped to). A round of the health bars (MC1-160) runs GVAppearance's or PUAppearance's drawBars on an appearance
whose object is the vehicle, with its box, the weapons' effectiveness, the refit flag and the five armor plates drawn
(each no more than its most), and compares the bar's polygon; the original's vehicle vtable gets getTotalEffectiveness
(+0x274) for it. Vehicles with no armor block are skipped (both sides' getTotalEffectiveness reads through 0).

Stood in for on the original's side: the appearance's update, render, recalcBounds and setTypeId (logged), the window's
setBackColor, draw, addChild and destroy (logged), camera 1, the draw list, the sound; for the title, sprintf (read off
the stack), setTitle, aTitleWindow::draw, aObject::display, aPort::frame and VFX_pane_wipe (logged). The port's: the
appearance and the windows (probe_gvupdate.cpp's, logging the same calls). Not compared: the window made by
openStatusWindow (it needs the interface's art.pak and a screen: tests/test_gvupdate_bounds.cpp runs it with the real
ones, docs/testing.md).
"""
import ctypes
import math
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UC_HOOK_CODE, UcError
from unicorn.x86_const import UC_X86_REG_ESI, UC_X86_REG_ESP  # noqa: E402
from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_EIP  # noqa: E402

import test_effects as fx  # noqa: E402
from fastfiles import s32  # noqa: E402
from original import finish  # noqa: E402
from drawing import TER_PROJECT  # noqa: E402
from terrain import GAME_MAP, LAND, Fail, f32  # noqa: E402
from vfx import SIGNATURES as VFX_SIGNATURES  # noqa: E402
from test_effects import I32, P, U32, U64, PU32, close, fl  # noqa: E402
from test_gvnet import GVNet, NAMES as NET_NAMES  # noqa: E402
from test_mover_paths import PILOT_VEHICLE  # noqa: E402
from test_refit import TMAP_GLOBAL, VEHICLE  # noqa: E402
from test_wchunk import FILE_CTOR, FILE_DELETE, FILE_DTOR, FILE_NEW, FILE_WRITE_STRING  # noqa: E402
from warrior import ORDER_CODE  # noqa: E402

F = ctypes.c_float
PI32 = ctypes.POINTER(ctypes.c_int32)
PU8 = ctypes.POINTER(ctypes.c_uint8)
SIGNATURES = {
    'probe_gu_bars': ([P, ctypes.c_int32, ctypes.POINTER(ctypes.c_float)], None), 'probe_gu_plates': ([P, ctypes.c_char_p], None),
    'probe_gv_armor': ([P, ctypes.c_int32, ctypes.c_float, ctypes.c_int32], None),
    'probe_gv_tail': ([P, ctypes.c_char_p, ctypes.POINTER(U64)], None),
    'probe_gv_set_tail': ([P, ctypes.c_char_p, ctypes.POINTER(U64)], None),
    'probe_gu_objects': ([], None), 'probe_gu_type_set': ([P, ctypes.c_int32, F, F], None), 'probe_gu_made_reset': ([], None), 'probe_gu_clear_smoke': ([P], None),
    'probe_gu_made': ([ctypes.c_int32, ctypes.POINTER(F), PI32], P),
    'probe_gu_swap_vehicle': ([P], None), 'probe_gu_revealed': ([ctypes.c_int32], None),
    'probe_gu_sound': ([ctypes.c_int32, ctypes.c_int32], None),
    'probe_gu_swap_app': ([P], None), 'probe_gu_swap_control': ([P], None),
    'probe_gu_dynamics_link': ([P, P], None), 'probe_gu_control_result': ([ctypes.c_int32], None), 'probe_gu_seen': ([ctypes.c_int32], None),
    'probe_gu_app_get': ([P, PI32], None), 'probe_gu_pu_set': ([PI32, ctypes.c_int32, ctypes.c_int32, ctypes.c_int32], None), 'probe_gu_use_pu': ([P, ctypes.c_int32, P], None),
    'probe_gu_pu_get': ([PI32], None), 'probe_gu_app_sync': ([P, ctypes.c_int32, ctypes.c_int32], None), 'probe_gu_pu_ptr': ([], P),
    'probe_gu_world': ([ctypes.POINTER(F), PI32, PI32], None), 'probe_gu_markers': ([ctypes.c_char_p, ctypes.c_int32], None), 'probe_gu_setup': ([ctypes.c_int32] * 3, None),
    'probe_gu_unhook': ([], None),
    'probe_gu_windows': ([P, ctypes.c_int32, ctypes.c_int32, ctypes.c_int32], None),
    'probe_gu_title': ([P, ctypes.c_int32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int32, ctypes.c_int32, ctypes.c_char_p, PI32], None),
    'probe_gu_turn': ([ctypes.c_int32], None), 'probe_gu_window_address': ([ctypes.c_int32], P), 'probe_gu_windows_get': ([P, PI32], None),
    'probe_gu_log': ([ctypes.POINTER(U64), ctypes.c_int32], ctypes.c_int32),
    'probe_gu_call': ([P, ctypes.c_int32, PI32, ctypes.c_char_p, PU32], ctypes.c_int64),
    'probe_gu_queue': ([P, PI32, PU32], ctypes.c_int32), 'probe_gu_list': ([PU32, ctypes.c_int32], ctypes.c_int32),
    'probe_gu_queue_block': ([ctypes.c_char_p], P), 'probe_gu_smoke': ([], P), 'probe_gu_smoke_get': ([ctypes.POINTER(F)], P),
}
# The original's functions.
UPDATE, ONSCREEN, RENDER, CLOSE, VITAL = 0x0066df10, 0x0066d670, 0x0066ea70, 0x006724b0, 0x006724e0
PROBE_EFFECT, TAC_QUEUE = 0x00687ff0, 0x006a2940
SOUND_SYSTEM = 0x00809454
CREATE_OBJECT, CREATE_PILOT, VT_BIG, OBJECT_LIST = 0x0068dea0, 0x0066dc40, 0x0077c520, 0x007e3718
GU_SLOTS = {0x18: UPDATE, 0x1c: RENDER, 0x4c: ONSCREEN, 0xf4: CLOSE, 0x1cc: VITAL, 0x274: 0x00672520}  # (+0x274 getTotalEffectiveness)
# The title's functions and what they call, and the globals.
GVSW_DISPLAY, GVSW_DRAW = 0x00672740, 0x006727e0
SPRINTF, SET_TITLE, TITLE_DRAW, OBJECT_DISPLAY, PORT_FRAME, PANE_WIPE = 0x0075f973, 0x00619360, 0x00619180, 0x0060f790, 0x0060cbe0, 0x0076f7cc
FRAME_MARK = 0x0badf00d
SCREEN_WINDOW, WAYPOINT_MARKERS, USE_OLD_PROJECT = 0x007ab154, 0x00809440, 0x0080941c
SCENARIO_TIME, HILL, WARP, MINE_WAIT, DRAW_EXTENTS = 0x007f09c4, 0x007de520, 0x007a9e30, 0x008093e0, 0x007dd020
SCENARIO, USE_SOUND = 0x00809404, 0x007a5460
ELLIPSE_ELEMENT, LINE_ELEMENT = 0x007806cc, 0x007806c8
PILOT_WINDOW = 0x1e48
# update's and render's basic blocks (a jump's target and the instruction after a conditional one) are counted as
# they run: the reached ones listed at the end, the others with the reason.
NAMES = ('update', 'onScreen', 'render', 'getProbeEffect', 'getVitalInfo', 'windowTitle', 'closeStatusWindow',
         'getTacOrderQueue', 'GVAppearance::drawBars', 'PUAppearance::drawBars')


def edge_timer(length):
    """A destroyed or disabled vehicle's timer (+0x794) that a frame takes to just above -30 unrounded but to -30.0
    as a float: update's -30 tests (0x66e0c9, 0x66e332) are on the unrounded value. None when no float lands there."""
    if not length > 0.0:
        return None
    bits = struct.unpack('<I', struct.pack('<f', f32(-30.0 + length)))[0]
    for k in range(-8, 9):
        timer = struct.unpack('<f', struct.pack('<I', bits + k))[0]
        left = timer - length
        if left > -30.0 and f32(left) == -30.0:
            return timer
    return None


def blocks_of(asm_lo, asm_hi):
    """The basic blocks of a function from the exe's own disassembly (the repo's analysis-output)."""
    path = Path(__file__).resolve().parents[2] / 'analysis-output' / 'mcx.asm'
    if not path.exists():
        raise SystemExit(f'test_gvupdate.py: no {path} (the exe\'s disassembly, made from the game files)')
    rows = []
    for line in path.read_text().splitlines():
        t = line.split(':', 1)
        if len(t) == 2 and t[0].strip().isalnum():
            try:
                a = int(t[0], 16)
            except ValueError:
                continue
            if asm_lo <= a < asm_hi:
                rows.append((a, t[1].split('\t')[1:]))
    starts, after = {asm_lo}, False
    for k, (a, f) in enumerate(rows):
        text = ' '.join(f).strip()
        op = text.split()[0] if text else ''
        if after:
            starts.add(a)
            after = False
        if op.startswith('j'):
            for w in text.split():
                if w.startswith('0x'):
                    try:
                        t = int(w, 16)
                    except ValueError:
                        continue
                    if asm_lo <= t < asm_hi:
                        starts.add(t)
            if op != 'jmp':
                after = True
    return sorted(starts)


BLOCKS = {'update': (UPDATE, 0x0066ea20), 'onScreen': (ONSCREEN, 0x0066d826), 'render': (RENDER, 0x0066f730),
          'GVAppearance::drawBars': (0x0063c170, 0x0063c480), 'PUAppearance::drawBars': (0x00641320, 0x00641600)}
BLOCK_ADDRS = {name: blocks_of(lo, hi) for name, (lo, hi) in BLOCKS.items()}
COVER = {a: f'{name} {a:#x}' for name, addrs in BLOCK_ADDRS.items() for a in addrs}
# Blocks the rounds do not reach, each with why (the check-in lists them as not checked).
NOT_REACHED = {}
NOT_REACHED[0x66e597] = 'the ground slope exactly 90 degrees (fcom equal): no terrain normal gives it'
NOT_REACHED[0x66e79d] = 'a status chunk\'s cell off the map (Fatal): test_gvupdate_bounds.cpp'
for _a in (0x66ec06, 0x66ecbc, 0x66eda5, 0x66ee5b, 0x66ef2a, 0x66f039, 0x66f1d3, 0x66f3ea, 0x66f642, 0x66f6d7):
    NOT_REACHED[_a] = 'the draw list\'s pool full: Element::operator new stops the game first (Fatal)'
for _a in (0x63c467, 0x6415ef):
    NOT_REACHED[_a] = 'the draw list\'s pool full: Element::operator new stops the game first (Fatal)'
for _a in (0x63c23b, 0x63c240, 0x63c2a5, 0x63c2ad, 0x63c2d2, 0x63c2d5, 0x63c2e6, 0x63c2eb, 0x63c310, 0x63c313,
           0x63c31e, 0x63c323, 0x63c334, 0x6413e6, 0x6413ff, 0x641404, 0x64144b, 0x641450, 0x641475, 0x641478,
           0x641486, 0x64148b, 0x6414b0, 0x6414b3, 0x6414c1):
    NOT_REACHED[_a] = 'drawBars for a class other than a vehicle\'s (3): test_appearance_render.py\'s stand-ins'
NOT_REACHED[0x63c286] = 'canRefit tested again after its test sent 0 away (0x63c266): never taken'
WIDTH, HEIGHT = fx.WIDTH, fx.HEIGHT


class GVUpdate(GVNet):
    mover_count = (6, 8)

    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for table, names in ((fx.SIGNATURES, ('probe_ar_eye', 'probe_fx_camera', 'probe_ar_frame')),
                             (VFX_SIGNATURES, ('probe_vfx_window', 'probe_vfx_pane'))):
            for name in names:
                fn = getattr(p, name)
                fn.argtypes, fn.restype = table[name]
        vt = self.vtables[VEHICLE]
        for slot, fn in GU_SLOTS.items():
            o.u32(vt + slot, fn)
        at = o.code(b'\xc3')  # (isRevealed, slot 0x190: what the round says)
        o.stub_function(at, lambda o: (self.ulog.append((55, self.revealed)), self.revealed)[1], 0)
        o.u32(vt + 0x190, at)
        self.revealed = 0
        o.u32(self.type_vt + 0x14, 0x0066a120)  # (the types' handleDestruction, real on both sides: MC1-217)
        o.stub_function(0x006d05f0, lambda o: 0, 4)  # (InterfaceObject::RemoveMech)
        # createObject (logged 53, the number; the blocks made for the round, by number) and the original's createVehiclePilot
        # (logged as the createObject of the marine it starts with, answered none: its Fatal at 0x66dc6d), and the first list.
        self.made_by_id, self.consumed, self.made_types = {}, set(), {}

        def create_object(o):
            n = s32(o.arg(0))
            self.ulog.append((53, n & 0xffffffff))
            if n in self.made_by_id:
                self.consumed.add(n)
                return self.made_by_id[n]
            return 0

        def create_pilot(o):
            self.ulog.append((53, 653))
            o.u32(o.ecx + 0x930, 0)
            self.orig_fatals.append(0xffffffff)
            return 0
        o.stub_function(CREATE_OBJECT, create_object, 0)
        o.stub_function(CREATE_PILOT, create_pilot, 0)
        self.list_queue, self.list_node = o.alloc(0x20), o.alloc(0x40)
        o.write(self.list_queue, bytes(0x20))
        o.write(self.list_node, bytes(0x40))
        o.u32(self.list_queue, self.list_node)
        o.u32(OBJECT_LIST, self.list_queue)
        self.gv_port, self.pu_type, self.pu_states, self.pu_user = {}, None, 0, None
        self.sound_block = o.alloc(0x1000)
        o.write(self.sound_block, bytes(0x1000))
        self.rounds = {}
        self.ulog = []
        self.seen = 0
        self.render_made = 0
        # The appearance's slots: update, render, recalcBounds, setTypeId, logged (the vehicle's own state word +0x74).
        app = self.app_vt
        for slot, size, make in ((0xc, 0, lambda o: (self.ulog.append((30,)), 0)[1]),
                                 (0x10, 4, lambda o: (self.ulog.append((31, o.arg(0) & 0xffffffff)), 0)[1]),
                                 (0x1c, 4, lambda o: (self.ulog.append((32,)), self.seen)[1]),
                                 (0x34, 4, lambda o: (self.ulog.append((33, o.arg(0) & 0xffffffff)),
                                                      o.u32(o.ecx + 0x74, o.arg(0) & 0xffffffff), 0)[2])):
            at = o.code(b'\xc3')
            o.stub_function(at, make, size)
            o.u32(app + slot, at)
        self.control_result = 1
        self.ctl_vt = o.alloc(0x40)
        at = o.code(b'\xc3')
        o.stub_function(at, lambda o: self.control_result, 0)
        o.u32(self.ctl_vt + 8, at)
        # The windows: three stand-in objects (the vehicle's, the pilot's, the screen's) with the vtable's slots logged.
        self.win_vt = o.alloc(0x100)
        for slot, size, make in ((0x8, 0, lambda o: self.ulog.append((45, self.win_id(o.ecx))) or 0),
                                 (0x28, 4, lambda o: self.ulog.append((44, self.win_id(o.ecx))) or 0),
                                 (0x40, 0, lambda o: self.ulog.append((43, self.win_id(o.ecx))) or 0),
                                 (0xb0, 4, lambda o: self.ulog.append((42, self.win_id(o.ecx), o.arg(0) & 0xffffffff)) or 0)):
            at = o.code(b'\xc3')
            o.stub_function(at, make, size)
            o.u32(self.win_vt + slot, at)
        # The smoke: a stand-in block whose update (+0x18), render (+0x1c) and deleting destructor (+0xc) are logged; its owner, place and speed are
        # written by the original's own setters into blocks made already.
        self.smoke_vt = o.alloc(0x40)
        for slot, n in ((0x18, 50), (0x1c, 51), (0xc, 52)):
            at = o.code(b'\xc3')
            o.stub_function(at, lambda o, n=n: self.ulog.append((n,)) or 0, 0)
            o.u32(self.smoke_vt + slot, at)
        self.smoke_o, self.smoke_at = o.alloc(0x100), o.alloc(24)
        self.smoked = set()
        self.windows = [o.alloc(0x40) for _ in range(3)]
        for w in self.windows:
            o.write(w, bytes(0x40))
            o.u32(w, self.win_vt)
        for k, w in enumerate(self.windows):
            self.pair(w, p.probe_gu_window_address(k))
        self.title_mode, self.titles, self.wipes, self.frames, self.shown = False, [], [], [], []

        def title_sprintf(o):
            fmt, args = self.title_text(o.arg(1)), 2
            text = ''
            for part in fmt.split('%s'):
                text += part
                if args < 2 + fmt.count('%s'):
                    ptr = o.arg(args)
                    text += self.title_text(ptr) if ptr else '(null)'
                    args += 1
            o.write(o.arg(0), text.encode('latin-1') + b'\0')
            return 0
        when = lambda o: self.title_mode  # noqa: E731
        o.stub_function(SPRINTF, title_sprintf, 0, when)
        o.stub_function(SET_TITLE, lambda o: self.titles.append(self.title_text(o.arg(0))) or 0, 4, when)
        o.stub_function(TITLE_DRAW, lambda o: 0, 0, when)
        o.stub_function(OBJECT_DISPLAY, lambda o: self.shown.append(o.ecx) or 0, 0, when)
        o.stub_function(PORT_FRAME, lambda o: self.frames.append(o.ecx) or FRAME_MARK, 0, when)
        o.stub_function(PANE_WIPE, lambda o: self.wipes.append((o.arg(0), o.arg(1))) or 0, 0, when)
        # Camera 1, the screen and the draw list (test_effects.py's).
        self.screen_setup()

        def hit(uc, address, size, name):
            self.reached[name] = self.reached.get(name, 0) + 1
        for address, name in COVER.items():
            o.uc.hook_add(UC_HOOK_CODE, hit, name, begin=address, end=address)
        p.probe_gu_setup(fx.POOL_SIZE, fx.MAX_ELEMENTS, fx.MAX_GROUPS)
        p.probe_heap_next_address(self.next_reserve)  # (the port's list and pool took heap addresses the original's did not)
        p.probe_gu_objects()
        self.vital_buf = o.alloc(0x1000)
        self.queue_block = o.alloc(0x18 * 16)
        self.queue_port = p.probe_gu_queue_block(bytes(0x18 * 16))
        self.pair(self.queue_block, self.queue_port)

    def equip(self, rng, a, w):
        """The vehicle's parts of test_gvnet.py's, the appearance and the control made over as logging ones."""
        super().equip(rng, a, w)
        o, p = self.o, self.probe
        p.probe_gu_swap_app(self.eq[a][3])
        ctl = o.r32(a + 0x1c8)
        o.u32(ctl, self.ctl_vt)
        p.probe_gu_swap_control(self.ports[a])
        d, dc = self.dyn[a]  # (its owner and its type's dynamics, as Dynamics::init leaves them)
        o.u32(d + 4, self.eq[a][0])
        o.u32(d + 8, a)
        p.probe_gu_dynamics_link(self.ports[a], dc)
        p.probe_gu_swap_vehicle(self.ports[a])

    def restore_pu(self):
        """The vehicle that had the PUAppearance for its round has its own again."""
        if self.pu_user:
            m, ap = self.pu_user
            self.probe.probe_gu_use_pu(self.ports[m], 0, self.gv_port[ap])
            self.pair(ap, self.gv_port[ap])
            self.pu_user = None

    def world_ending(self, rng, w):
        self.restore_pu()
        super().world_ending(rng, w)

    def compare_made(self, what):
        """The objects the update made (the explosion and the smoke): that each was, and what it came to."""
        o = self.o
        for which, number in enumerate((0x30, 0x1c2)):
            out, last = (ctypes.c_float * 5)(), ctypes.c_int32()
            got = self.probe.probe_gu_made(which, out, ctypes.byref(last))
            self.check(f'{what}: object {number:#x} made', number in self.consumed, got is not None)
            if got is None:
                continue
            blk, typ = self.made_by_id[number], self.made_types[number]
            self.pair(blk, got)
            self.check(f'{what}: object {number:#x}: its place, its type\'s extent radius and its damage',
                       list(struct.unpack('<3f', o.read(blk + 0x18, 12))) + list(struct.unpack('<f', o.read(typ + 0x20, 4)))
                       + list(struct.unpack('<f', o.read(blk + 0x68, 4))), list(out))
            if which == 0:
                self.check(f'{what}: the explosion is the first list\'s last', o.r32(self.list_node + 0x10) == blk, bool(last.value))

    def pu_ptr(self):
        return self.probe.probe_gu_pu_ptr()

    def compare_fatals(self, what):
        """Fatal reports counted on both sides (render unpacks several queued orders, each can report)"""
        text = ctypes.create_string_buffer(512)
        n = self.probe.probe_ar_fatals(text)
        orig, self.orig_fatals = self.orig_fatals, []
        if len(orig) != n:
            raise Fail(f'{what}: Fatal: original {len(orig)} times, port {n} ({text.value!r})')
        self.fatals += len(orig)

    def win_id(self, address):
        return self.windows.index(address) if address in self.windows else 9

    # test_effects.py's screen: the pane, the temp buffer, the draw list, camera 1.
    def screen_setup(self):
        o = self.o
        o.uc.mem_map(fx.WINDOW_AT - 0x1000 - fx.BEFORE,
                     fx.BEFORE + ((WIDTH * (HEIGHT + 2) + 0x2000 + 0xfff) & ~0xfff))
        self.pbuf = ctypes.create_string_buffer(WIDTH * HEIGHT)
        owindow, opane = o.alloc(20), o.alloc(20)
        o.write(owindow, struct.pack('<IiiII', fx.WINDOW_AT, WIDTH - 1, HEIGHT - 1, 0, 0))
        o.write(opane, struct.pack('<Iiiii', owindow, 0, 0, WIDTH - 1, HEIGHT - 1))
        self.probe.probe_vfx_window(0, self.pbuf, WIDTH - 1, HEIGHT - 1)
        self.probe.probe_vfx_pane(0, 0, 0, 0, WIDTH - 1, HEIGHT - 1)
        o.u32(fx.GLOBAL_PANE, opane)
        o.u32(fx.TEMP_BUFFER, o.alloc(0x1fa40))
        o.write(fx.UNIT_X, struct.pack('<12f', 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0))
        o.uc.mem_map(fx.ELEMENTS_AT, fx.ELEMENTS_SIZE)
        self.draw_groups, self.next_element = [(0, 1, [])], fx.ELEMENTS_AT

        def element_new(o):
            at = self.next_element
            self.next_element += (o.arg(0) + 7) & ~7
            if self.next_element > fx.ELEMENTS_AT + fx.ELEMENTS_SIZE:
                raise Fail('the elements\' region is full (test bug)')
            return at

        def add(o):
            self.draw_groups[-1][2].append(o.arg(0))
            return 0

        def open_group(o):
            _, sortable, made = self.draw_groups[-1]
            if sortable and len(made) > 1:
                depth = lambda e: struct.unpack('<f', self.o.read(e + 4, 4))[0]
                for i in range(len(made)):
                    for j in range(i, len(made)):
                        if depth(made[i]) < depth(made[j]):
                            made[i], made[j] = made[j], made[i]
            self.draw_groups.append((o.arg(0), o.arg(1), []))
            return 0
        o.stub_function(fx.ELEMENT_NEW, element_new)
        o.stub_function(fx.LIST_ADD, add, 4)
        o.stub_function(fx.OPEN_GROUP_AT, open_group, 8)
        o.u32(fx.ELEMENT_LIST, o.alloc(0x40))
        o.u32(fx.CAMERA_LIST, 0x0e000200)
        self.camera_there = True
        self.orig_eye = o.alloc(0x100)
        o.stub_function(fx.FIND_CAMERA, lambda o: self.orig_eye if s32(o.arg(0)) == 1 and self.camera_there else 0, 4)

    def reset_list(self):
        self.draw_groups[:] = [(0, 1, [])]
        self.next_element = fx.ELEMENTS_AT
        self.probe.probe_ar_frame()

    # The camera (test_effects.py's set_eye: about the vehicle, mostly).
    def set_eye(self, rng, m):
        o = self.o
        w = bytearray(0x100)
        angle = rng.choice((30.0, 45.0, rng.uniform(0, 360)))
        for off, v in ((0x0c, math.sin(math.radians(angle))), (0x10, math.cos(math.radians(angle))),
                       (0x14, WIDTH), (0x18, HEIGHT), (0x1c, WIDTH / 2), (0x20, HEIGHT / 2)):
            struct.pack_into('<f', w, off, v)
        x, y, z = struct.unpack('<3f', o.read(m + 0x18, 12))
        struct.pack_into('<3f', w, 0xbc, f32(x + rng.uniform(-300, 300)), f32(y + rng.uniform(-300, 300)),
                         f32(z + rng.uniform(-50, 200)))
        for off in (0x24, 0x2c, 0x34, 0x3c):
            spots = o.alloc(0x10)
            self.call(TER_PROJECT, ecx=o.r32(LAND), args=(m + 0x18, spots, spots + 8))
            sx, sy = struct.unpack('<2f', o.read(spots + (8 if off in (0x2c, 0x3c) else 0), 8))
            struct.pack_into('<2f', w, off, f32(sx + rng.uniform(-WIDTH / 2, WIDTH / 2)),
                             f32(sy + rng.uniform(-HEIGHT / 2, HEIGHT / 2)))
        struct.pack_into('<i', w, 0xd0, 1)
        struct.pack_into('<i', w, 0xd8, int(rng.random() < 0.92))
        struct.pack_into('<i', w, 0xe0, rng.choice((1, 100, 1, 100, 50)))
        self.camera_there = rng.random() < 0.95
        o.write(self.orig_eye, bytes(w))
        o.u32(fx.EYE, self.orig_eye)
        self.probe.probe_ar_eye(bytes(w))
        self.probe.probe_fx_camera(bytes(w))
        if not self.camera_there:
            struct.pack_into('<i', w, 0xd8, 0)
            self.probe.probe_fx_camera(bytes(w))

    # The world: the frame, the clock, the factors, the mission's shapes and markers, the projection.
    def update_world(self, rng, m):
        o, p = self.o, self.probe
        length = f32(rng.choice((0.0, 0.016, 0.05, 0.1, 0.25, rng.uniform(0, 0.3))))
        wupm = f32(rng.choice((1.0, 5.0, rng.uniform(0.5, 8))))
        clock = f32(rng.choice((0.0, 10.0, 100.0, 1000.0)))
        hill = f32(rng.choice((0.0, 0.5, 1.0, rng.uniform(0, 2))))
        warp = f32(rng.choice((0.0, 5.0, 20.0, 1000.0, 1.0e6)))
        mine = f32(rng.choice((0.0, 0.2, 1.0)))
        sight = f32(rng.choice((0.0, 50.0, 200.0)))
        self.length = length
        self.turn = rng.randrange(1, 1 << 20)
        paused = int(rng.random() < 0.15)
        extents = int(rng.random() < 0.4)
        old = int(rng.random() < 0.5)
        grid = int(rng.random() < 0.5)
        scenario = 1  # (update and render read the mission through the global: the original crashes with none)
        counts = [rng.randrange(1, 9) for _ in range(6)] + [rng.choice((0, 512))]  # (the markers: a frame for each index an order's byte gives, 511 at most)
        o.write(fx.FRAME_LENGTH, struct.pack('<f', length))
        o.write(fx.WUPM, struct.pack('<f', wupm))
        o.write(SCENARIO_TIME, struct.pack('<f', clock))
        o.write(HILL, struct.pack('<f', hill))
        o.write(WARP, struct.pack('<f', warp))
        o.write(MINE_WAIT, struct.pack('<f', mine))
        o.u32(fx.TURN, self.turn)
        o.u32(fx.GAME_PAUSED, paused)
        o.u32(DRAW_EXTENTS, extents)
        o.u32(USE_OLD_PROJECT, old)
        o.u32(fx.DRAW_GRID, grid)
        have, use = rng.choice((0, 1, 1)), rng.choice((0, 1, 1))  # (a sound system with no bites, and whether sound is on)
        o.u32(SOUND_SYSTEM, self.sound_block if have else 0)
        o.u32(USE_SOUND, use)
        p.probe_gu_sound(have, use)
        self.set_mines(rng)  # (no explosion id: a mine the update's warp lands on makes no object)
        # The sensor shapes (each a table's header: its version, its frames) at the scenario's +0x260, the markers.
        self.scenario = o.alloc(0x300)  # (a block kept from an earlier world could be one the world's own allocations came to reuse)
        o.write(self.scenario, bytes(0x300))
        self.shape_at = []
        for k in range(6):
            a = o.alloc(16)
            o.write(a, b'1.10' + struct.pack('<i', counts[k]) + bytes(8))
            o.u32(self.scenario + 0x260 + 4 * k, a)
            self.shape_at.append(a)
        marker, table = 0, b''
        if counts[6]:  # (the table's entries: each frame's offset and flags, then each frame's header, its bounds first)
            n = counts[6]
            table = b'1.10' + struct.pack('<i', n) + b''.join(struct.pack('<II', 8 + 8 * n + 0x20 * k, 0) for k in range(n))
            table += b''.join(struct.pack('<I', rng.getrandbits(32)) + bytes(0x1c) for _ in range(n))
            marker = o.alloc(len(table))
            o.write(marker, table)
        self.marker_at = marker
        p.probe_gu_markers(table, len(table))
        o.u32(WAYPOINT_MARKERS, marker)
        o.write(self.scenario + 0x278, struct.pack('<f', sight))
        o.u32(SCENARIO, self.scenario if scenario else 0)
        self.has_scenario = scenario
        p.probe_gu_world((F * 7)(length, wupm, clock, hill, warp, mine, sight),
                         (ctypes.c_int32 * 6)(self.turn, paused, extents, old, grid, scenario),
                         (ctypes.c_int32 * 6)(*counts[:6]))
        self.set_eye(rng, m)

    def compare_log(self, what):
        """The appearance's and the windows' calls, and the network and debug calls the base compares."""
        super().compare_log(what)
        out = (U64 * 512)()
        n = self.probe.probe_gu_log(out, 512)
        port, i = [], 0
        sizes = {53: 2, 55: 2, 30: 1, 31: 2, 32: 1, 33: 2, 50: 1, 51: 1, 52: 1, 40: 5, 41: 5, 42: 3, 43: 2, 44: 2, 45: 2}
        while i < n:
            size = sizes[out[i]]
            port.append(tuple(int(x) for x in out[i:i + size]))
            i += size
        orig, self.ulog = self.ulog, []
        self.check(f'{what}: the appearance\'s and windows\' calls', orig, port)

    def compare_appearance(self, m, what):
        o = self.o
        ap = o.r32(m + 0x1c4)
        out = (ctypes.c_int32 * 3)()
        if o.r32(m + 0x8b8) == 0:  # (a PUAppearance)
            self.probe.probe_gu_pu_get(out)
            self.check(f'{what}: the PUAppearance\'s field08, current frame and state',
                       [o.r32(ap + 8), o.r32(ap + 0x40), o.r32(ap + 0x58)], [x & 0xffffffff for x in out])
            return
        self.probe.probe_gu_app_get(self.o2p[ap], out)
        self.check(f'{what}: the appearance\'s field08 and state', [o.r32(ap + 8), o.r32(ap + 0x74)], [out[0] & 0xffffffff, out[1] & 0xffffffff])

    # The vehicle's own state for a round (both sides).
    def draw_state(self, rng, m, pilot):
        o = self.o
        self.restore_pu()
        # The vehicle's type's explosion, and the objects its destroyed timer's end makes (the blocks the original's createObject
        # hands out, the first list they go on).
        t, p = o.r32(m + 0x14), self.probe
        expl, dmg, rad = rng.choice((-1, 0x30, 0x30)), f32(rng.choice((0.0, 25.5, 100.0))), f32(rng.choice((0.0, 0.0, 12.5, 40.0)))
        o.u32(t + 0x14, expl & 0xffffffff)
        o.write(t + 0x78, struct.pack('<ff', dmg, rad))
        p.probe_gu_type_set(self.o2p[t], expl, dmg, rad)
        self.made_by_id, self.consumed, self.made_types = {}, set(), {}
        for number in (0x30, 0x1c2):
            blk, typ = o.alloc(0x200), o.alloc(0x100)
            o.write(blk, bytes(0x200)), o.write(typ, bytes(0x100))
            o.u32(blk, VT_BIG)
            o.u32(blk + 0x14, typ)
            self.made_by_id[number], self.made_types[number] = blk, typ
        o.write(self.list_node, bytes(0x40))
        p.probe_gu_made_reset()
        self.pilot_write(pilot, 0x34, struct.pack('<i', rng.choice((0, 0, 1, 2))))
        scen = struct.unpack('<f', o.read(SCENARIO_TIME, 4))[0]
        smoke_on = rng.choice((0, 1, 1))
        timer = [-1.0, -10.0, -40.0, 1.0e9, 1.0e9, 0.0, 0.01, 0.05]
        edge = edge_timer(self.length)
        if edge is not None:
            timer += [edge] * 2
        fields = [(0x79c, struct.pack('<i', rng.choice((0, 0, 0, 1)))),
                  (0x794, struct.pack('<f', f32(rng.choice(timer)))),
                  (0x38, struct.pack('<f', f32(rng.choice((0.0, 20.0, 40.0, 60.0, 100.0))))), (0x5c, bytes([rng.choice((5, 5, 5, 4, 7, 6, 1))])),
                  (0x78, struct.pack('<i', rng.choice((0, 1, 2, 5, 60)))), (0x7c, struct.pack('<f', f32(rng.choice((0.0, 0.03, 0.06, 0.2))))),
                  (0x7c8, struct.pack('<f', f32(rng.choice((0.0, 5.0, 100.0, 1000.0))))),
                  (0x88c, struct.pack('<f', f32(rng.choice((0.0, 0.0, scen - 1, scen + 5))))),
                  (0x28, struct.pack('<i', rng.choice((0, 1)))),
                  (0x89c, struct.pack('<i', rng.choice((0, 1)))),
                  (0x8b4, struct.pack('<i', rng.choice((0, 1)))),
                  (0x8b8, struct.pack('<i', rng.choice((1, 1, 0)))),  # (0: a PUAppearance's calls, on the appearance's own memory)
                  (0x30, struct.pack('<i', rng.choice((0, 0, 0, 1, 2)))),
                  (0x20c, struct.pack('<i', rng.choice((0, 1)))), (0x204, struct.pack('<i', rng.choice((0, 0, 1)))),
                  (0x210, struct.pack('<4i', rng.randrange(self.height - 2), rng.randrange(self.width - 2), rng.randrange(3), rng.randrange(3))),  # (the last row and column: the terrain's normal there is read past the vertices, the original's own garbage; a cell off the map: the original's Fatal, then its table read past the start; the bounds test's)
                  (0x24, struct.pack('<i', rng.choice((0, 1, 1)))),
                  (0x8a4, struct.pack('<i', rng.choice((0, 1)))),
                  (0x944, struct.pack('<f', f32(rng.choice((0.0, 0.1, 3.0))))),
                  (0x8d4, struct.pack('<f', f32(rng.choice((0.0, 0.5))))),
                  (0x8d8, struct.pack('<i', rng.choice((0, 0, 1)))),
                  (0x8cc, struct.pack('<i', rng.choice((0, 0, 1)))),
                  (0x8e0, struct.pack('<i', rng.randrange(-1, 4))), (0x8e4, struct.pack('<i', rng.randrange(-1, 4)))]
        # The side it fights for, and the contact the teams hold of it (a level, or none): update asks each team of it and
        # render asks the home team, whose answer (none, seen, on sensors) shows it a way.
        team = rng.choice(self.teams + [self.teams[0], 0])
        self.mover_set(m, [(0x34, struct.pack('<i', rng.choice((-1, 0, 1, 2, 3))))], ptrs=[(0x40, team, self.o2p[team] if team else 0)])
        self.vcall(m, 0x80, [rng.choice((0, 1, 1, 2, 3, 3)) if o.r32(m + 0x40) else 0], 'setPotentialContact')
        if o.r32(m + 0x44):  # (how many of each team's sensors see it, and its tags: its type is what update's updateStatus leaves)
            self.contacts.write(o.r32(m + 0x44), 0xb, bytes([rng.randrange(3) for _ in range(3)] + [rng.randrange(2) for _ in range(3)]))
        if o.r32(m + 0x44) and not o.r32(m + 0x40):  # (a contact with no team: the original reads the team's id through 0)
            self.mover_set(m, ptrs=[(0x44, 0, 0)])
        self.mover_set(m, [f for f in fields if f[0] < 0x8a0])
        self.tail_set(m, [f for f in fields if f[0] >= 0x8a0], smoke_on)
        # A PUAppearance's type has the frame counts its combat mode compares the current frame with.
        ap = o.r32(m + 0x1c4)
        self.gv_port.setdefault(ap, self.o2p[ap])
        pu = o.r32(m + 0x8b8) == 0
        self.probe.probe_gu_app_sync(self.gv_port[ap], s32(o.r32(ap + 8)), s32(o.r32(ap + 0x74)))  # (the PUAppearance's rounds changed only the original's block)
        counts = [rng.randrange(1, 6) for _ in range(4)]
        cur = rng.choice([-1, 0, 1, 2, counts[1] - 1, counts[3] - 1, counts[1] - 1, counts[3] - 1])
        st = rng.choice((0, 1, 2, 3, 3, 1, 2))
        self.pu_type, self.pu_states = o.alloc(0x40), o.alloc(0x14 * 4)  # (fresh: the world's heap is reset between worlds)
        o.write(self.pu_type, bytes(0x40)), o.write(self.pu_states, bytes(0x14 * 4))
        o.u32(self.pu_type + 0x2c, self.pu_states)
        for k in range(4):
            o.u32(self.pu_states + 0x14 * k + 8, counts[k])
        o.u32(ap + 0x38, self.pu_type)
        o.u32(ap + 0x40, cur & 0xffffffff)
        o.u32(ap + 0x58, st)
        self.probe.probe_gu_pu_set((ctypes.c_int32 * 4)(*counts), cur, st, s32(o.r32(ap + 8)))
        self.probe.probe_gu_use_pu(self.ports[m], int(pu), self.gv_port[ap])
        self.pair(ap, self.pu_ptr() if pu else self.gv_port[ap])
        self.pu_user = (m, ap) if pu else None
        # The pilot's order (the mines: curTacOrder +0xa3c) and the order queue.
        base = 0x94c
        self.pilot_write(pilot, base + ORDER_CODE, struct.pack('<i', rng.choice((0, 2, 0x11, 0x11))))
        self.pilot_write(pilot, 0xa3c, struct.pack('<i', rng.choice((0, 1, 1))))
        queued = rng.choice((0, 0, 1, 3, 15, 16, -1))
        player = rng.choice((0, 1))
        self.pilot_write(pilot, 0xd74, struct.pack('<i', player))
        self.pilot_write(pilot, 0xd80, struct.pack('<i', queued & 0xff))
        # (the queue's entries and the player's order hold places on the map and packed words: a word of a kind the
        # order never has is unpack's Fatal, on both sides, counted)
        near = lambda v: f32(v + rng.uniform(-1500, 1500))
        px, py, pz = struct.unpack('<3f', self.o.read(m + 0x18, 12))
        word = lambda: rng.choice((0, 0, 0, rng.getrandbits(32)))
        data = b''.join(struct.pack('<I3fII', rng.randrange(1 << 16), near(px), near(py), near(pz), word(), word())
                        for _ in range(16))
        self.o.write(self.queue_block, data)
        self.probe.probe_gu_queue_block(data)
        self.pilot_write_pointer(pilot, 0xd84, self.queue_block, self.queue_port)
        self.pilot_write(pilot, 0x5a4, struct.pack('<I', rng.randrange(1 << 16)))
        self.pilot_write(pilot, 0x5a4 + 0x24, struct.pack('<3f', near(px), near(py), near(pz)))
        self.pilot_write(pilot, 0x5a4 + 0x130, struct.pack('<II', word(), word()))

    def tail_set(self, m, fields, smoke=False):
        """The vehicle's words past the Mover's (+0x8a0 on), on both sides."""
        p, c = self.probe, self.ports[m]
        tail, ptrs = ctypes.create_string_buffer(0xa8), (U64 * 16)()
        p.probe_gv_tail(c, tail, ptrs)
        t = bytearray(tail.raw[:0xa8])
        for off, data in fields:
            t[off - 0x8a0:off - 0x8a0 + len(data)] = data
            self.o.write(m + off, data)
        # (a smoke is the stand-in one on both sides: its puffs are the smoke manager's, test_effects.py's)
        ptrs[0] = 0
        self.o.u32(m + 0x8c0, 0)
        if smoke:
            self.smoked.add(m)
            self.o.write(self.smoke_o, bytes(0x100))
            self.o.u32(self.smoke_o, self.smoke_vt)
            self.o.u32(self.smoke_o + 0x9c, self.smoke_at)
            self.o.u32(self.smoke_o + 0xa0, self.smoke_at + 12)
            self.o.write(self.smoke_at, bytes(24))
            ptrs[0] = ctypes.cast(p.probe_gu_smoke(), ctypes.c_void_p).value
            self.o.u32(m + 0x8c0, self.smoke_o)
        p.probe_gv_set_tail(c, bytes(t), ptrs)

    def prepare_update(self, rng, w):
        prep = self.prepare(rng, w)
        if prep is None:
            return None
        m, pilot = prep
        self.setup(rng, m, pilot, 1)
        self.update_world(rng, m)
        self.draw_state(rng, m, pilot)
        return m, pilot

    # Calls on both sides.
    def title_text(self, addr):
        out = bytearray()
        while True:
            byte = self.o.read(addr + len(out), 1)[0]
            if byte == 0:
                return out.decode('latin-1')
            out.append(byte)

    def window_title(self, rng, m, pilot, what):
        """GroundVehicleStatusWindow's draw or display on a vehicle with a callsign, an interface name and a side."""
        o, p = self.o, self.probe
        variant = rng.choice((0, 1))
        callsign = rng.choice((None, b'', b'Ace', b'Hawk Eye', b'x' * 30))
        name = rng.choice((None, b'Bushwacker', b'Mad Cat', b''))
        side = rng.choice((-1, 0, 1))
        color = rng.randrange(256)

        def text(value):
            if value is None:
                return 0
            at = o.alloc(len(value) + 1)
            o.write(at, value + b'\0')
            return at
        saved = (o.r32(pilot + 4), o.r32(m + 0xc4), o.r32(m + 0x34))
        o.u32(pilot + 4, text(callsign)), o.u32(m + 0xc4, text(name)), o.u32(m + 0x34, side & 0xffffffff)
        window, port = o.alloc(0x4c8), o.alloc(0x20)
        o.write(window, bytes(0x4c8))
        o.u32(window + 0x494, color), o.u32(window + 0x498, port), o.u32(window + 0x4c0, m)
        self.titles, self.wipes, self.frames, self.shown = [], [], [], []
        self.title_mode = True
        try:
            o.call(GVSW_DISPLAY if variant else GVSW_DRAW, ecx=window)
        finally:
            self.title_mode = False
        o.u32(pilot + 4, saved[0]), o.u32(m + 0xc4, saved[1]), o.u32(m + 0x34, saved[2])
        out, wiped = ctypes.create_string_buffer(0x100), ctypes.c_int32()
        p.probe_gu_title(self.ports[m], variant, callsign, name, side, color, out, ctypes.byref(wiped))
        tag = f'{what}: {"display" if variant else "draw"}'
        self.check(f'{tag}: the title set', self.titles, [out.value.decode('latin-1')])
        if variant:
            self.check(f'{tag}: the pane wiped and its color', self.wipes, [(FRAME_MARK, color)])
            self.check(f'{tag}: the port asked for its frame', self.frames, [port])
            self.check(f'{tag}: aObject::display', self.shown, [window])
            self.check(f'{tag}: the port wiped to', color, wiped.value)
        else:
            self.check(f'{tag}: nothing wiped or shown', (self.wipes, self.frames, self.shown), ([], [], []))
        self.compare_everything(tag)

    def call_both_gu(self, m, fn, args, what):
        o, p = self.o, self.probe
        c = self.ports[m]
        out = (U32 * 3)()
        buf = ctypes.create_string_buffer(0x1000)
        a = (ctypes.c_int32 * 4)(*args)
        S = self.scr
        self.fatals_logged()
        try:
            if fn == 0:
                oret = self.call(UPDATE, ecx=m)
            elif fn == 1:
                oret = self.call(ONSCREEN, ecx=m)
            elif fn == 2:
                self.reset_list()
                oret = self.call(RENDER, ecx=m)
            elif fn == 3:
                self.call(PROBE_EFFECT, ecx=m)
                oret = struct.unpack('<I', struct.pack('<f', float(o.st0())))[0]
            elif fn == 4:
                o.write(self.vital_buf, bytes(0x1000))
                oret = self.call(VITAL, ecx=m, args=(self.vital_buf,))
            else:
                oret = self.call(CLOSE, ecx=m)
            pret = p.probe_gu_call(c, fn, a, buf, out)
        finally:
            self.fatals_ended()
        oret &= 0xffffffff
        pret &= 0xffffffff
        return oret, pret, out, buf

    def one_round(self, rng, w):
        prep = self.prepare_update(rng, w)
        if prep is None:
            return
        m, pilot = prep
        o, p = self.o, self.probe
        fn = rng.choice((0, 0, 0, 0, 0, 1, 1, 2, 2, 2, 3, 3, 4, 5, 6, 7, 8, 8, 9, 9))
        self.last_vehicle, self.last_pilot = m, pilot
        what = f'{w} {NAMES[fn]} (vehicle {m:#x})'
        self.rounds[fn] = self.rounds.get(fn, 0) + 1
        try:
            if fn == 7:  # getTacOrderQueue(pilot)
                res = (U32 * (6 * 17))()
                count = (ctypes.c_int32 * 1)()
                n = p.probe_gu_queue(self.o2p[pilot], count, res)
                self.call(TAC_QUEUE, ecx=pilot, args=(0,))
                buf = o.alloc(0x18 * 17)
                o.write(buf, bytes(0x18 * 17))
                oc0 = self.call(TAC_QUEUE, ecx=pilot, args=(0,)) & 0xffffffff
                on = self.call(TAC_QUEUE, ecx=pilot, args=(buf,)) & 0xffffffff
                self.check(f'{what}: the count (asked of 0)', oc0, count[0] & 0xffffffff)
                self.check(f'{what}: the count', on, n & 0xffffffff)
                got = list(res)[:6 * n]
                orig = list(struct.unpack(f'<{6 * n}I', o.read(buf, 0x18 * n)))
                self.check(f'{what}: the entries', orig, got)
                self.compare_everything(what)
                return
            if fn == 5:  # the window's title
                self.window_title(rng, m, pilot, what)
                return
            if fn in (8, 9):
                if not o.r32(m + 0x10c):  # (no armor block: getTotalEffectiveness reads through 0 on both sides)
                    return
                self.bars(rng, m, fn - 8, what)
                return
            if fn == 4 and not o.r32(m + 0xc4):  # (test_mover.py's: a vehicle with no name block, the original reads through it)
                return
            if fn == 0 and not o.r32(m + 0x10c):  # (test_gvnet.py's: no armor block, a mine the warp lands on has the original read through 0)
                return
            turns = rng.choice((1, 1, 2, 3, 4)) if fn == 0 else 1
            args = (0, 0, 0, 0)
            if fn == 6:  # the windows there or not, the screen's too
                own, pw, scr = 1, 1 if o.r32(m + 0x124) else 0, rng.choice((0, 1, 1))  # (the original destroys through the window it holds: it crashes with none)
                o.u32(m + 0x8bc, self.windows[0] if own else 0)
                o.u32(pilot + PILOT_WINDOW, self.windows[1] if pw else 0)
                o.u32(SCREEN_WINDOW, self.windows[2] if scr else 0)
                p.probe_gu_windows(self.ports[m], own, pw, scr)
                self.ulog = []
            for turn in range(turns):
                self.seen = rng.choice((0, 1, 1, 1))
                p.probe_gu_seen(self.seen)
                self.revealed = rng.choice((0, 1))
                p.probe_gu_revealed(self.revealed)
                self.control_result = rng.choice((1, 1, 1, 1, 1, 1, 0, 2))
                p.probe_gu_control_result(self.control_result)
                tag = f'{what} turn {turn}'
                contact, kept = o.r32(m + 0x44), b''
                if fn == 2 and contact:  # (render only asks what each team sees: made up for the call, the lists never hold it)
                    kept = o.read(contact + 8, 3)
                    self.contacts.write(contact, 8, bytes(rng.randrange(3) for _ in range(3)))
                if fn == 0:  # (the network game's mine chunks, the roster and the client's and server's ways)
                    self.mover_set(m, [(0x1dc, struct.pack('<i', 0))])  # (a hit sent packs the vehicle's roster place: one inside the roster)
                    oret, pret, out, buf = self.with_net(rng, lambda: self.call_both_gu(m, fn, args, tag), rng.random() < 0.25, roster_min=1)
                else:
                    oret, pret, out, buf = self.call_both_gu(m, fn, args, tag)
                if fn == 0:
                    self.compare_made(tag)
                if fn in (0, 1, 3, 6):
                    self.check(f'{tag}: the answer', s32(oret), s32(pret))
                if fn == 4:
                    self.check(f'{tag}: the size', oret, pret)
                    # (the record is Mover::getVitalInfo's, tested with it: it holds the mover's pointers; the byte added is this one's)
                    self.check(f'{tag}: the byte added', o.read(self.vital_buf, oret)[-1], buf.raw[oret - 1])
                if fn == 3:
                    if not close(struct.unpack('<f', struct.pack('<I', oret))[0], struct.unpack('<f', struct.pack('<I', pret))[0]):
                        raise Fail(f'{tag}: getProbeEffect: original {oret:#x}, port {pret:#x}')
                if fn in (0, 1):
                    self.compare_appearance(m, tag)
                if fn == 2:
                    self.compare_list(tag)
                if fn == 6:
                    got = (ctypes.c_int32 * 2)()
                    p.probe_gu_windows_get(self.ports[m], got)
                    ow = [self.win_id(o.r32(m + 0x8bc)) + 1 if o.r32(m + 0x8bc) else 0,
                          self.win_id(o.r32(pilot + PILOT_WINDOW)) + 1 if o.r32(pilot + PILOT_WINDOW) else 0]
                    self.check(f'{tag}: the windows left', ow, list(got))
                if m in self.smoked and fn in (0, 2) and o.r32(m + 0x8c0) == self.smoke_o:  # (what the vehicle gave its smoke: its owner, place and speed)
                    sm = (ctypes.c_float * 6)()
                    owner = ctypes.cast(p.probe_gu_smoke_get(sm), ctypes.c_void_p).value or 0
                    self.check(f'{tag}: the smoke\'s owner', o.r32(self.smoke_o + 0x94) == m, owner == self.o2p[m])
                    self.check(f'{tag}: the smoke\'s place and speed', struct.unpack('<6f', o.read(self.smoke_at, 24)), tuple(sm))
                self.compare_log(tag)
                self.compare_everything(tag)
                if fn == 0 and 0x1c2 in self.consumed:  # (the smoke made is no Smoke: the next turn would treat it as one)
                    o.u32(m + 0x8c0, 0)
                    p.probe_gu_clear_smoke(self.ports[m])
                if kept:
                    self.contacts.write(contact, 8, kept)
                if fn == 0:  # the next turn: a new turn number and the camera as it was
                    self.turn += 1
                    o.u32(fx.TURN, self.turn)
                    p.probe_gu_turn(self.turn)
        except Fail:
            raise
        except UcError as e:
            raise Fail(f'{what}: the original stopped at {o.uc.reg_read(UC_X86_REG_EIP):#x} with ecx '
                       f'{o.uc.reg_read(UC_X86_REG_ECX):#x} and esi {o.uc.reg_read(UC_X86_REG_ESI):#x} ({e}); vehicle {m:#x}, scenario '
                       f'{o.r32(SCENARIO):#x}, its shapes {[hex(o.r32(o.r32(SCENARIO) + 0x260 + 4 * k)) for k in range(6)] if o.r32(SCENARIO) else None}, '
                       f'the eye\'s scale {o.r32(o.r32(fx.EYE) + 0xe0)}')

    def bars(self, rng, m, kind, what):
        """GVAppearance's or PUAppearance's drawBars on an appearance whose object is the vehicle (the real one): its
        screen box, its weapons' effectiveness, refit flag and refit plate (+0x10c's fifth) drawn, the draw list
        compared."""
        o, p = self.o, self.probe
        x, y = f32(rng.uniform(-50, 700)), f32(rng.uniform(-50, 500))
        box = [x, y, f32(x - rng.uniform(0, 40)), f32(y - rng.uniform(0, 60)), f32(x + rng.uniform(0, 40)),
               f32(y + rng.uniform(0, 10))]
        if not hasattr(self, 'bars_twin'):
            self.bars_twin = o.alloc(0x200)
        twin = self.bars_twin
        o.write(twin, bytes(0x200))
        o.u32(twin + 0x10, m)
        o.write(twin + 0x14, struct.pack('<2f', *box[:2]))
        o.write(twin + 0x28, struct.pack('<4f', *box[2:]))
        most = f32(rng.choice((0.0, 10.0, rng.uniform(1, 60))))
        working = f32(rng.choice((most, most * 0.5, rng.uniform(0, most), -1.0, most + 1.0, float('nan'),
                                  most * rng.uniform(0.002, 0.02))))
        kept = (bytes(o.read(m + 0x144, 8)), bytes(o.read(m + 0x8c8, 4)))
        self.mover_set(m, [(0x144, struct.pack('<2f', most, working))])
        armor = o.r32(m + 0x10c)
        plates = bytes(o.read(armor, 0x28))
        refit = rng.choice((0, 1, 1))
        self.tail_set(m, [(0x8c8, struct.pack('<i', refit))])
        # (the plates as a game has them, each no more than its most: getTotalEffectiveness is test_gvehicles.py's)
        for k in range(5):
            full = rng.choice((1, 50, 100, 255)) if k < 4 else rng.choice((0, 1, 50, 100, 255))
            points = f32(rng.choice((0.0, float(full), rng.uniform(0, full))))
            o.write(armor + 8 * k, struct.pack('<f', points) + bytes([full]))
            p.probe_gv_armor(self.ports[m], k, points, full)
        self.reset_list()
        self.fatals_logged()
        try:
            self.call((0x0063c170, 0x00641320)[kind], ecx=twin)
            p.probe_gu_bars(self.ports[m], kind, (ctypes.c_float * 6)(*box))
        finally:
            self.fatals_ended()
        self.compare_list(what)
        self.compare_everything(what)
        # (the vehicle put back: the next rounds' set-up reads its refit flag and plates)
        self.mover_set(m, [(0x144, kept[0])])
        self.tail_set(m, [(0x8c8, kept[1])])
        o.write(armor, plates)
        p.probe_gu_plates(self.ports[m], plates)  # (as bytes: a plate's points may be a signaling NaN)

    def compare_list(self, what):
        """The draw list: the groups and the elements, the ellipses, lines, health bars and shape elements."""
        o = self.o
        room = 8 + 3 * fx.MAX_GROUPS + 18 * 4096
        out = (U32 * room)()
        n = self.probe.probe_gu_list(out, room)
        port, k = list(out)[:n], 1
        self.check(f'{what}: the draw list\'s groups', len(self.draw_groups), port[0])
        elements = []
        for depth, sortable, made in self.draw_groups:
            got = port[k:k + 3]
            self.check(f'{what}: a group (depth, sortable, count)', [depth & 0xffffffff, sortable, len(made)],
                       [int(fl(got[0])) & 0xffffffff, got[1], got[2]])
            k += 3
            elements += made
        self.check(f'{what}: the elements', len(elements), port[k])
        k += 1
        for i, e in enumerate(elements):
            vt = o.r32(e)
            if vt == ELLIPSE_ELEMENT and port[k] == 7:
                orig = struct.unpack('<f2f2fi', o.read(e + 4, 4) + o.read(e + 0xc, 0x14))
                got = [fl(port[k + 1]), fl(port[k + 2]), fl(port[k + 3]), fl(port[k + 4]), fl(port[k + 5]), s32(port[k + 6])]
                if not all(close(a, c) for a, c in zip(orig[:5], got[:5])) or orig[5] != got[5]:
                    raise Fail(f'{what}: element {i} (an ellipse): original {orig}, port {got}')
                k += 7
                self.render_made += 1
                continue
            if vt == LINE_ELEMENT and port[k] == 8:
                depth = struct.unpack('<f', o.read(e + 4, 4))[0]
                orig = list(struct.unpack('<4f', o.read(e + 0xc, 16))) + list(struct.unpack('<2i', o.read(e + 0x1c, 8)))
                got = [fl(port[k + 2]), fl(port[k + 3]), fl(port[k + 4]), fl(port[k + 5])] + [s32(port[k + 6]), s32(port[k + 7])]
                if not close(depth, fl(port[k + 1])) or not all(close(a, c) for a, c in zip(orig[:4], got[:4])) \
                        or orig[4:] != got[4:]:
                    raise Fail(f'{what}: element {i} (a line): original {orig} depth {depth}, port {got} depth {fl(port[k + 1])}')
                k += 8
                self.render_made += 1
                continue
            if vt == fx.POLY_ELEMENT and port[k] == 6:  # (a health bar)
                fx.Effects.compare_polygon(self, f'{what}: element {i}', e, port[k + 1:k + 3 + 0xbc // 4])
                k += 3 + 0xbc // 4
                self.render_made += 1
                continue
            if vt != fx.VFX_ELEMENT or port[k] != 4:
                raise Fail(f'{what}: element {i}: original\'s vtable {vt:#x}, port\'s kind {port[k]}')
            place = port[k + 1:k + 3]
            orig = list(struct.unpack('<14I', o.read(e + 4, 56)))
            got = port[k + 3:k + 17]
            k += 17
            if 0x10 <= place[0] < 0x16:
                if orig[2] != self.shape_at[place[0] - 0x10]:
                    raise Fail(f'{what}: element {i}: original\'s shape {orig[2]:#x}, port\'s sensor shape {place[0] - 0x10}')
            elif place[0] == 0x20:
                if orig[2] != self.marker_at:
                    raise Fail(f'{what}: element {i}: original\'s shape {orig[2]:#x}, port\'s way point markers')
            else:
                raise Fail(f'{what}: element {i}: its shape: original {orig[2]:#x}, port {place[0]:#x}')
            orig[2] = 0
            orig[7] = 0 if orig[7] == 0 else 0xffffffff
            name = struct.pack('<2I', *got[10:12])
            cut = lambda b: b[:b.index(0) + 1].ljust(8, b'\0') if 0 in b else b
            for w in (orig, got):
                b = struct.pack('<4I', *w[10:14])
                w[10:14] = list(struct.unpack('<4I', cut(b[:8]) + bytes(8)))
            if orig != got:
                raise Fail(f'{what}: element {i}: original {[hex(w) for w in orig]}, port {[hex(w) for w in got]}')
            self.render_made += 1

    def step(self, rng, what):
        self.one_round(rng, what)


def main():
    worlds = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    steps = int(sys.argv[2]) if len(sys.argv) > 2 else 40
    rng = random.Random(12101)
    t = GVUpdate()
    name = 'Achilles'
    try:
        if t.load(name) != 0:
            raise Fail(f'{name}: the map did not load')
        t.dump_stubs()
        gm = t.o.r32(GAME_MAP)
        t.gm, t.height, t.width = gm, s32(t.o.r32(gm + 4)), s32(t.o.r32(gm + 8))
        t.anywhere, _ = t.points(rng, 40)
        t.map_name = name
        t.make_move_map(rng)
        for _ in range(worlds):
            t.world(rng, steps)
        t.drop_move_map()
        for a in (FILE_NEW, FILE_CTOR, FILE_WRITE_STRING, FILE_DTOR, FILE_DELETE):
            t.o.stubs.pop(a, None)
        t.o.u32(TMAP_GLOBAL, 0)
        t.unload(name)
        t.probe.probe_mo_unhook()
        t.probe.probe_tm_unhook()
        t.probe.probe_gn_unhook()
        t.probe.probe_gu_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    missed = [n for a, n in COVER.items() if n not in t.reached and a not in NOT_REACHED]
    rounds = ', '.join(f'{k}: {v}' for k, v in sorted(t.rounds.items()))
    blocks = ', '.join(f'{n} {sum(1 for a in addresses if COVER[a] in t.reached)}/{len(addresses)}'
                       for n, addresses in BLOCK_ADDRS.items())
    finish(not missed, f'{"ok" if not missed else "NOT REACHED " + str(missed)}: {worlds} worlds of {steps} rounds '
                       f'(rounds by function {rounds}; {t.render_made} draw-list elements); blocks reached {blocks}: as the original')


if __name__ == '__main__':
    main()
