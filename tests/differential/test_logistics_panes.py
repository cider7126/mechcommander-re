"""The logistics screens' objects and scroll pane against the original x86 (docs/gui.md, "Logistics objects" and "The
scroll pane"), on test_widgets.py's heaps, walk and compares: lPort, lObject and ScrollPane.

    .venv/bin/python tests/differential/test_logistics_panes.py [rounds] [seed]

A third heap, the logistics heap (globalLogPtr's +0x23c), is real at the same address on both sides, as guiHeap and
systemHeap are; every lPort, lObject and scroll pane and their windows, panes, pixels and pictures come from it. The
scroll bar's pictures (logart\\scroll.tga, supbup.tga, sdnbup.tga, lscsb03.tga and lscsb04.tga) are ART.FST's,
written out to a folder artPath names, beside a few made-up pictures for backgrounds and contents.

Each of `rounds` (default 30) rounds makes a few scroll panes (with a background picture or none), lObjects (their
own port, or a port given) and plain objects put in them as children, gives some panes a taller content (a picture
or a port of a size, the old one deleted or not, the place kept or not), then makes 120 random calls: the mouse on
the bar (the arrows held and let go on the bar or off it, the thumb dragged, paging above and below it), on the
content (to the children), moves, keys, timers (the arrows' repeat, sent and from the timer manager), the scroll and
the thumb set, the content changed, the children placed, the thumb erased and made again, displays, draws, moves,
resizes, FillBox, backgrounds, children added, and objects deleted (lObject's destroy leaves the first of two or
more children undeleted). After each call: its result; every object found (aObject's fields, its ports: their
sizes, panes and windows; a scroll pane's fields and the drag's globals), the application (the timers, the object
with the mouse), the log of events; every port's, bar's and thumb's pixels and the screen's; every 8 calls the
three heaps. Last everything deleted and the heaps compared again.

Left out: what crashes the original or runs past its memory, guarded in the port (FIX (A), checked by
gui_logistics_guards in mcgtests): drawing, displaying, filling or showing an lObject given a port (no port of its own; so
it is kept off the screen, whose draw draws it), a scroll pane under 40 high or resized taller than its bar (the
thumb and the bar's clean copy written past them), a pane's events with no parent, a first child 0 high (a row
step divides by it), and setUpSlider with no content. A
picture that isn't there stops the game (GeneralMsg), as a picture of 0 high divides by 0: not made here.
"""
import ctypes
import random
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
from heaps import s32  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EAX  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import CLASSES, SLOT, Fail, Widgets, u  # noqa: E402
from winfiles import fst_entries  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
W, H = tw.W, tw.H
LOGISTICS_HEAP_SIZE = 0x400000
# Globals.
GLOBAL_LOG, ART_PATH = 0x00808634, 0x007ab080
DRAG = (0x007a1560, 0x00808744, 0x00808748)  # the thumb's last y, dragging, the arrow held
# Functions.
LPORT_NEW, LPORT_VTABLE, LPORT_INIT, LPORT_INIT_NAME = 0x00710570, 0x007811a8, 0x007105b0, 0x007106d0
LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT, LOBJ_LPORT, FILL_BOX = 0x00710d40, 0x00780f40, 0x00710970, 0x00710d30, 0x00711040
LOBJ_SET_BACKGROUND = 0x007110a0
PANE_NEW, PANE_VTABLE, PANE_INIT0, PANE_INIT5 = 0x00727580, 0x00781318, 0x007275c0, 0x007276b0
SET_SCROLL_POS, SET_SLIDER_POS, SET_CHILDREN = 0x00727b60, 0x00727c30, 0x00727cf0
SET_DISPLAY_PORT, ERASE_SLIDER, PANE_LPORT = 0x00727f80, 0x007280c0, 0x00728110
SCROLL_OFFSET, SCROLL_BOTTOM = 0x00728dc0, 0x00728de0
# Where the original takes a structure from the logistics heap: the instructions after the heap's malloc in lPort's
# new, lPort::init's WINDOW and PANE, lObject::init's frame, lObject's new and ScrollPane's new.
STRUCT_SITES = [0x00710588, 0x007105fb, 0x0071068d, 0x00710a71, 0x00710d58, 0x00727598]
LOBJECT, PANE = 27, 28
BAR_PICTURES = ['scroll.tga', 'supbup.tga', 'sdnbup.tga', 'lscsb03.tga', 'lscsb04.tga']
# The made-up pictures (width, height): backgrounds the size of a pane or not, contents taller and shorter.
PICTURES = [(120, 90), (60, 200), (150, 400), (100, 60), (80, 700), (40, 41)]

