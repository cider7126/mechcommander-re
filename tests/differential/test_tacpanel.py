"""TacticalMap::draw (0x7438d0) with DrawBar, DrawParts, GetColors, drawPilot, CompareWeapons (through qsort) and
drawWeapons (MC1-210, docs/tacmap.md) against the original x86: the real functions on both sides, on the maps
test_tacinit.py makes, with test_tacdisplay.py's worlds (the scenario, the sides, the clocks) and a unit the map shows.

    .venv/bin/python tests/differential/test_tacpanel.py [seed]

Each case makes a map, then 40 worlds: the display type (the info view 1 mostly, the mission view 2, the others), the
data mode (0 the armor, 1 the structure, 2 the weapons), the redraw flag, and a shown unit of class 2 (a mech), 3 (a
vehicle with up to four seated pilots), 4 and 8 (elementals), another class or none: its body and armor at every
damage state (destroyed, empty, each color band), its inventory (the weapons with their ranges, damage, health,
shots, tech base and rank in the master list), its sensor, ECM and jammer slots and ammo, its tonnage and
effectiveness, its pilot (rank, four skills, wounds, whether this machine runs the unit). The mission view runs the
objectives with names, types, status and timers (the application's, as Scenario::checkObjectiveTimer reads them). Then
draw is called on both sides and compared as test_tacdisplay.py does: the map, its ports and children (the briefing
text's pixels), the application's log and the screen.

What stands in: the unit's virtuals (the original's by a vtable of code stubs reading the unit's words, the port's by
TpUnit in tests/probe.cpp); the shape table (a real one from the game's archives), the palette's fade tables
(random bytes), the master list (24 weapons), skills' limits. The shapes, ports, fonts, qsort, strings and the
briefing text are the real code on both sides.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from heaps import s32  # noqa: E402
from original import ROOT  # noqa: E402
from original import finish  # noqa: E402
from test_tachandle import ADD_TIMER, REMOVE_TIMERS  # noqa: E402
from test_tacdisplay import Display, G, floats, ints  # noqa: E402
from test_vfx_shapes import tables  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from tacmapart import tga  # noqa: E402

I32, F32, P = ctypes.c_int32, ctypes.c_float, ctypes.c_void_p
PI32 = ctypes.POINTER(I32)
GAME_PALETTE, MASTER_LIST, MIN_SKILL, MAX_SKILL, SCENARIO_TIME = 0x007f09a8, 0x007dd054, 0x00808750, 0x0080877c, 0x007f09c4
DRAW = 0x007438d0
TIMER_BASE = 0x49f1
WORDS = 248
WORLDS = 24  # (the original's plain heap has no free: its 16 MB and 128 MB more last this long)
HAZE = 4
NAMES = ['Atlas', 'Hawk', 'Cobra', 'Zeus', 'Mad Cat', 'Thor', 'Loki', 'Vulture Prime Heavy Assault']
CALLS = ['Ace', 'Bull', 'Shadow', 'Rook', 'Ghost', 'Viper', 'Pop', 'Longest Callsign Allowed']
ABBREVIATIONS = ['LRM20', 'ML', 'SL', 'PPC', 'AC/10', 'SRM6', 'GAUSS', 'FLAM', 'LRM5', 'MG', 'JAM', 'ECM',
                 'TAG', 'BAP', 'SSRM', 'CL ML', 'ERPPC', 'AMS', 'HG', 'HAG', 'MRM', 'LB-X', 'UAC5', 'NARC']
SIGNATURES = {
    'probe_tp_env': ([ctypes.c_char_p, I32, I32, ctypes.c_char_p, I32, F32, F32], None),
    'probe_tp_turn': ([I32], None),
    'probe_tp_strings': ([ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_tp_master': ([I32, ctypes.c_char_p, I32, I32, F32, F32], None), 'probe_tp_unit': ([PI32], None),
    'probe_tp_none': ([], None), 'probe_tp_commander': ([I32, I32, I32, I32], None), 'probe_tp_map': ([I32, I32, I32], None),
    'probe_tp_goal': ([I32, ctypes.c_char_p, I32, I32], None), 'probe_tp_timers': ([I32, I32, F32], None),
'probe_tp_draw': ([], None), 'probe_tp_part': ([I32], None), 'probe_tp_fill': ([ctypes.c_char_p, I32], None), 'probe_tp_free': ([], None), 'probe_tp_colors': ([ctypes.c_char_p], None), 'probe_tp_ports': ([I32, I32, ctypes.c_char_p], None),
}


NAN_RNG = random.Random(5)  # (its own, so the main sequence's draws stay as they were)

def f32bits(x):
    return struct.unpack('<i', struct.pack('<f', x))[0]


class Panel(Display):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        o.uc.mem_map(0x11000000, 0x8000000)  # more room for the plain allocations (nothing frees them here)
        rng = random.Random(210)
        for name in ('mfddwn01.tga', 'mfddwn02.tga', 'mfddwn03.tga'):
            (self.art / name).write_bytes(tga(name, 100, 60))
        # --- the shape table: a real one with shapes enough for the parts and the armor
        self.shape = None

        def fits(data):
            count = struct.unpack_from('<I', data, 4)[0]
            if count < 28 or len(data) > 0x80000:
                return False
            for n in range(28):
                at = struct.unpack_from('<I', data, 8 + 8 * n)[0]
                if at + 0x1a > len(data):
                    return False
                xmin, ymin, xmax, ymax = struct.unpack_from('<4i', data, at + 8)
                if xmin < -0x22 or ymin < -0x65 or xmax + 0x22 >= 140 or ymax + 0x65 >= 239:
                    return False
            return True
        cache = ROOT / 'build' / 'test-tmp' / 'tacpanel-shapes.bin'
        if cache.exists() and fits(cache.read_bytes()):
            self.shape = cache.read_bytes()
        for name, data in (tables(p, 0) if self.shape is None else ()):
            if fits(data):
                cache.parent.mkdir(parents=True, exist_ok=True)
                cache.write_bytes(data)
                self.shape = data
                break
        if self.shape is None:
            raise Fail('no shape table of 40 shapes in the archives')
        self.shape_at = o.alloc(len(self.shape))
        o.write(self.shape_at, self.shape)
        # --- the palette's fade tables, the skills' limits
        fades = bytes(rng.randrange(256) for _ in range(0x8000))
        palette, ftab = o.alloc(0x100), o.alloc(len(fades))
        o.write(ftab, fades)
        o.u32(palette + 0x7c, HAZE)
        o.u32(palette + 0x94, ftab)
        o.u32(GAME_PALETTE, palette)
        o.u32(MIN_SKILL, f32bits(1.0) & 0xffffffff)
        o.u32(MAX_SKILL, f32bits(100.0) & 0xffffffff)
        self.fades = fades
        p.probe_tp_env(fades, len(fades), HAZE, self.shape, len(self.shape), 1.0, 100.0)
        # --- the strings and the master list
        text = lambda items: b''.join(s.encode().ljust(24, b'\0')[:24] for s in items)  # noqa: E731
        p.probe_tp_strings(text(NAMES), text(CALLS))
        self.names = [o.alloc(24) for _ in NAMES]
        self.calls = [o.alloc(24) for _ in CALLS]
        for k, a in enumerate(self.names):
            o.write(a, NAMES[k].encode()[:23] + b'\0')
        for k, a in enumerate(self.calls):
            o.write(a, CALLS[k].encode()[:23] + b'\0')
        masters = o.alloc(24 * 0x84)
        o.u32(MASTER_LIST, masters)
        self.master = []
        for k in range(24):
            health = rng.choice([0, 1, 3, 5, 10])
            tech = rng.choice([1, 2, 3])
            damage = rng.choice([0.0, 2.0, 5.0, 10.0, 25.0, 40.0])
            reach = rng.choice([0.0, 40.0, 75.0, 76.0, 100.0, 150.0, 151.0, 200.0, 300.0])
            self.master.append((health, tech, damage, reach))
            m = masters + 0x84 * k
            o.write(m + 0x2a, ABBREVIATIONS[k].encode()[:14] + b'\0')
            o.write(m + 0x41, struct.pack('<b', health))
            o.write(m + 0x4c, bytes([tech]))
            o.u32(m + 0x58, f32bits(damage) & 0xffffffff)
            o.u32(m + 0x74, f32bits(reach) & 0xffffffff)
            p.probe_tp_master(k, ABBREVIATIONS[k].encode(), health, tech, damage, reach)
        # --- the unit: a vtable of code stubs reading its words
        def code(b):
            return o.code(bytes(b))
        vt = o.alloc(0x380)
        stubs = {0x68: code([0x8B, 0x81, 0x00, 0x02, 0x00, 0x00, 0xC3]),
                 0x110: code([0x8B, 0x81, 0x04, 0x02, 0x00, 0x00, 0xC3]),
                 0x14c: code([0xD9, 0x81, 0x08, 0x02, 0x00, 0x00, 0xC3]),
                 0x274: code([0xD9, 0x81, 0x0C, 0x02, 0x00, 0x00, 0xC3]),
                 0x368: code([0x8B, 0x81, 0x10, 0x02, 0x00, 0x00, 0xC3]),
                 0x2a4: code([0x8B, 0x54, 0x24, 0x04, 0x8B, 0x84, 0x91, 0x00, 0x03, 0x00, 0x00, 0xC2, 0x04, 0x00])}
        for off, addr in stubs.items():
            o.u32(vt + off, addr)
        self.unit_vt = vt
        self.unit = o.alloc(0x1000)
        self.other = o.alloc(0x1000)
        self.pilot_blocks = [o.alloc(0x80) for _ in range(5)]
        self.body = o.alloc(16 * 0x14)
        self.armor = o.alloc(16 * 8)
        self.inventory = o.alloc(20 * 0x1c)
        self.ammo = o.alloc(15 * 4)
        self.commander = o.alloc(0x200)
        self.tally = {}
        self.seen_kinds = {}

    def put_unit(self, w):
        o = self.o
        a = self.unit
        o.write(a, bytes(0x1000))
        o.u32(a, self.unit_vt)
        o.u32(a + 4, w[0])
        o.write(a + 0xfc, struct.pack('<b', w[1]))
        o.u32(a + 0xf8, self.body)
        o.u32(a + 0x10c, self.armor)
        o.write(a + 0x110, bytes([w[2]]))
        o.u32(a + 0x114, self.inventory)
        o.write(a + 0x118, bytes([w[3], w[4]]))
        o.u32(a + 0x11c, self.ammo)
        o.write(a + 0x120, struct.pack('<b', w[5]))
        o.write(a + 0x137, bytes([w[6], w[7], w[9], w[8]]))  # +0x137, +0x138, +0x139, +0x13a
        o.u32(a + 0x1d8, u(w[10]))
        o.u32(a + 0x200, self.teams_by_word[w[13]])
        o.u32(a + 0x204, self.pilot_blocks[0] if w[192] else 0)
        o.u32(a + 0x208, u(w[11]))
        o.u32(a + 0x20c, u(w[12]))
        o.u32(a + 0x210, self.names[w[191]])
        for i in range(20):
            o.u32(a + 0x300 + 4 * i, u(w[156 + i]))
        o.write(a + 0x924, bytes([w[14]]))
        for k in range(4):
            o.u32(a + 0x914 + 4 * k, self.pilot_blocks[1 + k] if w[238 + k] else 0)
        for i in range(16):
            o.u32(self.body + 0x14 * i + 0xc, u(w[16 + 3 * i]))
            o.write(self.body + 0x14 * i + 0x11, bytes([w[17 + 3 * i], w[18 + 3 * i]]))
            o.u32(self.armor + 8 * i, u(w[64 + 2 * i]))
            o.write(self.armor + 8 * i + 4, bytes([w[65 + 2 * i]]))
        for i in range(20):
            item = self.inventory + 0x1c * i
            o.write(item, bytes([w[96 + 3 * i], w[97 + 3 * i]]))
            o.u32(item + 4, u(w[98 + 3 * i]))
        for i in range(15):
            o.u32(self.ammo + 4 * i, u(w[176 + i]))
        # the other unit (a pilot's vehicle that is not the shown one)
        o.write(self.other, bytes(0x1000))
        o.u32(self.other + 0x1d8, u(w[243]))
        for p_ in range(5):
            b = self.pilot_blocks[p_]
            o.write(b, bytes(0x80))
            o.u32(b, self.names[w[199 + 9 * p_]])
            o.u32(b + 4, self.calls[w[200 + 9 * p_]])
            o.write(b + 0x20, struct.pack('<b', w[193 + 9 * p_]))
            o.write(b + 0x21, struct.pack('<4b', *w[194 + 9 * p_:198 + 9 * p_]))
            o.u32(b + 0x2c, u(w[198 + 9 * p_]))
            o.u32(b + 0x64, a if (p_ != 0 or w[242]) else self.other)
        o.u32(self.made[-1] + 0x748, a)
        self.probe.probe_tp_unit(ints(w))

    def words(self, r, kind):
        w = [0] * WORDS
        w[0] = kind
        num_body = r.choice([0, 1, 5, 8]) if kind == 2 else r.randrange(0, 6)
        num_armor = r.randrange(0, 17) if r.random() < 0.8 else 8
        w[1], w[2] = num_body, num_armor
        num_other = r.randrange(0, 6)
        num_weapons = r.randrange(0, 15)
        w[3], w[4] = num_other, num_weapons
        w[5] = r.randrange(0, 6)
        for k in range(6, 10):
            w[k] = r.choice([0xff, 0xff, r.randrange(0, num_other + num_weapons + 1)]) if num_other + num_weapons else 0xff
        w[10] = r.choice([-1, 0, 1, 7])
        w[11] = f32bits(r.choice([0.0, 20.0, 39.0, 40.0, 59.0, 60.0, 79.0, 80.0, 100.0, 5.5]))
        w[12] = f32bits(r.choice([0.0, 0.1, 0.19, 0.2, 0.21, 0.49, 0.5, 0.75, 1.0, 1.2, float('nan')]))
        w[13] = r.randrange(2)
        w[14] = r.randrange(0, 5)
        for i in range(16):
            most = r.randrange(1, 40)
            cur = r.choice([float(most), float(most), r.uniform(0, most), 0.0, most * 0.76, most * 0.51, most * 0.26, most * 0.25])
            w[16 + 3 * i], w[17 + 3 * i] = f32bits(cur), most
            w[18 + 3 * i] = r.choice([0, 0, 1, 2])
            most = r.randrange(1, 60)
            cur = r.choice([float(most), r.uniform(0, most), 0.0, most * 0.76, most * 0.5, most * 0.26, most * 0.25, most * 0.75])
            if NAN_RNG.random() < 0.05:  # a NaN armor value draws as gone (0x74650a)
                cur = float('nan')
            w[64 + 2 * i], w[65 + 2 * i] = f32bits(cur), most
        for i in range(20):
            w[96 + 3 * i] = r.randrange(24)
            w[97 + 3 * i] = r.choice([0, 1, 3, 5, 10, 20])
            w[98 + 3 * i] = r.choice([0, 0, 0, 1])
            w[156 + i] = r.choice([0, 0, 1, 5, 20])
        for k in range(5):
            w[176 + 3 * k] = r.randrange(24)
            most = r.randrange(1, 100)
            w[177 + 3 * k] = r.choice([0x270f, most, 0, most // 2, most // 2 - 1, r.randrange(0, most)])
            w[178 + 3 * k] = most
        w[191] = r.randrange(8)
        w[192] = 1 if w[10] >= 0 or r.random() < 0.7 else 0
        for p_ in range(5):
            base = 193 + 9 * p_
            w[base] = r.choice([0, 1, 2, 3])
            for s in range(4):
                w[base + 1 + s] = r.choice([0, 1, 20, 50, 99, 100, 120, -5])
            w[base + 5] = f32bits(r.choice([0.0, 0.5, 1.0, 2.5, 3.0, 6.0, 7.0]))
            if NAN_RNG.random() < 0.1:  # NaN wounds draw no marks (0x746b7e)
                w[base + 5] = f32bits(float('nan'))
            w[base + 6] = r.randrange(8)
            w[base + 7] = r.randrange(8)
        for k in range(4):
            w[238 + k] = int(r.random() < 0.7)
        w[242] = r.randrange(2)
        w[243] = r.choice([-1, 0, 3])
        return w

    def sync_map(self, a, showing=-1, hidden=0, slide=0):
        """The map's words draw may not read, the same on both sides: showing, not hidden, not sliding."""
        o = self.o
        for off, v in ((0x54, showing), (0x5c, hidden), (0x60, slide)):
            o.u32(a + off, u(v))
        r32 = lambda off: s32(o.r32(a + off))  # noqa: E731
        shown_at = struct.unpack('<f', o.read(a + 0x7f0, 4))[0]
        self.probe.probe_td_map(showing, hidden, slide, r32(0x68), r32(0x6c), shown_at, r32(0x7ec), r32(0x808),
                                r32(0x7f8), int(o.r32(a + 0x7f4) != 0), r32(0x810), r32(0x558))

    def draw_world(self, r, a, what):
        o, p = self.o, self.probe
        self.world(r, a)
        self.sync_map(a)
        self.teams_by_word = [o.r32(G['home']), self.teams[0] if o.r32(G['home']) != self.teams[0] else self.teams[1]]
        kind = r.choice([2, 2, 2, 3, 3, 4, 8, 0x10, 0])
        o.u32(a + 0x748, 0)
        counts = [r.choice([0, 1, 5, 99]) for _ in range(4)]
        p.probe_tp_commander(*counts)
        o.u32(0x007dd0a8, self.commander)
        for off, v in zip((0x8c, 0x90, 0x94, 0x98), counts):
            o.u32(self.commander + off, v)
        p.probe_tp_none()
        if kind:
            w = self.words(r, kind)
            self.has_pilot = bool(w[192])
            self.put_unit(w)
        view = r.choice([1, 1, 1, 2, 2, 0, 3])
        mode = r.choice([0, 0, 1, 2, 2])
        redraw = r.choice([0, -1])
        o.u32(a + 0x7c4, view)
        o.write(a + 0x800, struct.pack('<b', mode))
        o.u32(a + 0x804, u(redraw))
        p.probe_tp_map(view, mode, redraw)
        # --- the mission view's objectives: names, types, timers
        names = ['Destroy the base', 'Capture the depot', 'Protect the convoy', 'Reach the extraction zone']
        goals = o.r32(self.scenario + 0x248)
        o.u32(self.scenario + 0x240, 8)
        for i in range(8):
            name = r.choice(names) if r.random() < 0.9 else 'N' * 0x4f
            kind_word = r.choice([-1, 0, 1, 2, 3, 5])
            o.write(goals + 0x70 * i, name.encode()[:0x4f].ljust(0x50, b'\0'))
            o.u32(goals + 0x70 * i + 0x50, u(kind_word))
            p.probe_tp_goal(i, name.encode(), kind_word, 8)
        turn = r.choice([0, 1, 2, 9])
        o.u32(G['turn'], turn)
        p.probe_tp_turn(turn)
        scenario_time = r.choice([0.0, 0.5, 10.0, 100.0])
        o.u32(SCENARIO_TIME, f32bits(scenario_time) & 0xffffffff)
        o.call(REMOVE_TIMERS, ecx=self.app, stack_args=(self.app,))
        p.probe_tp_timers(-1, 0, scenario_time)
        for i in range(8):
            if r.random() < 0.4:
                interval = r.choice([0, 1000, 59000, 61000, 3600000, 125000])
                o.call(ADD_TIMER, ecx=self.app, stack_args=(self.app, TIMER_BASE + i, interval, 0x1405, 0, 1))
                p.probe_tp_timers(TIMER_BASE + i, interval, scenario_time)
        port_ = o.r32(a + 0x498)  # (the map's picture starts as noise, so a fill in the background's color shows)
        size = s32(o.r32(port_ + 4)) * s32(o.r32(port_ + 8))
        noise = bytes(r.randrange(256) for _ in range(size))
        o.write(o.r32(o.r32(port_ + 0xc)), noise)
        p.probe_tp_fill(noise, size)
        if kind in (2, 3, 4, 8) and not (kind == 2 and not self.has_pilot):
            for which, addr in enumerate((0x7463e0, 0x745f50, 0x745ec0, 0x746910, 0x746ce0)):
                if which == 3 and kind != 2:
                    continue
                p.probe_tp_part(which)
                o.call(addr, ecx=a, stack_args=(o.r32(self.unit + 0x204),) if which == 3 else ())
                buf = ctypes.create_string_buffer(0x118)
                p.probe_tp_colors(buf)
                if buf.raw[0x100:] != o.read(a + 0x7d0, 0x18):
                    self.fail(f'{what} part {which}: colors port {buf.raw[0x100:].hex()}, original {o.read(a + 0x7d0, 0x18).hex()}')
                self.tcheck(a, f'{what} (view {view}, mode {mode}, class {kind}) part {which}')
        p.probe_tp_draw()
        o.call(DRAW, ecx=a)
        key = f'class {kind} view {view}' + (f' mode {mode}' if view == 1 else '')
        self.tally[key] = self.tally.get(key, 0) + 1
        self.tcheck(a, f'{what} (view {view}, mode {mode}, redraw {redraw}, class {kind})')

    def panel_case(self, r, *args):
        self.o.stub_when[0x007438d0] = None
        super(Display, self).case(r, *args)  # (test_tachandle's Handle.case runs its own checks: Init's here)
        o, p = self.o, self.probe
        a = self.made[-1]
        p.probe_td_env()
        o.stub_when[0x007438d0] = lambda o_: False  # (test_tacinit's stand-in for draw: the real one runs here)
        W, H = 0x20, 0x20
        pictures = bytes((k * 37 + i * 7 + (i >> 5)) & 0xff for k in range(4) for i in range(W * H))
        for k in range(4):
            port = o.r32(a + 0x574 + 4 * k)
            o.call(0x0060c470, ecx=port, stack_args=(W, H))
            o.write(o.r32(o.r32(port + 0xc)), pictures[W * H * k:W * H * (k + 1)])
        p.probe_tp_ports(W, H, pictures)
        o.write(self.iface + 0xae, struct.pack('<h', 5))
        o.write(self.camera + 0xbc, bytes(12))
        o.u32(a + 0x7cc, self.shape_at)
        p.probe_tp_env(self.fades, len(self.fades), HAZE, self.shape, len(self.shape), 1.0, 100.0)
        for w in range(WORLDS):
            self.draw_world(r, a, f'case {self.cases - 1} world {w}')
        for k in range(4):
            o.call(0x0060ca70, ecx=o.r32(a + 0x574 + 4 * k))
        p.probe_tp_free()


def main():
    r = random.Random(int(sys.argv[1]) if len(sys.argv) > 1 else 210)
    t = Panel()
    try:
        for side, blocks, meters, alignment, network, only45 in [
                (6, 5, 11.0, 1, 0, 0), (7, 4, 7.5, -1, 0, 1), (5, 6, 3.25, 1, 1, 0), (6, 4, 21.5, -1, 1, 1),
                (4, 3, 0.5, -1, 0, 0), (5, 4, 4.0, 1, 1, 1)]:
            t.panel_case(r, side, blocks, meters, alignment, network, only45)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'OK: TacticalMap::draw and the unit panel, {t.cases} maps, {t.ops} comparisons, against the original ({sorted(t.tally.items())})')


if __name__ == '__main__':
    main()
