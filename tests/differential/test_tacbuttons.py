"""TacticalMap's part 3 against the original x86 (docs/tacmap.md, MC1-206): TogglePalette, BlinkerHandleEvent, the Armor,
Payload and Rear buttons, ToolPalButton's and ArtilleryButton's enter and leave, ArtilleryButton's draw and
handleEvent, the four switches, ToolPaletteButtonEvent and the tab strip's three events.

    .venv/bin/python tests/differential/test_tacbuttons.py [steps] [seed]

Each step makes test_tacmap.py's random map on both sides (its children the original's stub blocks, the port's spies),
then a random world around the call: the map's own showing word, the children's showing words, the palette buttons'
pushed words, orders and help texts, the interface's order words, the application's grabbed object, +0xae0 and cursor,
the map's help line, the strikes the home commander has left, the screen's answer for the object under the cursor, the
main holder's panes and the map's rectangle. The original's functions run in Unicorn (the application's grab, release
and cursor, cLoadString, SetDisplayType, CallStrike and ToggleZoom stood in for and logged, the rest real); the port's
run on the spies. After each call: the map's state (test_tacmap.py's words), the virtual calls and samples, and this
test's: the application's words, the help line, the buttons' words, the canvas an artillery button draws on.

Not reached by this test: the artillery button's click on a pane of the main view (its camera's inverseProject: the
pane's camera is none here) and ToggleZoom's own call (stood in for).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from terrain import Fail, f32, s32  # noqa: E402
from test_tacmap import APPLICATION, OBJECT_OFFSETS, TERRAIN_TACMAP, THE_INTERFACE, I32, Tac, run_ctor  # noqa: E402

I8P = ctypes.POINTER(ctypes.c_uint8)
GREY, WHITE, BLUE, SCREEN_WINDOW, MAIN_HOLDER, HOME_COMMANDER = 0x007ab174, 0x007ab178, 0x007ab188, 0x007ab154, \
    0x007f0924, 0x007dd0a8
CALLING_TEXT, THIS_INSTANCE = 0x0080a378, 0x007aaedc
SET_DISPLAY_TYPE, PT_IN_RECT, SPRINTF = 0x00744e10, 0x0077a2ac, 0x0075f973  # (__imp__PtInRect@12)
GRAB, RELEASE, SET_CURSOR, C_LOAD_STRING, CALL_STRIKE, TOGGLE_ZOOM = 0x00614910, 0x006149e0, 0x00615690, 0x0075aa30, \
    0x006d2990, 0x006ad930
INVERSE_PROJECT = 0x006ae7d0
HOLDER_VTABLE = 0x0077b0a8  # (any: the stubs below are copied over a vtable of failing slots)

# The functions: (fn id in the probe, original address).
TOGGLE_PALETTE, BLINKER, ARMOR, PAYLOAD, REAR = 0x0073ec90, 0x0073eda0, 0x0073f520, 0x0073f530, 0x0073f540
TP_ENTER, TP_LEAVE, ART_DRAW, ART_EVENT, ART_ENTER, ART_LEAVE = 0x0073f550, 0x0073f580, 0x0073f5f0, 0x0073f790, \
    0x0073fbc0, 0x0073fbf0
MAP_SW, SALVAGE_SW, INFO_SW, MISSION_SW = 0x0073fc20, 0x0073fc50, 0x0073fd00, 0x0073fdb0
PAL_EVENT, TAB_STRIP, TAB_TOP, TAB_BOTTOM = 0x0073fe60, 0x0073ff50, 0x007400a0, 0x007400f0
SIGNATURES = {
    'probe_tmap_buttons_setup': ([I8P], I32), 'probe_tmap_buttons_release': ([], None),
    'probe_tmap_string': ([ctypes.c_char_p], None),
    'probe_tmap_buttons_world': ([I32, I32, I32, ctypes.POINTER(I32), ctypes.POINTER(I32), I8P], None),
    'probe_tmap_camera': ([I32], None), 'probe_tmap_showing': ([I32, I32], None), 'probe_tmap_app': ([I32, I32, I32], None),
    'probe_tmap_app_current': ([I32], None), 'probe_tmap_app_out': ([ctypes.POINTER(I32)], None),
    'probe_tmap_art_set': ([I32, I32, I32, I32, ctypes.c_char_p], None),
    'probe_tmap_art_out': ([I32, ctypes.POINTER(I32)], None), 'probe_tmap_pal_text': ([I32, I32, ctypes.c_char_p], None),
    'probe_tmap_help_out': ([I32, ctypes.POINTER(I32), ctypes.c_char_p], None),
    'probe_tmap_help_set': ([I32, I32, I32], None), 'probe_tmap_art_draw': ([I32], None),
    'probe_tmap_canvas_out': ([I8P], None), 'probe_tmap_btn_call': ([I32] * 6, None),
    'probe_tmap_pushed': ([I32], I32), 'probe_tmap_maprect': ([I32] * 4, None), 'probe_tmap_holder': ([I32], None),
    'probe_tmap_btn': ([I32, I32, I32, I32], None), 'probe_tmap_type': ([I32], None),
}
CANVAS = 32 * 12


class TacB(Tac):
    def __init__(self, rng):
        super().__init__(rng)
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.ready = False
        self.showing = {}
        self.sprintfs = []
        self.sessions = 0

    # The original's one-time stand-ins.
    def init_buttons(self):
        o = self.o
        self.ready = True
        # The children's showing word: +0xfc sets it, +0x104 reads it (the real aObject's).
        o.stub_import(self.child_vt + 0xfc, lambda o_: self.set_showing(self.ids[o_.ecx], s32(o_.arg(0)), True), 4)
        o.stub_import(self.child_vt + 0x104, lambda o_: self.showing.get(self.ids[o_.ecx], 0), 0)
        # The panes (ids 100..102): globalX, globalY, pointInside, handleEvent, GetCamera.
        self.pane_vt = o.alloc(0x180)
        self.fill(self.pane_vt, 0x180)
        self.pane_words = [[0, 0, 0] for _ in range(3)]
        o.stub_import(self.pane_vt + 0x38, lambda o_: self.pane_words[self.pane_index(o_.ecx)][0], 0)
        o.stub_import(self.pane_vt + 0x3c, lambda o_: self.pane_words[self.pane_index(o_.ecx)][1], 0)
        o.stub_import(self.pane_vt + 0x48, lambda o_: self.log.append(
            (0x48, self.ids[o_.ecx], s32(o_.arg(0)), s32(o_.arg(1)))) or self.pane_words[self.pane_index(o_.ecx)][2], 8)
        o.stub_import(self.pane_vt + 0x54, lambda o_: self.note(0x54, o.r32(o.arg(0)), o.read(o.arg(0) + 0xe, 1)[0]), 4)
        o.stub_import(self.pane_vt + 0x100, lambda o_: self.note(0x100) or (self.camera_block if self.camera_on else 0), 0)
        self.camera_on, self.camera_block = False, o.alloc(0x40)

        def inverse(o_):  # (Camera::inverseProject: the screen point logged, a point of its own answered)
            x, y = struct.unpack('<2f', o.read(o_.arg(0), 8))
            self.log.append((0x101, 0, struct.unpack('<i', struct.pack('<f', x))[0], struct.unpack('<i', struct.pack('<f', y))[0]))
            o.write(o_.arg(1), struct.pack('<3f', f32(x * 2.0 + 1.0), f32(y * 2.0 - 3.0), 7.0))
            return 1
        o.stub_function(INVERSE_PROJECT, inverse, 8)
        self.panes = [o.alloc(0x40) for _ in range(3)]
        for pane in self.panes:
            o.u32(pane, self.pane_vt)
        # The main holder (+0x154 GetActivePane, +0x158 GetInactivePane) and the screen (+0x44 findObject).
        self.holder_vt = o.alloc(0x180)
        self.fill(self.holder_vt, 0x180)
        self.active = self.inactive = 0
        o.stub_import(self.holder_vt + 0x154, lambda o_: self.active, 0)
        o.stub_import(self.holder_vt + 0x158, lambda o_: self.inactive, 0)
        self.holder2 = o.alloc(0x40)
        o.u32(self.holder2, self.holder_vt)
        self.screen_vt = o.alloc(0x180)
        self.fill(self.screen_vt, 0x180)
        self.screen_answer = 0
        o.stub_import(self.screen_vt + 0x44, lambda o_: self.log.append(
            (0x44, 97, s32(o_.arg(0)), s32(o_.arg(1)))) or self.screen_answer, 8)
        self.screen = o.alloc(0x40)
        o.u32(self.screen, self.screen_vt)
        self.saved = {at: o.r32(at) for at in (SCREEN_WINDOW, MAIN_HOLDER, HOME_COMMANDER, GREY, WHITE, BLUE)}
        o.u32(SCREEN_WINDOW, self.screen)
        # The strikes left, the three fonts (the dot font, its colors 0, 0x40 and 0x80 on).
        self.commander = o.alloc(0xa0)
        o.u32(HOME_COMMANDER, self.commander)
        font = self.font_buf = ctypes.create_string_buffer(0x10000)
        size = self.probe.probe_tmap_buttons_setup(ctypes.cast(font, I8P))
        self.font_data = o.alloc(size)
        o.write(self.font_data, font.raw[:size])
        self.font_blocks = []
        for k, global_at in enumerate((GREY, WHITE, BLUE)):
            block = o.alloc(0x104)
            o.u32(block, self.font_data)
            o.write(block + 4, bytes((k * 0x40 + i) & 0xff for i in range(256)))
            o.u32(global_at, block)
            self.font_blocks.append(block)
        self.art_vt = o.alloc(0x180)  # (the real button's vtable, for the draw: aButton::draw calls its virtuals)
        o.write(self.art_vt, o.read(0x00784770, 0x180))
        # The button's canvas: a 32 by 12 pane.
        self.canvas = o.alloc(CANVAS)
        window, pane, port = o.alloc(0x20), o.alloc(0x20), o.alloc(0x40)
        o.write(window, struct.pack('<IiiII', self.canvas, 31, 11, 0, 0))
        o.write(pane, struct.pack('<Iiiii', window, 0, 0, 31, 11))
        o.u32(port + 0x10, pane)
        self.canvas_port = port
        # The application's grab, release and cursor (the real ones call Windows); SetDisplayType, CallStrike,
        # cLoadString and ToggleZoom logged or stood in for.
        o.stub_function(GRAB, lambda o_: o.u32(self.app + 0xaa0, o_.arg(0)) or 0, 4)
        o.stub_function(RELEASE, lambda o_: o.u32(self.app + 0xaa0, 0) or 0, 0)
        o.stub_function(SET_CURSOR, lambda o_: o.u32(self.app + 0xadc, o_.arg(0)) if o.r32(self.app + 0xae0) == 0 else 0, 4)
        o.stub_function(SET_DISPLAY_TYPE, lambda o_: self.log.append((0x744e10, 99, s32(o_.arg(0)), 0)) or 0, 4)

        def strike(o_):
            where = o_.arg(1)
            x, y, z = (o.r32(where + 4 * i) for i in range(3))
            self.log.extend([(0x6d2990, 98, s32(o_.arg(0)), s32(o_.arg(3))), (0x6d2991, 98, s32(o_.arg(4)), s32(o_.arg(5))),
                             (0x6d2992, 98, s32(x), s32(y)), (0x6d2993, 98, s32(z), 0)])
            return 0
        o.stub_function(CALL_STRIKE, strike, 0x18)
        text = ctypes.create_string_buffer(0x100)
        self.probe.probe_tmap_string(text)
        self.string98 = text.value + b'\0'
        o.stub_function(C_LOAD_STRING, lambda o_: (o.write(o_.arg(2), self.string98), len(self.string98) - 1)[1], 0)
        o.stub_function(TOGGLE_ZOOM, lambda o_: 0, 0)

        def sprintf(o_):  # (the CRT's, for the two formats here: "%02i" and a "%s" text)
            fmt = o.read(o_.arg(1), 0x100).split(b'\0')[0].decode('latin-1')
            args, text, k = 2, '', 0
            while k < len(fmt):
                if fmt.startswith('%02i', k):
                    text += '%02d' % s32(o_.arg(args))
                    args, k = args + 1, k + 4
                elif fmt.startswith('%s', k):
                    text += o.read(o_.arg(args), 0x40).split(b'\0')[0].decode('latin-1')
                    args, k = args + 1, k + 2
                else:
                    text += fmt[k]
                    k += 1
            o.write(o_.arg(0), text.encode('latin-1') + b'\0')
            self.sprintfs.append(text)
            return len(text)
        o.stub_function(SPRINTF, sprintf, 0)

        def pt_in_rect(o_):  # (Windows' PtInRect: right and bottom outside)
            left, top, right, bottom = (s32(o_.r32(o_.arg(0) + 4 * i)) for i in range(4))
            x, y = s32(o_.arg(1)), s32(o_.arg(2))
            return int(left <= x < right and top <= y < bottom)
        o.stub_import(PT_IN_RECT, pt_in_rect, 12)
        o.u32(THIS_INSTANCE, 0x400000)

    def restore(self):
        for at, v in self.saved.items():
            self.o.u32(at, v)
        self.showing = {}

    def pane_index(self, address):
        return self.panes.index(address)

    def set_showing(self, ident, v, log):
        if log:
            self.log.append((0xfc, ident, v, 0))
        self.showing[ident] = v
        return 0

    def register(self):
        """The ids of the world's own objects, after make() reset them."""
        for k, pane in enumerate(self.panes):
            self.ids[pane] = 100 + k
        self.ids[self.icon_obj] = 96
        self.ids[self.holder2] = 95
        self.ids[self.screen] = 97

    def address(self, ident):
        if ident == 96:
            return self.icon_obj
        if ident >= 100:
            return self.panes[ident - 100]
        if ident == 99:
            return self.map
        return self.o.r32(self.map + OBJECT_OFFSETS[ident])

    def id_of(self, address):
        if address == 0:
            return -1
        return self.ids.get(address, -2)

    # The state this test adds to test_tacmap's.
    def orig_extra(self, art_ids):
        o, m = self.o, self.map
        out = [self.id_of(o.r32(self.app + 0xaa0)), s32(o.r32(self.app + 0xae0)), s32(o.r32(self.app + 0xadc))]
        help_ptr = o.r32(m + 0x7f4)
        kind = 0 if help_ptr == 0 else 2 if help_ptr == CALLING_TEXT else 1
        text = b''
        if help_ptr:
            text = o.read(help_ptr, 0x40).split(b'\0')[0]
        out += [kind, s32(o.r32(m + 0x7f8)), s32(o.r32(m + 0x7fc)), text]
        a24 = self.address(24)
        out.append(s32(o.r32(a24 + 0x4c8)) if a24 else -7)
        for ident in art_ids:
            a = self.address(ident)
            out += [s32(o.r32(a + 0x4c8)), s32(o.r32(a + 0x4c0)), s32(o.r32(a + 0x500)), s32(o.r32(a + 0x504))]
        return out

    def port_extra(self, art_ids):
        p = self.probe
        app = (I32 * 3)()
        p.probe_tmap_app_out(app)
        out = list(app)
        words = (I32 * 3)()
        text = ctypes.create_string_buffer(0x40)
        p.probe_tmap_help_out(0, words, text)
        out += [words[0], words[1], words[2], text.value]
        out.append(p.probe_tmap_pushed(24) if self.address(24) else -7)
        for ident in art_ids:
            w = (I32 * 4)()
            p.probe_tmap_art_out(ident, w)
            out += list(w)
        return out

    def compare_extra(self, what, art_ids):
        orig, port = self.orig_extra(art_ids), self.port_extra(art_ids)
        if orig != port:
            k = next(i for i in range(len(orig)) if orig[i] != port[i])
            raise Fail(f'{what}: the buttons\' state differs at word {k}: original {orig[k]!r}, port {port[k]!r}\n'
                       f'  original {orig}\n  port     {port}')


