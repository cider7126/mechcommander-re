"""TacticalMap::display (0x742ca0) and drawObjects (0x744010) (MC1-209, docs/tacmap.md) against the original x86: the real
functions on both sides, on the maps test_tacinit.py makes (its heaps, fonts, application, screen, art), over a world of
stand-in units.

    .venv/bin/python tests/differential/test_tacdisplay.py [seed]

Each case makes a map as test_tacinit.py does, then 24 worlds: a scenario (a time limit, up to 8 objectives with their
status, radius and unset places), the clock the blink runs on, the map's words (showing, hidden and sliding, the saved
place, the help word, the cursor flag, the reveal word, the rings word, the tick), and units: movers of classes 2, 3, 4
and 8 and buildings and other classes, each with scripted answers (awake, disabled, in transport, the pilot withdrawn,
alignment, tagged, building, revealed, exists and awake, the sensor's range band), a place, a part id, a status, a
sensor slot and inventory, and often a sensor (owned by the unit or a shot, on a team or not, with a multiplier and
ranges); shots (class 7) with a time to impact, a minor range and a sensor; two sides (their ids, alignments,
objective ranges, sensor and sight contact lists, sensors) one of them the home team; the Inner Sphere's and the
Clans' mech lists and the object list's default list over the units and shots, and the selected part ids. Then the
display is called twice on both sides (the tick moving between) and drawObjects once. After each call: the map's
words, ports (sizes and pixels), children, the application's log, the screen's pixels, the clock and blink phase, and
each sensor's current range and target turn.

What stands in: Team::getSensorContacts and getLOSContacts on the original (0x6973b0, 0x697360: the lists the test
gives, as test_teams.py covers the real ones); the units' virtuals (the original's by a vtable of stubs reading the
unit's words, the port's by TdMover and TdShot in tests/probe.cpp). The sensors, their enabled and getSkilledRange,
IsSelected, the ellipses, lines, polygons and fonts are the real code on both sides.

The terrain windows' cameras answer through CameraHooks::inverseProject (a stand-in on both sides: the frame's corners,
its color by the camera's id); Camera::inverseProject's own test is test_camera. The display types 1 to 3 reach the display's timers, which draw is stood in for.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_tachandle import Handle  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, F32, P = ctypes.c_int32, ctypes.c_float, ctypes.c_void_p
PI32, PF32 = ctypes.POINTER(I32), ctypes.POINTER(F32)
DISPLAY, DRAW_OBJECTS = 0x00742ca0, 0x00744010
INVERSE_PROJECT = 0x006ae7d0
G = dict(scenario=0x00809404, actual=0x008093f8, frame=0x00794730, revealed=0x00809424, turn=0x007f09c0,
         clock=0x0080a3f4, on_now=0x0080a3f8, home=0x007e4944, is_team=0x007e4940, clan_team=0x007e4938,
         is_list=0x007e3720, clan_list=0x007e371c, object_list=0x007e3718, land=0x00809f64)
GET_SENSOR_CONTACTS, GET_LOS_CONTACTS, DEFAULT_LIST_ID = 0x006973b0, 0x00697360, 0x007928a4
TD_MAX, UNITS, SHOTS = 24, 12, 4
MOVERS = (2, 3, 4, 8)
SIGNATURES = {
    'probe_td_env': ([], None), 'probe_td_unhook': ([], None),
    'probe_td_scene': ([I32, F32, F32, I32, PI32, PF32, I32, F32, I32, I32], None),
    'probe_td_unit': ([I32, I32, PI32, PF32, I32, I32, I32, I32, I32], None),
    'probe_td_shot': ([I32, PI32, PF32, F32, F32, I32, I32], None),
    'probe_td_sensor': ([I32, I32, I32, I32, F32, PF32, F32, I32], None),
    'probe_td_team': ([I32, I32, I32, I32, I32, I32, PI32, I32, PI32, I32, PI32], None),
    'probe_td_owner': ([I32, I32, I32], None), 'probe_td_lists': ([I32, PI32, I32, PI32, I32, PI32, I32, PI32], None),
    'probe_td_home': ([I32], None), 'probe_td_help': ([I32], None),
    'probe_td_map': ([I32, I32, I32, I32, I32, F32, I32, I32, I32, I32, I32, I32], None),
    'probe_td_sensor_state': ([I32, PI32], None), 'probe_td_display': ([], None), 'probe_td_cameras': ([PI32], None), 'probe_td_cameras_off': ([], None),
    'probe_td_draw_objects': ([], None), 'probe_td_clock': ([PI32], None),
}


def bits(x):
    return struct.unpack('<i', struct.pack('<f', x))[0]


def ints(values):
    return (I32 * max(len(values), 1))(*values)


def floats(values):
    return (F32 * max(len(values), 1))(*values)


class Display(Handle):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.vtable = o.alloc(0x200)
        pilots = [o.alloc(0x40) for _ in range(2)]
        o.u32(pilots[1] + 0x34, 2)
        self.pilots = pilots

        def stand(fn, pop):
            addr = o.code(b'\xc3')
            o.stub_function(addr, fn, pop)
            return addr

        word = lambda off: (lambda o_: o_.r32(o_.ecx + off))  # noqa: E731

        def position(o_):
            at = o_.arg(0)
            o_.write(at, o_.read(o_.ecx + 0x18, 12))
            return at

        def contact_type(o_):
            o_.u32(o_.arg(1), o_.r32(o_.ecx + 0x214))
            return 0

        slots = {0x10: stand(word(0x228), 0), 0x6c: stand(position, 4), 0x9c: stand(contact_type, 8),
                 0xb8: stand(word(0x204), 0), 0x110: stand(lambda o_: pilots[1 if o_.r32(o_.ecx + 0x20c) else 0], 0),
                 0x114: stand(word(0x218), 0), 0x11c: stand(word(0x208), 0), 0x128: stand(word(0x200), 0),
                 0x130: stand(word(0x220), 0), 0x174: stand(word(0x210), 0), 0x190: stand(word(0x21c), 0),
                 0x1d4: stand(word(0x224), 0)}
        for off, addr in slots.items():
            o.u32(self.vtable + off, addr)
        self.units = [o.alloc(0x400) for _ in range(UNITS)]
        self.shots = [o.alloc(0x400) for _ in range(SHOTS)]
        self.types = [o.alloc(0x80) for _ in range(SHOTS)]
        self.sensors = [o.alloc(0x1ec) for _ in range(TD_MAX)]
        self.teams = [o.alloc(0x818) for _ in range(2)]  # the Clans', the Inner Sphere's
        self.scenario = o.alloc(0x300)
        self.goals = o.alloc(8 * 0x70)
        o.u32(self.scenario + 0x248, self.goals)
        o.u32(G['scenario'], self.scenario)
        self.queue = o.alloc(8)
        self.nodes = [o.alloc(0x18) for _ in range(3)]
        o.write(self.nodes[2], o.read(DEFAULT_LIST_ID, 8))
        self.table = [o.alloc(4 * TD_MAX) for _ in range(2)]
        self.help_text = o.alloc(16)
        o.write(self.help_text, b'help text\0')
        windows = self.windows = o.alloc(4 * 0x34)
        o.u32(self.land_block() + 0x14, windows)
        self.cams = [o.alloc(0x100) for _ in range(4)]
        self.cam_points = {}
        o.stub_function(INVERSE_PROJECT, self.inverse_project, 8)
        self.lists = {}

        def contacts(which):
            def fn(o_):
                items = self.lists.get(o_.ecx, ([], []))[which]
                for k, addr in enumerate(items):
                    o_.u32(o_.arg(0) + 4 * k, addr)
                return len(items)
            return fn
        o.stub_function(GET_SENSOR_CONTACTS, contacts(0), 4)
        o.stub_function(GET_LOS_CONTACTS, contacts(1), 4)
        atexit_unhook = self.probe.probe_td_unhook
        import atexit
        atexit.register(atexit_unhook)

    def inverse_project(self, o_):
        screen, world = o_.arg(0), o_.arg(1)
        first = o_.r32(screen) == 0 and o_.r32(screen + 4) == 0  # (the map's corner (0, 0), then its far corner)
        for k, cam in enumerate(self.cams):
            if cam == o_.ecx:
                o_.write(world, struct.pack('<3f', *self.cam_points[k][0 if first else 1]))
        return 0

    def set_cameras(self, r):
        """The four terrain windows' cameras (some absent, some inactive), each with an id and the two world points the
        view's corners answer, the same on both sides; the map is every camera's window."""
        o = self.o
        words = []
        for k in range(4):
            present, cid, active = int(r.random() < 0.7), r.choice([0, 1, 2, 3, 4, 5]), int(r.random() < 0.8)
            pts = [[r.uniform(-300.0, 300.0), r.uniform(-300.0, 300.0), r.uniform(0.0, 50.0)] for _ in range(2)]
            self.cam_points[k] = [[struct.unpack('<f', struct.pack('<f', x))[0] for x in pt] for pt in pts]
            cam = self.cams[k]
            o.write(cam, bytes(0x100))
            o.u32(cam + 0xd0, cid)
            o.u32(cam + 0xd8, active)
            o.u32(cam + 0xdc, self.made[-1])
            o.u32(self.windows + 0x34 * k + 4, cam if present else 0)
            words += [present, cid, active] + [bits(x) for pt in pts for x in pt]
        self.probe.probe_td_cameras(ints(words))

    def land_block(self):
        return self.o.r32(G['land'])

    def tcheck(self, a, what):
        self.check(a, what)
        o, p = self.o, self.probe
        out = (I32 * 3)()
        p.probe_td_clock(out)
        want = [s32(o.r32(G['clock'])), s32(o.r32(G['on_now']))]
        got = [out[1], out[2]]
        if got != want:
            self.fail(f'{what}: the blink clock and phase: port {got}, original {want}')
        for k in range(UNITS + SHOTS):
            state = (I32 * 2)()
            p.probe_td_sensor_state(k, state)
            have = [state[0], state[1]]
            orig = [s32(o.r32(self.sensors[k] + 0x24)), s32(o.r32(self.sensors[k] + 0x28))]
            if have != orig:
                self.fail(f'{what}: sensor {k} (range, turn): port {have}, original {orig}')

    def world(self, r, a):
        """A world on both sides: the scenario, clock, map words, sides, sensors, units, shots and lists."""
        o, p = self.o, self.probe
        scale = struct.unpack('<f', o.read(a + 0x50c, 4))[0]
        reach = 110.0 * scale
        spot = lambda: [r.uniform(-reach, reach), r.uniform(-reach, reach), r.uniform(-50.0, 300.0)]  # noqa: E731
        turn = r.randrange(0, 60)
        o.u32(G['turn'], turn)
        # --- the scenario
        limit = r.choice([-1, -1, 0, 30, 600, 4000])
        actual = r.choice([0.0, 5.0, 29.5, 31.0, 599.0, 700.0, 3999.5, 4100.0, r.uniform(0, 5000)])
        frame = r.choice([0.0, 0.05, 0.1, 0.25, 0.3])
        revealed = r.choice([0, 0, -1])
        status = [r.choice([0, 0, 0, 1, 2, 3]) for _ in range(8)]
        coords = []
        for _ in range(8):
            x, y, z = spot()
            if r.random() < 0.12:
                x = -99.0
            if r.random() < 0.08:
                y = -99.0
            if r.random() < 0.08:
                z = -99.0
            coords += [x, y, z, r.choice([-5.0, 0.0, 12.0, r.uniform(1, 90)])]
        clock = r.choice([0.0, 0.1, 0.19, 0.2, 0.21, 0.4])
        on_now = r.choice([0, -1])
        o.u32(self.scenario + 0x290, u(limit))
        o.u32(G['actual'], u(bits(actual)))
        o.u32(G['frame'], u(bits(frame)))
        o.u32(G['revealed'], u(revealed))
        for k in range(8):
            base = self.goals + 0x70 * k
            o.u32(base + 0x58, status[k])
            for j in range(4):
                o.u32(base + 0x5c + 4 * j if j < 3 else base + 0x6c, u(bits(coords[4 * k + j])))
        o.u32(G['clock'], u(bits(clock)))
        o.u32(G['on_now'], u(on_now))
        p.probe_td_scene(limit, actual, frame, revealed, ints(status), floats(coords), 8, clock, on_now, turn)
        # --- the sensors: owned by the unit or shot of the same index (units 0 to 11, shots 12 to 15)
        names = {}
        for k in range(UNITS + SHOTS):
            names[k] = (0, k) if k < UNITS else (1, k - UNITS)
        have_sensor = {k: r.random() < 0.6 for k in range(UNITS + SHOTS)}
        kinds, parts = {}, {}
        for k in range(UNITS):
            kinds[k] = r.choice([2, 2, 3, 4, 8, 8, 0x10, 0x14, 9, 1, 0])  # (1 and 0: below the contacts' class test, 0x744594)
            parts[k] = 0x200 + k
        # --- the units
        for k in range(UNITS):
            kind = kinds[k]
            mover = kind in MOVERS
            words = [int(r.random() < 0.85), int(r.random() < 0.15), int(r.random() < 0.1), int(r.random() < 0.15),
                     r.choice([-1, 1, 1, -1, 0]), int(r.random() < 0.3), 0 if mover else int(r.random() < 0.8),
                     int(r.random() < 0.5), int(r.random() < 0.9), r.choice([0, 1, 2])]
            at = spot()
            st = r.choice([0, 0, 1, 2, 5, 6])
            slot = r.choice([0, 1, 0xff])
            broken = int(r.random() < 0.2)
            sensor = k if have_sensor[k] else -1
            b = self.units[k]
            o.u32(b, self.vtable)
            o.u32(b + 4, kind)
            o.u32(b + 0xc, parts[k])
            o.u32(b + 0x10, 0)
            o.write(b + 0x18, struct.pack('<3f', *at))
            o.write(b + 0x30, bytes([st]))
            inventory = o.alloc(0x38)
            o.u32(inventory + 4, broken)
            o.u32(inventory + 0x1c + 4, broken)
            o.u32(b + 0x114, inventory)
            o.u32(b + 0x128, self.sensors[k] if sensor >= 0 else 0)
            o.write(b + 0x137, bytes([slot]))
            for j, w in enumerate(words):
                o.u32(b + 0x200 + 4 * j, u(w))
            p.probe_td_unit(k, kind, ints(words), floats(at), parts[k], st, slot, broken, sensor)
        for k in range(SHOTS):
            words = [r.choice([-1, 1]), int(r.random() < 0.3), int(r.random() < 0.5), int(r.random() < 0.9)]
            at = spot()
            impact = r.choice([-1.0, -0.5, -1.0, -2.0, 0.0, 1.5, 3.99, 4.0, 4.5, 8.0])
            minor = r.choice([0.0, 0.0, 0.3, 3.0, r.uniform(1, 40)])
            sensor = UNITS + k if have_sensor[UNITS + k] else -1
            b = self.shots[k]
            o.u32(b, self.vtable)
            o.u32(b + 4, 7)
            o.u32(b + 0xc, 0x300 + k)
            o.u32(b + 0x10, 0)
            o.write(b + 0x18, struct.pack('<3f', *at))
            o.u32(b + 0xa4, u(bits(impact)))
            o.u32(b + 0xb4, self.sensors[sensor] if sensor >= 0 else 0)
            for j, w in zip((0x210, 0x218, 0x21c, 0x220), words):
                o.u32(b + j, u(w))
            o.u32(b + 0x200, 1)
            o.u32(self.types[k] + 0x54, u(bits(minor)))
            o.u32(b + 0x228, self.types[k])
            p.probe_td_shot(k, ints(words), floats(at), impact, minor, sensor, 0x300 + k)
        for k in range(UNITS + SHOTS):
            kind, index = names[k]
            p.probe_td_owner(k, kind, index)
        # --- the sensors' own words
        for k in range(UNITS + SHOTS):
            kind, index = names[k]
            owner = self.units[index] if kind == 0 else self.shots[index]
            team_index = r.choice([0, 1, 5, -1]) if r.random() < 0.85 else -1
            mult = r.choice([0.5, 0.5, 1.0, 0.99, 1.25])
            ranges = [r.choice([0.0, 20.0, 120.0, r.uniform(1, 400)]) for _ in range(3)]
            current = r.choice([0.0, ranges[0] * mult, r.uniform(0, 300)])
            target = r.choice([-1, -1, turn - 1, turn + 3])
            b = self.sensors[k]
            o.write(b, bytes(0x1ec))
            o.u32(b + 4, owner)
            o.u32(b + 0x10, u(team_index))
            for j in range(3):
                o.u32(b + 0x18 + 4 * j, u(bits(ranges[j])))
            o.u32(b + 0x24, u(bits(current)))
            o.u32(b + 0x28, u(target))
            o.u32(b + 0x38, u(bits(mult)))
            p.probe_td_sensor(k, kind, index, team_index, mult, floats(ranges), current, target)
        # --- the sides
        addresses = {}
        for k in range(UNITS):
            addresses[k] = self.units[k]
        for k in range(SHOTS):
            addresses[UNITS + k] = self.shots[k]
        everyone = list(range(UNITS + SHOTS))
        for which, (tid, alignment) in enumerate(((1, -1), (0, 1))):
            first = r.randrange(0, 4)
            count = r.randrange(-1, 5)  # (-1: the objectives loop's jle, 0x744071)
            sensed = r.sample(everyone, r.randrange(0, 9))
            seen = r.sample(everyone, r.randrange(0, 9))
            sensors = r.sample(everyone, r.randrange(0, 8))
            t = self.teams[which]
            o.write(t, bytes(0x818))
            o.u32(t + 4, tid)
            o.u32(t + 8, u(alignment))
            o.u32(t + 0x14, first)
            o.u32(t + 0x18, count)
            for j, k in enumerate(sensors):
                o.u32(self.table[which] + 4 * j, self.sensors[k])
            o.u32(t + 0x804, self.table[which])
            o.u32(t + 0x80c, len(sensors))
            self.lists[t] = ([addresses[k] for k in sensed], [addresses[k] for k in seen])
            p.probe_td_team(which, tid, alignment, first, count, len(sensed), ints(sensed), len(seen), ints(seen),
                            len(sensors), ints(sensors))
        o.u32(G['clan_team'], self.teams[0])
        o.u32(G['is_team'], self.teams[1])
        home = r.randrange(2)
        o.u32(G['home'], self.teams[home])
        p.probe_td_home(home)
        # --- the lists: the Inner Sphere's and the Clans' mechs, the default list: each object in one at most
        mover_units = [k for k in range(UNITS)]
        r.shuffle(mover_units)
        cut1, cut2 = r.randrange(0, 5), r.randrange(0, 5)
        is_units, clan_units = mover_units[:cut1], mover_units[cut1:cut1 + cut2]
        rest = mover_units[cut1 + cut2:] + [UNITS + k for k in range(SHOTS)]
        default = [k for k in rest if r.random() < 0.8]
        r.shuffle(default)

        def chain(node, objs):
            for j, k in enumerate(objs):
                o.u32(addresses[k] + 0x10, addresses[objs[j + 1]] if j + 1 < len(objs) else 0)
            o.u32(node + 0xc, addresses[objs[0]] if objs else 0)

        chain(self.nodes[0], is_units)
        chain(self.nodes[1], clan_units)
        chain(self.nodes[2], default)
        o.u32(self.nodes[2] + 8, 0)
        o.u32(self.queue, self.nodes[2])
        o.u32(self.queue + 4, self.nodes[2])
        o.u32(G['is_list'], self.nodes[0])
        o.u32(G['clan_list'], self.nodes[1])
        o.u32(G['object_list'], self.queue)
        picked = [0x200 + k for k in r.sample(range(UNITS), r.randrange(0, 7))]
        o.write(self.iface + 0xc, struct.pack('<h', len(picked)))
        for j, part in enumerate(picked):
            o.u32(self.iface + 0xb8 + 4 * j, part)

        def pairs(objs):
            flat = []
            for k in objs:
                flat += list(names[k])
            return flat
        p.probe_td_lists(len(is_units), ints(pairs(is_units)), len(clan_units), ints(pairs(clan_units)), len(default),
                         ints(pairs(default)), len(picked), ints(picked))
        # --- the map's own words
        showing = r.choice([-1, -1, -1, 0])
        hidden = r.choice([0, 0, -1])
        slide = r.choice([0, 0, 0, -20, 20, -3, 7])
        gx, gy = s32(self.vcall(a, 'globalX')), s32(self.vcall(a, 'globalY'))
        saved_x, saved_y = gx + r.choice([-30, -20, -3, 0, 5, 7, 20]), gy + r.choice([-1, 0, 2])
        shown_at = r.choice([0.0, actual, actual - 0.5, actual - 1.5, r.uniform(0, 5000)])
        tick_at = r.choice([0, 100, 600, 1500])
        inside = r.choice([0, -1])
        help_on = r.choice([0, 1])
        help_word = r.choice([0, -1])
        reveal_word = r.choice([0, -1])
        rings = r.choice([0, -1])
        self.tick = r.choice([0, 400, 700, 1000, 2000, 5000])
        p.probe_wg_tick(self.tick)
        for off, v in ((0x54, showing), (0x5c, hidden), (0x60, slide), (0x68, saved_x), (0x6c, saved_y),
                       (0x7ec, tick_at), (0x808, inside), (0x7f8, help_word), (0x810, reveal_word), (0x558, rings)):
            o.u32(a + off, u(v))
        o.u32(a + 0x7f0, u(bits(shown_at)))
        o.u32(a + 0x7f4, self.help_text if help_on else 0)
        p.probe_td_map(showing, hidden, slide, saved_x, saved_y, shown_at, tick_at, inside, help_word, help_on,
                       reveal_word, rings)

    def run_case(self, r, *args):
        super(Handle, self).case(r, *args)
        o, p = self.o, self.probe
        a = self.made[-1]
        p.probe_td_env()
        o.write(self.iface + 0xae, struct.pack('<h', 5))
        o.write(self.camera + 0xbc, bytes(12))
        for w in range(24):
            self.world(r, a)
            self.set_cameras(r)
            if r.random() < 0.3:
                self.display(a, r.choice([1, 2, 3, 0]), f'case {self.cases - 1} world {w}')
                self.world(r, a)
            what = f'case {self.cases - 1} world {w}'
            for step in range(2):
                p.probe_td_display()
                o.call(DISPLAY, ecx=a)
                self.tcheck(a, f'{what}: display {step}')
                self.tick += r.choice([0, 100, 600, 1200])
                word = r.choice([-1, 0])
                o.u32(a + 0x7f8, u(word))
                p.probe_td_help(word)
                p.probe_wg_tick(self.tick)
            p.probe_td_draw_objects()
            o.call(DRAW_OBJECTS, ecx=a)
            self.tcheck(a, f'{what}: drawObjects')
        self.probe.probe_td_cameras_off()
        for k in range(4):
            o.u32(self.windows + 0x34 * k + 4, 0)


def main():
    r = random.Random(int(sys.argv[1]) if len(sys.argv) > 1 else 209)
    t = Display()
    try:
        for side, blocks, meters, alignment, network, only45 in [
                (6, 5, 11.0, 1, 0, 0), (7, 4, 7.5, -1, 0, 1), (5, 6, 3.25, 1, 1, 0), (6, 4, 21.5, -1, 1, 1),
                (4, 3, 0.5, -1, 0, 0), (5, 4, 4.0, 1, 1, 1)]:
            t.run_case(r, side, blocks, meters, alignment, network, only45)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'OK: TacticalMap::display and drawObjects, {t.cases} maps, {t.ops} comparisons, against the original')


if __name__ == '__main__':
    main()
