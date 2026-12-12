"""The logistics chat window (logistics/loggen.cpp, docs/logistics.md, L5: LogChatWindow) against the original x86, on
test_logistics_screens.py's heaps, pictures and compares.

    .venv/bin/python tests/differential/test_logistics_chat.py [rounds] [seed]

Each of `rounds` (default 20) rounds makes a chat window or two (a random place, height and scrollback) and calls
handleNetworkMessage and processChatString (the real SMUTI on both sides: texts of words, colors, sizes, newlines and
tabs, from players with names and colors), resize, reset (after the input's first byte is set), draw, display, move,
events and timers, then deletes the windows. After each call: its result, every object found (aObject's fields, the
ports, the scroll pane's fields), the chat window's own fields and strip, the log, the pixels (the scrolled text) and
every 8 calls the heaps.

What the port stands in for (docs/fixes.md): lChatInput (not ported yet) is lObject on both sides (the original's
vtable at 0x783790 holds lObject's), the players come from GetPlayer's stand-in, and the font table holds the two
fonts the harness loads.
"""
import ctypes
import os
import random
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_widget_boxes as tb  # noqa: E402
import test_logistics_controls as tc  # noqa: E402
import test_logistics_panes as tp  # noqa: E402
import test_logistics_dialogs as td  # noqa: E402
import test_logistics_screens as ts  # noqa: E402
from test_smuti import make_text  # noqa: E402
from netsession import make_manager  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import CLASSES, Fail, u  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_INIT, Round, info  # noqa: E402

CHAT_VTABLE, CHAT_SIZE, CHAT_INIT = 0x007832b0, 0x4d0, 0x0070aed0
CHAT_INPUT_VTABLE = 0x00783790
LOBJECT_VTABLE = 0x00780f40
HANDLE_MESSAGE, PROCESS, RESIZE, RESET = 0x0070b270, 0x0070b2a0, 0x0070b490, 0x0070b640
LOGISTICS_COLORS = 0x1484
TABLE = 0x007aadf8
S = ctypes.c_char_p
I32 = ctypes.c_int32