def event_block(t, type_, key, x, y):
    o = t.o
    e = o.alloc(0x30)
    o.write(e, bytes(0x30))
    o.u32(e, type_)
    o.write(e + 0xe, bytes([key & 0xff]))
    o.u32(e + 0x14, x & 0xffffffff)
    o.u32(e + 0x18, y & 0xffffffff)
    return e


def present_ids(t, ids):
    return all(t.present[i] for i in ids)


def world(t, rng, pals=True, bias=None):
    """The random world around a call, on both sides."""
    o, p = t.o, t.probe
    t.register()
    p.probe_tmap_buttons_setup(ctypes.cast(t.font_buf, I8P))  # (make() reset the map's hooks)
    # The map's showing, the children's showing words.
    shown = rng.choice((0, 1, -1))
    o.u32(t.map + 0x54, shown & 0xffffffff)
    p.probe_tmap_showing(99, shown)
    t.showing = {}
    for ident in (24, 25):
        if t.present[ident]:
            v = rng.choice((0, 1, -1))
            t.showing[ident] = v
            p.probe_tmap_showing(ident, v)
    # The palette buttons (ids 4..10, the zoom 11): pushed, order, text.
    for ident in range(4, 12):
        if not t.present[ident]:
            continue
        a = t.address(ident)
        pushed = rng.choice((0, 0, 1, -1))
        order = rng.choice((0x35, 3, 7, 0x11, 0, 9, 0x35))
        name = bytes(rng.randrange(65, 90) for _ in range(rng.randrange(0, 12)))
        o.u32(a + 0x4c8, pushed & 0xffffffff)
        o.u32(a + 0x4d8, order)
        o.write(a + 0x4dc, name + bytes(0x34 - len(name)))
        p.probe_tmap_btn(ident, 0, pushed, order)
        p.probe_tmap_pal_text(ident, order, name)
    for ident in (24,):
        if t.present[ident]:
            a = t.address(ident)
            pushed = rng.choice((0, 1, -1))
            o.u32(a + 0x4c8, pushed & 0xffffffff)
            p.probe_tmap_btn(24, 0, pushed, 0)
    # The interface's order words.
    for at, v in ((0xa0, rng.choice((0, 0, 3, 0x11))), (0x18, rng.choice((0, 0, -1, 5)))):
        o.u32(t.interface + at, v & 0xffffffff)
        p.probe_tmap_iface(at, v)
    # The application: grabbed, +0xae0, cursor 0, current object.
    objects = [i for i in range(35) if t.present[i]]
    grabbed = rng.choice([-1, -1] + objects)
    ae0 = rng.choice((0, 0, -1))
    o.u32(t.app + 0xaa0, t.address(grabbed) if grabbed >= 0 else 0)
    o.u32(t.app + 0xae0, ae0 & 0xffffffff)
    o.u32(t.app + 0xadc, 0)
    o.u32(t.app + 0xaa8, 0)
    p.probe_tmap_app(grabbed, ae0, 0)
    # The map's help line.
    calling, f7f8, help_ = rng.choice((0, 0, -1)), rng.choice((-1, 5)), rng.choice((0, 1))
    o.u32(t.map + 0x7fc, calling & 0xffffffff)
    o.u32(t.map + 0x7f8, f7f8 & 0xffffffff)
    o.u32(t.map + 0x7f4, CALLING_TEXT if help_ else 0)
    o.write(CALLING_TEXT, bytes(0x40))
    p.probe_tmap_help_set(calling, f7f8, help_)
    # The map's rectangle (+0x4cc) and the strikes left.
    rect = [rng.randrange(-20, 40), rng.randrange(-20, 40)]
    rect += [rect[0] + rng.randrange(0, 80), rect[1] + rng.randrange(0, 80)]
    o.write(t.map + 0x4cc, struct.pack('<4i', *rect))
    p.probe_tmap_maprect(*rect)
    strikes = [rng.choice((0, 1, 5, 99, -1)) for _ in range(4)]
    for k, v in enumerate(strikes):
        o.u32(t.commander + 0x8c + 4 * k, v & 0xffffffff)
    # The screen's answer and the holder's panes.
    pool = [-1] * 3 + [i for i in objects] + [100, 101, 102, 96] + ([bias] * 8 if bias is not None else [])
    screen, active, inactive = rng.choice(pool), rng.choice([-1, 100, 101, 102]), rng.choice([-1, 100, 101, 102])
    if bias is not None and active >= 0 and rng.random() < 0.4:  # (the cursor over the active pane: the strike by the camera)
        screen = active
    t.camera_on = rng.random() < 0.6
    p.probe_tmap_camera(1 if t.camera_on else 0)
    t.screen_answer = t.address(screen) if screen >= 0 else 0
    t.active = t.address(active) if active >= 0 else 0
    t.inactive = t.address(inactive) if inactive >= 0 else 0
    o.u32(MAIN_HOLDER, t.holder2)
    o.u32(SCREEN_WINDOW, t.screen)
    o.u32(HOME_COMMANDER, t.commander)
    for global_at, block in zip((GREY, WHITE, BLUE), t.font_blocks):
        o.u32(global_at, block)
    t.pane_words = [[rng.randrange(-50, 100), rng.randrange(-50, 100), rng.choice((0, 1))] for _ in range(3)]
    canvas = bytes(rng.randrange(256) for _ in range(CANVAS))
    o.write(t.canvas, canvas)
    flat = (I32 * 9)(*(w for words in t.pane_words for w in words))
    p.probe_tmap_buttons_world(screen, active, inactive, flat, (I32 * 4)(*strikes), (ctypes.c_uint8 * CANVAS)(*canvas))
    t.log.clear()
    t.samples.clear()
    p.probe_tmap_holder(1)
    return dict(grabbed=grabbed, screen=screen, active=active, inactive=inactive, rect=rect, strikes=strikes)


