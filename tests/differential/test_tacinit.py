"""TacticalMap::init (MC1-207, docs/tacmap.md) against the original x86: the real 0x7406c0 on both sides, on
test_widget_boxes.py's heaps, fonts, application and screen.

    .venv/bin/python tests/differential/test_tacinit.py [seed]

Each case sets the world the init reads (the terrain's block sizes and name, the meters per vertex, the home team's
alignment, what each side sees, the network game, only45Pixel), makes the map (the constructor, then init(0, 0)) and
puts it on the screen window as Terrain::init does, from generated TGAs (tacmapart.py: the map's picture the
terrain's size, the buttons', tabs' and windows' random sizes and bytes) and the exe's strings. Then, on both sides:
the map's fields, ports (sizes and pixels), children (every picture's pixels, callbacks and routines), the strings it
keeps, the globals, the application's log (draw, stood in for as MC1-210's, logged; SetDisplayType runs for real),
the screen's pixels and both heaps.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
from heaps import s32  # noqa: E402
from original import exe_path, finish  # noqa: E402
from tacmapart import NAMES, tga  # noqa: E402
from fastfiles import scratch  # noqa: E402
from test_cloadstring import LOADSTRINGA, table as string_table  # noqa: E402
from test_widget_boxes import Boxes  # noqa: E402
from test_widgets import CLASSES, Fail, u  # noqa: E402

I32, P, S = ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p

# The original's: the map's vtable, size, constructor and init; what the init stands in for.
TAC_VTABLE, TAC_SIZE, TAC_CTOR, TAC_INIT = 0x00784280, 0x918, 0x007404d0, 0x007406c0
TAC_DRAW = 0x007438d0
ARTILLERY, TOOLPAL, VIDEO, TACMAP = 33, 34, 35, 36
# Globals.
G = dict(side=0x00809f0c, blocks=0x00809f10, meters=0x00809f2c, name=0x00809f54, seen=0x00809ef8, clan=0x00809f00,
         map=0x00809ef4, home=0x007e4944, only45=0x007d870c, mplayer=0x007a9e2c, terrain_path=0x007aa8d0,
         art_path=0x007ab080, instance=0x007aaedc, center=0x0080a3e0, type_strings=0x0080a3c8,
         status_strings=0x0080a3b8)
# The routines the map sets (probe.cpp's wgTacRoutine order), ids 100 on.
TAC_ROUTINES = [0x0073edf0, 0x0073eed0, 0x0073efb0, 0x0073f090, 0x0073f170, 0x0073f340, 0x0073ec90, 0x0073eda0,
                0x0073f520, 0x0073f530, 0x0073f540, 0x0073fe60, 0x0073ff50, 0x007400a0, 0x007400f0]
SIGNATURES = {
    'probe_ti_world': ([S, S, S, I32, I32, I32, I32, I32, I32, ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_ti_make': ([I32, I32], I32), 'probe_ag_strings': ([S], I32),
}


class Init(Boxes):
    deep = False

    def __init__(self):
        tw.BUTTONS.update({ARTILLERY, TOOLPAL})
        tw.TOOL_BUTTONS.update({ARTILLERY, TOOLPAL})
        super().__init__()
        for k in range(len(CLASSES), 33):  # (the classes between aMainWindow's id and ours: not made here)
            CLASSES.append((f'unused{k}', 0xdead0000 + k, 0x4ac, None))
        CLASSES.extend([('ArtilleryButton', 0x00784770, 0x508, None), ('ToolPalButton', 0x00784628, 0x510, None),
                        ('VideoWindow', 0x007844f4, 0x4c8, None), ('TacticalMap', TAC_VTABLE, TAC_SIZE, TAC_CTOR)])
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.vtables = {c[1]: k for k, c in enumerate(CLASSES)}
        strings = string_table(scratch('test_tacinit_strings'))
        self.art = scratch('test_tacinit')

        def load_string(o_):
            sid, buf, size = o_.arg(1), o_.arg(2), o_.arg(3)
            text = strings.get(sid & 0xffff, b'') if sid < 0x10000 else b''
            n = min(len(text), max(size - 1, 0))
            if size:
                o_.write(buf, text[:n] + b'\0')
            return n
        o.stub_import(LOADSTRINGA, load_string, 16)
        if not p.probe_ag_strings(str(exe_path()).encode()):
            raise Fail('the port could not read the exe\'s strings')
        for name in NAMES:
            (self.art / name).write_bytes(tga(name))
        o.stub_function(TAC_DRAW, lambda o_: self.log.append(TAC_DRAW) or 0, 0)
        self.cases = 0

    # --- the original's routines' ids ---
    def routine_id(self, f):
        return 100 + TAC_ROUTINES.index(f) if f in TAC_ROUTINES else super().routine_id(f)

    def exec_id(self, f):
        return 100 + TAC_ROUTINES.index(f) if f in TAC_ROUTINES else super().exec_id(f)

    # --- the state, in probe_wg_state's order ---
    def hash_of(self, port):
        o = self.o
        if port == 0:
            return -9
        bitmap = o.r32(port + 0xc)
        buffer = o.r32(bitmap) if bitmap else 0
        if not buffer:
            return -8
        n = max(s32(o.r32(port + 4)), 0) * max(s32(o.r32(port + 8)), 0)
        h = 7
        for b in o.read(buffer, n):
            h = (h * 31 + b) & 0x7fffffff
        return h

    def orig_state(self, a):
        v = super().orig_state(a)
        o, c = self.o, self.cls(a)
        r32 = lambda off: s32(o.r32(a + off))  # noqa: E731
        idx = lambda off: self.index(o.r32(a + off))  # noqa: E731
        if c == ARTILLERY:
            v += list(o.read(a + 0x4cc, 0x34)) + [r32(0x500), r32(0x504)]
        if c == TOOLPAL:
            v += [r32(0x4d8)] + list(o.read(a + 0x4dc, 0x34))
        if c == VIDEO:
            v += [int(o.r32(a + 0x4ac) != 0)] + [r32(off) for off in (0x4b0, 0x4b4, 0x4b8, 0x4bc, 0x4c0, 0x4c4)]
        if self.deep:  # (probe_ti_world's wgDeep)
            v += [self.hash_of(o.r32(a + 0x498)), self.hash_of(o.r32(a + 0x478))]
            if c in tw.BUTTONS:
                v += [self.hash_of(o.r32(a + off)) for off in (0x4ac, 0x4b0, 0x4b4)]
        if c == TACMAP:
            v += [r32(0x4ac + 4 * k) for k in range(8)] + [r32(0x4cc + 4 * k) for k in range(4)]
            v += [r32(off) for off in (0x50c, 0x510, 0x514, 0x518, 0x51c, 0x520, 0x524, 0x528, 0x52c, 0x530, 0x534,
                                       0x538, 0x53c, 0x540, 0x544, 0x548, 0x54c, 0x550, 0x554, 0x558)]
            for off in (0x55c, 0x560, 0x564, 0x568, 0x56c, 0x570):
                port = o.r32(a + off)
                v += self.port_of(port) + [self.hash_of(port)]
            for k in range(4):
                v += self.port_of(o.r32(a + 0x574 + 4 * k))
            v += [idx(off) for off in (0x584, 0x588, 0x58c, 0x73c, 0x740, 0x744, 0x75c, 0x798, 0x79c, 0x7ac, 0x7b0,
                                       0x7b4, 0x7b8, 0x7bc, 0x790, 0x794)]
            v += [idx(0x74c + 4 * k) for k in range(4)] + [idx(0x760 + 4 * k) for k in range(8)]
            v += [idx(0x780 + 4 * k) for k in range(4)] + [idx(0x7a0 + 4 * k) for k in range(3)]
            window = o.r32(a + 0x594)
            v += [int(o.r32(a + 0x748) != 0), s32(o.r32(window + 4)) if window else -9,
                  s32(o.r32(window + 8)) if window else -9]
            v += [r32(off) for off in (0x590, 0x598, 0x59c, 0x5a0, 0x5a4, 0x5a8)]
            v += [int(o.r32(a + 0x5ac + 4 * k) != 0) for k in range(100)]
            v += [r32(off) for off in (0x7c0, 0x7c4, 0x7c8)] + [int(o.r32(a + 0x7cc) != 0)]
            v += [r32(0x7ec), r32(0x7f0), int(o.r32(a + 0x7f4) != 0), r32(0x7f8), r32(0x7fc)]
            v += [struct.unpack('<b', o.read(a + 0x800, 1))[0], r32(0x804), r32(0x808), r32(0x80c), r32(0x810)]
            v += [r32(0x814 + 4 * k) for k in range(64)]
            for base, count in ((G['type_strings'], 5), (G['status_strings'], 4)):
                for k in range(count):
                    text = o.r32(base + 4 * k)
                    if not text:
                        v.append(-1)
                        continue
                    n = 0
                    while o.read(text + n, 1) != b'\0':
                        n += 1
                    v += [n] + list(o.read(text, n + 1))
            v += [s32(o.r32(G['center'] + 4 * k)) for k in range(3)]
        return v

    # --- a case ---
    def case(self, r, side, blocks, meters, alignment, network, only45):
        o, p = self.o, self.probe
        n = side * blocks
        name = f'tmap{self.cases}'
        (self.art / f'{name}.tga').write_bytes(tga(name, n, n))
        seen = [bytes(r.randrange(256) for _ in range(n * n)) for _ in range(2)]
        meters_bits = struct.unpack('<i', struct.pack('<f', meters))[0]
        for key in ('terrain_path', 'art_path'):
            o.write(G[key], b'\0')
        o.u32(G['side'], side)
        o.u32(G['blocks'], blocks)
        o.u32(G['meters'], u(meters_bits))
        text = o.alloc(len(name) + 1)
        o.write(text, name.encode() + b'\0')
        o.u32(G['name'], text)
        for key, data in zip(('seen', 'clan'), seen):
            heap, flag, buf = o.alloc(0x20), o.alloc(0x20), o.alloc(len(data))
            o.write(buf, data)
            o.u32(heap + 4, buf)
            o.write(heap + 8, struct.pack('<III', 1, len(data), len(data)))
            o.u32(flag, heap)
            o.u32(G[key], flag)
        team = o.alloc(0x40)
        o.u32(team + 8, u(alignment))
        o.u32(G['home'], team)
        o.u32(G['mplayer'], o.alloc(0x40) if network else 0)
        o.u32(G['only45'], only45)
        o.write(G['center'], bytes(12))
        o.write(G['type_strings'], bytes(20))
        o.write(G['status_strings'], bytes(16))
        self.deep = True
        p.probe_ti_world(b'', b'', name.encode(), side, blocks, meters_bits, alignment, network, only45, seen[0],
                         seen[1])
        a = o.call(tw.OBJ_NEW, stack_args=(TAC_SIZE,))
        o.call(TAC_CTOR, ecx=a)
        o.u32(G['map'], a)
        want = s32(o.call(TAC_INIT, ecx=a, stack_args=(0, 0)))
        self.vcall(self.objs[0], 'addChild', a)
        self.made.append(a)
        got = p.probe_ti_make(0, 0)
        if got != want:
            self.fail(f'init({name}): port {got}, original {want}')
        video = o.r32(a + 0x744)
        if video:  # +0x4b0..+0x4bc: the block's words (0x740140 never writes them); the port's block holds the fill
            o.write(video + 0x4b0, b'\xff' * 16)
        self.walk()
        what = f'case {self.cases} (side {side}, blocks {blocks}, meters {meters}, alignment {alignment}, ' \
               f'network {network}, only45 {only45})'
        self.compare(what, heaps=True)
        self.cases += 1


def main():
    r = random.Random(int(sys.argv[1]) if len(sys.argv) > 1 else 207)
    t = Init()
    try:
        for side, blocks, meters, alignment, network, only45 in [
                (6, 5, 11.0, 1, 0, 0), (7, 4, 7.5, -1, 0, 1), (5, 6, 3.25, 1, 1, 0), (6, 4, 21.5, -1, 1, 1),
                (20, 8, 11.0, 1, 0, 0), (4, 3, 0.5, -1, 1, 0)]:
            t.case(r, side, blocks, meters, alignment, network, only45)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'OK: TacticalMap::init, {t.cases} cases, against the original')


if __name__ == '__main__':
    main()
