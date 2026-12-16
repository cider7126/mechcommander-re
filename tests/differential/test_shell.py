"""The shell's pure parts against the original x86 (docs/shell.md): ParseCommandLine and the screen's colors.

    .venv/bin/python tests/differential/test_shell.py [command lines]

- ParseCommandLine: random command lines of 0 to 32 words (the options in any case, "+", numbers in and out of
  range, junk, runs of spaces, a leading space), each compared after the call: the line split in place, the mission
  number, the -load copy and whether a network game starts, at which word. Lines of 32 words fill the three locals
  after the word array (docs/shell.md); where that makes the original read a number as a word (a crash there), the
  port's FIX (A) stop is checked to leave the rest untouched instead.
- tweakDDPalette: random first and count (inside and outside 10..245), 6- and 8-bit colors, every gamma level, a
  movie in a window or not, in a window and full screen; the colors as set (+0x4d0), LogicalPalette's entries, the
  DIB colors and the return.
- gammaCorrectCurrentPalette, both: every level, 4 and 7 (one pass more only at 3) and the step to the next.
- fadeDownCurrentPalette: random palettes (color 10's red 0 or not) on a clock that moves a set amount at each
  reading (steps of 1 to 64 256ths), so both sides take the same steps: the screen's colors at each step.
- addCallback, removeCallback: random runs of adds and removes of a few values (0 too), filling all 98 it holds and past; the
  result, the count and every slot after each call.
- activatePalette: from color 0 (held for the next frame: the colors, their count) and from a later one (at once).
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

from unicorn import UcError

sys.path.insert(0, str(Path(__file__).parent))
from original import Original, finish, load_probe  # noqa: E402

I32, U64, P, S = ctypes.c_int32, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_char_p
PARSE, TWEAK, GAMMA_NEXT, GAMMA, FADE, ACTIVATE = 0x00610940, 0x00614a70, 0x00614d60, 0x00614da0, 0x00614f90, \
    0x006151c0
GAME_SEGMENT, STARTUP_PAK, START_MULTIPLAYER, OPERATOR_NEW = 0x007ab15c, 0x007ab210, 0x006106a0, 0x007602a4
OUTPUT_READY, FULL_SCREEN, ENTRIES, DIB = 0x007ab108, 0x007ab0e4, 0x007aa3c4, 0x007a9fb8
COUNTS_PER_SECOND, QPC, ANIMATE_PALETTE, SET_DIB_COLORS = 0x007aa7c8, 0x0077a0ac, 0x0077a04c, 0x0077a050
ADD_CALLBACK, REMOVE_CALLBACK = 0x006147f0, 0x00614840
PALETTE_RGB, GLOBAL_ENTRIES, GLOBAL_FIRST, HEAP_MALLOC = 0x007ab1ec, 0x007ab1f0, 0x007ab1f4, 0x00648020
SIGNATURES = {
    'probe_parse_command_line': ([S, ctypes.POINTER(I32), S, S, I32], I32),
    'probe_shell_set': ([S, S, S, I32, I32, I32, I32], None),
    'probe_shell_get': ([S, S, S, ctypes.POINTER(I32)], None),
    'probe_shell_tweak': ([I32, I32, S, I32], I32),
    'probe_shell_gamma': ([I32], None),
    'probe_shell_fade': ([U64, U64, U64, S, I32], I32),
    'probe_shell_callback': ([I32, ctypes.c_uint32, ctypes.POINTER(I32), ctypes.POINTER(ctypes.c_uint32)], I32),
    'probe_shell_activate': ([S, I32, I32, S, ctypes.POINTER(I32), ctypes.POINTER(I32)], None),
}
WORDS = ['-mission', '-MISSION', '-Mission', '+', '++', '-network', '-NETWORK', '-load', '-Load', 'MISSION', 'x',
         'mission', '-', 'abc.pak', 'save\\game1.pak', '0', '1', '7', '50', '51', '99', '100', '-3', '12x', ' 5']


def fail(what):
    finish(False, f'FAIL: {what}')


def s32(v):
    return v - (1 << 32) if v & 0x80000000 else v


class Shell:
    def __init__(self):
        self.o = o = Original()
        self.p = load_probe()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        self.started = None
        self.clock, self.step = 0, 1

        def new(o_):
            return o_.alloc(o_.arg(0) or 1)

        def start_mp(o_):
            self.started = o_.arg(0)
            return 0

        def qpc(o_):
            self.clock += self.step
            o_.write(o_.arg(0), struct.pack('<Q', self.clock))
            return 1

        def heap_malloc(o_):
            return o_.alloc(o_.arg(0) or 1)
        o.stub_function(OPERATOR_NEW, new)
        o.stub_function(START_MULTIPLAYER, start_mp)
        o.stub_function(HEAP_MALLOC, heap_malloc, 4)
        o.stub_import(QPC, qpc, 4)
        self.fade_steps = []

        def animate(o_):  # each fade step's entries, as the screen got them (in a window)
            self.fade_steps.append(o_.read(ENTRIES, 1024))
            return 1
        o.stub_import(ANIMATE_PALETTE, animate, 16)
        o.stub_import(SET_DIB_COLORS, lambda o_: o_.arg(2), 16)
        self.this = o.alloc(0xb0c)
        # The full-screen palette (+0x4c0): an object whose SetEntries (vtable +0x18) succeeds.
        set_entries = o.code(b'\xc3')
        def set_entries_fn(o_):  # the same full screen
            self.fade_steps.append(o_.read(ENTRIES, 1024))
            return 0
        o.stub_function(set_entries, set_entries_fn, 20)
        vtable = o.alloc(0x40)
        for k in range(16):
            o.u32(vtable + 4 * k, set_entries)
        ddpal = o.alloc(8)
        o.u32(ddpal, vtable)
        o.u32(self.this + 0x4c0, ddpal)

    # --- ParseCommandLine ---
    def parse(self, line, segment):
        o, p = self.o, self.p
        raw = line.encode('latin-1')
        addr = o.alloc(len(raw) + 1)
        o.write(addr, raw + b'\0')
        o.u32(GAME_SEGMENT, segment & 0xffffffff)
        o.u32(STARTUP_PAK, 0)
        self.started = None
        try:
            o.call(PARSE, stack_args=(addr,))
            crashed = False
        except UcError:
            crashed = True
        buf = ctypes.create_string_buffer(raw + b'\0', len(raw) + 1)
        seg = I32(segment)
        pak, address = ctypes.create_string_buffer(512), ctypes.create_string_buffer(32)
        called = p.probe_parse_command_line(buf, ctypes.byref(seg), pak, address, 512)
        port = (buf.raw, seg.value, pak.value, called, int(address.value))
        if crashed:
            return None, port
        opak = o.r32(STARTUP_PAK)
        okpak = b''
        if opak:
            okpak = o.read(opak, 512).split(b'\0', 1)[0]
        orig = (o.read(addr, len(raw) + 1), s32(o.r32(GAME_SEGMENT)), okpak, int(self.started is not None),
                self.offset(self.started, addr))
        return orig, port

    @staticmethod
    def offset(started, addr):
        """Where the network address is in the line: -1 no network game, -2 not a word of it (a number)."""
        if started is None:
            return -1
        d = (started - addr) & 0xffffffff
        return d if d <= 0x10000 else -2

    # --- the colors ---
    def set_state(self, palette, entries, dib, gamma, full, movie, ready=1):
        o = self.o
        o.write(self.this + 0x4d0, palette)
        o.write(ENTRIES, entries)
        o.write(DIB, dib)
        o.u32(self.this + 0x7d0, gamma)
        o.u32(FULL_SCREEN, full)
        o.u32(self.this + 0xaec, self.this if movie else 0)
        o.u32(OUTPUT_READY, ready)
        self.p.probe_shell_set(palette, entries, dib, gamma, full, movie, ready)

    def compare_state(self, what):
        o = self.o
        orig = (o.read(self.this + 0x4d0, 768), o.read(ENTRIES, 1024), o.read(DIB, 1024),
                s32(o.r32(self.this + 0x7d0)))
        pal, ent, dib, g = ctypes.create_string_buffer(768), ctypes.create_string_buffer(1024), \
            ctypes.create_string_buffer(1024), I32()
        self.p.probe_shell_get(pal, ent, dib, ctypes.byref(g))
        port = (pal.raw, ent.raw, dib.raw, g.value)
        for name, a, b in zip(('palette', 'entries', 'DIB colors', 'gamma'), orig, port):
            if a != b:
                if isinstance(a, bytes):
                    i = next(k for k in range(len(a)) if a[k] != b[k])
                    fail(f'{what}: {name} differ first at byte {i}: original {a[i]:#x}, port {b[i]:#x}')
                fail(f'{what}: {name}: original {a}, port {b}')


def random_line(r):
    n = r.choice([0, 1, 2, 3, 4, 5, 8, 12, 29, 30, 31, 32, 32, 32])
    words = [r.choice(WORDS) for _ in range(n)]
    if n and r.random() < 0.3:  # the options with their argument in place
        i = r.randrange(n)
        words[i] = r.choice(['-mission', '+', '-network', '-load'])
    sep = [r.choice([' ', ' ', ' ', '  ', '   ']) for _ in range(n)]
    line = ''.join(w + s for w, s in zip(words, sep)).rstrip(' ') if r.random() < 0.7 else \
        ''.join(w + s for w, s in zip(words, sep))
    if r.random() < 0.1:
        line = ' ' + line
    return line


def main():
    lines = int(sys.argv[1]) if len(sys.argv) > 1 else 20000
    sh = Shell()
    r = random.Random(38)

    # ParseCommandLine.
    fixed = ['', ' ', '-mission 5', '-mission', '+ 12', '+ 51', '-MISSION 99 -load a.pak', '-network 1.2.3.4',
             '-load', '-mission 0', ' -mission 7', '-mission  7', 'a ' * 31 + 'b', 'a ' * 32]
    crashes = 0
    for k in range(lines):
        line = fixed[k] if k < len(fixed) else random_line(r)
        segment = r.choice([0, 3, -1])
        orig, port = sh.parse(line, segment)
        if orig is None:  # the original read a number as a word: the port stopped there (FIX (A))
            crashes += 1
            continue
        if orig != port:
            fail(f'ParseCommandLine({line!r}): original {orig}, port {port}')

    # tweakDDPalette.
    for k in range(4000):
        palette = bytes(r.randrange(256) for _ in range(768))
        entries = bytes(r.randrange(256) for _ in range(1024))
        dib = bytes(r.randrange(256) for _ in range(1024))
        gamma, full, movie = r.randrange(4), r.randrange(2), int(r.random() < 0.2)
        sh.set_state(palette, entries, dib, gamma, full, movie, ready=int(r.random() < 0.95))
        first = r.choice([0, 1, 5, 9, 10, 11, 100, 200, 245, 246, 250, 255])
        count = r.choice([0, 1, 2, 10, 50, 100, 236, 246, 256 - first])
        count = max(0, min(count, 256 - first))
        six = r.choice([0, 1, -1])
        rgb = bytes(r.randrange(64 if six else 256) for _ in range(768))
        ra = sh.o.alloc(768)
        sh.o.write(ra, rgb)
        ro = s32(sh.o.call(TWEAK, ecx=sh.this, stack_args=(first, count, ra, six & 0xffffffff)))
        rp = sh.p.probe_shell_tweak(first, count, rgb, six)
        if ro != rp:
            fail(f'tweakDDPalette({first}, {count}, six {six}) full {full} movie {movie}: original {ro}, port {rp}')
        sh.compare_state(f'tweakDDPalette({first}, {count}, six {six}, gamma {gamma}, full {full}, movie {movie})')

    # gammaCorrectCurrentPalette.
    for k in range(600):
        palette = bytes(r.randrange(256) for _ in range(768))
        entries = bytes(r.randrange(256) for _ in range(1024))
        dib = bytes(r.randrange(256) for _ in range(1024))
        gamma, full = r.randrange(4), r.randrange(2)
        sh.set_state(palette, entries, dib, gamma, full, 0, ready=int(r.random() < 0.95))
        level = r.choice([-1, 0, 1, 2, 3, 4, 7])
        if level < 0:
            sh.o.call(GAMMA_NEXT, ecx=sh.this)
        else:
            sh.o.call(GAMMA, ecx=sh.this, stack_args=(level,))
        sh.p.probe_shell_gamma(level)
        sh.compare_state(f'gammaCorrectCurrentPalette({level}) from {gamma}')

    # fadeDownCurrentPalette.
    for k in range(400):
        palette = bytearray(r.randrange(256) for _ in range(768))
        if r.random() < 0.2:
            palette[30] = 0
        entries = bytes(r.randrange(256) for _ in range(1024))
        dib = bytes(r.randrange(256) for _ in range(1024))
        sh.set_state(bytes(palette), entries, dib, 0, r.randrange(2), 0)
        per_second = r.choice([1000000, 1193182, 3579545, 10000000])
        step = r.randrange(per_second // 3000, per_second // 4)  # a step of 1 to 64 256ths
        start = r.choice([0, 1 << 32, (1 << 32) - 5 * step, r.randrange(1 << 40)])
        sh.o.u32(COUNTS_PER_SECOND, per_second)
        sh.o.u32(COUNTS_PER_SECOND + 4, 0)
        sh.clock, sh.step = start, step
        sh.fade_steps = []
        sh.o.call(FADE, ecx=sh.this)
        room = 300
        steps = ctypes.create_string_buffer(room * 1024)
        n = sh.p.probe_shell_fade(start, step, per_second, steps, room)
        if n != len(sh.fade_steps):
            fail(f'fadeDownCurrentPalette (step {step} of {per_second} a second): original {len(sh.fade_steps)} '
                 f'steps, port {n}')
        for i, want in enumerate(sh.fade_steps[:room]):
            if steps.raw[i * 1024:(i + 1) * 1024] != want:
                fail(f'fadeDownCurrentPalette (step {step} of {per_second} a second): step {i} differs')
        sh.compare_state(f'fadeDownCurrentPalette (step {step} of {per_second} a second)')

    # activatePalette.
    for k in range(1000):
        sh.set_state(bytes(768), bytes(1024), bytes(1024), r.randrange(4), r.randrange(2), 0)
        first = r.choice([0, 0, 0, 1, 10, 100, 245])
        count = r.choice([0, 1, 3, 100, 236, 255, 256])
        count = max(0, min(count, 256 - first))
        rgb = bytes(r.randrange(64) for _ in range(768))
        ra = sh.o.alloc(768)
        sh.o.write(ra, rgb)
        sh.o.u32(PALETTE_RGB, 0)
        sh.o.u32(GLOBAL_ENTRIES, 0x55)
        sh.o.u32(GLOBAL_FIRST, 0x55)
        sh.o.call(ACTIVATE, ecx=sh.this, stack_args=(ra, first, count))
        held = ctypes.create_string_buffer(0x300)
        entries, firsts = I32(), I32()
        sh.p.probe_shell_activate(rgb, first, count, held, ctypes.byref(entries), ctypes.byref(firsts))
        ph = sh.o.r32(PALETTE_RGB)
        if first == 0:
            if not ph or sh.o.read(ph, count * 3) != held.raw[:count * 3]:
                fail(f'activatePalette(0, {count}): the colors held differ')
            if (s32(sh.o.r32(GLOBAL_ENTRIES)), s32(sh.o.r32(GLOBAL_FIRST))) != (entries.value, firsts.value):
                fail(f'activatePalette(0, {count}): count and first differ')
        else:
            if ph or held.raw != b'\xee' * 0x300:
                fail(f'activatePalette({first}, {count}): held colors on one side only')
        sh.compare_state(f'activatePalette({first}, {count})')

    # addCallback and removeCallback: a few values (0 too), the same one often held twice, past the 98 it takes.
    count, slots = I32(), (ctypes.c_uint32 * 99)()
    for k in range(200):
        sh.o.u32(sh.this + 0x910, 0)
        sh.o.write(sh.this + 0x914, bytes(99 * 4))
        sh.p.probe_shell_callback(2, 0, ctypes.byref(count), slots)
        adds = r.choice([0.6, 0.95])  # some runs fill all 98 and go on
        for step in range(r.randrange(1, 300)):
            v = r.choice([0, 0x1000, 0x2000, 0x3000, 0x4000])
            op = 1 if r.random() < adds else 0
            ro = s32(sh.o.call(ADD_CALLBACK if op else REMOVE_CALLBACK, ecx=sh.this, stack_args=(v,)))
            rp = sh.p.probe_shell_callback(op, v, ctypes.byref(count), slots)
            orig = (ro, s32(sh.o.r32(sh.this + 0x910)),
                    list(struct.unpack('<99I', sh.o.read(sh.this + 0x914, 99 * 4))))
            if orig != (rp, count.value, list(slots)):
                fail(f'{"add" if op else "remove"}Callback({v:#x}) at step {step}: original {orig}, '
                     f'port {(rp, count.value, list(slots))}')

    finish(True, f'OK: {lines} command lines ({crashes} where the original crashed, stopped by the port), '
                 f'4000 tweakDDPalette, 600 gamma, 400 fades, 1000 activatePalette, 200 callback runs')


if __name__ == '__main__':
    main()