SIGNATURES = {
    'probe_lp_setup': ([P, S], None),
    'probe_lp_make': ([I32] * 5 + [S] + [I32] * 5, I32),
    'probe_lp_pixels': ([I32, I32, P], I32),
}


def fbits(f):
    return struct.unpack('<i', struct.pack('<f', f))[0]


class Panes(Widgets):
    def __init__(self):
        # Kinds 15 to 26 are test_widget_boxes.py's (not made here).
        while len(CLASSES) < LOBJECT:
            CLASSES.append((f'unused{len(CLASSES)}', -len(CLASSES), 0, None))
        CLASSES.extend([('lObject', LOBJ_VTABLE, 0x4bc, None), ('ScrollPane', PANE_VTABLE, 0x508, None)])
        tw.STRUCT_SITES.extend(STRUCT_SITES)
        self.lheap = None
        self.held = {}  # each structure block in use: what the original's held before (on_struct)
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(bar=0, drags=0, contents=0, deleted=0, leaked=0, lpixels=0)
        slots = struct.unpack('<128I', o.read(LOBJ_VTABLE, 0x200))
        SLOT['setBackground'] = 4 * slots.index(LOBJ_SET_BACKGROUND)
        SLOT['setUpSlider'] = 0x134
        # The logistics heap, and the Logistics its pointer is read from.
        self.lheap = self.new_heap()
        a, b, _ = self.init(self.lheap, LOGISTICS_HEAP_SIZE, 'LogisticsHeap')
        if a != b:
            raise SystemExit(f'FAIL: the logistics heap\'s init: original {a}, port {b}')
        logistics = o.alloc(0x240)
        o.u32(logistics + 0x23c, self.lheap[0])
        o.u32(GLOBAL_LOG, logistics)
        # The pictures, where artPath names: the bar's under logart\, the made-up ones beside.
        self.art_dir = tempfile.TemporaryDirectory(prefix='mcg-panes-', ignore_cleanup_errors=True)  # (a file left open: Windows won't remove it, MC1-323)
        art = self.art_dir.name + '/'
        if len(art) > 79:
            raise SystemExit(f'FAIL: the temporary folder\'s name is too long for artPath: {art}')
        (Path(art) / 'logart').mkdir()
        for name, d in zip(BAR_PICTURES, self.fst('ART.FST', BAR_PICTURES)):
            (Path(art) / 'logart' / name).write_bytes(d)
        made = random.Random(74)
        self.names = []
        for k, (pw, ph) in enumerate(PICTURES):
            head = bytearray(18)
            head[1], head[2], head[16] = 1, 1, 8
            struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, pw, ph)
            (Path(art) / f'pane{k}.tga').write_bytes(bytes(head) + bytes(made.randrange(256)
                                                                         for _ in range(768 + pw * ph)))
            self.names.append(f'pane{k}.tga')
        o.write(ART_PATH, art.encode() + b'\0')
        p.probe_lp_setup(self.lheap[1], art.encode())
        self.compare('logistics setup', heaps=True)

    def fst(self, archive, wanted):
        """The files of an archive by name (their last part), as test_widget_boxes.py reads them."""
        p = self.probe
        path = next(f for f in (tw.ROOT / 'game' / 'install').glob('*.[fF][sS][tT]') if f.name.upper() == archive)
        buf = ctypes.create_string_buffer(1 << 20)
        ff = p.probe_ff_new()
        if p.probe_ff_open(ff, str(path).encode()) != 0:
            raise SystemExit(f'FAIL: open {archive}')
        found = {}
        upper = [n.upper() for n in wanted]
        for _, _, size, name in fst_entries(path):
            short = name.split('\\')[-1].upper()
            if short in upper:
                i = p.probe_ff_openfast(ff, name.encode('latin-1'))
                n = p.probe_ff_read(ff, i, buf, size)
                p.probe_ff_closefast(ff, i)
                found[short] = buf.raw[:n]
        p.probe_ff_close(ff)
        missing = [n for n in upper if n not in found]
        if missing:
            raise SystemExit(f'FAIL: not in {archive}: {missing}')
        return [found[n] for n in upper]

    def on_struct(self, uc, addr, size, ud):
        """A structure's block: what it holds noted (the port's block keeps it: its structure lives beside)."""
        ptr = uc.reg_read(UC_X86_REG_EAX)
        pair, n = self.block(ptr)
        if pair:
            self.held[ptr] = self.o.read(ptr, n)

    def on_free(self, uc, addr, size, ud):
        """A structure's block freed: what it held before put back, as the port's block still holds it. (Not
        test_widgets.py's copy of the port's memory: the port runs the call after the original, so within a call
        that frees a block, makes pixels there and makes a structure there again, the port's memory isn't yet
        what it will be.)"""
        o = self.o
        ptr = o.arg(0)
        held = self.held.pop(ptr, None)
        if held is None:
            return
        pair, n = self.block(ptr)
        if pair and o.ecx == pair[0]:
            o.write(ptr, held[:n])

    def block(self, ptr):
        r32 = self.o.r32
        for pair in (self.gui, self.sys) + ((self.lheap,) if self.lheap else ()):
            base, size = r32(pair[0] + 4), r32(pair[0] + 0xc)
            if base + 8 <= ptr < base + size and r32(ptr - 8) & 1:
                return pair, (r32(ptr - 8) & ~1) - 8
        return None, 0

    def blocks_in_use(self):
        """Every block in use in the three heaps (the address malloc gave)."""
        r32 = self.o.r32
        used = set()
        for pair in (self.gui, self.sys, self.lheap):
            at, end = r32(pair[0] + 0x1c), r32(pair[0] + 0x20)
            while at < end:
                n = r32(at)
                if n & ~1 == 0:
                    break
                if n & 1:
                    used.add(at + 8)
                at += n & ~1
        return used

    # --- the state ---
    def lp_port(self, p):
        o, r32 = self.o, self.o.r32
        if p == 0:
            return [-9]
        v = [s32(r32(p + 4)), s32(r32(p + 8))]
        f, w = r32(p + 0x10), r32(p + 0xc)
        v += [*struct.unpack('<iiii', o.read(f + 4, 16)), int(r32(f) == w)] if f else [-9]
        v += [s32(r32(w + 4)), s32(r32(w + 8)), int(r32(w) != 0), int(r32(w + 0xc) != 0), int(r32(w + 0x10) != 0)] \
            if w else [-9]
        return v

    def orig_state(self, a):
        v = super().orig_state(a)
        c = self.cls(a)
        if c not in (LOBJECT, PANE):
            return v
        o, r32 = self.o, self.o.r32
        at = lambda off: r32(a + off)  # noqa: E731
        v += self.lp_port(at(0x4ac))
        if c == PANE:
            v.append(int(at(0x4b0) != 0))  # its first content, perhaps deleted since: only whether there is one
        else:
            v += self.lp_port(at(0x4b0))
        v += self.lp_port(at(0x4b4))
        v += [s32(at(0x4b8)), int(c != PANE and at(0x4ac) != 0 and at(0x4ac) == at(0x4b0))]
        if c == PANE:
            v += [s32(at(0x4bc)), s32(at(0x4c0)), s32(at(0x4c4)), int(at(0x4c8) != 0), s32(at(0x4cc))]
            v += list(o.read(a + 0x4d0, 0x14))
            v += [s32(at(0x4e4)), s32(at(0x4e8)), int(at(0x4ec) != 0)]
            v += self.lp_port(at(0x4f0)) + self.lp_port(at(0x4f4)) + self.lp_port(at(0x4f8))
            v += [s32(at(0x4fc)), s32(at(0x500)), s32(at(0x504))]
            v.append(int(at(0x4ac) == at(0x4f4)))
            v += [s32(r32(g)) for g in DRAG]
        return v

    def orig_lp_pixels(self, a, which):
        o, r32 = self.o, self.o.r32
        c = self.cls(a)
        if which >= 3 and c != PANE:
            return None
        if which <= 5:
            if which == 1 and c == PANE:
                return None
            p = r32(a + (0x4ac, 0x4b0, 0x4b4, 0x4f0, 0x4f4, 0x4f8)[which])
            w = r32(p + 0xc) if p else 0
            if not w or not r32(w):
                return None
            return o.read(r32(w), max(s32(r32(p + 4)), 0) * max(s32(r32(p + 8)), 0))
        if which == 6:
            bar, pixels = r32(a + 0x4f8), r32(a + 0x4ec)
            if not bar or not pixels:
                return None
            return o.read(pixels, s32(r32(bar + 4)) * s32(r32(bar + 8)))
        pixels = r32(a + 0x4c8)
        return o.read(pixels, r32(a + 0x4cc)) if pixels else None

    def compare(self, what, heaps=False, pixels=True):
        super().compare(what, heaps=heaps, pixels=pixels)
        if self.lheap is None:
            return
        if pixels:
            for i, a in enumerate(self.objs):
                if self.cls(a) not in (LOBJECT, PANE):
                    continue
                for which in range(8):
                    want = self.orig_lp_pixels(a, which)
                    out = ctypes.create_string_buffer(len(want or b'') + 16)
                    n = self.probe.probe_lp_pixels(i, which, out)
                    got = None if n < 0 else out.raw[:n]
                    if got != want:
                        k = next((j for j in range(min(len(got or b''), len(want or b'')))
                                  if got[j] != want[j]), None)
                        self.fail(f'{what}: object {i}\'s logistics pixels {which} differ at {k}: port '
                                  f'{None if got is None else len(got)} bytes, original '
                                  f'{None if want is None else len(want)}')
                    self.seen['lpixels'] += 1
        if heaps:
            self.compare_heap(self.lheap, 'logisticsHeap', what)

    # --- calls on both sides ---
    def new_lport(self):
        """The original's `new lPort` (inline: aPort's constructor, no window, pane or size, lPort's vtable)."""
        o = self.o
        p = o.call(LPORT_NEW, stack_args=(0x14,))
        o.call(tw.PORT_CTOR, ecx=p)
        o.write(p + 4, bytes(16))
        o.u32(p, LPORT_VTABLE)
        return p

    def make_l(self, kind, x, y, w, h, name=None, given=0, gw=0, gh=0, loose=0, logged=0):
        o = self.o
        if kind == LOBJECT:
            a = o.call(LOBJ_NEW, stack_args=(0x4bc,))
            o.call(tw.OBJ_CTOR, ecx=a)
            o.u32(a, LOBJ_VTABLE)
            port = 0
            if given:
                port = self.new_lport()
                o.call(LPORT_INIT, ecx=port, stack_args=(gw, gh, u(-1)))
            want = s32(o.call(LOBJ_INIT, ecx=a, stack_args=(u(x), u(y), u(w), u(h), 0, port)))
        else:
            a = o.call(PANE_NEW, stack_args=(0x508,))
            o.call(tw.OBJ_CTOR, ecx=a)
            o.u32(a, PANE_VTABLE)
            o.call(PANE_INIT0, ecx=a)
            if name is not None:
                want = s32(self.vcall(a, 'init', w, h, x, y, self.cstr(name)))
            else:
                o.call(PANE_INIT5, ecx=a, stack_args=(u(w), u(h), u(x), u(y), 0))
                want = 0
        if not loose:
            self.vcall(self.objs[0], 'addChild', a)
        if logged:
            o.u32(a + 0x4a0, self.log_event)
        self.made.append(a)
        got = self.probe.probe_lp_make(kind, x, y, w, h, name.encode() if name is not None else None, given, gw, gh,
                                       loose, logged)
        if got != want:
            self.fail(f'make {CLASSES[kind][0]}: init gave {got}, the original {want}')
        self.walk()
        self.compare(f'make {CLASSES[kind][0]}({x}, {y}, {w}, {h}, {name!r}, given {given} {gw}x{gh})', heaps=True)
        return len(self.made) - 1

    def op(self, op, i, a=0, b=0, c=0, d=0, e=0, text=None, what=''):
        if op < 111:
            return super().op(op, i, a, b, c, d, e, text=text, what=what)
        o = self.o
        obj = self.objs[i]
        tbuf = ctypes.create_string_buffer((text or b'') + b'\0', len(text or b'') + 1)
        want = 0
        if op == 111:
            self.vcall(obj, 'addChild', self.objs[a])
        elif op == 112:
            o.call(FILL_BOX, ecx=obj, stack_args=(u(a), u(b), u(c), u(d), e & 0xff))
        elif op == 113:
            want = s32(self.vcall(obj, 'setBackground', self.cstr(text.decode())))
        elif op == 114:
            o.call(SET_SCROLL_POS, ecx=obj, stack_args=(u(a),))
        elif op == 115:
            o.call(SET_SLIDER_POS, ecx=obj, stack_args=(u(a),))
        elif op == 116:
            port = 0
            if a:
                port = self.new_lport()
                if a == 1:
                    o.call(LPORT_INIT_NAME, ecx=port, stack_args=(self.cstr(text.decode()),))
                else:
                    o.call(LPORT_INIT, ecx=port, stack_args=(u(d), u(e), u(-1)))
            o.call(SET_DISPLAY_PORT, ecx=obj, stack_args=(port, u(b), u(c)))
        elif op in (117, 118):
            want = s32(o.call(SCROLL_OFFSET if op == 117 else SCROLL_BOTTOM, ecx=obj))
        elif op == 119:
            o.call(SET_CHILDREN, ecx=obj)
        elif op == 120:
            o.call(ERASE_SLIDER, ecx=obj)
        elif op == 121:
            self.vcall(obj, 'setUpSlider')
        elif op == 122:
            pane = self.cls(obj) == PANE
            got = o.call(PANE_LPORT if pane else LOBJ_LPORT, ecx=obj)
            want = 0 if got == 0 else 1 if got == o.r32(obj + 0x4ac) else 2
        got = self.probe.probe_wg_op(op, i, a, b, c, d, e, tbuf)
        if got != want:
            self.fail(f'{what}: op {op} on {i}: {got}, the original {want}')
        return want


