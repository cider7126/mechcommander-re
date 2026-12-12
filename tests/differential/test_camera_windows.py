"""The camera's windows (docs/camera.md, "The windows") against the original x86, on test_widget_boxes.py's heaps,
fonts and screen: viewWindow (init, destroy, handleEvent, resize, display, leave, setWindowCamera, drawBox),
ToggleZoom, aMainWindow (both inits, destroy, handleEvent, display, Retile, SetVertical, SetTiled, ZoomActivePane,
SetActivePane) and Camera::init from a saved layout (CamData).

    .venv/bin/python tests/differential/test_camera_windows.py [runs] [seed]

A 640 by 480 screen and six cameras, blocks of zeros with their activate, deactivate and changeTarget logged (the
port's a Camera with those three overridden); a target is one of 8 addresses. The map (setPosition's) is 20 by 6
blocks of 128 meters, with no terrain (land null) but for Camera::init, which gets one with no windows. The camera
list is being destroyed (remove does nothing). Scenario::render, SessionManager::GetStats (its text "STATS n") and
InterfaceObject::HideTags are stood in for and logged, as test_widget_boxes.py's InterfaceObject::handleEvent.

Each of `runs` (default 20) runs makes a main window (made mainHolder most times), two or three view windows given
cameras (or none) and added as its panes, one view on the screen, then 150 random calls: resizes (the grid on or
off, swoopy left off or not), boxes drawn, cameras set and changed (scale, id, target, place, angle), the drag box,
the game's flags (paused, asked, network, 45 degrees only, the turn), the mission (none, its time limit, the time,
the last turn), the interface and the network statistics, events (click, close, the screen's size, zoom, center,
and others) with the views in mainHolder or not, displays, leave, the main window's tiling, panes, zoom and active
pane, ToggleZoom, Camera::init with a random layout (its own view window). Then every window is destroyed. After
each call: every object (aObject's fields and the windows': the drag box, camera, inMainHolder, the panes, clock and
clockTime), each view's last event, each camera's fields, the globals (forceRedraw, leaveSwoopyOff, the box drawn,
mainHolder, the line font's scale, the cursor, globalPane and globalWindow), the log, the screen's and every
object's pixels; the heaps every 10 calls and at each end.

Left out: what reads through null or past the panes in the original, guarded in the port (FIX (A), docs/fixes.md):
a click with no mainHolder, ToggleZoom with none, a display with a mission on a view without a camera, SetTiled
with a camera-less pane to show or hide, ZoomActivePane on an empty pane, the main window's display with no
mission, Camera::init with no terrain or home team. Camera::init's whole terrain-window branch is not run: the
terrain has no windows on either side, so newWindow answers none, and modes 0 and 1, the partNumber/objectClassId
copy, the home side's units (the following camera) and settled = 0 go untested (a working terrain window needs a
loaded map, drawing.py's). Nor are the hooks useViewWindows fills (makeViewWindow and the rest: Camera::init(FIT)'s).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402

tw.W, tw.H = 640, 480  # before test_widget_boxes reads them
import test_widget_boxes as wb  # noqa: E402
from heaps import s32  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import CLASSES, TITLE_WINDOWS, Fail, u  # noqa: E402

I32 = ctypes.c_int32
PI32 = ctypes.POINTER(I32)
VIEW, MAIN = 31, 32
VIEW_VTABLE, VIEW_SIZE, VIEW_CTOR = 0x0078054c, 0x500, 0x00618d60  # aTitleWindow's constructor, then the vtable
MAIN_VTABLE, MAIN_SIZE, MAIN_INIT0 = 0x007803e4, 0x4c8, 0x006ad940
# The original's functions called.
SET_WINDOW_CAMERA, TOGGLE_ZOOM, ZOOM_ACTIVE_PANE, LEAVE = 0x006ad820, 0x006ad930, 0x006ade00, 0x006ad800
RETILE, SET_VERTICAL, SET_TILED, SET_ACTIVE_PANE, DRAW_BOX = 0x006add10, 0x006add70, 0x006add90, 0x006ade90, \
    0x006ad860
CAMERA_INIT, APORT_FRAME = 0x006ae550, 0x0060cbe0
# Stood in for: Scenario::render (pops the window), InterfaceObject::HideTags, SessionManager::GetStats (the text).
SCENARIO_RENDER, HIDE_TAGS, GET_STATS = 0x0072fc30, 0x006d2ba0, 0x00756cf0
# Globals.
MAIN_HOLDER, SCENARIO, ACTUAL_TIME, END_TURN = 0x007f0924, 0x00809404, 0x008093f8, 0x007a1c2c
THE_INTERFACE, PROFILE_DATA, LINE_FONT = 0x007ab1dc, 0x007ab140, 0x007aa824
GLOBAL_PANE, GLOBAL_WINDOW, SCALE_TABLE = 0x007f09c8, 0x007f09cc, 0x007f091c
SWOOPY_OFF, FORCE_REDRAW, LAND, CAMERA_LIST = 0x007f0928, 0x007a33f8, 0x00809f64, 0x007f0948
BLOCK_SIDE, MAP_SIDE, METERS = 0x00809f0c, 0x00809f10, 0x00809f2c
BOX = [0x007f090c, 0x007f0910, 0x007f0508, 0x007f0504, 0x007f0938]  # viewBoxDrawn: x0, y0, x1, y1, drawn
MOUSE_FRAME = 0x007bbbbc
CURSOR_TYPE, CURSOR_FIELD, CURSOR = 0xadc, 0xae0, 0xb08  # the application's
# The camera's slots called (activate, deactivate, changeTarget(object, jump)) and its fields.
CAM_ACTIVATE, CAM_DEACTIVATE, CAM_CHANGE_TARGET = 0x14, 0x18, 0x20
CAM_INTS = [(0x44, 'i'), (0x48, 'B'), (0x4c, 'i'), (0x5c, 't'), (0x60, 'i'), (0x64, 'i'), (0xb0, 'i'), (0xb8, 'p'),
            (0xd0, 'i'), (0xd4, 'B'), (0xdc, 'o'), (0xe0, 'i'), (0xe4, 'i'), (0xe8, 'i')]
CAM_FLOATS = [0x04, 0x08, 0x0c, 0x10, 0x14, 0x18, 0x1c, 0x20, 0xbc, 0xc0, 0xc4]
CAMERAS = 6
# probe_wg_op's numbers.
SET_CAMERA, TOGGLE, ZOOM, HOLDER, DRAG_BOX, MISSION, INIT, LEAVE_OP, INTERFACE, CAM_FIELD, IN_MAIN = range(134, 145)
RETILE_OP, VERTICAL, TILED, ACTIVE, BOX_OP, GRID = range(145, 151)
ADD_PANE, REMOVE_PANE, GLOBAL_FLAG, EVENT, DISPLAY, RESIZE, DESTROY = 94, 95, 106, 0, 59, 3, 99
PAUSED, ASKED, MPLAYER, ONLY45, TURN = 5, 2, 3, 6, 7  # op 106's

SIGNATURES = {
    'probe_cw_setup': ([I32, I32, I32], None),
    'probe_cw_camera': ([], I32),
    'probe_cw_state': ([PI32], I32),
    'probe_cw_event': ([I32, PI32], None),
}


def bits(f):
    return struct.unpack('<i', struct.pack('<f', f))[0]


def flt(b):
    return struct.unpack('<f', struct.pack('<i', b))[0]


class CamWin(wb.Boxes):
    def __init__(self):
        super().__init__()
        while len(CLASSES) < VIEW:
            CLASSES.append((f'unused{len(CLASSES)}', -len(CLASSES), 0, None))
        CLASSES.append(('viewWindow', VIEW_VTABLE, VIEW_SIZE, VIEW_CTOR))
        CLASSES.append(('aMainWindow', MAIN_VTABLE, MAIN_SIZE, None))
        TITLE_WINDOWS.add(VIEW)  # its five bar pointers (always null)
        self.vtables = {c[1]: k for k, c in enumerate(CLASSES)}
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(calls=0, events=0, displays=0, inits=0, clocks=0, stats=0, nosession=0, swaps=0, zooms=0)
        # The map, no terrain, the camera list being destroyed, a scale table, the cursor.
        for addr, v in ((BLOCK_SIDE, 20), (MAP_SIDE, 6), (METERS, bits(128.0)), (LAND, 0), (MAIN_HOLDER, 0),
                        (SWOOPY_OFF, 0), (FORCE_REDRAW, 0), (END_TURN, u(-1)), (MOUSE_FRAME, 3)):
            o.u32(addr, v)
        for a in BOX:
            o.u32(a, 0)
        self.land = o.alloc(0x40)
        o.write(self.land, bytes(0x40))
        cl = o.alloc(0x40)
        o.write(cl, bytes(0x40))
        o.u32(cl + 0x24, 1)
        o.u32(CAMERA_LIST, cl)
        o.u32(SCALE_TABLE, o.alloc(4))
        for off, v in ((CURSOR_TYPE, 7), (CURSOR_FIELD, 0), (CURSOR, 7)):
            o.u32(self.app + off, v)
        self.stats = 0
        self.manager = o.r32(self.mplayer + 4)  # the network game's session manager, taken away and put back
        o.stub_function(SCENARIO_RENDER, lambda o_: self.log.extend([7, self.index(o_.arg(0))]), 4)
        o.stub_function(HIDE_TAGS, lambda o_: self.log.append(6), 0)
        o.uc.hook_add(UC_HOOK_CODE, lambda *_: self.seen.update(stats=self.seen['stats'] + 1), begin=GET_STATS,
                      end=GET_STATS)
        self.session = o.alloc(0xd4)
        o.u32(self.manager + 0xc4, 7)
        self.mission = o.alloc(0x300)
        o.write(self.mission, bytes(0x300))
        self.interface = o.alloc(0x10)
        self.targets = o.alloc(8)
        p.probe_cw_setup(20, 6, bits(128.0))
        # The cameras: blocks of zeros with a vtable of the three logged.
        vt = o.alloc(0x40)
        o.write(vt, bytes(0x40))
        o.u32(vt + CAM_ACTIVATE, self.stub(lambda o_: self.cam_log(o_, 1), 0))
        o.u32(vt + CAM_DEACTIVATE, self.stub(lambda o_: self.cam_log(o_, 2), 0))
        o.u32(vt + CAM_CHANGE_TARGET, self.stub(lambda o_: self.cam_log(o_, 3), 8))
        self.cams = []
        for k in range(CAMERAS):
            c = o.alloc(0x100)
            o.write(c, bytes(0x100))
            o.u32(c, vt)
            self.cams.append(c)
            if p.probe_cw_camera() != k:
                raise SystemExit('FAIL: probe_cw_camera')
        self.compare_all('camera setup')

    # --- the stand-ins ---
    def target(self, t):
        return -1 if t == 0 else t - self.targets if self.targets <= t < self.targets + 8 else -2

    def cam_log(self, o, what):
        k = self.cams.index(o.ecx) if o.ecx in self.cams else -2
        self.log.extend([5, k, what] + ([self.target(o.arg(0)), s32(o.arg(1))] if what == 3 else []))
        return 0

    def cam(self, c):
        return -1 if c == 0 else self.cams.index(c) if c in self.cams else -2

    # --- the original's side ---
    def pointers(self, a):
        super().pointers(a)
        if self.cls(a) == MAIN:
            for off in (0x4ac, 0x4b0, 0x4c0):
                self.find(self.o.r32(a + off))

    def orig_state(self, a):
        v = super().orig_state(a)
        o, c = self.o, self.cls(a)
        r32 = lambda off: s32(o.r32(a + off))  # noqa: E731
        h16 = lambda off: struct.unpack('<h', o.read(a + off, 2))[0]  # noqa: E731
        if c == VIEW:
            v += [r32(off) for off in (0x4c0, 0x4c4, 0x4c8, 0x4cc)]
            v += [self.cam(o.r32(a + 0x4d0)), h16(0x58), r32(0x4d4)]
        elif c == MAIN:
            v += [self.index(o.r32(a + 0x4ac)), self.index(o.r32(a + 0x4b0)), r32(0x4b4)]
            v += [struct.unpack('<b', o.read(a + 0x4b8, 1))[0], r32(0x4bc), self.index(o.r32(a + 0x4c0))]
            v += [r32(0x4c4), h16(0x58)]
        return v

    def orig_cameras(self):
        """probe_cw_state's list from the original, and which entries are floats."""
        o = self.o
        v, floats = [], set()
        for c in self.cams:
            for off, how in CAM_INTS:
                x = o.r32(c + off)
                v.append({'i': s32(x), 'B': x & 0xff, 't': self.target(x), 'p': int(x != 0), 'o': self.index(x)}[how])
            for off in CAM_FLOATS:
                if off in (0x0c, 0x10):  # projSin, projCos: the x87's sin and cos against the host's
                    floats.add(len(v))
                v.append(s32(o.r32(c + off)))
        v += [s32(o.r32(FORCE_REDRAW)), s32(o.r32(SWOOPY_OFF))] + [s32(o.r32(a)) for a in BOX]
        v.append(self.index(o.r32(MAIN_HOLDER)))
        lf = o.r32(LINE_FONT)
        v += [s32(o.r32(lf + 0x10)), s32(o.r32(lf + 0x18))]
        v += [s32(o.r32(self.app + CURSOR_TYPE)), s32(o.r32(self.app + CURSOR)), s32(o.r32(MOUSE_FRAME))]
        frame = o.call(APORT_FRAME, ecx=o.r32(tw.SCREEN_PORT))
        v += [int(o.r32(GLOBAL_PANE) == frame), int(o.r32(GLOBAL_WINDOW) == o.r32(frame))]
        return v, floats

    def compare_all(self, what, heaps=False):
        self.compare(what, heaps=heaps)
        o, p = self.o, self.probe
        out = (I32 * 1024)()
        n = p.probe_cw_state(out)
        got = list(out[:n])
        want, floats = self.orig_cameras()
        if len(got) != len(want):
            self.fail(f'{what}: the cameras and globals: {len(got)} values in the port, {len(want)} in the original')
        for k, (g, w) in enumerate(zip(got, want)):
            if g == w:
                continue
            if k in floats:
                fg, fw = flt(g), flt(w)
                if abs(fg - fw) <= 1e-5 * max(1.0, abs(fw)):
                    continue
                g, w = fg, fw
            where = f'camera {k // 25}\'s value {k % 25}' if k < 25 * CAMERAS else f'global {k - 25 * CAMERAS}'
            self.fail(f'{what}: {where}: port {g}, original {w}')
        ev = (I32 * 6)()
        for i, a in enumerate(self.objs):
            if self.cls(a) != VIEW:
                continue
            p.probe_cw_event(i, ev)
            e = o.read(a + 0x4d8, 0x28)
            typ, obj = struct.unpack_from('<iI', e, 0)
            want = [typ, self.index(obj), *struct.unpack_from('<iiii', e, 0x14)]
            if list(ev) != want:
                self.fail(f'{what}: view {i}\'s last event: port {list(ev)}, original {want}')

    # --- calls on both sides ---
    def make(self, kind, x, y, w, h, name, loose, logged):
        if kind not in (VIEW, MAIN):
            return super().make(kind, x, y, w, h, name, loose, logged)
        o = self.o
        _, vtable, size, ctor = CLASSES[kind]
        a = o.call(tw.OBJ_NEW, stack_args=(size,))
        o.call(ctor or tw.OBJ_CTOR, ecx=a)
        o.u32(a, vtable)
        if kind == VIEW:
            want = s32(self.vcall(a, 'init', x, y, w, h, 0))
        else:
            want = s32(o.call(MAIN_INIT0, ecx=a))
        if not loose:
            self.vcall(self.objs[0], 'addChild', a)
        self.made.append(a)
        got = self.probe.probe_wg_make(kind, x, y, w, h, None, loose, 0)
        if got != want:
            self.fail(f'make {CLASSES[kind][0]}: init gave {got}, the original {want}')
        self.walk()
        self.compare_all(f'make {CLASSES[kind][0]}({x}, {y}, {w}, {h})', heaps=True)
        return len(self.made) - 1

    def op(self, op, i, a=0, b=0, c=0, d=0, e=0, text=None, what=''):
        if op < SET_CAMERA:
            return super().op(op, i, a, b, c, d, e, text=text, what=what)
        o = self.o
        obj = self.objs[i] if i >= 0 else 0
        by = lambda k: self.objs[k] if k >= 0 else 0  # noqa: E731
        tbuf = ctypes.create_string_buffer((text or b'') + bytes(9), len(text or b'') + 9)
        want = 0
        if op == SET_CAMERA:
            o.call(SET_WINDOW_CAMERA, ecx=obj, stack_args=(self.cams[a] if a >= 0 else 0,))
        elif op == TOGGLE:
            o.call(TOGGLE_ZOOM)
        elif op == ZOOM:
            o.call(ZOOM_ACTIVE_PANE, ecx=obj)
        elif op == HOLDER:
            o.u32(MAIN_HOLDER, by(a))
        elif op == DRAG_BOX:
            o.write(obj + 0x4c0, struct.pack('<4I', u(a), u(b), u(c), u(d)))
        elif op == MISSION:
            o.u32(SCENARIO, self.mission if a else 0)
            o.u32(self.mission + 0x290, u(b))
            o.u32(ACTUAL_TIME, u(c))
            o.u32(END_TURN, u(d))
        elif op == INIT:
            data = o.alloc(len(text))
            o.write(data, text)
            cam = self.cams[b]
            o.u32(LAND, self.land)
            want = s32(o.call(CAMERA_INIT, ecx=cam, stack_args=(data, u(a))))
            o.u32(LAND, 0)
            if o.r32(cam + 0xdc):
                self.made.append(o.r32(cam + 0xdc))
        elif op == LEAVE_OP:
            o.call(LEAVE, ecx=obj)
        elif op == INTERFACE:
            o.u32(THE_INTERFACE, self.interface if a else 0)
            o.u32(PROFILE_DATA, u(b))
            self.stats = c
            o.u32(self.manager + 0xac, 0 if c else self.session)
        elif op == CAM_FIELD:
            if a < 0:
                if b == 0:
                    o.u32(SWOOPY_OFF, u(c))
                elif b == 1:
                    o.u32(FORCE_REDRAW, u(c))
                elif b == 2:
                    o.u32(self.app + CURSOR_TYPE, u(c))
                    o.u32(self.app + CURSOR, u(c))
                    o.u32(self.app + CURSOR_FIELD, u(d))
                elif b == 4:
                    o.u32(self.mplayer + 4, self.manager if c else 0)
                else:
                    o.u32(MOUSE_FRAME, u(c))
            else:
                cam = self.cams[a]
                off = {0: 0xd0, 1: 0xe0, 2: 0x5c, 3: 0xbc, 4: 0xc0, 5: 0xc4, 7: 0xdc}.get(b, 0x08)
                value = (0 if c < 0 else self.targets + c) if b == 2 else 0 if b == 7 else u(c)
                o.u32(cam + off, value)
        elif op == IN_MAIN:
            o.u32(obj + 0x4d4, u(a))
        elif op == RETILE_OP:
            o.call(RETILE, ecx=obj)
        elif op == VERTICAL:
            o.call(SET_VERTICAL, ecx=obj, stack_args=(u(a),))
        elif op == TILED:
            o.call(SET_TILED, ecx=obj, stack_args=(u(a),))
        elif op == ACTIVE:
            o.call(SET_ACTIVE_PANE, ecx=obj, stack_args=(by(a),))
        elif op == BOX_OP:
            o.call(DRAW_BOX, ecx=obj, stack_args=(a & 0xff, u(b), u(c), u(d), u(e)))
        elif op == GRID:
            o.u32(obj + 4, u(a))
        got = self.probe.probe_wg_op(op, i, a, b, c, d, e, tbuf)
        if got != want:
            self.fail(f'{what}: op {op} on {i}: {got}, the original {want}')
        return want

    # --- the original's state, for choosing what may be called ---
    def holder(self):
        return self.o.r32(MAIN_HOLDER)

    def camera_of(self, view):
        return self.o.r32(view + 0x4d0) if view and self.cls(view) == VIEW else 0

    def active(self, main):
        n = struct.unpack('<b', self.o.read(main + 0x4b8, 1))[0]
        return n, (self.o.r32(main + 0x4ac + 4 * n) if 0 <= n <= 1 else 0)

    def inactive(self, main):
        n, _ = self.active(main)
        return self.o.r32(main + 0x4b0) if n == 0 else self.o.r32(main + 0x4ac) if n == 1 else 0

    def views_shown(self, a):
        """The views a display of `a` reaches (itself and the views among its children)."""
        out = [a] if self.cls(a) == VIEW else []
        n = min(max(s32(self.o.r32(a + 0x470)), 0), 255)
        for k in range(n):
            out += self.views_shown(self.o.r32(a + 0x74 + 4 * k))
        return out

    def mission_on(self):
        o = self.o
        end, turn = s32(o.r32(END_TURN)), s32(o.r32(wb.EVENT_GLOBALS[7]))
        return o.r32(SCENARIO) != 0 and (end == -1 or turn < end)


