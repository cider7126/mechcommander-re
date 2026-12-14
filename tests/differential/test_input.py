"""The game's events and cursor against the original x86 (docs/input.md).

    .venv/bin/python tests/differential/test_input.py [rounds]

Both sides get the same Windows input (GetKeyState, GetAsyncKeyState and GetMessagePos stood in for on the
original's side; the port's own winput fed the same presses) and the same objects: a few, each with what
findObject gives on it and its parent, whose calls (handleEvent, enter, leave, bringToFront) are recorded with each
event in the original's 0x28-byte layout. After each call the recorded calls and events and every global the code
touches are compared.

- Cheat: the exe's eight codes and random ones (lengths 0 to 20, negative), against the last characters typed in
  any case, near and across the ring's end, with bytes above 0x7f.
- translateMessage: random window messages (keys, characters, timers, the mouse's, others, from 0x1400 on) with
  random wParam, lParam (repeat counts), Ctrl, Shift and Alt held, the cursor anywhere (GetMessagePos's 16 bits),
  cheats on or off, a scenario or not; through handleEvent to the objects, as the game's chain runs.
- handleEvent: random events (every type, the shell's keys with Ctrl and Alt held or not) with a text box, a grabbed
  object, a modal one, the mission results screen, the cursor's current object, the feature screen, the pause and
  network flags; Pause with Alt (the user break) and Ctrl+Alt+V (the version box) are left out.
- CheckMouse: random runs of button presses and releases between polls (pressed and let go in one frame too) and
  cursor moves, with Ctrl, Shift and Alt.
- aSystem: setScrollRect, SetCurrentCursor (the interface's cursors), showCursor, setText, releaseText, grab,
  release, setModalObject.
- SaveMouseBackBuffer and EraseMouseInBuffer with cursors.pak's shapes, anywhere on screens of several sizes (the
  edges, off the screen).
"""
import atexit
import ctypes
import random
import struct
import sys
from pathlib import Path

from unicorn import UcError

sys.path.insert(0, str(Path(__file__).parent))
from original import ROOT, STUBS, Original, finish, load_probe  # noqa: E402
from vfx import Table, stale_tables  # noqa: E402

I32, U32, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_char_p
PI32 = ctypes.POINTER(I32)
CHEAT, TRANSLATE, HANDLE_EVENT, CHECK_MOUSE = 0x006117c0, 0x00611860, 0x00610fb0, 0x006127e0
SET_SCROLL, SET_CURSOR, SHOW_CURSOR, SET_TEXT, RELEASE_TEXT = 0x0060e400, 0x00615690, 0x00615730, 0x00614970, \
    0x006149f0
GRAB, RELEASE, SET_MODAL = 0x00614910, 0x006149e0, 0x006148d0
SAVE_MOUSE, ERASE_IN_BUFFER = 0x0061df00, 0x0061f080
CHEAT_CODES = [0x00789f0c, 0x00789f18, 0x00789f24, 0x00789f2c, 0x00789f34, 0x00789f3c, 0x00789f50, 0x00789f6c]
# Windows' imports.
MESSAGE_BEEP, GET_KEY_STATE, GET_ASYNC_KEY_STATE, GET_MESSAGE_POS, MAP_WINDOW_POINTS = 0x0077a220, 0x0077a224, \
    0x0077a21c, 0x0077a28c, 0x0077a210
SET_CAPTURE, RELEASE_CAPTURE, ANIMATE_PALETTE, SET_DIB_COLORS = 0x0077a284, 0x0077a288, 0x0077a04c, 0x0077a050
# The game's own, stood in for (the port's hooks).
BETTY, HEAL_ALL, DEAD_EYE, REVEAL_ALL, DISABLE, KILL = 0x0073a5d0, 0x006c88c0, 0x006c8a20, 0x0073b1f0, 0x006983e0, \
    0x006983f0
