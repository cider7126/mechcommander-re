"""The logistics screens' controls (logistics/loggen.cpp, docs/logistics.md, L2) against the original x86, on
test_logistics_panes.py's logistics heap, pictures and compares: lButton, lTextObject, lScrollTextObject, GameList and
lSlider.

    .venv/bin/python tests/differential/test_logistics_controls.py [rounds] [seed]

Each of `rounds` (default 30) rounds makes a few of the five controls (as the screens do: from the logistics heap,
the original's block and constructor, its `init` through the vtable), then makes 100 random calls: the buttons' four
pictures, the mouse on them, enter, leave, disabled and the sounds; the text box's buffer, font, strings, keys,
clicks, focus (the caret's timer) and timer events; the scroll text's prints (wrapped or not), clears, scroll tab (its
own events), scroll position, clicks and lines read back; the game list's games, clicks, timer event and selected
game; the slider's range, value and mouse; and for all of them draws, displays, moves, resizes and deletes. After
each call: its result, every object found (aObject's fields, its ports: sizes, panes and windows; each class's own
fields), the application (the timers, the object with the mouse), the log (the events, the sounds played, the
display updates, Cancel), the objects' ports' pixels and the screen's, and every 8 calls the three heaps.

What the port stands in for (hooks, docs/fixes.md): the sound (SoundSystem::playDigitalSample 0x73a6f0), UpdateDisplay
(0x61e2e0), Cancel (0x703650) and GetCaretBlinkTime are stubs on both sides, logged. The game list's sessions
(MC1-273): each round a network game or none, its session manager's sessions on both sides (the original's
GetSessions and GetPlayers stood in for with lists of the same sessions, the port's real ones over a DirectPlay that
reports them; FindMatchingSession runs on both). Left out: a mouse move on the scroll text's tab while it is grabbed (the original takes the box's field at +0x4c8 as an
aScrollTextObject's tab: FIX (A), docs/fixes.md).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_logistics_panes as tp  # noqa: E402
from heaps import s32  # noqa: E402
from netsession import make_manager  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import CLASSES, Fail, u  # noqa: E402
from test_logistics_panes import LOBJ_NEW, Panes, Round, W, H, info  # noqa: E402

I32 = ctypes.c_int32

BUTTON, TEXT, SCROLL, GAMES, SLIDER = 37, 38, 39, 40, 41
MINE = (BUTTON, TEXT, SCROLL, GAMES, SLIDER)
NAMES = {BUTTON: 'lButton', TEXT: 'lTextObject', SCROLL: 'lScrollTextObject', GAMES: 'GameList', SLIDER: 'lSlider'}
VTABLE = {BUTTON: 0x007816f0, TEXT: 0x00781838, SCROLL: 0x00781f9c, GAMES: 0x00781e5c, SLIDER: 0x007820dc}
SIZE = {BUTTON: 0x4e4, TEXT: 0x4ec, SCROLL: 0x4f8, GAMES: 0x910, SLIDER: 0x4cc}
SLIDER_NEW_CTOR, LCALLBACK_NEW_SITE = 0x006e75d0, 0x006e4b48
PLAY_SAMPLE, UPDATE_DISPLAY, CANCEL = 0x0073a6f0, 0x0061e2e0, 0x00703650
SOUND_SYSTEM, EMPTY_FILE, FONT_TABLE, CARET_SLOT = 0x00809454, 0x0080864c, 0x007aadf8, 0x0077a290
DELETED = 0x008084f8
SLOT_OWN = {'enter': 0xa4, 'leave': 0xa8}
# One call each (probe_wg_op's numbers): the original's address, how its arguments go (as test_widgets.CALLS), 'r' when
# its result is compared.
CALLS = {
    400: (0x006e4600, 't', 'r'), 401: (0x006e46f0, 't', 'r'), 402: (0x006e47b0, 't', 'r'), 403: (0x006e4870, 't', 'r'),
    410: (0x006e1930, 'ab'), 411: (0x006e1a20, 't', 'r'), 412: (0x006e1520, 'a'), 413: (0x006e1570, 'a', 'r'),
    420: (0x006e6b60, 'tb'), 421: (0x006e6cb0, 'tba'), 422: (0x006e6d80, ''), 423: (0x006e6ad0, ''),
    424: (0x006e6dd0, 'a'), 425: (0x006e6e50, ''), 426: (0x006e6f70, 'ab'), 427: (0x006e7090, 'atb', 'r'),
    440: (0x006e77b0, 'a'),
}
SIGNATURES = {'probe_lc_setup': ([], None), 'probe_lc_sessions': ([I32, I32, ctypes.POINTER(ctypes.c_uint32)], None)}
# MC1-273: the game list's sessions. MPlayer, SessionManager::GetSessions and GetPlayers (stood in for: their own
# test is test_sessionmanager.py), the names probe_lc_sessions gives.
MPLAYER, GET_SESSIONS, GET_PLAYERS = 0x007a9e2c, 0x00751750, 0x00751850
SESSION_NAMES = [b'Alpha', b'Bravo game', b'c', b'A session with a long name']


class Controls(Panes):
    def __init__(self):
        tw.STRUCT_SITES.append(LCALLBACK_NEW_SITE)
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        while len(CLASSES) < BUTTON:
            CLASSES.append((f'unused{len(CLASSES)}', -len(CLASSES), 0, None))
        for k in MINE:
            CLASSES.append((NAMES[k], VTABLE[k], SIZE[k], None))
        self.vtables = {c[1]: k for k, c in enumerate(CLASSES)}
        self.seen.update(sounds=0, keys=0, prints=0, clicks=0)
        # A picture for the slider's thumb (artPath's prefs_02.tga), as the others.
        head = bytearray(18)
        head[1], head[2], head[16] = 1, 1, 8
        struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, 12, 14)
        made = random.Random(230)
        (Path(self.art_dir.name) / 'prefs_02.tga').write_bytes(bytes(head) + bytes(made.randrange(256)
                                                                                    for _ in range(768 + 12 * 14)))
        # What the controls call: the sound, the display update and Cancel logged; the caret's time; the font table.
        o.stub_function(PLAY_SAMPLE, lambda o_: (self.log.extend([7, s32(o_.arg(0))]), u(-1))[1], 20)
        o.stub_function(UPDATE_DISPLAY, lambda o_: (self.log.append(8), 0)[1], 0)
        o.stub_function(CANCEL, lambda o_: (self.log.append(9), 0)[1], 0)
        o.stub_import(CARET_SLOT, lambda o_: 530, 0)
        o.u32(SOUND_SYSTEM, o.alloc(0x100))
        text = o.alloc(16)
        o.write(text, b'<empty>\0')
        o.u32(EMPTY_FILE, text)
        for k in range(30):
            o.u32(FONT_TABLE + 4 * k, self.fonts_at[k % 2])
        p.probe_lc_setup()
        self.mplayer = o.alloc(0x400)
        o.write(self.mplayer, bytes(0x400))
        self.manager = make_manager(o)
        o.u32(self.mplayer + 4, self.manager)
        self.player_lists = {}
        o.stub_function(GET_SESSIONS, lambda o_: self.manager + 0x14, 0)
        o.stub_function(GET_PLAYERS, lambda o_: self.player_lists.get(o_.arg(0), 0), 4)
        self.seen.update(sessions=0, listed=0)

    def set_sessions(self, on, sessions):
        """sessions: (guid words, maximum, players it says, players enumerated, name index)."""
        o = self.o
        head = tail = 0
        self.player_lists = {}
        for guid, most, says, count, name in sessions:
            s = o.alloc(0xd4)
            o.write(s, bytes(0xd4))
            o.write(s + 0xc, struct.pack('<4I', *guid))
            o.u32(s + 0x2c, most)
            o.u32(s + 0x30, says)
            text = o.alloc(0x40)
            o.write(text, SESSION_NAMES[name] + b'\0')
            o.u32(s + 0x34, text)
            players = o.alloc(0x10)
            o.write(players, struct.pack('<4I', 0, 0, count, 0))
            self.player_lists[s] = players
            link = o.alloc(0x10)
            o.write(link, struct.pack('<4I', 0, 0, s, 0))
            if tail:
                o.u32(tail + 4, link)
            else:
                head = link
            tail = link
        o.write(self.manager + 0x14, struct.pack('<4I', tail, head, len(sessions), head))
        o.u32(MPLAYER, self.mplayer if on else 0)
        o.u32(DELETED, 0)
        words = [w for guid, most, says, count, name in sessions for w in (*guid, most, says, count, name)]
        self.probe.probe_lc_sessions(on, len(sessions), (ctypes.c_uint32 * max(len(words), 1))(*words))
        self.seen['sessions'] += len(sessions) if on else 0

    def on_event(self, o):
        e = o.read(o.arg(1), 0x28)
        typ, x, y, wparam, lparam = struct.unpack_from('<i', e, 0)[0], *struct.unpack_from('<iiIi', e, 0x14)
        if o.arg(1) != self.sent and typ == 0x1e:  # posted: no x, y; the lParam of the game list's (wParam 3 or 4)
            self.log.extend([1, self.index(o.arg(0)), typ, s32(wparam), lparam if wparam in (3, 4) else -7, -7, -7])
            return 0
        return super().on_event(o)

    # --- the state ---
    def orig_state(self, a):
        c = self.cls(a)
        if c not in MINE:
            return super().orig_state(a)
        o, r32 = self.o, self.o.r32
        at = lambda off: r32(a + off)  # noqa: E731
        sat = lambda off: s32(r32(a + off))  # noqa: E731
        v = tw.Widgets.orig_state(self, a)
        v += self.lp_port(at(0x4ac)) + self.lp_port(at(0x4b0)) + self.lp_port(at(0x4b4))
        v += [sat(0x4b8), int(at(0x4ac) != 0 and at(0x4ac) == at(0x4b0))]
        if c == BUTTON:
            for off in (0x4c0, 0x4c4, 0x4c8, 0x4cc):
                v += self.lp_port(at(off))
            v += self.callback(at(0x4d0))
            v += [sat(0x4bc), sat(0x4d4), sat(0x4d8), sat(0x4dc), sat(0x4e0)]
        if c == TEXT:
            v += [sat(0x4bc), sat(0x4c8), sat(0x4cc), sat(0x4d0), sat(0x4dc), sat(0x4e0), self.font_id(at(0x4e4)),
                  sat(0x4e8)]
            for off in (0x4c0, 0x4c4):
                v += list(o.read(at(off), sat(0x4bc))) if at(off) else [-1]
        if c in (SCROLL, GAMES):
            v.append(sat(0x4bc))
            v += list(o.read(a + 0x4c0, 4))
            v += list(struct.unpack('<4i', o.read(a + 0x4c4, 16)))
            v += list(o.read(at(0x4d4), 0x1000)) if at(0x4d4) else [-1]
            v += [self.index(at(0x4d8)), struct.unpack('<h', o.read(a + 0x4dc, 2))[0], sat(0x4e0), sat(0x4ec),
                  sat(0x4f0), sat(0x4f4)]
        if c == GAMES:
            v += [sat(0x8f8), sat(0x8fc)]
            if at(0x4d4) and any(n in o.read(at(0x4d4), 0x1000) for n in SESSION_NAMES[:2] + SESSION_NAMES[3:]):
                self.seen['listed'] += 1
            v += list(struct.unpack('<256i', o.read(a + 0x4f8, 0x400)))
            v += list(struct.unpack('<4i', o.read(a + 0x900, 16)))
            v.append(s32(r32(DELETED)))
        if c == SLIDER:
            v += [sat(0x4bc), sat(0x4c0), sat(0x4c4)] + self.lp_port(at(0x4c8))
        return v

    def compare(self, what, heaps=False, pixels=True):
        tw.Widgets.compare(self, what, heaps=heaps, pixels=pixels)
        if self.lheap is None:
            return
        if pixels:
            for i, a in enumerate(self.objs):
                c = self.cls(a)
                if c not in tp_classes():
                    continue
                for which in range(8 if c in (tp.LOBJECT, tp.PANE) else 3):
                    want = self.orig_lp_pixels(a, which)
                    out = ctypes.create_string_buffer(len(want or b'') + 16)
                    n = self.probe.probe_lp_pixels(i, which, out)
                    got = None if n < 0 else out.raw[:n]
                    if got != want:
                        k = next((j for j in range(min(len(got or b''), len(want or b''))) if got[j] != want[j]), None)
                        first = [(j, got[j], want[j]) for j in range(min(len(got or b''), len(want or b''))) if got[j] != want[j]][:12]
                        many = sum(1 for j in range(min(len(got or b''), len(want or b''))) if got[j] != want[j])
                        self.fail(f'{what}: object {i}\'s logistics pixels {which} differ at {k} ({many} bytes {first}): port '
                                  f'{None if got is None else len(got)} bytes, original '
                                  f'{None if want is None else len(want)}')
                    self.seen['lpixels'] += 1
        if heaps:
            self.compare_heap(self.lheap, 'logisticsHeap', what)

    # --- making ---
    def make_c(self, kind, x, y, w, h):
        o = self.o
        a = o.call(LOBJ_NEW, stack_args=(SIZE[kind],))
        if kind == SLIDER:
            o.call(SLIDER_NEW_CTOR, ecx=a)
        else:
            o.call(tw.OBJ_CTOR, ecx=a)
            o.u32(a, VTABLE[kind])
            if kind == TEXT:
                for off, value in ((0x4c0, 0), (0x4c4, 0), (0x4bc, 0), (0x4c8, 0), (0x4cc, -1), (0x4d4, -1),
                                   (0x4d8, 0), (0x4dc, -1), (0x4e0, -1), (0x4e8, 0)):
                    o.u32(a + off, u(value))
        if kind == TEXT:
            want = s32(o.call(tp.LOBJ_INIT, ecx=a, stack_args=(u(x), u(y), u(w), u(h), 0, 0)))
        else:
            want = s32(self.vcall(a, 'init', x, y, w, h, 0))
        self.vcall(self.objs[0], 'addChild', a)
        o.u32(a + 0x4a0, self.log_event)
        self.made.append(a)
        got = self.probe.probe_lp_make(kind, x, y, w, h, None, 0, 0, 0, 0, 1)
        if got != want:
            self.fail(f'make {NAMES[kind]}: init gave {got}, the original {want}')
        self.walk()
        self.compare(f'make {NAMES[kind]}({x}, {y}, {w}, {h})', heaps=True)
        return len(self.made) - 1

    # --- calls on both sides ---
    def op(self, op, i, a=0, b=0, c=0, d=0, e=0, text=None, what=''):
        if op < 400:
            return super().op(op, i, a, b, c, d, e, text=text, what=what)
        o = self.o
        obj = self.objs[i]
        tbuf = ctypes.create_string_buffer((text or b'') + b'\0' + bytes(8), len(text or b'') + 9)
        taddr = o.alloc(len(text or b'') + 9)
        o.write(taddr, (text or b'') + b'\0' + bytes(8))
        want = 0
        if op in CALLS:
            addr, how, *res = CALLS[op]
            args = [{'a': u(a), 'b': u(b), 't': taddr}[ch] for ch in how]
            r = o.call(addr, ecx=obj, stack_args=args)
            if res == ['r']:
                want = s32(r)
        elif op in (404, 405):
            self.vcall_at(obj, SLOT_OWN['enter' if op == 404 else 'leave'])
        elif op == 406:
            o.u32(obj + 0x4d4, u(a))
        elif op == 407:
            o.u32(obj + 0x4dc, u(a))
            o.u32(obj + 0x4e0, u(b))
        elif op == 414:
            o.u32(obj + 0x4e4, self.fonts_at[a] if a >= 0 else 0)
            o.u32(obj + 0x4e8, u(b))
        elif op == 428:
            o.u32(obj + 0x4f0, u(a))
            o.u32(obj + 0x4f4, u(b))
        elif op == 429:
            o.u32(obj + 0x4c4 + 4 * (a & 3), u(b))
            o.write(obj + 0x4c0 + (a & 3), bytes([c & 0xff]))
        elif op == 430:
            o.u32(obj + 0x8f8, u(a))
            o.u32(obj + 0x8fc, u(b))
        elif op == 431:
            for k, word in enumerate((b, c, d, e)):
                o.u32(obj + 0x4f8 + 16 * (a & 63) + 4 * k, u(word))
        elif op == 432:
            r = o.call(0x006e7570, ecx=obj)
            want = -99 if r == 0 else s32(r - (obj + 0x4f8)) // 16
        elif op == 441:
            o.u32(obj + 0x4bc, u(a))
            o.u32(obj + 0x4c0, u(b))
        elif op == 450:  # a character: the key a (type 10)
            ev = o.alloc(0x28)
            event = bytearray(0x28)
            struct.pack_into('<i', event, 0, 10)
            event[0xe] = a & 0xff
            o.write(ev, bytes(event))
            self.vcall(obj, 'handleEvent', ev)
        else:
            self.fail(f'{what}: op {op}')
        got = self.probe.probe_wg_op(op, i, a, b, c, d, e, tbuf)
        if got != want:
            self.fail(f'{what}: op {op} on {i}: {got}, the original {want}')
        if text is not None and tbuf.raw[:len(text) + 1] != o.read(taddr, len(text) + 1):
            self.fail(f'{what}: op {op} on {i}: the text after: port {tbuf.raw[:len(text) + 1]!r}, '
                      f'original {o.read(taddr, len(text) + 1)!r}')
        return want

    def vcall_at(self, obj, slot):
        o = self.o
        return o.call(o.r32(o.r32(obj) + slot), ecx=obj)


def tp_classes():
    return MINE + (tp.LOBJECT, tp.PANE)


def sentence(r, most):
    pool = [c for c in range(0x20, 0x7f)] * 3 + [0x20] * 20 + [0x09] * 6
    return bytes(r.choice(pool) for _ in range(r.randrange(0, most)))


def run_round(t, r, rnd, calls):
    o = t.o
    rd = Round(t, calls)
    t.tick = r.randrange(1 << 31)
    t.probe.probe_wg_tick(t.tick)
    # The game list's sessions: a network game or none; guids few and small, so they repeat (the deleted list's
    # break) and the guids set by hand (op 431) seldom find one.
    sessions = []
    for first in r.sample(range(1, 10), r.randrange(0, 7)):
        most = r.choice([2, 4, 6])
        sessions.append(((first, 0, 0, r.choice([0, 1])), most, r.randrange(0, most + 1), r.choice([0, 1, 1, 2]),
                         r.randrange(4)))
    t.set_sessions(r.random() < 0.7, sessions)
    kinds = list(MINE)
    r.shuffle(kinds)
    made = {}
    for kind in kinds[:r.randrange(2, 6)]:
        w, h = r.randrange(24, 160), r.randrange(24, 120)
        if kind == SLIDER:
            w, h = r.randrange(30, 150), r.randrange(8, 30)
        if kind in (SCROLL, GAMES):  # under 0x1e high the tab's height is negative: init stops (no text buffer)
            h = r.randrange(50, 120)
        k = t.make_c(kind, r.randrange(0, W - 100), r.randrange(0, H - 100), w, h)
        made[k] = kind
        i = t.index(t.made[k])
        if kind == TEXT:
            rd.call(410, i, r.randrange(2, 40), r.choice([0, 1, 2, 3, 0, 0]), what=f'round {rnd}: initBuffer')
            rd.call(414, i, r.choice([0, 1]), r.choice([0, 1]), what=f'round {rnd}: font')
        if kind == SCROLL or kind == GAMES:
            rd.call(428, i, r.choice([-1, 0x20, 0x73, 60]), r.choice([0, 1, 2]), what=f'round {rnd}: columns')
        if kind == SLIDER:
            rd.call(441, i, r.randrange(-10, 10), r.choice([r.randrange(-10, 40), 100]), what=f'round {rnd}: range')
        rd.call(4, i, 1, what=f'round {rnd}: show')
    n = tries = 0
    while n < 100 and tries < 3000:
        tries += 1
        alive = [k for k in rd.alive() if k in made]
        if not alive:
            break
        k = r.choice(alive)
        a = t.made[k]
        i = t.index(a)
        if i < 0:
            continue
        kind = made[k]
        c, gx, gy, w, h, _, _ = info(t, a)
        what = f'round {rnd} call {n} ({NAMES[kind]})'
        x = r.random()
        px, py = gx + r.randrange(-4, w + 4), gy + r.randrange(-4, h + 4)
        if x < 0.06:
            rd.call(1, i, what=f'{what}: draw')
        elif x < 0.1:
            rd.call(59, i, what=f'{what}: display')
        elif x < 0.14:
            rd.call(2, i, r.randrange(-20, W), r.randrange(-20, H), r.choice([0, 0, 1]), what=f'{what}: moveTo')
        elif x < 0.17:
            rd.call(3, i, r.randrange(8, 150), r.randrange(50 if kind in (SCROLL, GAMES) else 8, 110),
                    what=f'{what}: resize')
        elif x < 0.2:
            rd.call(4, i, r.choice([0, 1]), what=f'{what}: ShowGUIWindow')
        elif x < 0.22:
            rd.call(99, i, what=f'{what}: delete')
            if kind == SCROLL or kind == GAMES:
                pass
        elif kind == BUTTON:
            y = r.random()
            if y < 0.3:
                rd.call(r.choice([400, 401, 402, 403]), i, text=r.choice(t.names[:3] + t.names[5:]).encode(),
                        what=f'{what}: picture')
            elif y < 0.6:
                typ = r.choice([1, 1, 4, 7, 3, 0x10])
                rd.call(0, i, typ, px, py, 0, 0, what=f'{what}: event {typ:#x}')
                t.seen['clicks'] += 1
            elif y < 0.75:
                rd.call(r.choice([404, 405]), i, what=f'{what}: enter or leave')
            elif y < 0.85:
                rd.call(406, i, r.choice([0, 0, 1, -1]), what=f'{what}: disabled')
            else:
                rd.call(407, i, r.choice([0xf, 0x20, 0x33, 0, -1]), r.choice([-1, 5, 0x40]), what=f'{what}: sounds')
        elif kind == TEXT:
            y = r.random()
            if y < 0.25:
                rd.call(450, i, r.choice([8, 8, 0xd, 0x1b, 0x20, 0x30, 0x35, 0x41, 0x7a, 0x7f, 0x80, 0x31, 0x32, 0x37,
                                          r.randrange(0, 256)]), what=f'{what}: key')
                t.seen['keys'] += 1
            elif y < 0.4:
                rd.call(411, i, text=r.choice([sentence(r, 45), b'<empty>', b'', sentence(r, 4)]),
                        what=f'{what}: setStringBuffer')
            elif y < 0.5:
                if s32(o.r32(a + 0x4c8)) != 0:
                    # initBuffer leaves the length: a longer one than the new buffer is the original's overrun (FIX (A),
                    # the bounds test): the text emptied first.
                    rd.call(411, i, text=b'', what=f'{what}: setStringBuffer (empty)')
                rd.call(410, i, r.randrange(2, 40), r.choice([0, 1, 2, 3, -1, 5]), what=f'{what}: initBuffer')
            elif y < 0.58:
                rd.call(414, i, r.choice([0, 1]), r.choice([0, 1]), what=f'{what}: font and clear on focus')
            elif y < 0.68:
                typ = r.choice([1, 0x10, 0x13, 0x1e, 0x1e, 0x1e, 7])
                rd.call(0, i, typ, px, py, r.choice([0, 7, 8, 5, 1]) if typ in (0x13, 0x1e) else 0, 0,
                        what=f'{what}: event {typ:#x}')
            elif y < 0.78:
                t.tick = (t.tick + r.choice([100, 530, 531, 1100])) & 0xffffffff
                t.probe.probe_wg_tick(t.tick)
                rd.call(50, -1, what=f'{what}: timers')
            elif y < 0.88:
                rd.call(413, i, r.choice([0x20, 0x41, 0x30, 0x7f, 0x1f, 0x36, 0x31, 0x39]), what=f'{what}: isValid')
            else:
                length = s32(o.r32(a + 0x4c8))
                rd.call(412, i, r.randrange(0, max(length, 0) + 1), what=f'{what}: setCursorPos')
        elif kind in (SCROLL, GAMES):
            tab = t.index(o.r32(a + 0x4d8))
            y = r.random()
            if y < 0.25 and kind == SCROLL:
                t.seen['prints'] += 1
                if s32(o.r32(a + 0x4e0)) > 2500:
                    rd.call(422, i, what=f'{what}: Clear')
                else:
                    rd.call(420, i, r.choice([0x1f, 0xc, 0x14, 0]), text=sentence(r, 60), what=f'{what}: Print')
            elif y < 0.35 and kind == SCROLL:
                if s32(o.r32(a + 0x4e0)) > 2500:
                    rd.call(422, i, what=f'{what}: Clear')
                else:
                    rd.call(421, i, r.choice([0x1f, 0xc]), r.choice([20, 60, 110, 3]),
                            text=sentence(r, 80) or b'a', what=f'{what}: PrintWrapped')
            elif y < 0.4:
                rd.call(422, i, what=f'{what}: Clear')
            elif y < 0.45:
                rd.call(423, i, what=f'{what}: ResetPortSize')
            elif y < 0.52:
                rd.call(424, i, r.randrange(-5, 200), what=f'{what}: CalcFirstPixel')
            elif y < 0.58:
                rd.call(425, i, what=f'{what}: PositionScrollTab')
            elif y < 0.64:
                rd.call(426, i, r.choice([0, 1, 2, 3, 4]), r.randrange(-5, h + 5), what=f'{what}: ReceiveClick')
            elif y < 0.7:
                rd.call(427, i, r.randrange(-1, 8), r.randrange(1, 60), text=b'x' * 64, what=f'{what}: getTextLine')
            elif y < 0.74:
                rd.call(429, i, r.randrange(4), r.choice([-1, 0, 1, 2, 5]), r.randrange(256), what=f'{what}: highlight')
            elif y < 0.78:
                rd.call(428, i, r.choice([-1, 0x20, 0x73, 60, 0]), r.randrange(0, 3), what=f'{what}: columns')
            elif y < 0.86 and kind == GAMES:
                if r.random() < 0.5:
                    rd.call(430, i, r.randrange(-1, 8), r.randrange(-2, 9), what=f'{what}: games')
                    rd.call(0, i, 1, gx + r.randrange(1, max(w - 14, 2)), gy + r.randrange(0, 60), 0, 0,
                            what=f'{what}: click a row')
                else:
                    rd.call(431, i, r.randrange(0, 64), *(r.randrange(1 << 31) for _ in range(4)),
                            what=f'{what}: a game')
            elif y < 0.92 and kind == GAMES:
                rd.call(432, i, what=f'{what}: getSelectedGame')
            elif y < 0.96 and tab >= 0:
                # Down on the tab and up again (a move while it is grabbed: the original's quirk, left out).
                tg = info(t, t.objs[tab])
                rd.call(0, tab, 1, tg[1] + 1, tg[2] + 2, 0, 0, what=f'{what}: tab down')
                if r.random() < 0.8:
                    rd.call(0, tab, 4, tg[1] + 1, tg[2] + 2, 0, 0, what=f'{what}: tab up')
            else:
                typ = r.choice([1, 1, 1, 4, 7, 0x13, 0x10, 5])
                rd.call(0, i, typ, px, py, 0, 0, what=f'{what}: event {typ:#x}')
                t.seen['clicks'] += 1
        elif kind == SLIDER:
            y = r.random()
            if y < 0.3:
                lo, hi = s32(o.r32(a + 0x4bc)), s32(o.r32(a + 0x4c0))
                rd.call(440, i, r.choice([lo, hi, hi + 1, lo - 1, r.randrange(-20, 120)]),
                        what=f'{what}: setCurrentValue')
            elif y < 0.4:
                rd.call(441, i, r.randrange(-20, 20), r.choice([r.randrange(-20, 130), 0]), what=f'{what}: range')
            else:
                typ = r.choice([1, 1, 4, 7, 7, 3])
                rd.call(0, i, typ, px, py, 0, 0, what=f'{what}: event {typ:#x}')
                t.seen['clicks'] += 1
        else:
            continue
        n += 1
    while rd.alive():
        k = rd.alive()[0]
        rd.call(99, t.index(t.made[k]), what=f'round {rnd}: delete made {k}')
    t.compare(f'round {rnd}: the end', heaps=True)
    return rd.n


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 230)
    t = Controls()
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the logistics controls, {calls} calls in {rounds} rounds ({s["clicks"]} mouse events, '
                 f'{s["keys"]} keys, {s["prints"]} prints, {s["sessions"]} sessions, {s["listed"]} game lists drawn with sessions, {s["deleted"]} objects deleted by a call, '
                 f'{s["lpixels"]} logistics pixel compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