class Round:
    def __init__(self, t, n):
        self.t, self.n = t, n

    def alive(self):
        return [k for k, a in enumerate(self.t.made) if a]

    def call(self, op, i, *args, text=None, what=''):
        t = self.t
        want = t.op(op, i, *args, text=text, what=what)
        # What the call deleted (an object's destroy deletes its children): its block no longer in use (walked: a
        # freed block merged into the one below keeps its old header).
        used = t.blocks_in_use()
        for k in self.alive():
            if t.made[k] not in used:
                t.made[k] = 0
                t.probe.probe_wg_forget(k)
                t.seen['deleted'] += 1
        t.walk()
        t.compare(what or f'op {op}', heaps=self.n % 8 == 0)
        self.n += 1
        return want


def info(t, a):
    """A made object's class, place and size, and (a pane) its bar's height and whether it has content."""
    o = t.o
    c = t.cls(a)
    gx, gy = s32(t.vcall(a, 'globalX')), s32(t.vcall(a, 'globalY'))
    w, h = s32(o.r32(a + 0xc)), s32(o.r32(a + 0x10))
    bar = o.r32(a + 0x4f8) if c == PANE else 0
    return c, gx, gy, w, h, (s32(o.r32(bar + 8)) if bar else 0), (o.r32(a + 0x4f4) if c == PANE else 0)