INTERFACE_EVENT, ASSERT = 0x006cc4c0, 0x00644250
# Globals.
APPLICATION, CHEAT_KEY, OUTPUT_READY, TACTICAL_MAP = 0x007aae80, 0x007a9f0c, 0x007ab108, 0x00809ef4
CURSOR_SHAPES, OFFSCREEN, WIDTH, HEIGHT, MOUSE_BUFFER = 0x007ab114, 0x007ab104, 0x00789f70, 0x00789f74, 0x007abaac
MOUSE_FRAME = 0x007bbbbc
AG = [0x0078aaf8, 0x0078aafc, 0x0078ab00, 0x0078ab04, 0x0078ab08, 0x007ab2a4, 0x007ab2a0, 0x007bbbb4]
# probe_input_state's globals, in its order: (address, kind). Kinds: i32, flag (a pointer the code only tests or
# reads through: our block or 0), obj (an object), byte, gamma (application + 0x7d0).
STATE = [
    (0x00789f7c, 'i32'), (0x0080879c, 'i32'), (0x00809404, 'scenario'), (0x007f09c0, 'i32'), (0x007a9e2c, 'mplayer'),
    (0x007ab0e8, 'i32'), (0x007ab0f0, 'i32'), (0x007ab0f4, 'i32'), (0x007ab0f8, 'i32'), (0x007ab0fc, 'i32'),
    (0x007bbba4, 'i32'), (0x007a9ed0, 'i32'), (0x007a9ed4, 'i32'), (0x007aa998, 'i32'), (0x007aa99c, 'i32'),
    (0x0078aaf0, 'i32'), (0x0078aaf4, 'i32'), (0x007ab154, 'obj'), (0x008087a8, 'mission'), (0x0080878c, 'i32'),
    (0x007ab1dc, 'interface'), (0x007ab1fc, 'obj'), (0x007ab200, 'i32'), (0x007ab160, 'i32'), (0x007ab164, 'i32'),
    (0x00809408, 'i32'), (0x007ab158, 'byte'), (0x007ab168, 'i32'), (0x00809f68, 'i32'), (0x007ab140, 'i32'),
    (0x007ab1e8, 'i32'), (0x007ab118, 'i32'), (None, 'gamma'), (0x007ab100, 'i32'),
]
NAMES = ['applicationActive', 'cheatsOn', 'scenario', 'turn', 'MPlayer', 'CheatPointer', 'CantTouchThis',
         'CantBlowSalvage', 'BunnyStrikesOn', 'Duh', 'andyFramerate', 'oldMouseX', 'oldMouseY', 'leftMouseButtonDown',
         'rightMouseButtonDown', 'AG_mouseX', 'AG_mouseY', 'screenWindow', 'mission', 'EventsToMissionResultsScreen',
         'theInterface', 'featureScreen', 'featureScreenDone', 'gamePaused', 'gameAsked', 'scenarioResult',
         'keySetting', 'QueuePlayerOrders', 'drawTerrainGrid', 'displayProfileData', 'forceGatesClosed',
         'lockFrameRate', 'gamma', 'recordClicks']
APP = [0xaa0, 0xaa4, 0xaa8, 0xaac, 0xb08, 0xadc, 0xae0, None, 0xaf8, 0xafc, 0xb00, 0xb04]  # None: AG_mouseFrame
APP_NAMES = ['grabbed', 'text', 'current', 'modal', 'cursor', 'cursorType', '+0xae0', 'AG_mouseFrame',
             'scrollLeft', 'scrollTop', 'scrollRight', 'scrollBottom']
CALL_BETTY, CALL_HEAL, CALL_DEADEYE, CALL_REVEAL, CALL_DISABLE, CALL_KILL, CALL_INTERFACE, CALL_HANDLE, CALL_ENTER, \
    CALL_LEAVE, CALL_BEEP, CALL_BRING_TO_FRONT = range(1, 13)
VK_SHIFT, VK_CONTROL, VK_MENU, VK_LBUTTON, VK_RBUTTON = 0x10, 0x11, 0x12, 1, 2
# The event's bytes the original leaves as they were on the stack (padding): never compared. Where clear() leaves
# wParam and lParam too (CheckMouse's, setText's), those aren't either.
PADDING = (0x0f, 0x12, 0x13)
SIGNATURES = {
    'probe_input_state': ([I32, PI32, PI32, PI32, S, PI32], None),
    'probe_input_objects': ([I32, ctypes.POINTER(U32), ctypes.POINTER(U32), ctypes.POINTER(U32), I32, I32], None),
    'probe_input_log': ([PI32, PI32, S, PI32, I32], None),
    'probe_input_keys': ([PI32, I32, I32, I32], None),
    'probe_input_physical': ([I32, I32, I32], None),
    'probe_cheat': ([S], I32),
    'probe_translate_message': ([U32, U32, I32], I32),
    'probe_handle_event': ([S], None),
    'probe_check_mouse': ([], None),
    'probe_system_call': ([I32, I32, I32, I32], None),
    'probe_mouse_buffer': ([I32, S, I32, I32, ctypes.POINTER(P), I32, I32, I32, PI32, S, I32, I32], None),
}


def fail(what):
    finish(False, f'FAIL: {what}')


def s32(v):
    v &= 0xffffffff
    return v - (1 << 32) if v & 0x80000000 else v


def masked(event, mask_params=False):
    b = bytearray(event)
    for i in PADDING:
        b[i] = 0
    if mask_params == 'lParam':
        b[0x20:0x24] = bytes(4)
    elif mask_params:
        b[0x1c:0x24] = bytes(8)
    return bytes(b)


