"""The interface's boxes against the original x86 (docs/gui.md), on test_widgets.py's heaps, walk and compares: the
text box, the scroll text box and its tab, the transparent label, the chat line and window, the list and combo
boxes, the help tip, the holder through the camera's window (aEmptyTitleWindow), the version box (aMessageBox), the
ABL debugger's window and its output pane.

    .venv/bin/python tests/differential/test_widget_boxes.py [rounds] [seed]

All 26 interface fonts and the line font (font.bin) are read from MISC.FST on both sides; the chat line's team
button reads its three TGAs from ART.FST (written out to a folder artPath names). Standing in on both sides, the
same way: the network game (a send logged, the team 0x77, this player 0x1234, a player's name "P<id>" and color
index id % 6), SMUTI (a height of 8 a 60 characters, the text's bytes written on its row), the interface's key
handler (logged), GetCaretBlinkTime (530), and the object a help tip floats below (its class, the turn it is seen,
its place and its picture's bottom, set by the test; a terrain object's place through MiscTerrainObject's).

Each of `rounds` (default 30) rounds sets the globals the boxes read (a mission, its results screen, a network
game and its pause, the Enter that opened the chat, the pause, the camera's zoom lock, the turn), makes a few boxes
of random kinds, places and sizes (and loose panes for the camera window), then makes 120 random calls: the mouse's
gestures, keys (characters, Backspace, Enter, the list's keys, Alt), the text focus and the timers, messages,
draws, moves and resizes, displays, and each class's own calls (text, printing and wrapping, scrolling, highlights,
the chat's messages and cursor, lines added, changed, selected and read, the scroll bar, help text and its object,
panes added, removed, tiled and made active, titles, the debugger's print, the version box closed). After each call
everything test_widgets.py compares, with each class's fields (the text buffers and list lines byte for byte).
Last every box destroyed and deleted (a help tip's pixels given back first, sometimes), the heaps compared again.

Left out: what crashes the original or reads past its data, guarded in the port (FIX (A), checked by
gui_box_guards in mcgtests): a list's top below its first line (End, Page Down or the bar's 0x6c with fewer lines
than it shows: it drew the bytes before its buffer), so a closing combo with nothing selected; a negative list
index; a chat line taller than its window; a help tip of 64 characters or more (the original cut it into the
object pointer). Also left out, as the original crashes there and the game never does it: the debugger's print
on a pane 10 high or less (VFX_pane_scroll spoils the caller's registers), a chat line from a player with no
network game (the port's chatHooks give "?"), a help tip drawn after its pixels are given back, and a holder's own
draw (no port). A box closed by a message (destroyed) is called no more. Also what test_widgets.py leaves out.
docs/fixes.md.
"""
import ctypes
import random
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
from netsession import make_manager  # noqa: E402
from heaps import s32  # noqa: E402
from original import STUBS, finish  # noqa: E402
from test_widgets import CLASSES, SLOT, TITLE_WINDOWS, Fail, Round, Widgets, random_text, u  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EIP, UC_X86_REG_ESP  # noqa: E402
from winfiles import fst_entries  # noqa: E402

I32, P = ctypes.c_int32, ctypes.c_void_p
PI32 = ctypes.POINTER(I32)
W, H = tw.W, tw.H

# The classes after test_widgets.py's 15 (probe_wg_make's kinds 15 on): name, vtable, size, constructor, and
# whether the vtable is written after it (the original's `new` of a subclass of a class with one).
MORE = [('aTextObject', 0x0077a7a4, 0x5b8, None), ('aScrollTextObject', 0x007843b4, 0x4e8, None),
        ('aTransparentTextObject', None, 0x5b0, None), ('aChatInput', 0x0077b30c, 0x5c4, None),
        ('aChatWindow', 0x007848b8, 0x4b0, None), ('aListBox', 0x0077a53c, 0x4d0, 0x0060b2b0),
        ('aComboBox', 0x0077a670, 0x4b8, 0x0060bee0), ('aFloatHelp', 0x00780a70, 0x4f4, None),
        ('aEmptyTitleWindow', 0x0077bf4c, 0x4d4, 0x0061d670), ('aMessageBox', 0x0077b03c, 0x4b0, None),
        ('DebuggerWindow', 0x00784a80, 0x4c0, 0x00618d60), ('ScrollingTextWindow', 0x0077c0d0, 0x4b4, None)]
TEXT, SCROLL_TEXT, LABEL, CHAT_INPUT, CHAT, LIST, COMBO, HELP, CAMERA, VERSION, DEBUGGER, OUT = range(15, 27)
NO_PORT = {7, CAMERA}  # a scroll area and the holder have none
# aTransparentTextObject has no vtable (never made): aObject's with its init, draw and display.
LABEL_INIT, LABEL_DRAW, LABEL_DISPLAY = 0x00617b20, 0x00617b90, 0x00617c40
MESSAGE_BOX_INIT, OUT_INIT0, DESTROY_VERSION = 0x00616660, 0x00620fe0, 0x00610f80
# The routines after test_widgets.py's (ids 14 on): the scroll text tab's paint and events, the combo's list's.
MORE_ROUTINES = [0x00616bd0, 0x00616c60, 0x0060beb0]
# Globals.
LINE_FONT, ART_PATH, GLOBAL_PANE, FONT_GLOBALS, FONT_TABLE = 0x007aa824, 0x007ab080, 0x007f09c8, 0x007ab16c, 0x007aadf8
DEBUGGER_OUT, DEBUGGER_IN, VERSION_DIALOG = 0x0080a820, 0x0080a824, 0x007ab130
EVENT_GLOBALS = [0x00809404, 0x0080878c, 0x007ab164, 0x007a9e2c, 0x007ab228, 0x007ab160, 0x007d870c, 0x007f09c0]
SCENARIO, MPLAYER = 0, 3  # the two pointers among them
# Stood in for.
SMUTI_PROCESS, SEND_CHAT, GET_PLAYER, INTERFACE_EVENT = 0x00728ed0, 0x00606690, 0x0074f2c0, 0x006cc4c0
MISC_SCREEN_POS, FONT_GET_HEIGHT, GET_CARET_BLINK_TIME = 0x00653ec0, 0x00646bf0, 0x0077a290
# The fonts after blkfnt.fnt and white.fnt (probe_wg_more_setup's order), then where each global and table slot
# points (GuiFonts: systemFont, black, grey, white, red, green, dim, blue, yellow, the drops, then medium and large).
FONT_FILES = ['red', 'yellow', 'green', 'blue', 'gryfnt', 'dim', 'yelldrp', 'bluedrp'] + \
    [f'{c}{n}' for n in (10, 12) for c in ('blkfnt', 'red', 'yellow', 'green', 'blue', 'gryfnt', 'white', 'dim')]
