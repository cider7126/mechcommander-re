"""The sides, their contacts and sensors, and the commanders (docs/teams.md), against the original x86: Team,
_PotentialContact and PotentialContactManager, SensorSystem and SensorSystemManager, Commander and MoverGroup.

    .venv/bin/python tests/differential/test_teams.py [worlds]

On a mission's map (Achilles, loaded on both sides as test_terrain.py loads it: the teams' lineOfSight reads its
visible bits), each world: three teams (the Inner Sphere's, the Clans', the allies' or none), units with random
fields at points on the map (the original's BigGameObjects with a mover's vtable past BigGameObject's: its pilot,
its sensor's range band, the hit and damage calls, shutting down; its inventory's sensor and ECM, its group and
local id in its fields; the port's a BigGameObject with the same parts), pilots (real MechWarriors; most with a
radio, a vehicle under home command or not and the times they last spoke, so a scan's radioMessage speaks or waits),
a scenario's parts for the rosters, the real contact manager (64 records) and sensor manager. Then random steps:
contacts made, moved and let go through the units' own setPotentialContact, every contact's status for the teams,
the teams' functions, the sensors' (handed out, given owners and teams, ranges set, scans), the world changed (the
turn and clock, the units' fields and places, the pilots, what the teams see). After each, compared: the answer, the
teams' 0x818 bytes, the live sensors' 0x1ec bytes, the manager's records, the managers' fields, the units' fields
and local ids, what each side asked of the world (shut down, hit, damaged) in order, the statics (numSensors, the
sort lists, inContact), the random seed and what each pilot last said (+0x40 to +0x58); systemHeap and objectCache
byte for byte every few steps (the objects the port keeps beside their blocks left out: compared field by field; the
tables' slack past their counts, and the sort lists' values within 1e-5, as getContacts' distances differ by an ulp
between the x87 and the port). Fatal reports compared where the original stops. Last the commanders: made, their
groups set (the groups' calls compared), local ids, strikes with and without the tactical map, each deleted at its
round's end on both sides.

Single player only: in a network game _WeaponShotInfo::init reads MPlayer's fields, which nothing here stands in for.
Some units carry ECM (components 0x26 and 0x2a) and stand near the points the ECM steps ask about. The original's
sensors' fields init leaves unset are given the port's values at the start.

Not here (the original crashes or writes past its memory; tests/test_teams_bounds.cpp): setTeam to a full team (the
Fatal, then writes past the sensors' table into the heap's block headers), statusCount with a roster id no unit has (the Assert, then a
call through 0), Team's quirks past its lists and the managers' FIX (A) guards.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import s32  # noqa: E402
from original import finish  # noqa: E402
from objtypes import GameEnded  # noqa: E402
from heaps import NEW as CRT_NEW  # noqa: E402
from terrain import MAP_BLOCKS, TER_MARK_RADIUS, TERRAIN_TILES, TURN, Fail, bits, f32  # noqa: E402
from test_gameobj import VT_BIG, Objects, close  # noqa: E402
from sides import Sensors, compare_commander, new_commander, new_team, set_teams  # noqa: E402
import sides  # noqa: E402

FATAL = 0x00644180
VT_COMMANDER = 0x007841e0
TEAM_INIT0, TEAM_INIT, BUILD_ROSTER, ADD_SENSOR, REMOVE_SENSOR, UPDATE_SENSORS = (
    0x00697050, 0x006970b0, 0x006970f0, 0x00697250, 0x006972a0, 0x00697300)
GET_LOS, GET_SENSOR, GET_CONTACTS, GET_CONTACT_TYPE, IS_CONTACT, TEAM_SCAN = (
    0x00697360, 0x006973b0, 0x00697400, 0x00697650, 0x00697670, 0x00697710)
INC_ENEMY, DEC_ENEMY, REMOVE_LOS_AT, REMOVE_SENSOR_AT, GET_ROSTER = (
    0x00697740, 0x00697770, 0x006977f0, 0x006978d0, 0x00697980)
DISABLE_TARGETS, DESTROY_TARGETS, IS_TARGETING = 0x006979d0, 0x00697a50, 0x00697b60
ADD_JAMMER, REMOVE_JAMMER, GET_JAMMER, ADD_ECM, REMOVE_ECM, GET_ECM = (
    0x00697c20, 0x00697d00, 0x00697d50, 0x00697d80, 0x00697e60, 0x00697eb0)
ESCAPE, STATUS_COUNT, TEAM_DESTROY, LINE_OF_SIGHT = 0x00697f50, 0x00698180, 0x00698260, 0x006982f0
SS_SET_RANGE, SS_SKILLED, SS_SET_TEAM, SS_ENABLED, SS_DISABLE, SS_EFFECT, SS_MULTIPLIERS = (
    0x00658da0, 0x00658e70, 0x00658f10, 0x00658fa0, 0x00659010, 0x00659030, 0x00659090)
SS_REMOVE_AT, SS_CLEAR, SS_UPDATE_CONTACTS, SS_UPDATE_SCAN, SS_SCAN_SIDE, SS_SCAN, SS_ON_SENSORS = (
    0x00659200, 0x006592a0, 0x006592d0, 0x006593c0, 0x006594c0, 0x00659590, 0x00659600)
SSM_NEW, SSM_INIT, SSM_NEW_SENSOR, SSM_FREE_SENSOR = 0x006597b0, 0x006597f0, 0x006598e0, 0x00659930
PC_UPDATE = 0x006586a0
PCM_UPDATE = 0x00658bb0
CMD_NEW, CMD_DELETE, CMD_INIT, CMD_DESTROY, CMD_SET_GROUP, CMD_SET_LOCAL, CMD_ADD_GUI = (
    0x00658300, 0x00658320, 0x00658340, 0x00658430, 0x00658470, 0x00658520, 0x00658560)
CMD_STRIKES = (0x00658590, 0x006585c0, 0x006585f0, 0x00658620)  # small, large, sensor, camera drones
GROUP_ADD, GROUP_REMOVE, GROUP_DISBAND, GROUP_SET_POINT, GROUP_ADD_GUI = (
    0x00667720, 0x00667770, 0x00667820, 0x00667870, 0x00667a10)
GET_MOVER, GET_CHALLENGER, GET_LAST_TARGET, RADIO = 0x00684880, 0x00688060, 0x006a3180, 0x006a2280
USE_SOUND = 0x007a5460
NAN_RNG = random.Random(374)  # the NaN draws, apart from the rounds' sequence
ATEXIT = 0x007619c8  # the CRT's, which calcEscapeVector's static tables register with on first use
LASTING, LASTING_SIZE = 0x16000000, 0x100000  # the original's operator new (test_teams.py's own, past terrain.py's room)
# Globals.
TEAM_TABLE, CLAN_TEAM, ALLIED_TEAM, IS_TEAM, HOME_TEAM, CONTACT_SORT_LIST = (
    0x007e4948, 0x007e4938, 0x007e493c, 0x007e4940, 0x007e4944, 0x007e4954)
NUM_SENSORS, SENSOR_SORT_LIST, SENSOR_SUCCESS, SENSOR_MANAGER = 0x007dd0b8, 0x007dd0bc, 0x007dd0c0, 0x007dd0b4
IN_CONTACT, SCENARIO_TIME, MPLAYER, RAND_SEED = 0x00809460, 0x007f09c4, 0x007a9e2c, 0x007a7074
COMPONENTS, NUM_COMPONENTS = 0x007dd054, 0x007dd050
TACTICAL_MAP, HOME_COMMANDER = 0x00809ef4, 0x007dd0a8

CONTACTS, COMPONENT_COUNT, MAX_SENSORS = 64, 64, 0x41
TEAM_SIZE, SENSOR_SIZE, COMMANDER_SIZE, GROUP_SIZE, TRACKER_SIZE = 0x818, 0x1ec, 0x9c, 0x44, 0x14
MOVER_CLASSES = (2, 3, 4, 8)

I32, U32, U64, F, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_uint64, ctypes.c_float, ctypes.c_void_p, \
    ctypes.c_char_p
PU64, PU8, PI32, PF, PP = (ctypes.POINTER(U64), ctypes.POINTER(ctypes.c_uint8), ctypes.POINTER(I32),
                          ctypes.POINTER(F), ctypes.POINTER(P))
SIGNATURES = {
    'probe_tm_hooks': ([], None), 'probe_tm_real_last_target': ([], None), 'probe_tm_unhook': ([], None), 'probe_tm_log': ([PU64, I32], I32),
    'probe_tm_mover_new': ([U32], P),
    'probe_tm_mover_set': ([P, P, I32, I32, I32, PU8, PI32, P, P], None),
    'probe_tm_movers_reset': ([], None), 'probe_tm_mover_local_id': ([P], I32), 'probe_tm_mover_hit': ([P, I32], None),
    'probe_tm_seed': ([], U32), 'probe_tm_set_seed': ([U32], None),
    'probe_tm_pilot_new': ([I32, I32], P), 'probe_tm_pilot_target': ([P, P], None),
    'probe_tm_pilot_radio': ([P, I32, F, F], None), 'probe_tm_pilot_said': ([P, ctypes.POINTER(U32)], None),
    'probe_tm_scenario': ([I32, PP, ctypes.POINTER(ctypes.c_int8)], None),
    'probe_tm_components': ([I32, PF, PF], None), 'probe_tm_world': ([I32, F, I32], None),
    'probe_tm_teams': ([P, P, P, P, P, P, P], None), 'probe_tm_statics': ([PI32], None),
    'probe_tm_set_success': ([I32], None), 'probe_tm_tactical': ([I32, P], None),
    'probe_tm_team_new': ([], P), 'probe_tm_team_delete': ([P], None), 'probe_tm_team_alignment': ([P, I32], None),
    'probe_tm_team_image': ([P, PU8], None), 'probe_tm_tracker': ([P, ctypes.POINTER(U32)], None),
    'probe_tm_tracker_next': ([P, P, I32], P), 'probe_tm_system_block': ([P], U32),
    'probe_tm_team_call': ([P, I32, PU64, PU64], I32),
    'probe_tm_ssm_new': ([], P), 'probe_tm_ssm_init': ([P, P], I32), 'probe_tm_ssm_set': ([P], None),
    'probe_tm_ssm_block': ([P], U32), 'probe_tm_ssm_fields': ([P, ctypes.POINTER(U32)], None),
    'probe_tm_sensor': ([P, I32], P), 'probe_tm_sensor_block': ([P], U32),
    'probe_tm_sensor_image': ([P, PU8, PP], None), 'probe_tm_sensor_call': ([P, I32, PU64, PU64], I32),
    'probe_tm_new_sensor': ([P], P), 'probe_tm_free_sensor': ([P, P], None),
    'probe_tm_cmd_new': ([], P), 'probe_tm_cmd_delete': ([P], None), 'probe_tm_cmd_block': ([P], U32), 'probe_tm_cmd_group': ([P, I32], P),
    'probe_tm_cmd_image': ([P, ctypes.POINTER(U32), PP], None),
    'probe_tm_group_image': ([P, ctypes.POINTER(U32)], None), 'probe_tm_group_set': ([P, I32, PP], None),
    'probe_tm_cmd_call': ([P, I32, PU64, PU64], I32),
    'probe_ar_fatal_hooks': ([], None), 'probe_ar_fatals': ([S], I32),
}


def fl(w):
    return struct.unpack('<f', struct.pack('<I', w & 0xffffffff))[0]


class Teams(Objects):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        sides.bind(p)
        self.contacts.count = CONTACTS
        self.reset_contacts('setup')
        p.probe_tm_hooks()
        p.probe_ar_fatal_hooks()
        self.orig_fatals, self.fatals = [], 0

        def fatal(o):
            self.orig_fatals.append(o.arg(0))
            raise GameEnded()
        o.stubs[FATAL] = (fatal, 0)
        # What the original asks of the world, logged as the port's hooks log it.
        self.tlog = []
        self.pilot_of, self.range_index, self.challenger, self.last_target, self.hit = {}, {}, {}, {}, {}
        self.movers, self.cv = [], {}
        o.stub_function(ATEXIT, lambda o: 0)
        o.stub_function(GET_MOVER, self.mover_from_part)
        o.stub_function(GET_CHALLENGER, lambda o: self.challenger.get(o.ecx, 0))
        o.stub_function(GET_LAST_TARGET, lambda o: self.last_target.get(o.ecx, 0))
        # (a unit with no pilot whose scan finds something: the original radios through address 0; FIX (A): the
        # port's says nothing)
        o.stub_function(RADIO, lambda o: None, 8, when=lambda o: o.ecx == 0)
        o.u32(USE_SOUND, 0)  # (a radio's playMessage answers at once: probe_tm_pilot_radio sets the port's)
        o.stub_function(GROUP_ADD, lambda o: self.tlog.append((3, o.ecx, o.arg(0))) and 0, 4)
        o.stub_function(GROUP_REMOVE, lambda o: self.tlog.append((4, o.ecx, o.arg(0))) and 0, 4)
        o.stub_function(GROUP_DISBAND, lambda o: self.tlog.append((5, o.ecx)))
        o.stub_function(GROUP_SET_POINT, lambda o: self.tlog.append((6, o.ecx, o.arg(0))), 4)
        o.stub_function(GROUP_ADD_GUI, lambda o: self.tlog.append((7, o.ecx, o.arg(0))), 4)
        # The original's operator new (getContacts' sort list, made once) in memory of its own: each world's plain
        # memory is taken again by the next (world()).
        o.uc.mem_map(LASTING, LASTING_SIZE)
        self.lasting = LASTING

        def lasting_new(o):
            a = self.lasting
            self.lasting += (max(o.arg(0), 1) + 0xf) & ~0xf
            if self.lasting > LASTING + LASTING_SIZE:
                raise SystemExit('test_teams.py: out of room for the original\'s plain new')
            return a
        o.stubs[CRT_NEW] = (lasting_new, 0)  # (heaps.py's stub, its function changed)
        # A mover's vtable: BigGameObject's, and its own slots past it (stand-ins).
        self.vt_mover = o.alloc(0x320)
        o.write(self.vt_mover, o.read(VT_BIG, 0x1d0))

        def slot(off, fn, pop=0):
            at = o.code(b'\xc3')
            o.stub_function(at, fn, pop)
            o.u32(self.vt_mover + off, at)
        slot(0x110, lambda o: self.pilot_of.get(o.ecx, 0))
        slot(0x1a0, lambda o: o.r32(o.ecx + 0x74))
        slot(0x50, self.calc_hit, 16)
        slot(0x5c, self.weapon_hit, 8)
        slot(0x1d4, lambda o: self.range_index.get(o.ecx, 0))
        slot(0x30c, lambda o: self.tlog.append((1, o.ecx, o.arg(0))), 4)
        # The tactical map (setNum*Strikes' refresh, vtable +0x40).
        self.tac = o.alloc(0x10)
        tac_vt = o.alloc(0x48)
        at = o.code(b'\xc3')
        o.stub_function(at, lambda o: self.tlog.append((8,)))
        o.u32(tac_vt + 0x40, at)
        o.u32(self.tac, tac_vt)
        # The components: each one's range (+0x54) and effect (+0x58).
        rng = random.Random(84)
        ranges = [f32(rng.choice((0.0, rng.uniform(0.5, 3.0), rng.uniform(50, 900)))) for _ in range(COMPONENT_COUNT)]
        effects = [f32(rng.choice((1.0, rng.uniform(0.1, 1.0), rng.uniform(1, 2)))) for _ in range(COMPONENT_COUNT)]
        # The two ECMs (getECMEffect's 0x26 and 0x2a): a reach and an effect.
        ranges[0x26], effects[0x26], ranges[0x2a], effects[0x2a] = 300.0, f32(0.5), 650.0, f32(0.75)
        # Some NaN jammer reaches and effects (the x87 senses in calcTeamEffect, calcTeamMultipliers, onSensors).
        for i in range(COMPONENT_COUNT):
            if i not in (0x26, 0x2a) and NAN_RNG.random() < 0.08:
                ranges[i] = float('nan')
        table = o.alloc(0x84 * COMPONENT_COUNT)
        o.write(table, bytes(0x84 * COMPONENT_COUNT))
        for i in range(COMPONENT_COUNT):
            o.write(table + 0x84 * i + 0x54, struct.pack('<2f', ranges[i], effects[i]))
        o.u32(COMPONENTS, table)
        o.u32(NUM_COMPONENTS, COMPONENT_COUNT)
        p.probe_tm_components(COMPONENT_COUNT, (F * COMPONENT_COUNT)(*ranges), (F * COMPONENT_COUNT)(*effects))
        self.ecm_range = ranges
        # The sensor manager, made once (its sensors are never let go: docs/teams.md).
        self.ssmgr = Sensors(self)
        self.ssm, self.ssm_port, self.sensors = self.ssmgr.orig, self.ssmgr.port, self.ssmgr.sensors
        self.handed = []  # sensors handed out (original addresses)
        self.teams, self.trackers, self.world_no, self.world_mark = [], [], 0, None
        self.seed = 1
        self.turn, self.clock, self.mp = 2, 1.0, 0
        self.steps = self.compared_heaps = 0
        self.first_mover, self.system_masks, self.cache_masks = 0, [], []

    # The original's stand-ins.
    def mover_from_part(self, o):
        part = s32(o.arg(0))
        if part <= 0 or part > 0xfff:
            return 0
        for m in self.movers[self.first_mover:]:
            if s32(o.r32(m + 0xc)) == part:
                return m
        return 0

    def calc_hit(self, o):
        self.tlog.append((9, o.ecx, o.arg(0), o.arg(1), o.arg(2), o.arg(3)))
        return self.hit.get(o.ecx, 0)

    def weapon_hit(self, o):
        shot = o.arg(0)
        w = struct.unpack('<5I', o.read(shot, 20))
        self.tlog.append((10, o.ecx) + w + (o.arg(1),))
        return 0

    # Logs.
    def port_tlog(self):
        out = (U64 * 65536)()
        n = self.probe.probe_tm_log(out, 65536)
        if n > 65536:
            raise Fail(f'the port\'s log is longer than the probe gives ({n})')
        words, entries, i = list(out[:n]), [], 0
        while i < n:
            k = words[i]
            entries.append(tuple(words[i + 1:i + 1 + k]))
            i += 1 + k
        return entries

    def name(self, port):
        return 0 if port == 0 else self.p2o.get(port, ('?', hex(port)))

    def compare_tlog(self, what):
        orig, port = self.tlog, self.port_tlog()
        self.tlog = []
        conv = []
        for e in port:
            k = e[0]
            if k == 1:
                conv.append((1, self.name(e[1]), e[2]))
            elif k in (3, 4, 6):
                conv.append((k, self.name(e[1]), self.name(e[2])))
            elif k == 5:
                conv.append((5, self.name(e[1])))
            elif k == 7:
                conv.append((7, self.name(e[1]), e[2]))
            elif k == 8:
                conv.append((8,))
            elif k == 9:
                conv.append((9, self.name(e[1]), self.name(e[2])) + tuple(x & 0xffffffff for x in e[3:6]))
            elif k == 10:
                conv.append((10, self.name(e[1]), self.name(e[2])) + tuple(x & 0xffffffff for x in e[3:8]))
        orig = [tuple(x & 0xffffffff if isinstance(x, int) else x for x in e) for e in orig]
        if len(orig) != len(conv) or any(a != c for a, c in zip(orig, conv)):
            k = next((i for i in range(min(len(orig), len(conv))) if orig[i] != conv[i]), min(len(orig), len(conv)))
            raise Fail(f'{what}: the world asked (original) {orig[k:k + 3]} of {len(orig)}, (port) {conv[k:k + 3]} '
                       f'of {len(conv)}')

    def compare_fatals(self, what):
        text = ctypes.create_string_buffer(512)
        n = self.probe.probe_ar_fatals(text)
        orig, self.orig_fatals = self.orig_fatals, []
        if len(orig) != (1 if n else 0):
            raise Fail(f'{what}: Fatal: original {len(orig)} times, port {n} ({text.value!r})')
        self.fatals += len(orig)

    # The world.
    def set_world(self):
        o, p = self.o, self.probe
        o.u32(TURN, self.turn)
        o.write(SCENARIO_TIME, struct.pack('<f', self.clock))
        o.u32(MPLAYER, 0x0e000400 if self.mp else 0)
        p.probe_tm_world(self.turn, self.clock, self.mp)
        o.u32(RAND_SEED, self.seed)
        p.probe_tm_set_seed(self.seed)

    def new_pilot(self, rng):
        skill, state = rng.choice((rng.randrange(-20, 100), 45, 46, 59, 60, 69, 70, 80, 81)), rng.choice((0, 0, 1, 2, 3))
        a = self.o.alloc(0x1e5c)  # a whole MechWarrior: no radio (+0x1e4c) until pilot_radio gives it one
        self.o.write(a, bytes(0x1e5c))
        self.o.write(a + 0x23, struct.pack('<b', skill))
        self.o.u32(a + 0x34, state)
        self.pair(a, self.probe.probe_tm_pilot_new(skill, state))
        return a

    def pilot_radio(self, rng, a):
        """A radio for the pilot and a vehicle under home command or not (its local id), and the times it last
        said 0x17 and 0x14 (+0x40, +0x4c: around 20 and 15 seconds ago), on both sides: a scan's radioMessage."""
        o = self.o
        local = rng.choice((0, 0, 3, -1))
        now = self.clock
        t = lambda: f32(rng.choice((-100.0, 0.0, now - 14.5, now - 15.0, now - 15.5, now - 19.5, now - 20.0,
                                    now - 20.5)))
        said17, said14 = t(), t()
        v = o.alloc(0x200)  # (the vehicle's +0x1d8: its local mover id, all underHomeCommand reads)
        o.write(v, bytes(0x200))
        o.u32(v + 0x1d8, local & 0xffffffff)
        r = o.alloc(0x10)  # (Radio: no .PAK, owned by the pilot, enabled)
        o.write(r, struct.pack('<4I', 0, a, 0, 1))
        o.u32(a + 0x64, v)
        o.u32(a + 0x1e4c, r)
        o.write(a + 0x40, struct.pack('<f', said17))
        o.write(a + 0x4c, struct.pack('<f', said14))
        self.probe.probe_tm_pilot_radio(self.o2p[a], local, said17, said14)

    def compare_pilots(self, what):
        """What each pilot last said (+0x40 to +0x58: the times and once flags, the message, the radio's answer)."""
        out = (U32 * 7)()
        for a in getattr(self, 'teams_pilots', ()):
            self.probe.probe_tm_pilot_said(self.o2p[a], out)
            orig = struct.unpack('<7I', self.o.read(a + 0x40, 28))
            self.check(f'{what}: pilot {a:#x}\'s radio fields', [hex(x) for x in orig], [hex(x) for x in out])

    def new_mover(self):
        o = self.o
        addr = o.alloc(0x200)
        o.write(addr, bytes(0x200))
        o.u32(addr, self.vt_mover)
        port = self.probe.probe_tm_mover_new(addr)
        self.pair(addr, port)
        self.big[addr] = True
        self.movers.append(addr)
        inventory = o.alloc(8 * 0x1c)
        o.write(inventory, bytes(8 * 0x1c))
        o.u32(addr + 0x114, inventory)
        return addr

    def mover_image(self, rng, addr, part, on):
        """The unit's fields at random (as a mover's), at a point on the map, on a team or none."""
        img = bytearray(0x84)
        cls = rng.choice(MOVER_CLASSES * 3 + (10, 0x1b))
        team = rng.choice(self.teams + [self.teams[0], self.teams[1], 0])
        alignment = {0: 1, 1: -1, 2: 0}.get(self.teams.index(team) if team else -1, rng.choice((-1, 0, 1)))
        if rng.random() < 0.1:
            alignment = rng.choice((-1, 0, 1, 2))
        struct.pack_into('<iii', img, 4, cls, 0, part)
        x, y, z = rng.choice(on)
        struct.pack_into('<3f', img, 0x18, f32(x), f32(y), f32(z))
        struct.pack_into('<ii', img, 0x30, rng.choice((0, 0, 0, 0, 1, 2, 3, 4, 5)), alignment)
        struct.pack_into('<f', img, 0x38, f32(rng.uniform(10, 100)))
        img[0x5c] = rng.choice((7, 7, 7, 7, 3, 5, 6, 1, 2, 0, 15))
        struct.pack_into('<ii', img, 0x70, rng.randrange(0, 2000), rng.randrange(0, 2000))
        contact = self.o.r32(addr + 0x44)
        ptrs = [0, 0, team, contact, 0, 0, 0]
        self.set_image(addr, img, ptrs)
        self.mover_parts(rng, addr)

    def mover_parts(self, rng, addr):
        """Its pilot, range band, inventory's sensor and ECM, challenger and hit answer."""
        o, p = self.o, self.probe
        pilot = rng.choice(self.pilots + [0])
        self.pilot_of[addr] = pilot
        self.range_index[addr] = rng.choice((0, 0, 1, 2))
        masters = [rng.choice((rng.randrange(COMPONENT_COUNT), 0x26, 0x2a)) for _ in range(8)]
        broken = [rng.choice((0, 0, 0, 1)) for _ in range(8)]
        inventory = o.r32(addr + 0x114)
        for i in range(8):
            o.write(inventory + 0x1c * i, bytes([masters[i]]))
            o.u32(inventory + 0x1c * i + 4, broken[i])
        sensor = rng.choice((rng.randrange(8), rng.randrange(8), 0xff))
        ecm = rng.choice((rng.randrange(8), 0xff, 0xff))
        o.write(addr + 0x137, bytes([sensor]))
        o.write(addr + 0x139, bytes([ecm]))
        challenger = rng.choice([0] * 4 + self.movers[self.first_mover:][:4])
        self.challenger[addr] = challenger
        self.hit[addr] = rng.randrange(-1, 11)
        group = o.r32(addr + 0x188)
        p.probe_tm_mover_set(self.o2p[addr], self.o2p[pilot] or None, self.range_index[addr], sensor, ecm,
                             (ctypes.c_uint8 * 8)(*masters), (I32 * 8)(*broken), self.o2p[challenger] or None,
                             self.o2p.get(group) or None)
        p.probe_tm_mover_hit(self.o2p[addr], self.hit[addr])

    def set_teams(self, allied):
        t = self.teams
        set_teams(self, t, t[1], t[0], t[2] if allied else 0, t[0])

    # Calls on both sides.
    def both(self, what, orig, port_call, ret='i', fatal_ok=False):
        """The original's call (a function of no arguments giving eax), then the port's (giving its out words);
        their answers compared (ret: 'i', 'f', 'p' or None). Returns (eax, out) (eax None where it stopped)."""
        try:
            eax = orig()
        except GameEnded:
            eax = None
        out = port_call()
        self.compare_fatals(what)
        if eax is None:
            if not fatal_ok:
                raise Fail(f'{what}: the original called Fatal')
            return None, out
        if ret == 'i' and s32(eax) != s32(out[0]):
            raise Fail(f'{what}: original {s32(eax)}, port {s32(out[0])}')
        if ret == 'f':
            a, c = f32(self.o.st0()), fl(out[0])
            if not close(a, c, 1e-4):
                raise Fail(f'{what}: original {a!r}, port {c!r}')
        if ret == 'p' and (eax & 0xffffffff) != self.name(out[0]):
            raise Fail(f'{what}: original {eax:#x}, port names {self.name(out[0])}')
        return eax, out

    def team_call(self, what, team, fn, addr, stack=(), words=(), ret='i', fatal_ok=False):
        out = (U64 * 640)()

        def port():
            self.probe.probe_tm_team_call(self.o2p[team], fn, (U64 * 16)(*words), out)
            return out
        return self.both(what, lambda: self.o.call(addr, ecx=team, stack_args=tuple(stack)), port, ret, fatal_ok)

    def sensor_call(self, what, s, fn, addr, stack=(), words=(), ret='i', fatal_ok=False):
        out = (U64 * 4)()

        def port():
            self.probe.probe_tm_sensor_call(self.sensors[s], fn, (U64 * 16)(*words), out)
            return out
        return self.both(what, lambda: self.o.call(addr, ecx=s, stack_args=tuple(stack)), port, ret, fatal_ok)

    # Comparing.
    def compare_team(self, team, what):
        o = self.o
        a = bytearray(o.read(team, TEAM_SIZE))
        c = (ctypes.c_uint8 * TEAM_SIZE)()
        self.probe.probe_tm_team_image(self.o2p[team], c)
        a[0:4] = bytes(4)
        c = bytes(c)
        if a != c:
            k = next(i for i in range(TEAM_SIZE) if a[i] != c[i]) & ~3
            raise Fail(f'{what}: team {self.teams.index(team)} +{k:#x}: original {a[k:k + 8].hex()}, port '
                       f'{c[k:k + 8].hex()}')
        # Its trackers, each list in order.
        for ecm, head in ((1, 0x810), (0, 0x814)):
            at, port = o.r32(team + head), self.probe.probe_tm_tracker_next(self.o2p[team], None, ecm)
            n = 0
            while at:
                if not port:
                    raise Fail(f'{what}: team {self.teams.index(team)}: the port\'s list {ecm} ends early')
                w = (U32 * 5)()
                self.probe.probe_tm_tracker(port, w)
                aw = list(struct.unpack('<5I', o.read(at, TRACKER_SIZE)))
                if aw != list(w):
                    raise Fail(f'{what}: team {self.teams.index(team)} list {ecm} tracker {n}: original '
                               f'{[hex(x) for x in aw]}, port {[hex(x) for x in w]}')
                at, port = aw[4], self.probe.probe_tm_tracker_next(self.o2p[team], port, ecm)
                n += 1
            if port:
                raise Fail(f'{what}: team {self.teams.index(team)}: the port\'s list {ecm} runs on')

    def compare_sensor(self, s, what):
        self.ssmgr.compare(s, what)

    def compare_statics(self, what):
        o = self.o
        out = (I32 * 5)()
        self.probe.probe_tm_statics(out)
        a = [s32(o.r32(NUM_SENSORS)), int(o.r32(SENSOR_SORT_LIST) != 0), int(o.r32(CONTACT_SORT_LIST) != 0),
             s32(o.r32(IN_CONTACT)), s32(o.r32(SENSOR_SUCCESS))]
        self.check(f'{what}: numSensors, the sort lists, inContact, SensorAutomaticSuccess', a, list(out))
        self.check(f'{what}: the random seed', o.r32(RAND_SEED), self.probe.probe_tm_seed())
        w = (U32 * 3)()
        self.probe.probe_tm_ssm_fields(self.ssm_port, w)
        self.check(f'{what}: the sensor manager', [hex(x) for x in struct.unpack('<3I', o.read(self.ssm, 12))],
                   [hex(x) for x in w])

    def compare_all(self, what):
        for t in self.teams:
            self.compare_team(t, what)
        for s in self.handed:
            self.compare_sensor(s, what)
        for m in self.movers[self.first_mover:]:
            self.compare_image(m, f'{what}: unit {m:#x}')
        self.contacts.compare(what)
        self.compare_pilots(what)
        self.compare_tlog(what)
        self.compare_statics(what)
        if self.asserts:
            raise Fail(f'{what}: the original asserted {self.asserts}')

    def compare_memory(self, what):
        """systemHeap and objectCache byte for byte, less the blocks of the objects the port keeps beside them
        (trackers, commanders, groups; the managers, the sensors) and the free blocks' old bytes."""
        o = self.o
        masks = list(self.free_blocks(self.sys_orig))
        for t in self.teams:
            # Its sensors' table past its count: never written, what the heap held before (the original's freed FIT
            # file, the port's file text).
            table, n = o.r32(t + 0x804), s32(o.r32(t + 0x80c))
            if table:
                masks.append(self.slack(table, 4 * max(n, 0)))
            roster, n = o.r32(t + 0x10), s32(o.r32(t + 0xc))
            if roster:
                masks.append(self.slack(roster, 4 * max(n, 0)))
            for head in (0x810, 0x814):
                at = o.r32(t + head)
                while at:
                    masks.append((at, (o.r32(at - 8) & ~1) - 8))  # (the whole block: its slack holds older bytes)
                    at = o.r32(at + 0x10)
        masks += self.system_masks
        masks += self.map_masks()
        self.heap_memory(f'{what}: systemHeap', self.sys_orig, self.sys_port, masks)
        masks = list(self.free_blocks(self.cache_orig))
        masks += [(self.ssm, 0xc), (self.contacts.orig, 0x1c)] + [(s, SENSOR_SIZE) for s in self.sensors]
        masks += self.cache_masks
        sorts = self.sort_lists()
        self.heap_memory(f'{what}: objectCache', self.cache_orig, self.cache_port, masks + sorts)
        self.compare_sort_lists(what, sorts)
        self.compared_heaps += 1

    def sort_lists(self):
        """The sort lists' nodes in objectCache (getContacts' and the sensors'): (address, size)."""
        out = []
        for g in (CONTACT_SORT_LIST, SENSOR_SORT_LIST):
            sl = self.o.r32(g)
            if sl and self.o.r32(sl):
                out.append((self.o.r32(sl), 8 * s32(self.o.r32(sl + 4))))
        return out

    def compare_sort_lists(self, what, sorts):
        """Each node's id exactly, its value (a distance or a contact's worth, the x87's against the port's) within
        a tolerance."""
        info = (U32 * 4)()
        self.probe.probe_heapmanager_fields(self.cache_port, info)
        base = self.probe.probe_heapmanager_memory(self.cache_port)
        for at, n in sorts:
            a = self.o.read(at, n)
            c = ctypes.string_at(base + (at - info[0]), n)
            for k in range(0, n, 8):
                fa, ia = struct.unpack_from('<fi', a, k)
                fc, ic = struct.unpack_from('<fi', c, k)
                if ia != ic or not close(fa, fc, 1e-5):
                    raise Fail(f'{what}: sort list node {at + k:#x}: original ({fa!r}, {ia}), port ({fc!r}, {ic})')

    def slack(self, block, used):
        """A block's bytes past what is used: what the heap held before (the port's objects beside their blocks
        never write theirs), never read."""
        size = (self.o.r32(block - 8) & ~1) - 8  # (a used block: its size and the one before, then the bytes)
        return block + used, max(0, size - used)

    def map_masks(self):
        """The map's objects in systemHeap (its open files, the scenario map): as Terrains' compare_system_heap."""
        r32 = self.o.r32
        tt, mbm = r32(TERRAIN_TILES), r32(MAP_BLOCKS)
        files = ([r32(tt + 0x10), r32(tt + 0x14)] if tt else []) + ([r32(mbm + 0x30)] if mbm else [])
        masks = [(f, 0x6c) for f in files if f]
        if self.gamemap:
            masks.append((self.gamemap, 0x978))
        return masks

    # A world.
    def world(self, rng, steps):
        o, p = self.o, self.probe
        self.world_no += 1
        w = f'world {self.world_no}'
        # The plain memory a world takes (its teams, units, pilots, scenario and step buffers) is the last world's
        # again: nothing reads an old world's (its freed sensors keep an old unit's address as their owner, the same
        # on both sides), and 3000 worlds would run past the emulator's room.
        if self.world_mark is None:
            self.world_mark = o.heap_next
        o.heap_next = self.world_mark
        self.system_masks = []
        _, on = self.points(rng, 40)
        self.on = on
        self.reset_contacts(w)
        allied = rng.random() < 0.6
        self.teams = []
        for tid, alignment in ((0, 1), (1, -1), (2, 1)):
            self.teams.append(new_team(self, tid, alignment, rng.choice((4, 8, 16, 30))))
        self.set_teams(allied)
        self.pilots = [self.new_pilot(rng) for _ in range(6)]
        self.teams_pilots = list(self.pilots)  # (compare_pilots': the tests built on this one have pilots of their own)
        self.first_mover = len(self.movers)
        p.probe_tm_movers_reset()
        count = rng.randrange(6, 28)
        for i in range(count):
            self.new_mover()
        mine = self.movers[self.first_mover:]
        for i, m in enumerate(mine):
            part = i + 1 if rng.random() < 0.95 else rng.choice((0, -3, 0x1000, i + 1))
            self.mover_image(rng, m, part, on)
        for pilot in self.pilots:
            t = rng.choice(mine + [0, 0])
            self.last_target[pilot] = t
            p.probe_tm_pilot_target(self.o2p[pilot], self.o2p[t] or None)
        self.turn, self.clock = rng.randrange(0, 5), f32(rng.uniform(0, 10))
        for pilot in self.pilots:
            if rng.random() < 0.6:
                self.pilot_radio(rng, pilot)
        self.mp = 0  # (a network game: _WeaponShotInfo::init reads MPlayer's fields, which no test stands in for)
        self.seed = rng.randrange(1 << 31)
        self.set_world()
        self.reveal(rng, rng.choice((0, 2, 4, 8)))
        # The rosters, from a scenario's parts (its +0x220 count, its +0x224 table of 0x58-byte records from 1).
        listed = mine + rng.sample(mine, min(3, len(mine)))
        rng.shuffle(listed)
        parts = [0] + listed
        teams = [0] + [rng.choice((0, 0, 1, 2, 2, 3, -1)) for _ in parts[1:]]
        scen = o.alloc(0x230)
        table = o.alloc(0x58 * len(parts))
        o.write(table, bytes(0x58 * len(parts)))
        for i, (m, t) in enumerate(zip(parts, teams)):
            o.u32(table + 0x58 * i, m)
            o.write(table + 0x58 * i + 0x31, struct.pack('<b', t))
        o.u32(scen + 0x220, len(parts) - 1)
        o.u32(scen + 0x224, table)
        p.probe_tm_scenario(len(parts) - 1, (P * len(parts))(*[self.o2p[m] or None for m in parts]),
                            (ctypes.c_int8 * len(parts))(*teams))
        for k, t in enumerate(self.teams):
            self.team_call(f'{w}: team {k} buildRoster', t, 2, BUILD_ROSTER, (scen,), (), ret=None)
        # As a mission starts: some units' ECMs and jammers on their teams' lists, most units' contacts made,
        # sensors fitted to many.
        for m in mine:
            t = o.r32(m + 0x40)
            if t and rng.random() < 0.3:
                self.add_tracker(rng, w, t, rng.random() < 0.7, m)
        for m in mine:
            if rng.random() < 0.7:
                self.vcall(m, 0x80, [rng.choice((1, 1, 1, 3))], f'{w}: setPotentialContact')
        for m in mine:
            if rng.random() < 0.5 and len(self.handed) < MAX_SENSORS:
                self.hand_sensor(rng, w, m, rng.random() < 0.9)
        self.compare_all(f'{w}: made')
        self.compare_memory(f'{w}: made')
        for step in range(steps):
            self.step(rng, f'{w} step {step}')
            self.steps += 1
            if step % 8 == 7:
                self.compare_memory(f'{w} step {step}')
        self.end_world(rng, w)
        self.trackers = []

    def reveal(self, rng, count):
        """Parts of the map seen (markRadiusSeen for the Inner Sphere or the Clans) on both sides."""
        for _ in range(count):
            x, y, z = rng.choice(self.on)
            r, who = f32(rng.uniform(50, 600)), rng.choice((1, 1, 0, 2))
            self.call(TER_MARK_RADIUS, ecx=self.land, args=(self.vec(x, y, z), self.vec(0, 0, 0), bits(360.0),
                                                            bits(r), who))
            self.probe.probe_ter_mark(1, x, y, z, 360.0, r, who)

    def end_world(self, rng, w):
        """Each sensor given back (no team, freed), each contact let go, the teams destroyed."""
        o, p = self.o, self.probe
        for s in list(self.handed):
            self.sensor_call(f'{w}: end: setTeam(0)', s, 4, SS_SET_TEAM, (0,), (0,), ret=None)
            self.free_sensor(s, w)
        for m in self.movers[self.first_mover:]:
            if o.r32(m + 0x44):
                self.vcall(m, 0x80, [0], f'{w}: end: setPotentialContact(0)')
        for k, t in enumerate(self.teams):
            self.team_call(f'{w}: team {k} destroy', t, 33, TEAM_DESTROY, (), (), ret=None)
        self.compare_all(f'{w}: end')
        self.compare_memory(f'{w}: end')
        for i in range(3):
            o.u32(TEAM_TABLE + 4 * i, 0)
        for a in (IS_TEAM, CLAN_TEAM, ALLIED_TEAM, HOME_TEAM):
            o.u32(a, 0)
        p.probe_tm_teams(None, None, None, None, None, None, None)
        self.teams = []

    def hand_sensor(self, rng, what, owner, fitted):
        """A sensor handed out (newSensor) to a unit, its owner set as the unit's init sets it; `fitted`: its range
        and its owner's team given, as a unit's sensor is fitted (when the team has room)."""
        o, p = self.o, self.probe
        s, out = self.both(f'{what}: newSensor', lambda: o.call(SSM_NEW_SENSOR, ecx=self.ssm),
                           lambda: [p.probe_tm_new_sensor(self.ssm_port) or 0], ret='p')
        self.handed.append(s)
        o.u32(s + 4, owner)
        p.probe_tm_sensor_call(self.sensors[s], 16, (U64 * 16)(self.o2p[owner]), (U64 * 4)())
        if not fitted:
            return
        r = f32(rng.uniform(150, 1500))
        self.sensor_call(f'{what}: setRange', s, 2, SS_SET_RANGE, (bits(r),), (bits(r),), ret=None)
        t = o.r32(owner + 0x40)
        if t and s32(o.r32(t + 0x80c)) < s32(o.r32(t + 0x808)) and t in (self.teams[0], self.teams[1],
                                                                         o.r32(ALLIED_TEAM)):
            self.sensor_call(f'{what}: setTeam', s, 4, SS_SET_TEAM, (t,), (self.o2p[t],), ret=None)

    def free_sensor(self, s, what):
        self.o.call(SSM_FREE_SENSOR, ecx=self.ssm, stack_args=(s,))
        self.probe.probe_tm_free_sensor(self.ssm_port, self.sensors[s])
        self.handed.remove(s)
        self.compare_sensor(s, f'{what}: freed')

    # The steps.
    def pick_mover(self, rng):
        return rng.choice(self.movers[self.first_mover:])

    def step(self, rng, what):
        o, p = self.o, self.probe
        kind = rng.choices(
            ('contact', 'status', 'pcm', 'team', 'sensor', 'new_sensor', 'world', 'unit', 'reveal'),
            (8, 10, 6, 26, 30, 4, 8, 4, 2))[0]
        mine = self.movers[self.first_mover:]
        team = rng.choice(self.teams)
        tk = self.teams.index(team)
        what = f'{what} {kind}'
        if kind == 'contact':
            m = self.pick_mover(rng)
            self.vcall(m, 0x80, [rng.choice((0, 1, 1, 2, 3, 3))], f'{what}: setPotentialContact')
        elif kind == 'status':
            m = self.pick_mover(rng)
            c = o.r32(m + 0x44)
            if c:
                t = rng.choice(self.teams)
                o.call(PC_UPDATE, ecx=c, stack_args=(t,))
                p.probe_pc_update(self.contacts.port_record(c), self.o2p[t])
        elif kind == 'pcm':
            self.both(f'{what}: PotentialContactManager::updateStatus',
                      lambda: o.call(PCM_UPDATE, ecx=self.contacts.orig),
                      lambda: p.probe_pcm_update(self.contacts.port) or [0], ret=None)
        elif kind == 'team':
            self.team_step(rng, what, team, tk, mine)
        elif kind == 'sensor':
            if self.handed:
                self.sensor_step(rng, what, rng.choice(self.handed), mine)
        elif kind == 'new_sensor':
            if len(self.handed) < MAX_SENSORS and rng.random() < 0.8:
                self.hand_sensor(rng, what, rng.choice(mine), rng.random() < 0.5)
            elif self.handed:
                s = rng.choice(self.handed)
                self.sensor_call(f'{what}: setTeam(0)', s, 4, SS_SET_TEAM, (0,), (0,), ret=None)
                self.free_sensor(s, what)
        elif kind == 'world':
            self.turn += rng.choice((0, 1, 1, 2, 7))
            self.clock = f32(self.clock + rng.choice((0.0, 0.5, 1.0, 4.0, rng.uniform(0, 6))))
            self.seed = rng.randrange(1 << 31)
            self.set_world()
            if rng.random() < 0.05:
                v = rng.choice((0, 1))
                o.u32(SENSOR_SUCCESS, v)
                p.probe_tm_set_success(v)
        elif kind == 'unit':
            m = self.pick_mover(rng)
            part = s32(o.r32(m + 0xc))
            self.mover_image(rng, m, part, self.on)
            if rng.random() < 0.3:
                pilot = rng.choice(self.pilots)
                t = rng.choice(mine + [0])
                self.last_target[pilot] = t
                p.probe_tm_pilot_target(self.o2p[pilot], self.o2p[t] or None)
        elif kind == 'reveal':
            self.reveal(rng, 2)
        self.compare_all(what)

    def team_step(self, rng, what, team, tk, mine):
        o, p = self.o, self.probe
        r32 = o.r32
        n_los, n_sensor, enemies = s32(r32(team + 0x410)), s32(r32(team + 0x7fc)), s32(r32(team + 0x800))
        fn = rng.choice((5, 6, 7, 8, 8, 8, 9, 10, 10, 11, 12, 13, 15, 18, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
                         29, 30, 30, 31, 32, 32))
        what = f'{what}: team {tk} fn {fn}'
        obj = rng.choice(mine)
        if fn == 5:
            self.team_call(what, team, 5, UPDATE_SENSORS, ret=None)
        elif fn in (6, 7, 20):
            lst = o.alloc(4 * 600)
            addr = {6: GET_LOS, 7: GET_SENSOR, 20: GET_ROSTER}[fn]
            eax, out = self.team_call(what, team, fn, addr, (lst,))
            got = [self.name(out[1 + i]) for i in range(s32(eax))]
            want = list(struct.unpack(f'<{s32(eax)}I', o.read(lst, 4 * s32(eax))))
            self.check(f'{what}: the list', [hex(x) if isinstance(x, int) else x for x in want],
                       [hex(x) if isinstance(x, int) else x for x in got])
        elif fn == 8:
            lst = o.alloc(4 * 600)
            looker = rng.choice(mine)
            flags = rng.choice((0, 1, 8, 9, 0x10, 0x11, 0x18, 0x19, rng.randrange(32)))
            sort = rng.choice((0, 1, 2, 2))
            eax, out = self.team_call(what, team, 8, GET_CONTACTS, (looker, lst, flags, sort),
                                      (self.o2p[looker], flags, sort))
            n = s32(eax)
            self.check(f'{what}: the ids', list(struct.unpack(f'<{n}i', o.read(lst, 4 * n))),
                       [s32(out[1 + i]) for i in range(n)])
        elif fn in (9, 10):
            flags = rng.randrange(16)
            self.team_call(what, team, fn, GET_CONTACT_TYPE if fn == 9 else IS_CONTACT,
                           (obj,) if fn == 9 else (obj, flags), (self.o2p[obj], flags))
        elif fn == 11:
            self.team_call(what, team, 11, TEAM_SCAN, ret=None)
        elif fn == 12:
            self.team_call(what, team, 12, INC_ENEMY, ret=None)
        elif fn == 13:
            if enemies > 0 or rng.random() < 0.05:
                self.team_call(what, team, 13, DEC_ENEMY, ret=None, fatal_ok=True)
        elif fn in (15, 18):
            n = n_los if fn == 15 else n_sensor
            if n > 0:
                i = rng.randrange(n)
                self.team_call(what, team, fn, REMOVE_LOS_AT if fn == 15 else REMOVE_SENSOR_AT, (i,), (i,),
                               ret=None)
        elif fn in (21, 22):
            self.team_call(what, team, fn, DISABLE_TARGETS if fn == 21 else DESTROY_TARGETS, ret=None)
        elif fn == 23:
            target = s32(r32(rng.choice(mine) + 0xc))
            attacker = rng.choice((0, s32(r32(rng.choice(mine) + 0xc))))
            self.team_call(what, team, 23, IS_TARGETING, (target & 0xffffffff, attacker & 0xffffffff),
                           (target & 0xffffffff, attacker & 0xffffffff))
        elif fn in (24, 27):
            self.add_tracker(rng, what, team, fn == 27, rng.choice(mine + [0]))
        elif fn in (25, 28):
            mine_t = [t for t in self.trackers if t[0] == team and t[1] == (fn == 28)]
            if mine_t:
                tr = rng.choice(mine_t)
                self.trackers.remove(tr)
                self.team_call(what, team, fn, REMOVE_JAMMER if fn == 25 else REMOVE_ECM, (tr[2],),
                               (self.o2p[tr[2]],), ret=None)
        elif fn == 26:
            self.team_call(what, team, 26, GET_JAMMER, ret='f')
        elif fn == 29:
            # Near a unit carrying an ECM (within its range, mostly), or anywhere.
            near = [o.r32(tr[2]) for tr in self.trackers if tr[0] == team and tr[1] and o.r32(tr[2])]
            if near and rng.random() < 0.7:
                obj = rng.choice(near)
            x, y, z = rng.choice(self.on) if rng.random() < 0.3 else struct.unpack('<3f', o.read(obj + 0x18, 12))
            if rng.random() < 0.5:
                x, y = x + rng.uniform(-3, 3), y + rng.uniform(-3, 3)
            v = (f32(x), f32(y), f32(z))
            self.team_call(what, team, 29, GET_ECM, tuple(bits(c) for c in v), tuple(bits(c) for c in v), ret='f')
        elif fn == 30:
            rng_m = f32(rng.choice((rng.uniform(0, 3000), 1e9, 0.0)))
            h = o.alloc(12)
            o.write(h, b'\xcd' * 12)
            eax, out = self.team_call(what, team, 30, ESCAPE, (h, obj, bits(rng_m)), (self.o2p[obj], bits(rng_m)),
                                      ret=None)
            a = struct.unpack('<3f', o.read(h, 12))
            c = [fl(out[i]) for i in range(3)]
            if not all(close(x, y, 1e-4) for x, y in zip(a, c)):
                raise Fail(f'{what}: calcEscapeVector original {a}, port {c}')
        elif fn == 31:
            size, roster = s32(r32(team + 0xc)), r32(team + 0x10)
            ids = struct.unpack(f'<{size}i', o.read(roster, 4 * size)) if size > 0 else ()
            if not all(any(s32(r32(m + 0xc)) == i for m in mine) and 0 < i <= 0xfff for i in ids):
                return  # a roster id with no mover: the original calls through 0 (tests/test_teams_bounds.cpp)
            counts = [rng.randrange(5) for _ in range(9)]
            buf = o.alloc(36)
            o.write(buf, struct.pack('<9i', *counts))
            eax, out = self.team_call(what, team, 31, STATUS_COUNT, (buf,), tuple(c & 0xffffffff for c in counts),
                                      ret=None)
            self.check(f'{what}: the counts', list(struct.unpack('<9i', o.read(buf, 36))),
                       [s32(out[i]) for i in range(9)])
        elif fn == 32:
            x, y, z = rng.choice(self.on)
            v = (f32(x), f32(y), f32(z))
            self.team_call(what, team, 32, LINE_OF_SIGHT, tuple(bits(c) for c in v), tuple(bits(c) for c in v))

    def add_tracker(self, rng, what, team, ecm, who):
        """addECM or addJammer: a unit's (or no one's) component on the team's list."""
        master = rng.choice((0x26, 0x2a, 0x26, rng.randrange(COMPONENT_COUNT)))
        eax, out = self.team_call(f'{what}: add{"ECM" if ecm else "Jammer"}', team, 27 if ecm else 24,
                                  ADD_ECM if ecm else ADD_JAMMER, (who, master), (self.o2p[who], master), ret=None)
        self.check(f'{what}: its block', eax, self.probe.probe_tm_system_block(out[0]))
        self.pair(eax, out[0])
        self.trackers.append((team, ecm, eax))

    def sensor_step(self, rng, what, s, mine):
        o, p = self.o, self.probe
        fn = rng.choice((2, 2, 3, 4, 4, 5, 6, 7, 7, 8, 9, 10, 11, 11, 11, 12, 12, 12, 12, 12, 13, 13, 14, 14, 15, 15))
        what = f'{what}: sensor {s:#x} fn {fn}'
        team = s32(o.r32(s + 8))
        if fn == 2:
            r = f32(rng.choice((-1.0, 0.0, rng.uniform(50, 1500), rng.uniform(200, 900))))
            if NAN_RNG.random() < 0.08:
                r = float('nan')  # the C3 range tests in updateScan, updateContacts, scanBattlefield
            self.sensor_call(what, s, 2, SS_SET_RANGE, (bits(r),), (bits(r),), ret=None)
        elif fn == 3:
            self.sensor_call(what, s, 3, SS_SKILLED, ret='f')
        elif fn == 4:
            t = rng.choice(self.teams + [0])
            if t and s32(o.r32(t + 0x80c)) >= s32(o.r32(t + 0x808)):
                return  # a full team: the original's Fatal inside addSensor (tests/test_teams_bounds.cpp)
            allied = o.r32(ALLIED_TEAM)
            ok = t in (0, self.teams[0], self.teams[1], allied)
            eax, _ = self.sensor_call(what, s, 4, SS_SET_TEAM, (t,), (self.o2p[t],), ret=None, fatal_ok=not ok)
            if eax is None:
                # The game ends at the Fatal; the sensor half joined is taken off the team to go on.
                self.sensor_call(f'{what}: after the Fatal', s, 4, SS_SET_TEAM, (0,), (0,), ret=None)
        elif fn == 5:
            self.sensor_call(what, s, 5, SS_ENABLED)
        elif fn == 6:
            self.sensor_call(what, s, 6, SS_DISABLE, ret=None)
        elif fn == 7:
            t = rng.choice(self.teams)
            self.sensor_call(what, s, 7, SS_EFFECT, (t,), (self.o2p[t],), ret='f')
        elif fn == 8:
            self.sensor_call(what, s, 8, SS_MULTIPLIERS, ret=None)
        elif fn == 9:
            n = s32(o.r32(s + 0x1dc))
            if n > 0:
                i = rng.randrange(n)
                self.sensor_call(what, s, 9, SS_REMOVE_AT, (i,), (i,), ret=None)
        elif fn == 10:
            self.sensor_call(what, s, 10, SS_CLEAR, ret=None)
        elif fn == 11:
            self.sensor_call(what, s, 11, SS_UPDATE_CONTACTS, ret=None)
        elif fn == 12:
            force = rng.choice((0, 0, 1))
            self.sensor_call(what, s, 12, SS_UPDATE_SCAN, (force,), (force,), ret=None)
        elif fn in (13, 14):
            if team == 0:
                return  # the original stops at its Fatal ("Sensor Owner has no team") and goes on in the port
            side = rng.choice((0, 1, 2))
            if fn == 13:
                self.sensor_call(what, s, 13, SS_SCAN_SIDE, (side,), (side,))
            else:
                self.sensor_call(what, s, 14, SS_SCAN)
        elif fn == 15:
            target = rng.choice(mine)
            self.sensor_call(what, s, 15, SS_ON_SENSORS, (target,), (self.o2p[target],))

    # The commanders.
    def commanders(self, rng, rounds):
        o, p = self.o, self.probe
        mine = self.movers[-12:]
        count, made = 0, []
        for r in range(rounds):
            what = f'commander {r}'
            a, c = new_commander(self, what)
            groups = [o.r32(a + 0xc + 4 * i) for i in range(32)]
            made.append((a, COMMANDER_SIZE))
            self.system_masks = made + [(g, GROUP_SIZE) for g in groups]
            # The units' groups (+0x188), some of the commander's.
            for m in mine:
                g = rng.choice(groups[:4] + [0, 0])
                o.u32(m + 0x188, g)
                self.mover_parts(rng, m)
            # The tactical map a stand-in (1) or none (2); this commander the home one or not.
            home, tac = rng.random() < 0.6, rng.choice((1, 1, 2))
            saved = o.r32(TACTICAL_MAP)
            o.u32(TACTICAL_MAP, self.tac if tac == 1 else 0)
            o.u32(HOME_COMMANDER, a if home else 0)
            p.probe_tm_tactical(tac, c if home else None)
            for step in range(30):
                fn = rng.choice((2, 3, 4, 5, 6, 7, 7, 7, 8, 8, 9, 10, 11, 12, 13, 'g'))
                w = f'{what} step {step} fn {fn}'
                out = (U64 * 4)()
                if fn == 'g':
                    # A group's movers set (as MoverGroup::add would), on both sides.
                    i = rng.randrange(32)
                    n = rng.randrange(0, 13)
                    ms = [rng.choice(mine) for _ in range(12)]
                    o.u32(groups[i] + 8, n)
                    o.write(groups[i] + 0xc, struct.pack('<12I', *ms))
                    p.probe_tm_group_set(self.o2p[groups[i]], n, (P * 12)(*[self.o2p[m] for m in ms]))
                elif fn in (2, 4):
                    self.both(w, lambda: o.call(o.r32(VT_COMMANDER + {2: 8, 4: 0x10}[fn]), ecx=a),
                              lambda: (p.probe_tm_cmd_call(c, fn, (U64 * 16)(), out), out)[1],
                              ret='i' if fn == 2 else 'p')
                elif fn in (3, 5):
                    v = rng.randrange(-3, 40) if fn == 3 else rng.choice(self.teams + [0]) if self.teams else 0
                    self.both(w, lambda: o.call(o.r32(VT_COMMANDER + {3: 0xc, 5: 0x14}[fn]), ecx=a, stack_args=(v,)),
                              lambda: (p.probe_tm_cmd_call(c, fn, (U64 * 16)(v if fn == 3 else self.o2p[v]), out),
                                       out)[1], ret=None)
                elif fn == 6:
                    i = rng.randrange(32)
                    self.both(w, lambda: o.call(o.r32(VT_COMMANDER + 0x18), ecx=a, stack_args=(i,)),
                              lambda: (p.probe_tm_cmd_call(c, 6, (U64 * 16)(i), out), out)[1], ret='p')
                elif fn == 7:
                    i, n = rng.randrange(32), rng.randrange(0, 6)
                    ms = [rng.choice(mine) for _ in range(max(n, 1))]
                    lst = o.alloc(4 * len(ms))
                    o.write(lst, struct.pack(f'<{len(ms)}I', *ms))
                    port_lst = (P * len(ms))(*[self.o2p[m] for m in ms])
                    point = rng.choice((-1, 0, n - 1, n, rng.randrange(-1, 8)))
                    self.both(w, lambda: o.call(CMD_SET_GROUP, ecx=a, stack_args=(i, n, lst, point & 0xffffffff)),
                              lambda: (p.probe_tm_cmd_call(c, 7, (U64 * 16)(i, n, ctypes.addressof(port_lst),
                                                                             point & 0xffffffff), out), out)[1])
                elif fn == 8:
                    v = rng.randrange(-2, 30)
                    self.both(w, lambda: o.call(CMD_SET_LOCAL, ecx=a, stack_args=(v,)),
                              lambda: (p.probe_tm_cmd_call(c, 8, (U64 * 16)(v), out), out)[1], ret=None)
                elif fn == 9:
                    v = rng.randrange(-2, 5)
                    self.both(w, lambda: o.call(CMD_ADD_GUI, ecx=a, stack_args=(v & 0xffffffff,)),
                              lambda: (p.probe_tm_cmd_call(c, 9, (U64 * 16)(v & 0xffffffff), out), out)[1], ret=None)
                else:
                    v = rng.randrange(-2, 10)
                    self.both(w, lambda: o.call(CMD_STRIKES[fn - 10], ecx=a, stack_args=(v & 0xffffffff,)),
                              lambda: (p.probe_tm_cmd_call(c, fn, (U64 * 16)(v & 0xffffffff), out), out)[1],
                              ret=None)
                self.compare_commander(a, c, w)
                for m in mine:
                    self.check(f'{w}: unit {m:#x}\'s local id', s32(o.r32(m + 0x1d8)),
                               p.probe_tm_mover_local_id(self.o2p[m]))
                self.compare_tlog(w)
                if self.asserts:
                    raise Fail(f'{w}: the original asserted {self.asserts}')
                count += 1
            self.compare_memory(f'{what}: used')
            o.call(CMD_DESTROY, ecx=a)
            p.probe_tm_cmd_call(c, 1, (U64 * 16)(), (U64 * 4)())
            self.check(f'{what}: destroy', [o.r32(a + 0xc + 4 * i) for i in range(32)], [0] * 32)
            self.call(CMD_DELETE, args=(a,))
            p.probe_tm_cmd_delete(c)
            made.remove((a, COMMANDER_SIZE))
            self.system_masks = []
            self.compare_memory(f'{what}: destroyed')
            o.u32(TACTICAL_MAP, saved)
            o.u32(HOME_COMMANDER, 0)
            p.probe_tm_tactical(0, None)
            for m in mine:
                o.u32(m + 0x188, 0)
                self.mover_parts(rng, m)
            self.compare_tlog(f'{what}: end')
        return count

    def compare_commander(self, a, c, what):
        compare_commander(self, a, what)


def main():
    worlds = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    rng = random.Random(8401)
    t = Teams()
    name = 'Achilles'
    try:
        if t.load(name) != 0:
            raise Fail(f'{name}: the map did not load')
        for _ in range(worlds):
            t.world(rng, 60)
        commanded = t.commanders(rng, max(2, worlds // 4))
        t.unload(name)
        t.probe.probe_tm_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'ok: {worlds} worlds, {t.steps} steps, {commanded} commander steps, {t.fatals} Fatal reports, '
                 f'{t.compared_heaps} heap comparisons: as the original')


if __name__ == '__main__':
    main()