def describe(event):
    t, o = struct.unpack_from('<iI', event, 0)
    sc, x, y, w, lp, f = struct.unpack_from('<hxxiiIii', event, 0x10)
    return (f'type {t:#x} object {o:#x} l/m/r {event[8]:#x}/{event[9]:#x}/{event[10]:#x} alt {event[11]:#x} '
            f'ctrl {event[12]:#x} shift {event[13]:#x} key {event[14]:#x} scan {sc:#x} x {x} y {y} wParam {w:#x} '
            f'lParam {lp:#x} +0x24 {f:#x}')


class Input:
    def __init__(self):
        self.o = o = Original()
        self.p = load_probe()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        atexit.register(self.p.probe_input_unhook)
        self.calls, self.events = [], []
        self.key_state = {}   # GetKeyState: vk -> down
        self.down, self.pressed = {}, {}  # GetAsyncKeyState's model
        self.message_pos = 0
        self.finds, self.parents = {}, {}

        def log(code, value=0):
            self.calls += [code, s32(value)]

        def logged(code, pop=0, value=lambda o_: 0):
            return (lambda o_: log(code, value(o_))), pop

        def async_key(o_):
            vk = o_.arg(0) & 0xff
            v = (0x8000 if self.down.get(vk) else 0) | (1 if self.pressed.get(vk) else 0)
            self.pressed[vk] = False
            return v

        o.stub_import(MESSAGE_BEEP, lambda o_: log(CALL_BEEP) or 1, 4)
        o.stub_import(GET_KEY_STATE, lambda o_: 0xff80 if self.key_state.get(o_.arg(0) & 0xff) else 0, 4)
        o.stub_import(GET_ASYNC_KEY_STATE, async_key, 4)
        o.stub_import(GET_MESSAGE_POS, lambda o_: self.message_pos, 0)
        o.stub_import(MAP_WINDOW_POINTS, lambda o_: 0, 16)
        o.stub_import(SET_CAPTURE, lambda o_: 0, 4)
        o.stub_import(RELEASE_CAPTURE, lambda o_: 1, 0)
        o.stub_import(ANIMATE_PALETTE, lambda o_: 1, 16)
        o.stub_import(SET_DIB_COLORS, lambda o_: o_.arg(2), 16)
        o.stub_function(BETTY, *logged(CALL_BETTY, 4, lambda o_: o_.arg(0)))
        for addr, code in ((HEAL_ALL, CALL_HEAL), (DEAD_EYE, CALL_DEADEYE), (REVEAL_ALL, CALL_REVEAL),
                           (DISABLE, CALL_DISABLE), (KILL, CALL_KILL)):
            o.stub_function(addr, *logged(code))

        def interface_event(o_):
            log(CALL_INTERFACE)
            self.events.append(o_.read(o_.arg(0), 0x28))
        o.stub_function(INTERFACE_EVENT, interface_event, 4)
        o.stub_function(ASSERT, lambda o_: 0, 0)

        # The application, its window handle (+0x4: anything) and the gamma's palette work (in a window).
        self.this = o.alloc(0xb0c)
        o.u32(APPLICATION, self.this)
        o.u32(OUTPUT_READY, 0)
        o.u32(TACTICAL_MAP, 0)
        # Its vtable: width (+0xc) and height (+0x10), the screen's.
        self.width, self.height = 640, 480
        vt = o.alloc(0x40)
        o.u32(vt + 0xc, self.slot(lambda o_: self.width))
        o.u32(vt + 0x10, self.slot(lambda o_: self.height))
        o.u32(self.this, vt)
        # The stand-in blocks: the scenario, the mission, the network game, the interface.
        self.scenario, self.mission = o.alloc(0x2b0), o.alloc(0x50)
        self.mplayer, self.interface = o.alloc(0x10), o.alloc(0x40)
        # The objects' vtable.
        self.ovt = o.alloc(0x100)

        def handle(o_):
            log(CALL_HANDLE, o_.ecx)
            self.events.append(o_.read(o_.arg(0), 0x28))
        o.u32(self.ovt + 0x44, self.slot(lambda o_: self.finds.get(o_.ecx, 0), 8))
        o.u32(self.ovt + 0x54, self.slot(handle, 4))
        o.u32(self.ovt + 0xa4, self.slot(lambda o_: log(CALL_ENTER, o_.ecx)))
        o.u32(self.ovt + 0xa8, self.slot(lambda o_: log(CALL_LEAVE, o_.ecx)))
        o.u32(self.ovt + 0x80, self.slot(lambda o_: log(CALL_BRING_TO_FRONT, o_.ecx + o_.arg(0)), 4))
        self.objects = []
        for _ in range(5):
            a = o.alloc(0x480)
            o.u32(a, self.ovt)
            self.objects.append(a)

    def slot(self, fn, pop=0):
        """A function only reached through a pointer (a vtable's): its stub's address."""
        addr = STUBS + 16 * len(self.o.stubs)
        self.o.stubs[addr] = (fn, pop)
        return addr

    # --- the state ---
    def objects_set(self, r, cursor_base=0):
        """Random finds (any object or none) and parents (an earlier object or none: no loops)."""
        ids = self.objects
        self.finds = {a: r.choice([0] + ids) for a in ids}
        self.parents = {a: r.choice([0] + ids[:i]) for i, a in enumerate(ids)}
        for a in ids:
            self.o.u32(a + 0x474, self.parents[a])
        self.o.u32(self.interface + 0x28, cursor_base)
        n = len(ids)
        arr = lambda vals: (U32 * n)(*vals)  # noqa: E731
        self.p.probe_input_objects(n, arr(ids), arr([self.finds[a] for a in ids]),
                                   arr([self.parents[a] for a in ids]), cursor_base, 0)

    def set_state(self, st, scenario=(0, 0, 0, 0), mission=(0, 0), cheat_key=bytes(128), app=None):
        o = self.o
        app = app or [0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0]
        for (addr, kind), v in zip(STATE, st):
            if kind == 'i32':
                o.u32(addr, v)
            elif kind == 'obj':
                o.u32(addr, v)
            elif kind == 'byte':
                o.write(addr, bytes([v & 0xff]))
            elif kind == 'gamma':
                o.u32(self.this + 0x7d0, v)
            else:
                block = {'scenario': self.scenario, 'mission': self.mission, 'mplayer': self.mplayer,
                         'interface': self.interface}[kind]
                o.u32(addr, block if v else 0)
        o.write(self.scenario + 0x29c, struct.pack('<4i', *scenario))
        o.u32(self.mission + 8, mission[0])
        o.u32(self.mission + 0x44, mission[1])
        o.write(CHEAT_KEY, cheat_key)
        for off, v in zip(APP, app):
            if off is None:
                o.u32(MOUSE_FRAME, v)
            else:
                o.u32(self.this + off, v)
        self.calls, self.events = [], []
        self.p.probe_input_state(1, (I32 * 34)(*st), (I32 * 4)(*scenario), (I32 * 2)(*mission),
                                 ctypes.create_string_buffer(bytes(cheat_key), 128), (I32 * 12)(*app))

    def original_state(self):
        o = self.o
        st = []
        for addr, kind in STATE:
            if kind in ('i32', 'obj'):
                st.append(s32(o.r32(addr)))
            elif kind == 'byte':
                st.append(o.read(addr, 1)[0])
            elif kind == 'gamma':
                st.append(s32(o.r32(self.this + 0x7d0)))
            else:
                st.append(int(o.r32(addr) != 0))
        scenario = list(struct.unpack('<4i', o.read(self.scenario + 0x29c, 16)))
        mission = [s32(o.r32(self.mission + 8)), s32(o.r32(self.mission + 0x44))]
        app = [s32(o.r32(MOUSE_FRAME)) if off is None else s32(o.r32(self.this + off)) for off in APP]
        return st, scenario, mission, o.read(CHEAT_KEY, 128), app

    def port_state(self):
        st, sc, mi, app = (I32 * 34)(), (I32 * 4)(), (I32 * 2)(), (I32 * 12)()
        ck = ctypes.create_string_buffer(128)
        self.p.probe_input_state(0, st, sc, mi, ck, app)
        return [s32(v) for v in st], list(sc), list(mi), ck.raw, list(app)

    def compare(self, what, mask_params=False):
        orig, port = self.original_state(), self.port_state()
        for name, a, b in zip(('', 'scenario', 'mission', 'CheatKey', 'application'), orig, port):
            if a == b:
                continue
            names = NAMES if name == '' else APP_NAMES if name == 'application' else None
            if names:
                i = next(k for k in range(len(a)) if a[k] != b[k])
                fail(f'{what}: {names[i]}: original {a[i]:#x}, port {b[i]:#x}')
            fail(f'{what}: {name}: original {a}, port {b}')
        calls, nc, ev, ne = (I32 * 512)(), I32(), ctypes.create_string_buffer(0x28 * 512), I32()
        self.p.probe_input_log(calls, ctypes.byref(nc), ev, ctypes.byref(ne), 512)
        pcalls = list(calls)[:nc.value]
        if self.calls != pcalls:
            fail(f'{what}: calls: original {self.calls}, port {pcalls}')
        pev = [ev.raw[i * 0x28:(i + 1) * 0x28] for i in range(ne.value)]
        if len(self.events) != len(pev):
            fail(f'{what}: {len(self.events)} events in the original, {len(pev)} in the port')
        for i, (a, b) in enumerate(zip(self.events, pev)):
            if masked(a, mask_params) != masked(b, mask_params):
                fail(f'{what}: event {i}:\n  original {describe(a)}\n  port     {describe(b)}')

    # --- Windows' input ---
    def keys_held(self, held, x, y):
        """GetKeyState's keys down and the last message's cursor, on both sides."""
        self.key_state = {vk: True for vk in held}
        self.down = {vk: True for vk in held}
        self.pressed = {vk: True for vk in held}
        self.message_pos = ((y & 0xffff) << 16) | (x & 0xffff)
        self.p.probe_input_keys((I32 * max(1, len(held)))(*held), len(held), x, y)

    def physical(self, what, a, b=0):
        """0 left, 1 right (a: down), 2 a key (a: vk, b: down), 3 the cursor to a, b."""
        if what in (0, 1):
            vk = VK_LBUTTON if what == 0 else VK_RBUTTON
            if a and not self.down.get(vk):
                self.pressed[vk] = True
            self.down[vk] = bool(a)
        elif what == 2:
            if b and not self.down.get(a):
                self.pressed[a] = True
            self.down[a] = bool(b)
        self.p.probe_input_physical(what, a, b)