ALL_FONTS = ['blkfnt', 'white'] + FONT_FILES
GLOBALS = ['gryfnt', 'blkfnt', 'gryfnt', 'white', 'red', 'green', 'dim', 'blue', 'yellow', 'yelldrp', 'bluedrp'] + \
    [f'{c}{n}' for n in (10, 12) for c in ('blkfnt', 'gryfnt', 'white', 'red', 'green', 'dim', 'blue', 'yellow')]
COLORS = ('blkfnt', 'red', 'yellow', 'green', 'blue', 'gryfnt', 'white', 'dim', 'yelldrp', 'bluedrp')
TABLE = [f if size == 0 else f'{f}{(10, 12)[size - 1]}' if k < 8 else (f if size == 1 else None)
         for k, f in enumerate(COLORS) for size in range(3)]
CHAT_PICTURES = ['mfdsbg00.tga', 'mfdsbh00.tga', 'mfdsbn00.tga']
# Each class's own calls (probe_wg_op's numbers): the original's address, how its arguments go (test_widgets.py's
# letters; 'n' a null pointer, 'M' a network message from the text with flag b), and how its result is compared.
CALLS = {
    61: (0x00616b80, 't'), 62: (0x006175e0, 'ta'), 63: (0x006175e0, 'na'), 64: (0x00617740, 'tab'),
    65: (0x00617810, ''), 66: (0x00617550, ''), 67: (0x00617860, 'a'), 68: (0x006178d0, ''), 69: (0x006179f0, 'ab'),
    72: (0x00617cb0, 't'), 73: (0x00617cb0, 'n'), 74: (0x00617f60, 'a', 'r'), 75: (0x00618480, 'a'),
    76: (0x00618700, 'aM'), 77: (0x00618730, 'atb'),
    78: (0x0060bc40, 't', 'r'), 79: (0x0060bd20, 'at', 'r'), 80: (0x0060bd90, 'a', 'r'), 81: (0x0060bdc0, '', 'r'),
    82: (0x0060be80, 'a', 'p'), 83: (0x0060c360, 'at', 'r'), 84: (0x0060c3b0, 'a', 'r'),
    85: (0x0060b130, 't'), 86: (0x0060ae60, ''),
    89: (0x006165f0, 'a'), 90: (0x0061d710, '', 'r'), 91: (0x006163c0, ''), 92: (0x0061d720, 'a'),
    93: (0x0061d740, '', 'r'), 94: (0x006164e0, 'A'), 95: (0x00616550, 'A'), 96: (0x0061d750, 'a', 'o'),
    97: (0x0061d780, '', 'o'), 98: (0x0061d7a0, '', 'o'), 100: (0x0061d7c0, '', 'c'), 101: (0x006165c0, 'A'),
    102: (0x0061d7d0, 'a'), 103: (0x0061de90, 't'), 105: (0x00621100, 't'),
}
NO_LOOK = -9999
# aScrollPort's init and resize: the instructions after guiHeap's malloc (its window and pane) and the C library's.
SCROLL_PORT_STRUCTS, SCROLL_PORT_PIXELS = [0x0060cc27, 0x0060cc9e], [0x0060cc69, 0x0060cd62]
# aListBox::draw: the call writing a row's text (its index a short at [ebp - 4]); writeString pops 0x14.
LIST_ROW_TEXT, LIST_ROW_NEXT = 0x0060bbd1, 0x0060bbd6
SLOT['setBackColor'] = 0xb0

SIGNATURES = {
    'probe_wg_more_setup': ([ctypes.POINTER(ctypes.c_char_p), PI32, I32, PI32, PI32, ctypes.c_char_p, I32, I32,
                             ctypes.c_char_p], None),
}