class Chat(ts.Screens):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        CLASSES.append(('LogChatWindow', CHAT_VTABLE, CHAT_SIZE, None))
        chat_cls = len(CLASSES) - 1
        self.vtables = {c[1]: k for k, c in enumerate(CLASSES)}
        self.vtables[ts.VTABLE[ts.FSP]] = tp.PANE
        self.vtables[CHAT_INPUT_VTABLE] = tp.LOBJECT
        tc.MINE = tc.MINE + (chat_cls,)
        p.probe_ch_make.argtypes, p.probe_ch_make.restype = [I32] * 5, I32
        p.probe_ch_setup.argtypes, p.probe_ch_setup.restype = [ctypes.POINTER(I32)], None
        # lChatInput is lObject (its vtable, 0x134 bytes, holds lObject's slots).
        o.write(CHAT_INPUT_VTABLE, o.read(LOBJECT_VTABLE, 0x134))
        # lChatInput::init's first call, lObject::init(x, y, w, h, 0, 0): slot 4 a thunk that makes the call.
        thunk = o.alloc(0x40)
        code = bytes([0x6a, 0x00]) + bytes([0xff, 0x74, 0x24, 0x18]) * 5 + bytes([0xe8]) + \
            struct.pack('<i', LOBJ_INIT - (thunk + 2 + 20 + 5)) + bytes([0xc2, 0x14, 0x00])
        o.write(thunk, code)
        o.u32(CHAT_INPUT_VTABLE + 4, thunk)
        made = random.Random(233)
        td.tga(Path(self.art_dir.name) / 'logart' / 'lsbdw04.tga', 184, 26, made)
        # The fonts table: both fonts, none for the last two colors' third size.
        for c in range(10):
            for k in range(3):
                o.u32(TABLE + 4 * (3 * c + k), 0 if c >= 8 and k == 2 else self.fonts_at[(c // 2 + k) % 2])
        self.colors = [made.randrange(0, 8) for _ in range(8)]
        for k, color in enumerate(self.colors):
            o.u32(o.r32(0x00808634) + LOGISTICS_COLORS + 4 * k, color)
        p.probe_ch_setup((I32 * 8)(*self.colors))
        # The network game: MPlayer's session manager, its players P<id> numbered id % 6.
        mplayer = o.alloc(0x40)
        o.u32(mplayer + 4, make_manager(o, [(pid, pid % 6, b'P%d' % pid) for pid in (0, 1, 7, 12, 0x1234)], 0x1234))
        o.u32(tb.EVENT_GLOBALS[3], mplayer)
        self.seen.update(messages=0, strings=0, resizes=0, resets=0)

    def orig_state(self, a):
        v = super().orig_state(a)
        if self.o.r32(a) != CHAT_VTABLE:
            return v
        o, r32 = self.o, self.o.r32
        at = lambda off: r32(a + off)  # noqa: E731
        inp = at(0x4c4)
        v += [self.index(at(0x4bc)), self.index(inp), s32(at(0x4c8)), s32(at(0x4cc)),
              o.read(inp + 0x4c0, 1)[0] if inp else -1]
        v += self.lp_port(at(0x4c0))
        return v

    def make_chat(self, x, y, w, h, scrollback):
        o = self.o
        a = o.call(LOBJ_NEW, stack_args=(CHAT_SIZE,))
        o.call(tw.OBJ_CTOR, ecx=a)
        o.write(a + 0x4ac, bytes(CHAT_SIZE - 0x4ac))
        o.u32(a, CHAT_VTABLE)
        o.call(CHAT_INIT, ecx=a, stack_args=(u(x), u(y), u(w), u(h), u(scrollback)))
        self.vcall(self.objs[0], 'addChild', a)
        o.u32(a + 0x4a0, self.log_event)
        self.made.append(a)
        got = self.probe.probe_ch_make(x, y, w, h, scrollback)
        if got != len(self.made) - 1:
            self.fail(f'make LogChatWindow: the port gave {got}')
        self.walk()
        self.compare(f'make LogChatWindow({x}, {y}, {w}, {h}, {scrollback})', heaps=True)
        return len(self.made) - 1

    def op(self, op, i, a=0, b=0, c=0, d=0, e=0, text=None, what=''):
        if op not in (710, 711, 712, 713, 714):
            return super().op(op, i, a, b, c, d, e, text=text, what=what)
        o = self.o
        obj = self.objs[i]
        data = text or b''
        tbuf = ctypes.create_string_buffer(data + b'\0', len(data) + 1)
        if op == 710:
            msg = o.alloc(len(data) + 16)
            o.write(msg, bytes(8) + bytes([b & 0xff]) + data + b'\0')
            o.call(HANDLE_MESSAGE, ecx=obj, stack_args=(u(a), msg))
        elif op == 711:
            at = o.alloc(len(data) + 8)
            o.write(at, data + b'\0')
            o.call(PROCESS, ecx=obj, stack_args=(u(a), at, u(b)))
        elif op == 712:
            o.call(RESIZE, ecx=obj, stack_args=(u(a),))
        elif op == 713:
            o.call(RESET, ecx=obj)
        else:
            o.write(o.r32(obj + 0x4c4) + 0x4c0, bytes([a & 0xff]))
        got = self.probe.probe_wg_op(op, i, a, b, c, d, e, tbuf)
        if got != 0:
            self.fail(f'{what}: op {op} on {i}: {got}')
        return 0


def chat_text(r):
    text = make_text(r)[:50]
    # (a code cut short by the end of the text, and an unterminated %c line: the original reads past the text, docs/fixes.md)
    text = re.sub(rb'%(?:fc?|t)?$', b'', text)
    at = text.rfind(b'%c')
    if at >= 0 and b'%' not in text[at + 2:]:
        text += b'%'
    return text


def run_round(t, r, rnd, calls):
    rd = Round(t, calls)
    t.tick = r.randrange(1 << 31)
    t.probe.probe_wg_tick(t.tick)
    made = []
    for _ in range(r.randrange(1, 3)):
        k = t.make_chat(r.randrange(0, 80), r.randrange(0, 60), r.randrange(190, 260), r.randrange(90, 200),
                        r.choice([0xb8 * 250, 0xb8 * 400, 0xb8 * 800]))
        made.append(k)
    for n in range(70):
        alive = [k for k in rd.alive() if k in made]
        if not alive:
            break
        k = r.choice(alive)
        a = t.made[k]
        i = t.index(a)
        what = f'round {rnd} call {n}'
        x = r.random()
        if x < 0.4:
            rd.call(711, i, r.choice([0, 1, 7, 12, 0x1234]), r.choice([-1, 4, 6, 2]), text=chat_text(r), what=f'{what}: processChatString')
            t.seen['strings'] += 1
        elif x < 0.6:
            rd.call(710, i, r.choice([0, 1, 7, 12]), r.choice([0, 1, 5]), text=chat_text(r), what=f'{what}: handleNetworkMessage')
            t.seen['messages'] += 1
        elif x < 0.7:
            rd.call(712, i, r.randrange(90, 220), what=f'{what}: resize')
            t.seen['resizes'] += 1
        elif x < 0.78:
            rd.call(714, i, r.choice([0, 65, 255]), what=f'{what}: input byte')
            rd.call(713, i, what=f'{what}: reset')
            t.seen['resets'] += 1
        elif x < 0.82:
            rd.call(1, i, what=f'{what}: draw')
        elif x < 0.85:
            rd.call(1, i, what=f'{what}: draw')
        elif x < 0.89:
            rd.call(2, i, r.randrange(-20, 300), r.randrange(-20, 200), r.choice([0, 1]), what=f'{what}: moveTo')
        elif x < 0.92:
            rd.call(4, i, r.choice([0, 1]), what=f'{what}: ShowGUIWindow')
        elif x < 0.97:
            c, gx, gy, w, h, _, _ = info(t, a)
            typ = r.choice([1, 4, 7, 9, 0x10, 0x13])
            rd.call(0, i, typ, gx + r.randrange(-4, w + 4), gy + r.randrange(-4, h + 4), 0, 0, what=f'{what}: event {typ:#x}')
        else:
            t.tick = (t.tick + r.choice([100, 450, 1000])) & 0xffffffff
            t.probe.probe_wg_tick(t.tick)
            rd.call(50, -1, what=f'{what}: timers')
    while rd.alive():
        k = rd.alive()[0]
        rd.call(99, t.index(t.made[k]), what=f'round {rnd}: delete made {k}')
    t.compare(f'round {rnd}: the end', heaps=True)
    return rd.n


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 233)
    t = Chat()
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the logistics chat window, {calls} calls in {rounds} rounds ({s["strings"]} chat strings, '
                 f'{s["messages"]} messages, {s["resizes"]} resizes, {s["resets"]} resets, {s["lpixels"]} logistics pixel '
                 f'compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