def random_state(r, inp, null_mission=False):
    ids = inp.objects
    obj = lambda p=0.5: r.choice(ids) if r.random() < p else 0  # noqa: E731
    st = [
        r.choice([-1, -1, 1, 0]),                   # applicationActive
        r.choice([0, 1, -1]),                        # cheatsOn
        int(r.random() < 0.7),                       # scenario
        r.choice([-3, 0, 1, 2, 5, 100]),             # turn
        int(r.random() < 0.2),                       # MPlayer
        r.randrange(128),                            # CheatPointer
        r.choice([0, 1, -1]), r.choice([0, 1]), r.choice([0, 1]), r.choice([0, 1, 5]),
        r.choice([0, 1, 2]),                         # andyFramerate
        r.choice([-1, 0, 100, 320]), r.choice([-1, 0, 100, 240]),
        r.choice([0, -1, 1]), r.choice([0, -1, 1]),  # the buttons down
        r.choice([0, 100, 320, 639]), r.choice([0, 100, 240, 479]),
        ids[0] if r.random() < 0.95 else 0,          # screenWindow
        int(r.random() < 0.9),                       # mission
        int(r.random() < 0.2),                       # EventsToMissionResultsScreen
        int(r.random() < 0.3),                       # theInterface
        obj(0.2), r.choice([0, 5]),                  # featureScreen, featureScreenDone
        r.choice([0, 0, -1, 1]), r.choice([0, 0, -1, 1]),  # gamePaused, gameAsked
        r.choice([0, 2]), r.randrange(256), r.choice([0, -1, 1, 7]), r.choice([0, -1]), r.choice([0, 1, 2, 3, 7]),
        r.choice([0, -1]), r.choice([0, -1, 1]), r.randrange(4), r.choice([0, 0, 1]),
    ]
    if st[19] and not st[18] and not null_mission:
        st[18] = 1  # the results screen's flag with no mission: only handleEvent's own test (a crash there)
    scenario = [r.choice([0, 0, 1]), r.choice([0, 50]), r.choice([0, 1, 3]), r.choice([0, 1, 2])]
    mission = [obj(0.6), r.choice([0, 0, -1])]
    app = [obj(0.15), obj(0.2), obj(0.4), obj(0.2), r.choice([-1, 0, 3]), r.choice([0, 3]), r.choice([0, -1]),
           r.randrange(3), 0, 0, 0, 0]
    return st, scenario, mission, app