def cam_data(r):
    """A random saved layout: pixelScalar, projectionAngle, cameraScale, height, width, left, top, field1c,
    backgroundColor, hazeLevel, ready, position, partNumber, objectClassId."""
    return struct.pack('<ffiffIIiB3xiB3xfffii', r.choice((1.0, 0.5, 1.25)), r.uniform(10, 80), r.choice((1, 100)),
                       float(r.randrange(60, 420)) + r.choice((0, 0.25, 0.5, 0.75)),
                       float(r.randrange(60, 520)) + r.choice((0, 0.5, 0.9)), r.randrange(0, 300), r.randrange(0, 200),
                       r.randrange(5), r.randrange(256), r.randrange(8), r.randrange(2), r.uniform(-4000, 4000),
                       r.uniform(-4000, 4000), r.uniform(0, 300), r.randrange(100), r.randrange(1000))


def run(t, r, n):
    o = t.o
    what = f'run {n}'
    mk = t.make(MAIN, 0, 0, 0, 0, None, False, False)
    main = t.made[mk]
    idx = t.index
    if r.random() < 0.85:
        t.op(HOLDER, 0, idx(main), what=f'{what}: mainHolder')
    views = []
    for k in range(r.choice((2, 3, 3))):
        w, h = r.randrange(80, 400), r.randrange(80, 300)
        vk = t.make(VIEW, r.randrange(0, 640 - w), r.randrange(0, 480 - h), w, h, None, True, False)
        views.append(t.made[vk])
        cam = r.randrange(-1, CAMERAS)
        t.op(SET_CAMERA, idx(t.made[vk]), cam, what=f'{what}: view {k}\'s camera {cam}')
    for v in views[:2]:
        t.op(ADD_PANE, idx(main), idx(v), what=f'{what}: AddPane')
        t.walk()
    t.compare_all(f'{what}: the panes', heaps=True)
    w, h = r.randrange(100, 300), r.randrange(100, 300)
    free = t.made[t.make(VIEW, r.randrange(0, 640 - w), r.randrange(0, 480 - h), w, h, None, False, False)]
    views.append(free)
    t.op(SET_CAMERA, idx(free), r.randrange(CAMERAS), what=f'{what}: the free view\'s camera')
    for step in range(150):
        alive = [v for v in views if v in t.objs]
        v = r.choice(alive)
        i = idx(v)
        roll = r.random()
        at = f'{what}, step {step}'
        if roll < 0.08:
            if r.random() < 0.3:
                t.op(GRID, i, r.randrange(2), what=f'{at}: gridSnap')
            if r.random() < 0.2:
                t.op(CAM_FIELD, 0, -1, 0, r.randrange(2), what=f'{at}: leaveSwoopyOff')
            w, h = r.randrange(1, 640), r.randrange(1, 480)
            t.op(RESIZE, i, w, h, what=f'{at}: resize({w}, {h})')
        elif roll < 0.13:
            sides = [-1 if r.random() < 0.4 else r.randrange(-20, 500) for _ in range(4)]
            t.op(BOX_OP, i, r.randrange(256), *sides, what=f'{at}: drawBox{sides}')
        elif roll < 0.18:
            cam = r.randrange(-1, CAMERAS)
            t.op(SET_CAMERA, i, cam, what=f'{at}: setWindowCamera({cam})')
        elif roll < 0.27:
            k, field = r.randrange(CAMERAS), r.randrange(7)
            value = [r.choice((0, 1, 2, 3, 1, 2)), r.choice((1, 100, 50)), r.randrange(-1, 8),
                     bits(r.uniform(-3000, 3000)), bits(r.uniform(-3000, 3000)), bits(r.uniform(0, 200)),
                     bits(r.uniform(5, 85))][field]
            t.op(CAM_FIELD, 0, k, field, value, what=f'{at}: camera {k}\'s field {field}')
        elif roll < 0.33:
            flag = r.choice((PAUSED, ASKED, MPLAYER, ONLY45, TURN))
            value = r.randrange(0, 12) if flag == TURN else int(r.random() < 0.3)
            t.op(GLOBAL_FLAG, 0, flag, value, what=f'{at}: flag {flag} = {value}')
        elif roll < 0.38:
            limit = r.choice((0, r.randrange(1, 5000)))
            time = r.uniform(0, limit * 1.2 + 10)
            end = r.choice((-1, -1, r.randrange(0, 12)))
            on = int(r.random() < 0.7)
            t.op(MISSION, 0, on, limit, bits(time), end, what=f'{at}: mission {on}, {limit}, {time}, {end}')
        elif roll < 0.42:
            t.op(INTERFACE, 0, int(r.random() < 0.5), r.choice((0, 2, 2, 1)), r.choice((0, 0, 1)),
                 what=f'{at}: the interface')
            if r.random() < 0.5:
                on = int(r.random() < 0.6)
                t.op(CAM_FIELD, 0, -1, 4, on, what=f'{at}: the network session {on}')
        elif roll < 0.45:
            t.op(IN_MAIN, i, int(r.random() < 0.5), what=f'{at}: inMainHolder')
        elif roll < 0.62:
            typ = r.choice((1, 1, 1, 0x12, 0x1a, 0x1a, 0x1c, 8, 9, 2, 0xd))
            target = v if r.random() < 0.85 else main
            if typ == 1 and not t.holder():
                continue
            if typ == 0xd and target == main:
                continue
            ti = idx(target)
            if typ == 1 and t.holder() and t.camera_of(t.active(t.holder())[1]) and t.camera_of(target):
                t.seen['swaps'] += 1
            t.op(EVENT, ti, typ, r.randrange(640), r.randrange(480), r.randrange(1 << 16), r.randrange(-99, 99),
                 what=f'{at}: event {typ:#x} on {ti}')
            t.seen['events'] += 1
        elif roll < 0.72:
            target = main if r.random() < 0.4 else v
            if t.mission_on() and any(not t.camera_of(x) for x in t.views_shown(target)):
                continue
            if target == main and not t.o.r32(SCENARIO):
                continue
            if target == main and o.r32(t.mission + 0x290) and s32(o.r32(main + 0x4c4)) != s32(o.r32(ACTUAL_TIME)):
                t.seen['clocks'] += 1
            if o.r32(wb.EVENT_GLOBALS[MPLAYER]) and o.r32(PROFILE_DATA) == 2 and not o.r32(t.mplayer + 4):
                t.seen['nosession'] += 1
            t.op(DISPLAY, idx(target), what=f'{at}: display {idx(target)}')
            t.seen['displays'] += 1
        elif roll < 0.76:
            if r.random() < 0.3:
                t.op(DRAG_BOX, i, 0, 0, 0, 0, what=f'{at}: no drag box')
            else:
                box = [bits(float(r.randrange(-20, 660)) + r.choice((0, 0.5))) for _ in range(4)]
                t.op(DRAG_BOX, i, *box, what=f'{at}: the drag box')
        elif roll < 0.78:
            t.op(LEAVE_OP, i, what=f'{at}: leave')
        elif roll < 0.80:
            t.op(CAM_FIELD, 0, -1, 2, r.choice((0, 7, 3)), int(r.random() < 0.2), what=f'{at}: the cursor')
        elif roll < 0.93:
            mi = idx(main)
            call = r.randrange(7)
            if call == 0:
                t.op(RETILE_OP, mi, what=f'{at}: Retile')
            elif call == 1:
                t.op(VERTICAL, mi, r.randrange(2), what=f'{at}: SetVertical')
            elif call == 2:
                on = r.randrange(2)
                other = t.inactive(main)
                if other and not t.camera_of(other):
                    continue
                t.op(TILED, mi, on, what=f'{at}: SetTiled({on})')
            elif call == 3:
                n_, pane = t.active(main)
                if n_ >= 0 and not pane:
                    continue
                t.op(ZOOM, mi, what=f'{at}: ZoomActivePane')
                t.seen['zooms'] += 1
            elif call == 4:
                holder = t.holder()
                if not holder:
                    continue
                n_, pane = t.active(holder)
                if n_ >= 0 and not pane:
                    continue
                t.op(TOGGLE, 0, what=f'{at}: ToggleZoom')
                t.seen['zooms'] += 1
            elif call == 5:
                t.op(ACTIVE, mi, idx(r.choice(alive)), what=f'{at}: SetActivePane')
            else:
                panes = [o.r32(main + 0x4ac), o.r32(main + 0x4b0)]
                if 0 not in panes or r.random() < 0.5:
                    pane = r.choice([p_ for p_ in panes if p_] or [v])
                    if pane in panes:
                        t.op(REMOVE_PANE, mi, idx(pane), what=f'{at}: RemovePane')
                elif v not in panes and v != free:
                    t.op(ADD_PANE, mi, i, what=f'{at}: AddPane')
        elif roll < 0.96:
            if sum(1 for x in views if x in t.objs) > 7:
                continue
            k = r.randrange(CAMERAS)
            has = r.randrange(2)
            t.op(INIT, 0, has, k, text=cam_data(r), what=f'{at}: camera {k}\'s init')
            made = o.r32(t.cams[k] + 0xdc)
            if made and made not in views:
                views.append(made)
            t.seen['inits'] += 1
        else:
            if t.mission_on() and not t.camera_of(v):
                continue
            t.op(DISPLAY, i, what=f'{at}: display')
            t.seen['displays'] += 1
        t.walk()
        t.seen['calls'] += 1
        t.compare_all(at, heaps=step % 10 == 9)
    # Every window destroyed: the views (their cameras' windows cleared, as the camera list does), then the main
    # window (no longer mainHolder).
    for v in views:
        if v not in t.objs:
            continue
        k = t.made.index(v)
        t.op(DESTROY, idx(v), what=f'{what}: destroy a view')
        t.made[k] = 0
        t.probe.probe_wg_forget(k)
        for c, cam in enumerate(t.cams):
            if o.r32(cam + 0xdc) == v:
                t.op(CAM_FIELD, 0, c, 7, what=f'{what}: camera {c}\'s window gone')
        t.walk()
        t.compare_all(f'{what}: a view destroyed')
    t.op(HOLDER, 0, -1, what=f'{what}: no mainHolder')
    t.op(DESTROY, idx(main), what=f'{what}: destroy the main window')
    t.made[mk] = 0
    t.probe.probe_wg_forget(mk)
    t.walk()
    t.compare_all(f'{what}: destroyed', heaps=True)


def main():
    runs = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 97)
    t = CamWin()
    try:
        for n in range(runs):
            run(t, r, n)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the camera\'s windows, {runs} runs, {s["calls"]} calls ({s["events"]} events, {s["swaps"]} '
                 f'clicks swapping cameras, {s["displays"]} displays, {s["clocks"]} clocks drawn, {s["zooms"]} zooms, '
                 f'{s["inits"]} Camera::inits, {s["stats"]} statistics lines, {s["nosession"]} network displays with no '
                 f'session, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