def finish_round(t, what, art_ids=()):
    t.compare(what)
    t.compare_extra(what, art_ids)


def run(t, rng, fn):
    o, p = t.o, t.probe
    f = t.fields
    if not t.ready:
        t.init_buttons()
    pal_ok = present_ids(t, range(4, 12))
    where = f'{fn} (zoom {f["zoom"]} f7c4 {f["f7c4"]} hidden {f["hidden"]})'
    # (the same conditions as test_tacmap's hide round: the real HideMe runs on both sides)
    hide_ok = t.with_sound and t.present[20]
    bias = None
    if fn == 'artevent':
        bias = rng.choice([i for i in range(4) if t.present[i]] or [None])
    w = world(t, rng, bias=bias)
    ex = rng.choice  # (short)
    if fn == 'togglepal':
        if not (present_ids(t, (24, 25)) and pal_ok and t.with_sound):
            return
        t.call(TOGGLE_PALETTE)
        p.probe_tmap_btn_call(0, -1, 0, 0, 0, 0)
    elif fn == 'blinker':
        objs = [i for i in range(35) if t.present[i]]
        if not objs or w['screen'] < 0 or w['screen'] == 96:
            return
        target = ex(objs)
        bx, by = rng.randrange(-5, 99), rng.randrange(-5, 99)
        e = event_block(t, 1, 0, bx, by)
        t.call(BLINKER, args=(t.address(target), e))
        p.probe_tmap_btn_call(1, target, 1, 0, bx, by)
    elif fn == 'modes':
        if not (present_ids(t, (27, 28, 29)) and t.with_sound):
            return
        k = rng.randrange(3)
        o.write(t.map + 0x800, bytes([rng.choice((0, 1, 2, 255))]))
        p.probe_tmap_call(26, o.read(t.map + 0x800, 1)[0], 0, (I32 * 8)())
        t.call((ARMOR, PAYLOAD, REAR)[k])
        p.probe_tmap_btn_call(2 + k, -1, 0, 0, 0, 0)
    elif fn == 'palenter':
        ident = rng.choice([i for i in range(4, 12) if t.present[i]] or [None])
        if ident is None:
            return
        leave = rng.choice((0, 1))
        t.call(TP_LEAVE if leave else TP_ENTER, ecx=t.address(ident))
        p.probe_tmap_btn_call(14 if leave else 13, ident, 0, 0, 0, 0)
        finish_round(t, f'{where} id {ident}')
        t.seen[fn] = t.seen.get(fn, 0) + 1
        return
    elif fn == 'artenter':
        ident = rng.choice([i for i in range(4) if t.present[i]] or [None])
        if ident is None:
            return
        name = bytes(rng.randrange(65, 90) for _ in range(rng.randrange(0, 20)))
        o.write(t.address(ident) + 0x4cc, name + bytes(0x34 - len(name)))
        p.probe_tmap_art_set(ident, 0, 0, 0, name)
        leave = rng.choice((0, 1))
        t.call(ART_LEAVE if leave else ART_ENTER, ecx=t.address(ident))
        p.probe_tmap_btn_call(16 if leave else 15, ident, 0, 0, 0, 0)
        finish_round(t, f'{where} id {ident}', (ident,))
        t.seen[fn] = t.seen.get(fn, 0) + 1
        return
    elif fn == 'artdraw':
        ident = rng.choice([i for i in range(4) if t.present[i]] or [None])
        if ident is None:
            return
        kind = rng.choice((0xf8, 0xf9, 0xfa, 0x204))  # (any other kind prints the stack's leftovers on the original's side: FIX (A))
        disabled, grabbed = rng.choice((0, -1)), rng.choice((0, 0, -1))
        a = t.address(ident)
        o.u32(a + 0x4c8, kind)
        o.u32(a + 0x4c0, disabled & 0xffffffff)
        o.u32(a + 0x504, grabbed & 0xffffffff)
        o.u32(a, t.art_vt)
        o.u32(a + 0x498, t.canvas_port)
        o.u32(a + 0x4c4, 0)
        o.u32(a + 0x4ac, 0), o.u32(a + 0x4b0, 0), o.u32(a + 0x4b4, 0)
        p.probe_tmap_art_set(ident, kind, disabled, grabbed, b'')
        # (this button grabbed and current, now and then)
        if rng.random() < 0.5:
            o.u32(t.app + 0xaa0, a)
            o.u32(t.app + 0xae0, 0)
            p.probe_tmap_app(ident, 0, 0)
            if rng.random() < 0.7:
                o.u32(t.app + 0xaa8, a)
                p.probe_tmap_app_current(ident)
        t.sprintfs.clear()
        from unicorn import UC_HOOK_CODE
        hits = []
        handle = o.uc.hook_add(UC_HOOK_CODE, lambda uc, address, size, ud: hits.append(hex(address)) if address in (
            0x60abf0, 0x609f10, 0x73f6e9, 0x73f6f7, 0x60cbe0, 0x73f6e1) else None)
        t.call(ART_DRAW, ecx=a)
        o.uc.hook_del(handle)
        p.probe_tmap_art_draw(ident)
        pc = (ctypes.c_uint8 * CANVAS)()
        p.probe_tmap_canvas_out(pc)
        if bytes(pc) != o.read(t.canvas, CANVAS):
            k = next(i for i in range(CANVAS) if bytes(pc)[i] != o.read(t.canvas, CANVAS)[i])
            raise Fail(f'{where} kind {kind:#x} disabled {disabled} strikes {w["strikes"]} sprintf {t.sprintfs} hits {hits} fonts {[hex(o.r32(g)) for g in (GREY, WHITE, BLUE)]} grabbed {grabbed}: the canvas differs at {k % 32},{k // 32} (original set {[i for i, v in enumerate(o.read(t.canvas, CANVAS)) if v][:12]}, port {[i for i, v in enumerate(bytes(pc)) if v][:12]}): original '
                       f'{o.read(t.canvas, CANVAS)[k]}, port {bytes(pc)[k]}')
        finish_round(t, f'{where} id {ident} kind {kind:#x}', (ident,))
        t.seen[fn] = t.seen.get(fn, 0) + 1
        return
    elif fn == 'artevent':
        ident = bias
        if ident is None or not t.with_sound:
            return
        a = t.address(ident)
        kind = rng.choice((0x100, 5, 0x101))  # (not a strike CallStrike would carry out)
        disabled, grabbed = rng.choice((0, 0, 0, 0, 0, 0, -1)), rng.choice((0, -1, -1, -1))
        if rng.random() < 0.6:  # (a second click, with the display on the map: the point is tested against the rectangle)
            disabled, grabbed = 0, -1
            o.u32(t.map + 0x7c4, 0)
            p.probe_tmap_type(0)
        name = bytes(rng.randrange(65, 90) for _ in range(rng.randrange(0, 20)))
        o.u32(a + 0x4c8, kind)
        o.u32(a + 0x4c0, disabled & 0xffffffff)
        o.u32(a + 0x504, grabbed & 0xffffffff)
        o.write(a + 0x4cc, name + bytes(0x34 - len(name)))
        p.probe_tmap_art_set(ident, kind, disabled, grabbed, name)
        type_ = rng.choice((1, 4, 4, 4, 4, 4, 8, 8, 7, 0x13, 0))
        if disabled != 0:
            type_ = rng.choice((1, 1, 4, 8))
        if rng.random() < 0.4:  # (the button grabbed, as a disabled one lets go of)
            o.u32(t.app + 0xaa0, a)
            p.probe_tmap_app(ident, s32(o.r32(t.app + 0xae0)), 0)
        if disabled == 0 and grabbed == -1 and rng.random() < 0.7:
            type_ = 4
        key = rng.choice((8, 0x1b, 65))
        if w['screen'] == 96 and type_ != 4:
            return  # (the mech bar's own handleEvent would run on the port's side)
        if type_ == 4 and grabbed != 0 and w['active'] < 0:
            return  # (no active pane: the original calls through address 0, the port goes to the inactive pane: FIX (A))
        mx, my = t.map_script['gx'], t.map_script['gy']
        cx = mx + rng.choice((w['rect'][0] - 1, w['rect'][0], w['rect'][2] - 1, w['rect'][2], rng.randrange(rect_min(w), rect_max(w))))
        cy = my + rng.choice((w['rect'][1] - 1, w['rect'][1], w['rect'][3] - 1, w['rect'][3], rng.randrange(rect_min(w, 1), rect_max(w, 1))))
        e = event_block(t, type_, key, cx, cy)
        p.probe_tmap_holder(1)
        try:
            t.call(ART_EVENT, ecx=a, args=(e,))
        except Fail as err:
            raise Fail(f'{err}\n  event {type_} key {key} at {cx},{cy} grabbed {grabbed} disabled {disabled} world {w}, panes {t.pane_words}, '
                       f'ids {[hex(x) for x in (a, t.screen_answer, t.active, t.inactive)]}')
        p.probe_tmap_btn_call(17, ident, type_, key, cx, cy)
        finish_round(t, f'{where} id {ident} event {type_} key {key} at {cx},{cy} kind {kind:#x} grabbed {grabbed} '
                        f'disabled {disabled}', (ident,))
        t.seen[fn + f' {type_}'] = t.seen.get(fn + f' {type_}', 0) + 1
        return
    elif fn == 'switch':
        if not hide_ok:
            return
        which = rng.randrange(4)
        t.call((MAP_SW, SALVAGE_SW, INFO_SW, MISSION_SW)[which])
        p.probe_tmap_btn_call((5, 6, 7, 8)[which], -1, 0, 0, 0, 0)
    elif fn == 'palevent':
        ident = rng.choice([i for i in range(4, 12) if t.present[i]] or [None])
        if ident is None or not pal_ok or not t.with_sound:
            return
        type_ = rng.choice((0x14, 0x14, 0x14, 1, 4))
        e = event_block(t, type_, 0, 0, 0)
        p.probe_tmap_holder(0)  # (ToggleZoom is stood in for on the original's side)
        t.call(PAL_EVENT, args=(t.address(ident), e))
        p.probe_tmap_btn_call(9, ident, type_, 0, 0, 0)
    elif fn == 'tabstrip':
        if not hide_ok:
            return
        ident = rng.choice([i for i in range(35) if t.present[i]] or [None])
        if ident is None:
            return
        t.script_object(ident, rng)
        type_ = rng.choice((1, 1, 1, 1, 4, 7, 0x13))
        gy = t.scripts[ident]['gy']
        cy = gy + rng.choice((0x1b, 0x1c, 0x4b, 0x4c, 0x73, 0x74, 0xad, 0xae, 0xe2, 0xe3, rng.randrange(-20, 300)))
        e = event_block(t, type_, 0, 3, cy)
        t.call(TAB_STRIP, args=(t.address(ident), e))
        p.probe_tmap_btn_call(10, ident, type_, 0, 3, cy)
    elif fn == 'tabtop':
        if not hide_ok:
            return
        type_ = rng.choice((1, 1, 7, 4, 0x13))
        e = event_block(t, type_, 0, 3, 3)
        t.call(TAB_TOP, args=(t.map, e))
        p.probe_tmap_btn_call(11, 99, type_, 0, 3, 3)
    elif fn == 'tabbottom':
        if not hide_ok:
            return
        type_ = rng.choice((1, 1, 7, 4, 0x13))
        e = event_block(t, type_, 0, 3, 3)
        t.call(TAB_BOTTOM, args=(t.map, e))
        p.probe_tmap_btn_call(12, 99, type_, 0, 3, 3)
    finish_round(t, where)
    t.seen[fn] = t.seen.get(fn, 0) + 1