def cheat_key(r):
    letters = b'framegraphlorriedeadeyeosmiuglennrocksthehousemineeyeshaveseenthegloryl ordbunnyduh'
    return bytes(r.choice([r.choice(letters), r.choice(letters) ^ 0x20, r.randrange(256)]) for _ in range(128))


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    inp = Input()
    o, p = inp.o, inp.p
    r = random.Random(39)
    inp.objects_set(r)

    # Cheat.
    exe_codes = [o.read(a, 1 + o.read(a, 1)[0]) for a in CHEAT_CODES]
    for k in range(rounds * 4):
        ck = bytearray(cheat_key(r))
        pointer = r.randrange(128)
        if r.random() < 0.6:  # one of the codes typed just before the pointer, in any case
            code = r.choice(exe_codes)
            for i in range(code[0]):
                c = (code[1 + i] - 0x32) & 0xff
                ck[(pointer - code[0] + i) & 0x7f] = c ^ (0x20 if r.random() < 0.3 and chr(c).isalpha() else 0)
            if r.random() < 0.2:
                ck[(pointer - 1) & 0x7f] ^= 1
        else:
            n = r.choice([0, 1, 2, 5, 20, 0x80, 0xff, 0xf0])
            code = bytes([n]) + bytes(r.randrange(256) for _ in range(n if n < 0x80 else 0))
        st, scenario, mission, app = random_state(r, inp)
        st[5] = pointer
        inp.set_state(st, scenario, mission, bytes(ck), app)
        addr = o.alloc(len(code) + 1)
        o.write(addr, code + b'\0')
        ro = s32(o.call(CHEAT, stack_args=(addr,)))
        rp = p.probe_cheat(ctypes.create_string_buffer(code + b'\0', len(code) + 1))
        if ro != rp:
            fail(f'Cheat({code.hex()}) at {pointer}: original {ro}, port {rp}')
        inp.compare(f'Cheat({code.hex()}) at {pointer}')

    # translateMessage, through handleEvent to the objects.
    messages = [0xf, 0x100, 0x100, 0x101, 0x102, 0x102, 0x104, 0x105, 0x113, 0x200, 0x201, 0x202, 0x203, 0x204,
                0x206, 0x209, 0x10, 0x1c, 0x103, 0x106, 0x400, 0x13ff, 0x1400, 0x1500, 0x2400, 0x2401, 0x8000]
    users = 0
    for k in range(rounds * 4):
        inp.objects_set(r)
        st, scenario, mission, app = random_state(r, inp)
        if r.random() < 0.5:  # the cheats typed: the codes' letters
            st[1] = 1
        message = r.choice(messages)
        wparam = r.choice([r.randrange(256), r.choice(b'flrdeogmudyhLDEG'), r.randrange(1 << 32),
                           r.choice([0x0d, 0x1b, 0x44, 0x47, 0x4b, 0x4c, 0x50, 0x51, 0x53, 0x57, 0x5a, 0x7b])])
        if message in (0x100, 0x104) and (wparam & 0xff) in (0x13, 0x56):
            wparam ^= 0x100 | 1  # Pause (Alt: the user break) and V (the version box) left out
        lparam = r.choice([1, 2, 0x10001, r.randrange(1 << 32)]) | (r.randrange(0x200) << 16 if r.random() < 0.5
                                                                     else 0)
        held = [vk for vk in (VK_SHIFT, VK_CONTROL, VK_MENU) if r.random() < 0.3]
        x = r.choice([0, 10, 639, r.randrange(-40000, 70000)])
        y = r.choice([0, 10, 479, r.randrange(-40000, 70000)])
        if message >= 0x1400:
            users += 1
        inp.set_state(st, scenario, mission, cheat_key(r) if r.random() < 0.5 else bytes(128), app)
        inp.keys_held(held, x, y)
        what = (f'translateMessage({message:#x}, {wparam:#x}, {s32(lparam):#x}) held {held} at {x}, {y}, '
                f'cheats {st[1]} scenario {st[2]} turn {st[3]}')
        ro = s32(o.call(TRANSLATE, stack_args=(0, message, wparam & 0xffffffff, lparam & 0xffffffff)))
        rp = p.probe_translate_message(message, wparam & 0xffffffff, s32(lparam))
        if ro != rp:
            fail(f'{what}: original {ro}, port {rp}')
        inp.compare(what)

    # handleEvent.
    types = [1, 3, 4, 6, 7, 7, 8, 9, 9, 9, 10, 10, 0xc, 0x10, 0x11, 0x13, 0x1e, 0x1400, 0x2400, 0x2401, 0, 2, 0x50]
    keys = [0x0d, 0x13, 0x1b, 0x44, 0x47, 0x4b, 0x4c, 0x50, 0x51, 0x53, 0x57, 0x5a, 0x7b, 0x41, 0x20, 0xff]
    crashes = 0
    for k in range(rounds * 4):
        inp.objects_set(r)
        st, scenario, mission, app = random_state(r, inp, null_mission=True)
        if r.random() < 0.6:
            st[1] = 1                       # cheats on, for the cheat keys
        etype = r.choice(types)
        key = r.choice(keys + [r.randrange(256)])
        alt, ctrl = r.choice([0, 0xff, 1]), r.choice([0, 0xff])
        if key == 0x13:
            alt = 0                         # the user break left out
        if key == 0x56:
            key = 0x55
        held = [vk for vk, on in ((VK_CONTROL, r.random() < 0.5), (VK_MENU, r.random() < 0.5),
                                  (VK_SHIFT, r.random() < 0.2)) if on]
        event = bytearray(0x28)
        struct.pack_into('<iI', event, 0, etype, r.choice([0, inp.objects[1]]))
        event[8:0xf] = bytes([r.choice([0, 0xff]), 0, r.choice([0, 2]), alt, ctrl, r.choice([0, 0xff]), key])
        struct.pack_into('<hxxiiIii', event, 0x10, r.randrange(-0x200, 0x200), r.randrange(-10, 700),
                         r.randrange(-10, 500), r.randrange(1 << 32), r.randrange(-(1 << 31), 1 << 31), 0)
        inp.set_state(st, scenario, mission, bytes(128), app)
        inp.keys_held(held, 0, 0)
        what = (f'handleEvent({describe(bytes(event))}) held {held}, state {dict(zip(NAMES, st))}, '
                f'application {dict(zip(APP_NAMES, app))}, mission {mission}')
        ea = o.alloc(0x28)
        o.write(ea, event)
        try:
            o.call(HANDLE_EVENT, stack_args=(ea,))
        except UcError:
            # No mission: the original reads the results screen through it (the flag set), or writes its end
            # through it (Enter, Ctrl+Alt+Q or W with a scenario); the port doesn't (FIX (A)). Nothing else may
            # crash.
            if st[18]:
                fail(f'{what}: the original crashed')
            crashes += 1
            p.probe_handle_event(bytes(event))
            continue
        p.probe_handle_event(bytes(event))
        inp.compare(what)

    # CheckMouse: runs of polls with presses, releases and moves between them.
    polls = 0
    for k in range(rounds):
        inp.objects_set(r)
        st, scenario, mission, app = random_state(r, inp)
        inp.set_state(st, scenario, mission, bytes(128), app)
        inp.keys_held([], st[15], st[16])
        x, y = st[15], st[16]
        for step in range(r.randrange(1, 12)):
            for _ in range(r.choice([0, 1, 1, 2, 3])):
                what = r.randrange(4)
                if what < 2:
                    inp.physical(what, r.randrange(2))
                elif what == 2:
                    inp.physical(2, r.choice([VK_SHIFT, VK_CONTROL, VK_MENU]), r.randrange(2))
                else:
                    x, y = r.choice([x, r.randrange(-5, 650)]), r.choice([y, r.randrange(-5, 490)])
                    o.u32(0x0078aaf0, x)
                    o.u32(0x0078aaf4, y)
                    inp.physical(3, x, y)
            polls += 1
            o.call(CHECK_MOUSE)
            p.probe_check_mouse()
            inp.compare(f'CheckMouse, run {k} poll {step}', mask_params=True)

    # The aSystem's own: SetCurrentCursor and showCursor over every type, the interface there or not, the cursor
    # shown or hidden; then random calls.
    for base in (0, 3, -20):
        for interface in (0, 1):
            for hidden in (0, -1, 1):
                for which, v in [(1, t) for t in (-1, 0, 1, 5, 0xe, 0xf, 0x10, 0x11, 0x12, 0x13)] + \
                                [(2, v) for v in (0, 1, -1)]:
                    inp.objects_set(r, cursor_base=base)
                    st, scenario, mission, app = random_state(r, inp)
                    st[20], app[6] = interface, hidden
                    inp.set_state(st, scenario, mission, bytes(128), app)
                    o.call(SET_CURSOR if which == 1 else SHOW_CURSOR, ecx=inp.this, stack_args=(v & 0xffffffff,))
                    p.probe_system_call(which, v, inp.width, inp.height)
                    inp.compare(f'{"SetCurrentCursor" if which == 1 else "showCursor"}({v:#x}), interface {interface} '
                                f'(cursor base {base}), +0xae0 {hidden}')
    for k in range(rounds):
        inp.objects_set(r, cursor_base=r.choice([0, 3, 100, -20]))
        st, scenario, mission, app = random_state(r, inp)
        st[20] = int(r.random() < 0.8)      # theInterface, for its cursors
        app[6] = r.choice([0, 0, -1, 1])
        inp.set_state(st, scenario, mission, bytes(128), app)
        inp.width, inp.height = r.choice([(640, 480), (800, 600), (1024, 768), (0, 0), (3, 2)])
        which = r.randrange(8)
        v = {1: r.choice([0, 1, 5, 0xe, 0xf, 0x10, 0x11, 0x12, 0x13, -1]), 2: r.choice([0, 1, -1, 2]),
             3: r.choice([0] + inp.objects), 5: r.choice(inp.objects), 7: r.choice(inp.objects)}.get(which, 0)
        what = f'aSystem call {which}({v:#x}) on {inp.width}x{inp.height}, application {app}'
        addr, args = [(SET_SCROLL, ()), (SET_CURSOR, (v,)), (SHOW_CURSOR, (v,)), (SET_TEXT, (v,)),
                      (RELEASE_TEXT, ()), (GRAB, (v,)), (RELEASE, ()), (SET_MODAL, (v,))][which]
        o.call(addr, ecx=inp.this, stack_args=tuple(a & 0xffffffff for a in args))
        p.probe_system_call(which, v, inp.width, inp.height)
        inp.compare(what, mask_params='lParam')  # setText's and releaseText's: the stack's leftovers

    # SaveMouseBackBuffer and EraseMouseInBuffer with the game's cursors.
    pak = (ROOT / 'game' / 'install' / 'data' / 'sprites' / 'CURSORS.PAK').read_bytes()
    shapes = packets(pak)
    oshapes = o.alloc(128 * 4)
    tables = [Table(p, s) for s in shapes]
    pshapes = (P * 128)(*[ctypes.cast(t.buf, P) for t in tables])
    for i, s in enumerate(shapes):
        a = o.alloc(len(s))
        o.write(a, s)
        o.u32(oshapes + 4 * i, a)
    o.u32(CURSOR_SHAPES, oshapes)
    room = 0x1000
    ofr = o.alloc(800 * 600)
    for k in range(rounds):
        w, h = r.choice([(640, 480), (800, 600), (64, 48), (16, 16)])
        frame = bytes((i * 7 + k) & 0xff for i in range(w * h))
        cursor = r.randrange(len(shapes))
        x, y = r.choice([0, 5, w // 2, w - 1, w - 3, -3, w + 5]), r.choice([0, 5, h // 2, h - 1, h - 2, -4, h + 3])
        erase = int(r.random() < 0.3)
        o.write(ofr, frame)
        o.u32(OFFSCREEN, ofr)
        o.u32(WIDTH, w)
        o.u32(HEIGHT, h)
        o.u32(inp.this + 0xb08, cursor)
        o.u32(0x0078aaf0, x)
        o.u32(0x0078aaf4, y)
        ag = [r.randrange(w), r.randrange(h), 0, 0, r.randrange(len(shapes)), r.randrange(1, 40), r.randrange(0, 40),
              r.choice([0, 1])]
        # The box a SaveMouseBackBuffer before it left: inside the frame (it clips to gWidth, gHeight). A box past the frame
        # the game never makes; there the original writes on into its 800x600 and the port past its frame (MC1-323).
        ag[5], ag[6] = min(ag[5], w - ag[0]), min(ag[6], h - ag[1])
        buf = bytes(r.randrange(256) for _ in range(room))
        for a, v in zip(AG, ag):
            o.u32(a, v)
        o.write(MOUSE_BUFFER, buf)
        o.call(ERASE_IN_BUFFER if erase else SAVE_MOUSE)
        pf = ctypes.create_string_buffer(frame, w * h)
        pag = (I32 * 8)(*ag)
        pbuf = ctypes.create_string_buffer(buf, room)
        p.probe_mouse_buffer(erase, pf, w, h, pshapes, cursor, x, y, pag, pbuf, room, 1)
        what = f'{"EraseMouseInBuffer" if erase else "SaveMouseBackBuffer"} cursor {cursor} at {x}, {y} on {w}x{h}'
        oag = [s32(o.r32(a)) for a in AG]
        if oag != list(pag):
            fail(f'{what}: AG_ (oldMouseX, Y, Xh, Yh, oldMouse, W, H, MouseBuffer): original {oag}, port {list(pag)}')
        if o.read(MOUSE_BUFFER, room) != pbuf.raw:
            fail(f'{what}: MouseBuffer differs')
        if o.read(ofr, w * h) != pf.raw[:w * h]:
            fail(f'{what}: the frame differs')
    for t in tables:
        t.forget()
    if stale_tables(p):
        fail('a shape table left registered')

    finish(True, f'OK: {rounds * 4} Cheat, {rounds * 4} translateMessage ({users} user messages), {rounds * 4} '
                 f'handleEvent ({crashes} where the original went through a null mission), {polls} CheckMouse '
                 f'polls, {rounds} aSystem calls, {rounds} cursor saves and erases ({len(shapes)} cursors)')


def packets(data):
    """A packet file's packets (docs/packetfile.md, all stored raw here): the table's end, then each packet's
    offset; each packet runs to the next."""
    first = struct.unpack_from('<I', data, 4)[0] & 0x1fffffff
    count = first // 4 - 2
    offs = [struct.unpack_from('<I', data, 8 + 4 * i)[0] for i in range(count)]
    if any(off >> 29 for off in offs):
        fail('cursors.pak has a packed packet: this reader takes raw ones only')
    out = []
    for i, off in enumerate(offs):
        start = off & 0x1fffffff
        end = (offs[i + 1] & 0x1fffffff) if i + 1 < count else len(data)
        out.append(data[start:end])
    return out


if __name__ == '__main__':
    main()