def run_round(t, r, rnd, calls):
    o = t.o
    rd = Round(t, calls)
    t.tick = r.randrange(1 << 31)
    t.probe.probe_wg_tick(t.tick)
    panes, lobjs, plain = [], [], []
    for _ in range(r.randrange(1, 4)):
        w, h = r.randrange(30, 200), r.randrange(40, 190)
        name = r.choice(t.names) if r.random() < 0.5 else None
        k = t.make_l(PANE, r.randrange(-10, W - 30), r.randrange(-10, H - 30), w, h, name,
                     logged=int(r.random() < 0.3))
        panes.append(k)
        if r.random() < 0.7:
            rd.call(4, t.index(t.made[k]), 1, what=f'round {rnd}: show pane')
    for _ in range(r.randrange(0, 3)):
        given = int(r.random() < 0.3)
        k = t.make_l(LOBJECT, r.randrange(-10, W - 30), r.randrange(-10, H - 30), r.randrange(4, 150),
                     r.randrange(4, 150), None, given, r.randrange(1, 90), r.randrange(1, 90), loose=given,
                     logged=int(r.random() < 0.5))
        lobjs.append((k, given))
    # Children: plain objects (and now and then an lObject) in the panes and lObjects with their own port.
    holders = panes + [k for k, g in lobjs if not g]
    for _ in range(r.randrange(0, 7)):
        if not holders:
            break
        if r.random() < 0.2:
            k = t.make_l(LOBJECT, r.randrange(0, 60), r.randrange(0, 200), r.randrange(4, 80), r.randrange(4, 40),
                         loose=1, logged=int(r.random() < 0.5))
            lobjs.append((k, 0))
        else:
            k = t.make(0, r.randrange(-5, 80), r.randrange(-5, 300), r.randrange(4, 100), r.choice(
                [9, 10, 12, 16, 25, r.randrange(1, 40)]), None, 1, int(r.random() < 0.7))
            plain.append(k)
        h = r.choice(holders)
        rd.call(111, t.index(t.made[h]), t.index(t.made[k]), what=f'round {rnd}: add child')
    given_ports = {k for k, g in lobjs if g}
    n = tries = 0
    while n < 120 and tries < 3000:
        tries += 1
        alive = rd.alive()
        if not alive:
            break
        k = r.choice(alive)
        a = t.made[k]
        i = t.index(a)
        if i < 0:
            continue
        c, gx, gy, w, h, barh, content = info(t, a)
        parent = o.r32(a + 0x474)
        what = f'round {rnd} call {n}'
        x = r.random()
        if c == PANE:
            if x < 0.3 and parent and content:
                # A gesture on the bar: down on an arrow, the thumb or the bar between, moves, up on or off it.
                top, thumb = s32(o.r32(a + 0x4c0)), s32(o.r32(a + 0x4bc))
                py = r.choice([gy + r.randrange(0, 16), gy + h - r.randrange(1, 16), gy + top + thumb // 2,
                               gy + r.randrange(16, max(h - 16, 17)), gy + top + r.choice([0, thumb])])
                px = gx + w - r.randrange(1, 14)
                rd.call(0, i, 1, px, py, what=f'{what}: bar down')
                for _ in range(r.randrange(0, 5)):
                    py += r.randrange(-40, 41)
                    if r.random() < 0.2:
                        px = gx + r.randrange(-10, w + 10)
                    rd.call(0, i, 7, px, py, what=f'{what}: move')
                    t.seen['drags'] += 1
                if r.random() < 0.3:
                    t.tick = (t.tick + r.choice([100, 250, 1000])) & 0xffffffff
                    t.probe.probe_wg_tick(t.tick)
                    rd.call(50, -1, what=f'{what}: timers')
                if r.random() < 0.8:
                    px = gx + w - r.randrange(1, 14) if r.random() < 0.7 else gx + r.randrange(-5, max(w - 14, 1))
                    rd.call(0, i, 4, px, py, what=f'{what}: up')
                t.seen['bar'] += 1
            elif x < 0.42 and parent and content:
                typ = r.choice([1, 4, 7, 7, 8, 9, 0x13, 0x13, 0x10, 0x65])
                rd.call(0, i, typ, gx + r.randrange(-5, w + 5), gy + r.randrange(-5, h + 5), r.randrange(0, 8),
                        r.randrange(-20, 300), what=f'{what}: event {typ:#x}')
            elif x < 0.5:
                pos = r.choice([0.0, 100.0, -5.0, r.uniform(0, 100), r.uniform(-50, 150), float(r.randrange(0, 101))])
                rd.call(114, i, fbits(pos), what=f'{what}: setScrollPos({pos})')
            elif x < 0.56:
                rd.call(115, i, r.randrange(-20, h + 20), what=f'{what}: setSliderPos')
            elif x < 0.63:
                mode = r.choice([1, 1, 2, 2, 0]) if r.random() < 0.95 else 0
                if mode == 0 and r.random() < 0.7:
                    mode = 1
                name = r.choice(t.names)
                rd.call(116, i, mode, r.choice([0, 1]), r.choice([0, 0, 1]), r.randrange(13, 220),
                        r.choice([r.randrange(10, 600), h, h + 1, h - 1]), text=name.encode(),
                        what=f'{what}: setDisplayPort({mode})')
                t.seen['contents'] += 1
            elif x < 0.67:
                rd.call(r.choice([117, 118, 122]), i, what=f'{what}: offset, bottom, lport')
            elif x < 0.71:
                rd.call(r.choice([119, 120] + ([121] if content else [])), i, what=f'{what}: children, slider')
            elif x < 0.77:
                rd.call(59, i, what=f'{what}: display')
            elif x < 0.8:
                rd.call(1, i, what=f'{what}: draw')
            elif x < 0.84:
                rd.call(4, i, r.choice([0, 1, 1]), what=f'{what}: ShowGUIWindow')
            elif x < 0.88:
                rd.call(2, i, r.randrange(-20, W), r.randrange(-20, H), r.choice([0, 0, 1]), what=f'{what}: moveTo')
            elif x < 0.9 and barh >= 40:
                rd.call(3, i, r.randrange(14, 220), r.randrange(40, barh + 1), what=f'{what}: resize')
            elif x < 0.93 and content:
                rd.call(112, i, r.randrange(-10, 150), r.randrange(-10, 300), r.randrange(-10, 200),
                        r.randrange(-10, 400), r.randrange(256), what=f'{what}: FillBox')
            elif x < 0.95:
                rd.call(113, i, text=r.choice(t.names).encode(), what=f'{what}: setBackground')
            elif x < 0.97 and plain:
                j = r.choice(plain)
                if t.made[j] and o.r32(t.made[j] + 0x474) == 0:
                    rd.call(111, i, t.index(t.made[j]), what=f'{what}: add child')
            elif x < 0.985:
                n_children = s32(o.r32(a + 0x470))
                rd.call(99, i, what=f'{what}: delete pane ({n_children} children)')
                t.seen['leaked'] += n_children >= 2
            else:
                continue
        elif c == LOBJECT:
            own = k not in given_ports
            if x < 0.25:
                typ = r.choice([1, 4, 7, 0x13, 8])
                rd.call(0, i, typ, gx + r.randrange(-5, w + 5), gy + r.randrange(-5, h + 5), 0, 0,
                        what=f'{what}: event {typ:#x}')
            elif x < 0.4 and own:
                rd.call(1, i, what=f'{what}: draw')
            elif x < 0.5 and own:
                rd.call(59, i, what=f'{what}: display')
            elif x < 0.6 and own:
                rd.call(112, i, r.randrange(-10, 100), r.randrange(-10, 100), r.randrange(-10, 160),
                        r.randrange(-10, 160), r.randrange(256), what=f'{what}: FillBox')
            elif x < 0.7:
                rd.call(113, i, text=r.choice(t.names).encode(), what=f'{what}: setBackground')
            elif x < 0.75:
                rd.call(122, i, what=f'{what}: lport')
            elif x < 0.82:
                rd.call(2, i, r.randrange(-20, W), r.randrange(-20, H), r.choice([0, 0, 1]), what=f'{what}: moveTo')
            elif x < 0.88:
                rd.call(3, i, r.randrange(-2, 150), r.randrange(-2, 150), what=f'{what}: resize')
            elif x < 0.92 and own:
                rd.call(4, i, r.choice([0, 1]), what=f'{what}: ShowGUIWindow')
            elif x < 0.97:
                n_children = s32(o.r32(a + 0x470))
                rd.call(99, i, what=f'{what}: delete lObject ({n_children} children)')
                if n_children >= 2:
                    t.seen['leaked'] += 1
            else:
                continue
        else:
            if x < 0.3:
                rd.call(1, i, what=f'{what}: draw')
            elif x < 0.4:
                rd.call(2, i, r.randrange(-20, 100), r.randrange(-20, 300), 0, what=f'{what}: moveTo')
            else:
                continue
        n += 1
    # Everything deleted, the panes and lObjects first (their children with them), then the heaps.
    while rd.alive():
        alive = rd.alive()
        holders = [k for k in alive if t.cls(t.made[k]) in (LOBJECT, PANE)]
        k = holders[0] if holders else alive[0]
        rd.call(99, t.index(t.made[k]), what=f'round {rnd}: delete made {k}')
    t.compare(f'round {rnd}: the end', heaps=True)
    return rd.n


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 74)
    t = Panes()
    calls = 0
    try:
        for rnd in range(rounds):
            calls = run_round(t, r, rnd, calls)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the logistics panes, {calls} calls in {rounds} rounds ({s["bar"]} gestures on the bar, '
                 f'{s["drags"]} moves held, {s["contents"]} contents set, {s["deleted"]} objects deleted by a call, '
                 f'{s["leaked"]} first children left by lObject\'s destroy, {s["lpixels"]} logistics pixel compares, '
                 f'{s["heaps"]} heap compares), against the original')


if __name__ == '__main__':
    main()