def rect_min(w, axis=0):
    return w['rect'][axis] - 10


def rect_max(w, axis=0):
    return w['rect'][axis + 2] + 10


FUNCS = ('togglepal', 'blinker', 'modes', 'palenter', 'artenter', 'artdraw', 'artevent', 'artevent', 'switch', 'palevent',
         'tabstrip', 'tabtop', 'tabbottom')


def main():
    steps = int(sys.argv[1]) if len(sys.argv) > 1 else 6000
    rng = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 206)
    t = None
    try:
        t = TacB(rng)
        for name in ('Achilles', 'm0506'):
            r = t.load(name)
            if r != 0:
                raise Fail(f'{name}: the map would not load ({r})')
            iface = t.o.r32(THE_INTERFACE)
            made = t.o.r32(TERRAIN_TACMAP)
            run_ctor(t)
            for k in range(steps // 2):
                fn = FUNCS[k % len(FUNCS)]
                t.star_alone = fn == 'switch'
                t.make(rng, False)
                run(t, rng, fn)
            t.restore()
            t.probe.probe_tmap_buttons_release()
            t.probe.probe_tmap_release()
            t.o.u32(TERRAIN_TACMAP, made)
            t.o.u32(THE_INTERFACE, iface)
            t.unload(name, True)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    seen = ', '.join(f'{v} {k}' for k, v in sorted(t.seen.items()))
    finish(True, f'OK: {steps} steps ({seen}): the port matched the original')


if __name__ == '__main__':
    main()