class Boxes(Widgets):
    def __init__(self):
        CLASSES.extend(MORE)
        TITLE_WINDOWS.add(DEBUGGER)
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(keys=0, chat=0, lines=0, panes=0, help=0, closed=0)
        vt = o.alloc(0x200)
        o.write(vt, o.read(tw.OBJ_VTABLE, 0x200))
        o.u32(vt + SLOT['init'], LABEL_INIT)
        o.u32(vt + SLOT['draw'], LABEL_DRAW)
        o.u32(vt + SLOT['display'], LABEL_DISPLAY)
        CLASSES[LABEL] = ('aTransparentTextObject', vt, 0x5b0, None)
        self.vtables = {c[1]: k for k, c in enumerate(CLASSES)}
        # The scroll text box's port: its window and pane from guiHeap (structures, as aPort's), its pixels from
        # malloc, zeroed as the port's (FIX (A): the original's held what malloc's memory held).
        for site in SCROLL_PORT_STRUCTS:
            o.uc.hook_add(UC_HOOK_CODE, self.on_struct, begin=site, end=site)
        for site in SCROLL_PORT_PIXELS:
            o.uc.hook_add(UC_HOOK_CODE, self.on_pixels, begin=site, end=site)
        # FIX (A): the list's rows above its first line (a top below 0) get no text (the original wrote the bytes
        # before its lines): writeString skipped there.
        o.uc.hook_add(UC_HOOK_CODE, self.on_list_row, begin=LIST_ROW_TEXT, end=LIST_ROW_TEXT)
        # The fonts: the other 24 after blkfnt.fnt and white.fnt, the globals and the table on both sides.
        data, line = self.misc([f + '.fnt' for f in FONT_FILES] + ['font.bin'])
        for d in data:
            f, buf = o.alloc(0x104), o.alloc(len(d) + 0x10000)
            o.write(buf, d)
            o.u32(f, buf)
            o.write(f + 4, bytes(range(256)))
            self.fonts_at.append(f)
        globals_ = [ALL_FONTS.index(n) for n in GLOBALS]
        table = [ALL_FONTS.index(n) if n else -1 for n in TABLE]
        for k, i in enumerate(globals_):
            o.u32(FONT_GLOBALS + 4 * k, self.fonts_at[i])
        for k, i in enumerate(table):
            o.u32(FONT_TABLE + 4 * k, self.fonts_at[i] if i >= 0 else 0)
        # The line font as Font::init leaves it, its height found by the original's getHeight.
        lf, lbuf = o.alloc(0x420), o.alloc(len(line))
        o.write(lbuf, line)
        o.write(lf, struct.pack('<iiIBxxxfii', 0, 0, 0xf, 0, 2.0, 0, 1) + struct.pack('<I', lbuf) +
                b'\xff' * 0x400)
        height = o.call(FONT_GET_HEIGHT, ecx=lf) & 0xff
        o.write(lf + 0xc, bytes([height]))
        o.u32(LINE_FONT, lf)
        # The chat button's pictures, where artPath names.
        self.art_dir = tempfile.TemporaryDirectory(prefix='mcg-boxes-')
        art = self.art_dir.name + '/'
        if len(art) > 79:
            raise SystemExit(f'FAIL: the temporary folder\'s name is too long for artPath: {art}')
        for name, d in zip(CHAT_PICTURES, self.fst('ART.FST', CHAT_PICTURES)):
            (Path(art) / name).write_bytes(d)
        o.write(ART_PATH, art.encode() + b'\0')
        # globalPane: the screen.
        pane = o.alloc(0x14)
        o.write(pane, struct.pack('<Iiiii', o.r32(o.r32(tw.SCREEN_PORT) + 0xc), 0, 0, W - 1, H - 1))
        o.u32(GLOBAL_PANE, pane)
        # The network game: its session manager's own player (+200, its id at +0x184), the team at +0x18.
        self.mplayer = o.alloc(0x40)
        o.u32(self.mplayer + 4, make_manager(o, [(pid, pid % 6, b'P%d' % pid) for pid in (0, 1, 7, 12, 0x1234)], 0x1234))
        o.u32(self.mplayer + 0x18, 0x77)
        self.scenario = o.alloc(0x10)
        o.stub_function(SEND_CHAT, self.send_chat, 8)
        o.stub_function(SMUTI_PROCESS, self.smuti, 16)
        o.stub_function(INTERFACE_EVENT, lambda o_: self.log.extend([4, s32(o_.r32(o_.arg(0)))]), 4)
        o.stub_function(MISC_SCREEN_POS, self.terrain_pos, 4)
        o.stub_import(GET_CARET_BLINK_TIME, lambda o_: 530, 0)
        # The object a help tip floats below: getAppearance (+0x20), getScreenPos (+0xa4), getWindowsVisible
        # (+0x18c); its picture's bottom at +0x34.
        self.thing, self.look = o.alloc(0x200), o.alloc(0x40)
        vt = o.alloc(0x200)
        o.u32(self.thing, vt)
        self.thing_state = (9, 0, 0, 0, NO_LOOK)
        o.u32(vt + 0x20, self.stub(lambda o_: self.look if self.thing_state[4] != NO_LOOK else 0, 0))
        o.u32(vt + 0xa4, self.stub(self.screen_pos, 8))
        o.u32(vt + 0x18c, self.stub(lambda o_: u(self.thing_state[1]), 0))
        sizes = (I32 * len(data))(*[len(d) for d in data])
        datas = (ctypes.c_char_p * len(data))(*data)
        p.probe_wg_more_setup(datas, sizes, len(data), (I32 * 27)(*globals_), (I32 * 30)(*table), line, len(line),
                              height, art.encode())
        self.compare('more setup')

    def on_pixels(self, uc, addr, size, ud):
        block = uc.reg_read(UC_X86_REG_EAX)
        if block:
            self.o.write(block, bytes(self.o.r32(uc.reg_read(UC_X86_REG_ESP))))

    def on_list_row(self, uc, addr, size, ud):
        index = struct.unpack('<h', self.o.read(uc.reg_read(UC_X86_REG_EBP) - 4, 2))[0]
        if index < 0:
            uc.reg_write(UC_X86_REG_ESP, uc.reg_read(UC_X86_REG_ESP) + 0x14)
            uc.reg_write(UC_X86_REG_EIP, LIST_ROW_NEXT)

    def stub(self, fn, pops):
        """An address the original can call that runs fn and pops `pops` bytes."""
        addr = STUBS + 16 * len(self.o.stubs)
        self.o.stubs[addr] = (fn, pops)
        return addr

    def fst(self, archive, wanted):
        """The files of an archive by name (their last part, as given), as aSystem reads them."""
        p = self.probe
        path = next(f for f in (tw.ROOT / 'game' / 'install').glob('*.[fF][sS][tT]') if f.name.upper() == archive)
        buf = ctypes.create_string_buffer(1 << 20)
        ff = p.probe_ff_new()
        if p.probe_ff_open(ff, str(path).encode()) != 0:
            raise SystemExit(f'FAIL: open {archive}')
        found = {}
        wanted = [n.upper() for n in wanted]
        for _, _, size, name in fst_entries(path):
            short = name.split('\\')[-1].upper()
            if short in wanted:
                i = p.probe_ff_openfast(ff, name.encode('latin-1'))
                n = p.probe_ff_read(ff, i, buf, size)
                p.probe_ff_closefast(ff, i)
                found[short] = buf.raw[:n]
        p.probe_ff_close(ff)
        missing = [n for n in wanted if n not in found]
        if missing:
            raise SystemExit(f'FAIL: not in {archive}: {missing}')
        return [found[n] for n in wanted]

    def misc(self, names):
        """The fonts (all but the last) and the last file, from MISC.FST."""
        got = self.fst('MISC.FST', names)
        return got[:-1], got[-1]

    # --- the stand-ins (the probe's are the same) ---
    def send_chat(self, o):
        text = o.read(o.arg(1), 0x100).split(b'\0')[0]
        self.log.extend([3, s32(o.arg(0)), *text, -1])

    def smuti(self, o):
        text = o.read(o.arg(0), 0x1000).split(b'\0')[0]
        port, x, y = o.arg(1), s32(o.arg(2)), s32(o.arg(3))
        if port:
            w, h = s32(o.r32(port + 4)), s32(o.r32(port + 8))
            buffer = o.r32(o.r32(port + 0xc))
            if 0 <= y < h:
                for k, c in enumerate(text):
                    if 0 <= x + k < w:
                        o.write(buffer + y * w + x + k, bytes([c]))
        return 8 + 8 * (len(text) // 60)

    def screen_pos(self, o):
        out = o.arg(0)
        o.write(out, struct.pack('<ff', self.thing_state[2], self.thing_state[3]))
        return out

    def terrain_pos(self, o):
        return self.screen_pos(o)

    # --- the original's side ---
    def routine_id(self, f):
        return 14 + MORE_ROUTINES.index(f) if f in MORE_ROUTINES else super().routine_id(f)

    def exec_id(self, f):
        return 4 if f == DESTROY_VERSION else super().exec_id(f)

    def pointers(self, a):
        super().pointers(a)
        o, c = self.o, self.cls(a)
        offs = {SCROLL_TEXT: [0x4c8], CHAT_INPUT: [0x4ac], CHAT: [0x4ac], LIST: [0x4c4], COMBO: [0x4ac, 0x4b0, 0x4b4],
                CAMERA: [0x4ac, 0x4b0, 0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0], VERSION: [0x4ac]}.get(c, [])
        for off in offs:
            self.find(o.r32(a + off))

    def orig_state(self, a):
        v = super().orig_state(a)
        o, c = self.o, self.cls(a)
        r32 = lambda off: s32(o.r32(a + off))  # noqa: E731
        idx = lambda off: self.index(o.r32(a + off))  # noqa: E731
        rd = lambda off, n: list(o.read(a + off, n))  # noqa: E731
        h16 = lambda off: struct.unpack('<h', o.read(a + off, 2))[0]  # noqa: E731
        if c == TEXT:
            v += [self.font_id(o.r32(a + 0x4ac))] + rd(0x4b0, 0x100) + [h16(0x5b0), r32(0x5b4)]
        elif c == SCROLL_TEXT:
            v += [r32(0x4ac)] + rd(0x4b0, 4) + [r32(0x4b4 + 4 * k) for k in range(4)]
            buf = o.r32(a + 0x4c4)
            v += list(o.read(buf, 0x1000)) if buf else [-1]
            v += [idx(0x4c8), h16(0x4cc)] + [r32(off) for off in (0x4d0, 0x4d4, 0x4d8, 0x4dc, 0x4e0, 0x4e4)]
        elif c == LABEL:
            v += rd(0x4ac, 0x100) + [h16(0x5ac), o.read(a + 0x5ae, 1)[0]]
        elif c == CHAT_INPUT:
            v += [idx(0x4ac)] + rd(0x4b0, 0x100) + [r32(off) for off in (0x5b0, 0x5b4, 0x5b8, 0x5bc)]
            v += [self.font_id(o.r32(a + 0x5c0))]
        elif c == CHAT:
            v += [idx(0x4ac)]
        elif c == LIST:
            v += [r32(off) for off in (0x4ac, 0x4b0, 0x4b4, 0x4b8)]
            items = o.r32(a + 0x4bc)
            v += list(o.read(items, 4000)) if items else [-1]
            v += [self.font_id(o.r32(a + 0x4c0)), idx(0x4c4), r32(0x4c8), r32(0x4cc)]
        elif c == COMBO:
            v += [idx(0x4ac), idx(0x4b0), idx(0x4b4)]
        elif c == HELP:
            obj = o.r32(a + 0x4ec)
            v += rd(0x4ac, 0x40) + [0 if obj == 0 else 1 if obj == self.thing else 2, o.read(a + 0x4f0, 1)[0]]
        elif c == CAMERA:
            v += [idx(0x4ac), idx(0x4b0), r32(0x4b4), struct.unpack('<b', o.read(a + 0x4b8, 1))[0], r32(0x4bc)]
            v += [idx(off) for off in (0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0)]
        elif c == VERSION:
            v += [idx(0x4ac)]
        elif c == DEBUGGER:
            v += [self.index(o.r32(DEBUGGER_OUT)), self.index(o.r32(DEBUGGER_IN))]
        elif c == OUT:
            v += [r32(0x4ac), r32(0x4b0)]
        return v

    # --- calls on both sides ---
    def make(self, kind, x, y, w, h, name, loose, logged):
        if kind < TEXT:
            return super().make(kind, x, y, w, h, name, loose, logged)
        o = self.o
        _, vtable, size, ctor = CLASSES[kind]
        a = o.call(tw.OBJ_NEW, stack_args=(size,))
        o.call(ctor or tw.OBJ_CTOR, ecx=a)
        if ctor is None or kind == DEBUGGER:
            o.u32(a, vtable)
        if kind == OUT:
            o.call(OUT_INIT0, ecx=a)
        text = self.cstr(name) if name is not None else 0
        if kind == VERSION:
            want = s32(o.call(MESSAGE_BOX_INIT, ecx=a, stack_args=(self.cstr(name or ''),)))
        else:
            want = s32(self.vcall(a, 'init', x, y, w, h, text))
        screen = self.objs[0]
        if not loose:
            self.vcall(screen, 'addChild', a)
        if logged:
            o.u32(a + 0x4a0, self.log_event)
        self.made.append(a)
        got = self.probe.probe_wg_make(kind, x, y, w, h, name.encode('latin-1') if name is not None else None, loose,
                                       logged)
        if got != want:
            self.fail(f'make {CLASSES[kind][0]}: init gave {got}, the original {want}')
        self.walk()
        self.compare(f'make {CLASSES[kind][0]}({x}, {y}, {w}, {h}, {name!r})', heaps=True)
        return len(self.made) - 1

    def op(self, op, i, a=0, b=0, c=0, d=0, e=0, text=None, what=''):
        if op <= 60 or op == 99:
            return super().op(op, i, a, b, c, d, e, text=text, what=what)
        o = self.o
        obj = self.objs[i] if i >= 0 else 0
        tbuf = ctypes.create_string_buffer((text or b'') + b'\0' + bytes(8), len(text or b'') + 9)
        taddr = o.alloc(len(text or b'') + 9)
        o.write(taddr, (text or b'') + b'\0' + bytes(8))
        by = lambda k: self.objs[k] if k >= 0 else 0  # noqa: E731
        want = 0
        if op == 70:
            o.u32(obj + 0x4e4, u(a))
        elif op == 71:
            o.write(obj + 0x4b0 + a, bytes([b & 0xff]))
            o.u32(obj + 0x4b4 + 4 * a, u(c))
        elif op == 87:
            o.write(obj + 0x4f0, bytes([a & 0xff]))
        elif op == 88:
            o.u32(obj + 0x4ec, self.thing if a else 0)
        elif op == 104:
            self.vcall(obj, 'setBackColor', a)
        elif op == 106:
            value = (self.scenario if a == SCENARIO else self.mplayer) if a in (SCENARIO, MPLAYER) and b else b
            o.u32(EVENT_GLOBALS[a], u(value))
        elif op == 107:
            o.u32(VERSION_DIALOG, obj)
            o.call(DESTROY_VERSION)
        elif op == 108:
            ev = self.sent = o.alloc(0x28)
            o.write(ev, struct.pack('<i7xBBBBxhxx8xI8x', a, c & 0xff, (c >> 8) & 0xff, (c >> 16) & 0xff, b & 0xff,
                                    d, u(e)))
            self.vcall(obj, 'handleEvent', ev)
            self.sent = None
        elif op == 109:
            o.u32(self.thing + 4, u(a))
            self.thing_state = (a, b, float(c), float(d), e)
            o.write(self.look + 0x34, struct.pack('<f', float(e)))
        elif op == 110:
            o.u32(obj + 0x5b4, u(a))
        else:
            addr, how, *res = CALLS[op]
            args = []
            for ch in how:
                if ch == 'M':
                    body = text or b''
                    msg = o.alloc(len(body) + 10)
                    o.write(msg, bytes(8) + bytes([b & 0xff]) + body + b'\0')
                    args.append(msg)
                    continue
                args.append({'a': lambda: u(a), 'b': lambda: u(b), 't': lambda: taddr, 'n': lambda: 0,
                             'A': lambda: by(a)}[ch]())
            r = o.call(addr, ecx=obj, stack_args=args)
            if res == ['r']:
                want = s32(r)
            elif res == ['o']:
                want = self.index(r)
            elif res == ['c']:
                want = struct.unpack('<b', bytes([r & 0xff]))[0]
            elif res == ['p']:
                want = r - o.r32(obj + 0x4bc) if r else -1
        got = self.probe.probe_wg_op(op, i, a, b, c, d, e, tbuf)
        if got != want:
            self.fail(f'{what}: op {op} on {i}: {got}, the original {want}')
        if text is not None and tbuf.raw[:len(text) + 1] != o.read(taddr, len(text) + 1):
            self.fail(f'{what}: op {op} on {i}: the text after: port {tbuf.raw[:len(text) + 1]!r}, '
                      f'original {o.read(taddr, len(text) + 1)!r}')
        return want


class BoxRound(Round):
    def after(self, before, what):
        t, o = self.t, self.t.o
        for k in self.made_alive():
            a, c = t.made[k], t.cls(t.made[k])
            # Closed: its port gone; the camera window (no port of its own) its title bar.
            if k not in self.destroyed and (o.r32(a + 0x498) == 0 and c not in NO_PORT
                                            or c == CAMERA and o.r32(a + 0x4d0) == 0):
                self.destroyed.add(k)
                for j in before.get(k, []):
                    self.forget(j)
        t.walk()
        t.compare(what, heaps=self.n % 8 == 0)
        self.n += 1

    def objects(self):
        t = self.t
        gone = {t.made[k] for k in self.destroyed}
        return [i for i, a in enumerate(t.objs) if a not in gone and (t.o.r32(a + 0x498) or t.cls(a) in NO_PORT)]


def list_short(t, a):
    """A list box that shows more lines than it has (its top would go below 0)."""
    o = t.o
    item_h = s32(o.r32(a + 0x4c8))
    return item_h > 0 and s32(o.r32(a + 0x4ac)) < s32(o.r32(a + 0x10)) // item_h


def owner_list(t, a):
    """The list box a scroll bar (or the list itself) belongs to, if any."""
    o = t.o
    if t.cls(a) == LIST:
        return a
    p = o.r32(a + 0x474)
    return p if p and t.cls(p) == LIST and o.r32(p + 0x4c4) == a else 0


def closing_reads_before(t):
    """The parts of each combo box whose list is showing with nothing selected: closing it then (the button, a 0x15)
    put the 40 bytes before the list's lines in its text in the original (FIX (A): nothing here)."""
    o = t.o
    held = set()
    for a in t.objs:
        if a and t.cls(a) == COMBO:
            lst = o.r32(a + 0x4b0)
            if lst and s32(o.r32(lst + 0x54)) != 0 and s32(o.r32(lst + 0x4b0)) < 0:
                held |= {a, lst, o.r32(a + 0x4ac), o.r32(a + 0x4b4), o.r32(lst + 0x4c4)}
    return held


def run_round(t, r, rnd, calls):
    o = t.o
    rd = BoxRound(t, r, calls)
    t.tick = r.randrange(1 << 31)
    t.probe.probe_wg_tick(t.tick)
    for which, value in enumerate([int(r.random() < 0.8), int(r.random() < 0.1), int(r.random() < 0.1),
                                   int(r.random() < 0.8), int(r.random() < 0.2), int(r.random() < 0.1),
                                   int(r.random() < 0.2), r.randrange(0, 4)]):
        rd.call(106, -1, which, value, what=f'round {rnd}: global {which} = {value}')
    kinds = r.sample(range(TEXT, OUT + 1), r.randrange(3, 7))
    panes = []
    for kind in kinds:
        x, y = r.randrange(-10, W - 40), r.randrange(-10, H - 40)
        w, h = r.randrange(30, 200), r.randrange(12, 130)
        name = random_text(r, 30).decode() if r.random() < 0.5 else None
        if kind == CHAT:
            h = r.randrange(40, 130)
        elif kind in (SCROLL_TEXT, DEBUGGER, OUT):
            h = r.randrange(60, 160)
        elif kind == VERSION:
            name = random_text(r, 40).decode()
        k = t.make(kind, x, y, w, h, name, 0, int(r.random() < 0.3))
        if kind == CAMERA:
            for _ in range(r.randrange(0, 3)):
                panes.append(t.make(0, 0, 0, r.randrange(10, 60), r.randrange(10, 60), None, 1, int(r.random() < 0.3)))
        elif kind == HELP and r.random() < 0.7:
            rd.call(109, -1, r.choice([2, 3, 9, 0x10, 0x18, 0x1b]), r.randrange(0, 4), r.randrange(-20, W + 20),
                    r.randrange(-20, H + 20), r.choice([NO_LOOK, r.randrange(-20, H)]), what=f'round {rnd}: thing')
            rd.call(88, t.index(t.made[k]), 1, what=f'round {rnd}: help object')
    n = 0
    tries = 0
    while n < 120 and tries < 3000:
        tries += 1
        objs = rd.objects()
        if not objs:
            break
        i = r.choice(objs)
        a = t.objs[i]
        c = t.cls(a)
        what = f'round {rnd} call {n}'
        choice = r.random()
        gx = s32(t.vcall(a, 'globalX'))
        gy = s32(t.vcall(a, 'globalY'))
        w, h = s32(o.r32(a + 0xc)), s32(o.r32(a + 0x10))
        px, py = gx + r.randrange(-4, max(w, 1) + 4), gy + r.randrange(-4, max(h, 1) + 4)
        lst = owner_list(t, a)
        short = lst and list_short(t, lst)
        if choice < 0.3 and a != t.objs[0] and o.r32(a + 0x474) == 0:
            continue  # no parent: its release reads its parent's place
        if choice < 0.46 and a in closing_reads_before(t):
            continue
        if choice < 0.22:
            if c == CAMERA or (short and lst != a):
                continue  # the holder's own handling draws (no port); a short list's bar would scroll it below 0
            right = r.random() < 0.15
            rd.call(0, i, 3 if right else 1, px, py, what=f'{what}: down')
            for _ in range(r.randrange(0, 5)):
                g = o.r32(t.app + 0xaa0)
                j = t.index(g) if g else i
                if j < 0:
                    break
                px, py = px + r.randrange(-30, 31), py + r.randrange(-30, 31)
                rd.call(0, j, 7, px, py, what=f'{what}: move')
                t.seen['grabs'] += g != 0
            g = o.r32(t.app + 0xaa0)
            j = t.index(g) if g else i
            if j >= 0 and j in rd.objects():
                rd.call(0, j, 6 if right else 4, px, py, what=f'{what}: up')
            t.seen['events'] += 1
        elif choice < 0.4:
            # Keys: characters (Backspace, Enter, letters, '%', high ones), the list's keys, Alt and its scan code.
            if c == CAMERA:
                continue
            k = r.random()
            if k < 0.6:
                key = r.choice([8, 8, 0xd, 0x20, 0x25, 0x41, 0x7a, 0x7f, 0xc0, 0xe9, 0xfe, r.randrange(0x20, 0x7f)])
                rd.call(108, i, 10, key, 0, 0, 0, what=f'{what}: char {key:#x}')
            elif k < 0.85:
                key = r.choice([0x21, 0x22, 0x23, 0x24, 0x26, 0x28, 0x41])
                if short and key in (0x22, 0x23):
                    continue
                rd.call(108, i, r.choice([8, 9]), key, 0, 0, 0, what=f'{what}: key {key:#x}')
            else:
                rd.call(108, i, r.choice([8, 9]), 0x12, r.choice([1, 0]), r.choice([0x38, 0x1e]), 0,
                        what=f'{what}: alt')
            t.seen['keys'] += 1
        elif choice < 0.46:
            typ = r.choice([0x13, 0x13, 0x1e, 0x1e, 0x15, 0x16, 0x1a, 0x1c, 0x65, 0x66, 0x6b, 0x6c, 0x17, 0xd])
            if c == CAMERA and typ not in (0xd, 0x1a, 0x1c):
                continue
            if typ == 0xd and c not in (CAMERA, DEBUGGER):
                continue  # a close only to a whole window
            if typ == 0xd and c == CAMERA and (o.r32(a + 0x4ac) or o.r32(a + 0x4b0)):
                continue  # aObject's destroy asserts it holds nothing: its panes are taken out first
            if typ == 0x6c and short:
                continue
            wparam = r.choice([0, 7, 8]) if typ == 0x1e else r.choice([0, 0, 1, 2])
            rd.call(0, i, typ, px, py, wparam, r.randrange(-20, 300), what=f'{what}: message {typ:#x}')
            t.seen['events'] += 1
        elif choice < 0.5:
            t.tick = (t.tick + r.choice([0, 100, 530, 1000, 5000])) & 0xffffffff
            t.probe.probe_wg_tick(t.tick)
            rd.call(50, -1, what=f'{what}: timers')
            t.seen['timers'] += 1
        elif choice < 0.54:
            if c in NO_PORT:
                continue
            rd.call(1, i, what=f'{what}: draw')
        elif choice < 0.59:
            if a == t.objs[0]:
                continue
            if r.random() < 0.5:
                rd.call(2, i, r.randrange(-20, W), r.randrange(-20, H), r.choice([0, 0, 1]), what=f'{what}: moveTo')
            elif c not in (8, 7):
                rd.call(3, i, r.randrange(4, 200), r.randrange(4, 160), what=f'{what}: resize')
        elif choice < 0.62:
            if c != 7:
                rd.call(59, i, what=f'{what}: display')
        elif choice < 0.64:
            if r.random() < 0.3:
                rd.call(106, -1, r.randrange(8), r.choice([0, 1, r.randrange(4)]), what=f'{what}: a global')
        else:
            mine = [j for j in objs if t.cls(t.objs[j]) >= TEXT]
            if mine and r.random() < 0.8:
                i = r.choice(mine)
                a = t.objs[i]
                c = t.cls(a)
            if c < TEXT:
                continue
            class_call(t, rd, r, i, a, c, what, panes)
        n += 1
    # Every box destroyed and deleted, a help tip's pixels given back first sometimes; then the heaps.
    while True:
        left = rd.made_alive()
        if not left:
            break
        k = left[0]
        i = t.index(t.made[k])
        if i >= 0 and k not in rd.destroyed and t.cls(t.made[k]) == HELP and r.random() < 0.5:
            rd.call(86, i, what=f'round {rnd}: tossBitmaps')
        # The camera window's panes taken out first (aObject's destroy asserts it has no children left).
        while t.cls(t.made[k]) == CAMERA and (o.r32(t.made[k] + 0x4ac) or o.r32(t.made[k] + 0x4b0)):
            pane = o.r32(t.made[k] + 0x4ac) or o.r32(t.made[k] + 0x4b0)
            rd.call(95, t.index(t.made[k]), t.index(pane), what=f'round {rnd}: RemovePane before the delete')
        i = t.index(t.made[k])
        t.op(99, i, what=f'round {rnd}: delete made {k}')
        rd.forget(k)
        t.walk()
        t.compare(f'round {rnd}: delete made {k}')
    t.compare(f'round {rnd}: the end', heaps=True)
    return rd.n


def class_call(t, rd, r, i, a, c, what, panes):
    o = t.o
    k = r.random()
    if c == TEXT:
        if k < 0.5:
            rd.call(61, i, text=random_text(r, 300), what=f'{what}: setText')
        else:
            rd.call(110, i, r.choice([0, 0, 1]), what=f'{what}: disabled')
    elif c == SCROLL_TEXT:
        if k < 0.35:
            rd.call(62, i, r.choice([0x0b, 0x0c, 0x10, 0x19, 0x1f, 0xef, 0xf2, 0x33]),
                    text=random_text(r, r.choice([40, 120, 600])), what=f'{what}: Print')
            t.seen['lines'] += 1
        elif k < 0.4:
            rd.call(63, i, 0x1f, what=f'{what}: Print(null)')
        elif k < 0.5:
            rd.call(64, i, r.choice([0x10, 0x1f]), r.choice([-1, r.randrange(20, 200)]), text=random_text(r, 200),
                    what=f'{what}: PrintWrapped')
        elif k < 0.55:
            rd.call(65, i, what=f'{what}: Clear')
        elif k < 0.6:
            rd.call(66, i, what=f'{what}: ResetPortSize')
        elif k < 0.65:
            rd.call(67, i, r.randrange(-10, 200), what=f'{what}: CalcFirstPixel')
        elif k < 0.7:
            rd.call(68, i, what=f'{what}: PositionScrollTab')
        elif k < 0.85:
            rd.call(69, i, r.choice([-1, 0, 1, 2]), r.randrange(-10, 200), what=f'{what}: ReceiveClick')
        elif k < 0.9:
            rd.call(70, i, r.randrange(3), what=f'{what}: fontSize')
        else:
            rd.call(71, i, r.randrange(4), r.randrange(256), r.choice([-1, 0, 1, 3, r.randrange(10)]),
                    what=f'{what}: highlight')
    elif c == LABEL:
        if k < 0.85:
            rd.call(72, i, text=random_text(r, 300).replace(b':', b'\n'), what=f'{what}: setText')
        else:
            rd.call(73, i, what=f'{what}: setText(null)')
    elif c == CHAT_INPUT:
        if k < 0.5:
            rd.call(74, i, r.randrange(0, 4), what=f'{what}: drawAndCheck')
        else:
            rd.call(75, i, r.randrange(0, s32(o.r32(a + 0x5b0)) + 2), what=f'{what}: setCursorPos')
    elif c == CHAT:
        # A player's line reads MPlayer's session (unchecked: chat only comes in a multiplayer game).
        sender = r.choice([0, 0x1234, 7, 12]) if o.r32(EVENT_GLOBALS[3]) else 0
        if s32(o.r32(a + 0x10)) < 16:
            return  # a line (8 high here) taller than the window: the original's move size went negative (a crash)
        if k < 0.5:
            rd.call(76, i, sender, r.choice([0, 1]), text=random_text(r, 30), what=f'{what}: handleNetworkMessage')
        else:
            rd.call(77, i, sender, r.choice([-1, 4, 6, 2]), text=random_text(r, 30), what=f'{what}: processChatString')
        t.seen['chat'] += 1
    elif c in (LIST, COMBO):
        lst = a if c == LIST else o.r32(a + 0x4b0)
        count = s32(o.r32(lst + 0x4ac))
        idx = r.randrange(0, count + 2)
        if c == COMBO:
            if k < 0.5:
                rd.call(83, i, idx, text=random_text(r, 60), what=f'{what}: ChangeItemString')
            else:
                rd.call(84, i, idx, what=f'{what}: SelectItem')
            return
        if k < 0.4:
            rd.call(78, i, text=random_text(r, 60), what=f'{what}: AddItem')
            t.seen['lines'] += 1
        elif k < 0.55:
            rd.call(79, i, idx, text=random_text(r, 60), what=f'{what}: ChangeItemString')
        elif k < 0.7:
            rd.call(80, i, idx, what=f'{what}: SelectItem')
        elif k < 0.8:
            rd.call(81, i, what=f'{what}: ActivateScrollbar')
        else:
            rd.call(82, i, idx, what=f'{what}: GetItemString')
    elif c == HELP:
        if k < 0.4:
            rd.call(85, i, text=random_text(r, 63).replace(b':', b'\n'), what=f'{what}: SetHelpText')
            t.seen['help'] += 1
        elif k < 0.5:
            rd.call(87, i, r.randrange(256), what=f'{what}: color')
        elif k < 0.6:
            rd.call(88, i, r.choice([0, 1]), what=f'{what}: object')
        elif k < 0.8:
            rd.call(109, -1, r.choice([2, 3, 9, 0x10, 0x18, 0x1b]), r.randrange(0, 4), r.randrange(-20, W + 20),
                    r.randrange(-20, H + 20), r.choice([NO_LOOK, r.randrange(-20, H)]), what=f'{what}: thing')
        else:
            rd.call(59, i, what=f'{what}: display')
            t.seen['help'] += 1
    elif c == CAMERA:
        holder_call(t, rd, r, i, a, what, panes)
    elif c == VERSION:
        if k < 0.1:
            # Deleted by the call: let go of before the walk.
            before = rd.bars_buttons()
            t.op(107, i, what=f'{what}: DestroyVersion')
            rd.forget(t.made.index(a))
            rd.after(before, f'{what}: DestroyVersion')
            t.seen['closed'] += 1
    elif c == DEBUGGER:
        if k < 0.5:
            rd.call(20, i, text=random_text(r, 60), what=f'{what}: setTitle')
        else:
            rd.call(104, i, r.randrange(32), what=f'{what}: setBackColor')
    elif c == OUT:
        # A pane 10 high or less: the original's VFX_pane_scroll wipes it and comes back with esi and edi spoiled
        # (a crash in print; not here).
        if s32(o.r32(a + 0x10)) > 10:
            rd.call(105, i, text=random_text(r, 80), what=f'{what}: print')


def holder_call(t, rd, r, i, a, what, panes):
    o = t.o
    k = r.randrange(14)
    loose = [t.index(t.made[j]) for j in panes if t.made[j] and o.r32(t.made[j] + 0x474) == 0]
    mine = [t.index(o.r32(a + off)) for off in (0x4ac, 0x4b0) if o.r32(a + off)]
    if k == 0 and loose:
        rd.call(94, i, r.choice(loose), what=f'{what}: AddPane')
        t.seen['panes'] += 1
    elif k == 1 and mine:
        rd.call(95, i, r.choice(mine), what=f'{what}: RemovePane')
    elif k == 2:
        rd.call(89, i, r.choice([0, 1]), what=f'{what}: SetTiled')
    elif k == 3:
        rd.call(90, i, what=f'{what}: GetTiled')
    elif k == 4:
        rd.call(91, i, what=f'{what}: Retile')
    elif k == 5:
        rd.call(92, i, r.choice([0, 1]), what=f'{what}: SetVertical')
    elif k == 6:
        rd.call(93, i, what=f'{what}: GetVertical')
    elif k == 7:
        rd.call(96, i, r.randrange(-1, 3), what=f'{what}: GetPane')
    elif k == 8:
        rd.call(r.choice([97, 98, 100]), i, what=f'{what}: the active pane')
    elif k == 9 and mine:
        rd.call(101, i, r.choice(mine + [-1]), what=f'{what}: SetActivePane')
    elif k == 10:
        rd.call(102, i, r.randrange(-1, 3), what=f'{what}: SetActivePaneNumber')
    elif k == 11:
        rd.call(103, i, text=random_text(r, 60), what=f'{what}: setTitle')
    elif k == 12:
        rd.call(104, i, r.randrange(32), what=f'{what}: setBackColor')
    else:
        rd.call(3, i, r.randrange(4, 200), r.randrange(4, 160), what=f'{what}: resize')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 65)
    t = Boxes()
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the boxes, {calls} calls in {rounds} rounds ({s["events"]} events and gestures, {s["keys"]} '
                 f'keys, {s["timers"]} timer frames, {s["lines"]} lines printed or added, {s["chat"]} chat lines, '
                 f'{s["panes"]} panes added, {s["help"]} help tips, {s["closed"]} version boxes closed, '
                 f'{s["pixels"]} pixel compares, {s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
