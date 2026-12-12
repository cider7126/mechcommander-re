"""Scenario::init section G (MC1-199, docs/scenario.md "Loading a mission"): the objectives, the commanders' strikes
and groups, the teams' rosters, the cameras, the loaded mechs' damage and the cleanup, against the original x86, to
init's end. Sections A to F run as test_scninit_parts.py's; the original goes on to init's return and the port runs
Scenario::initFinish.

    .venv/bin/python tests/differential/test_scninit_finish.py           # the first mission and the cases
    .venv/bin/python tests/differential/test_scninit_finish.py --all     # every mission on the disc
"""
import ctypes
import os
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP

sys.path.insert(0, str(Path(__file__).parent))
import test_scninit_parts as tp  # noqa: E402
import test_scninit_script as se  # noqa: E402
import test_scninit_world as sw  # noqa: E402
from original import RETURN  # noqa: E402
from terrain import Fail  # noqa: E402

U32, P, I32 = se.U32, se.P, se.I32
PU32 = ctypes.POINTER(U32)
SIGNATURES = {
    'probe_sg_result': ([], I32), 'probe_sg_fields': ([PU32], None), 'probe_sg_objectives': ([ctypes.c_char_p], None),
    'probe_sg_roster': ([ctypes.POINTER(I32)], None), 'probe_sg_group': ([I32, I32, PU32], I32),
    'probe_sg_team_roster': ([I32, PU32, I32], I32), 'probe_sg_hooks': ([], None), 'probe_sg_log': ([PU32, I32], I32),
    'probe_sg_net': ([I32, U32, I32], None), 'probe_sg_commanders': ([PU32], None),
    'probe_sg_net_state': ([ctypes.c_char_p, ctypes.POINTER(I32), PU32, I32], I32),
}
# The network layer sendPlayerCheckIn calls, logged: handleAppPlayerCheckIn (unported: docs/scenario.md) stood in for on
# both sides; SendMessageToServerGuaranteed (MC1-274) stood in for on the original, read from the port's manager's list.
HANDLE_CHECK_IN, SEND_TO_SERVER, CHAT_CALLBACK = 0x00601ea0, 0x007541b0, 0x00617d80
PLAYER_ID = 0x1234
MOVER_ROSTER, PLAYER_ROSTER, LOCAL_MOVERS = 0x006059c0, 0x00605a20, 0x00605960  # F's, in a network game
INTERFACE_SET_POINT, INTERFACE_ADD_MECH = 0x006d3180, 0x006d0450  # thiscall on theInterface
NUM_COMMANDERS, COMMANDER_TABLE = 0x007dd08c, 0x007dd090
CREATED_ROSTER, CURRENT_CREATOR = 0x00808ca8, 0x00809438
SCENARIO_TIME, MISSION_START, RUNNING_TIME, ACTUAL_TIME = 0x007f09c4, 0x008093f0, 0x008093f4, 0x008093f8
EYE, END_TURN, START_MUSIC, CONNECT_SHAPE = 0x007f0918, 0x007a1c2c, 0x00809410, 0x0080943c
TEAMS = (0x007e4938, 0x007e493c, 0x007e4940)  # clanTeam, alliedTeam, innerSphereTeam
SCENARIO = 0x00809404
MATES = 0x11d8  # init's ebp-0x11d8: the Mates array, 12 longs
OBJECTIVES_SIZE, MAX_GROUPS = 0x3f0, 32


class Finish(tp.Parts):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        self.in_g = False
        # The interface's calls (test_mover.py's stand-ins), logged on both sides.
        self.ilog = []
        o = self.o
        o.stub_function(INTERFACE_SET_POINT, lambda o: self.ilog.append((71, o.arg(0), o.arg(1), 0, 0)), 8)
        o.stub_function(INTERFACE_ADD_MECH, lambda o: self.ilog.append((72, o.arg(0), o.arg(1), o.arg(2), o.arg(3))) or 0,
                        16)
        o.stub_function(MOVER_ROSTER, lambda o: self.ilog.append((73, o.arg(0), 0, 0, 0)), 4)
        o.stub_function(PLAYER_ROSTER, lambda o: self.ilog.append((74, o.arg(0), o.arg(1), 0, 0)), 8)
        o.stub_function(LOCAL_MOVERS, lambda o: self.ilog.append((75, o.arg(0), 0, 0, 0)), 4)
        self.probe.probe_sg_hooks()
        self.netlog, self.server = [], None
        o.stub_function(HANDLE_CHECK_IN, lambda o: self.netlog.append((1, o.arg(0), o.arg(1) - self.message, 0, 0)), 0)
        o.stub_function(SEND_TO_SERVER, lambda o: self.netlog.append((2, o.arg(0) - self.message, o.arg(1), 0, 0)), 8)
        self.message = o.alloc(0x400)
        self.session = o.alloc(0x400)

    def after_f(self):
        o, p = self.o, self.probe
        o.write(self.frame - MATES, bytes(0x30))  # (the port's start at 0: docs/fixes.md)
        o.u32(SCENARIO, self.scenario)  # (Mission::StartScenario's: init runs on the global scenario)
        if self.server is not None:  # a network game: MultiPlayer's message buffer, session and check-ins
            net = self.net
            o.write(self.message, b'\xcd' * 0x400)
            o.u32(self.session + 0xc8, self.session + 0x100)
            o.u32(self.session + 0x100 + 0x184, PLAYER_ID)  # its +0xc8, then that's +0x184
            o.u32(net + 4, self.session)
            o.u32(net + 8, self.message)
            o.u32(net + 0x2e8, self.server)
            o.u32(net + 0x34, 0)
            o.u32(net + 0x408, 0)
            o.write(net + 0x39c, struct.pack('<6i', *[7] * 6))
            p.probe_sg_net(self.server, PLAYER_ID, 7)
        o.uc.emu_start(tp.STOP_F, RETURN, count=4_000_000_000)
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip != RETURN:
            raise Fail(f'{self.what}: the original stopped at {eip:#x} in section G')
        p.probe_si_run(0, 6)
        self.in_g = True
        what = f'{self.what}: section G'
        self.check(f'{what}: init\'s result', hex(o.uc.reg_read(UC_X86_REG_EAX)),
                   hex(p.probe_sg_result() & 0xffffffff))
        self.compare_finish(what)
        raise sw.Done()

    def expected_displays(self, section):
        """F's, then G's: 93 + 5 * i / NumObjectives (truncated) before each objective, 98 before each commander's
        blocks, 100 before the cameras."""
        if not self.in_g:
            return super().expected_displays(section)
        o, s = self.o, self.scenario
        n = tp.s32(o.r32(s + 0x240))
        objectives = [(0, 1, 20, 1, int(i / n * 5.0 + 93.0)) for i in range(n)] if n > 0 else []
        commanders = [(0, 1, 30, 1, 98)] * tp.s32(o.r32(NUM_COMMANDERS))
        return super().expected_displays(section) + objectives + commanders + [(0, 1, 30, 1, 100)]

    def compare_finish(self, what):
        o, p = self.o, self.probe
        r32, s = o.r32, self.scenario
        self.compare_parts(what)
        out = (U32 * 32)()
        p.probe_sg_fields(out)
        teams = [r32(t) for t in TEAMS]
        orig = [r32(s + k) for k in (0x290, 0x294, 0x298, 0x240, 0x248)] + [o.read(s + 0x28a, 1)[0]]
        orig += [r32(s + k) for k in (0x29c, 0x2a0, 0x2a8)] + [int(r32(s) != 0)]
        for t in teams:
            orig += [r32(t + 0x14), r32(t + 0x18)] if t else [0, 0]
        orig += [r32(CURRENT_CREATOR), r32(START_MUSIC), r32(END_TURN), r32(SCENARIO_TIME), r32(MISSION_START),
                 r32(RUNNING_TIME), r32(ACTUAL_TIME), int(r32(CONNECT_SHAPE) != 0), r32(EYE)]
        names = ('TimeLeft (+0x290)', '+0x294', '+0x298', 'NumObjectives (+0x240)', 'the objectives\' block (+0x248)',
                 'Output (+0x28a)', '+0x29c', '+0x2a0', '+0x2a8', 'the mission file open (+0)', 'clanTeam +0x14',
                 'clanTeam +0x18', 'alliedTeam +0x14', 'alliedTeam +0x18', 'innerSphereTeam +0x14',
                 'innerSphereTeam +0x18', 'currentCreatorPart', 'startMusic', 'scenarioEndTurn', 'scenarioTime',
                 'MissionStartTime', 'runningTime', 'actualTime', 'connectShape', 'eye')
        for k, name in enumerate(names):
            if orig[k] != out[k]:
                raise Fail(f'{what}: {name}: original {orig[k]:#x}, port {out[k]:#x}')
        block = r32(s + 0x248)
        if block:
            mine = ctypes.create_string_buffer(OBJECTIVES_SIZE)
            p.probe_sg_objectives(mine)
            a = o.read(block, OBJECTIVES_SIZE)
            if a != mine.raw:
                k = next(j for j in range(OBJECTIVES_SIZE) if a[j] != mine.raw[j])
                raise Fail(f'{what}: objective {k // 0x70} at +{k % 0x70:#x}: original {a[k - k % 4:k - k % 4 + 4].hex()}, '
                           f'port {mine.raw[k - k % 4:k - k % 4 + 4].hex()}')
        roster = (I32 * 200)()
        p.probe_sg_roster(roster)
        self.check(f'{what}: createdPartRoster', list(struct.unpack('<200i', o.read(CREATED_ROSTER, 800))), list(roster))
        self.compare_groups(what)
        out = (U32 * 30)()
        p.probe_sg_commanders(out)
        orig = []
        for c in range(6):
            k = r32(COMMANDER_TABLE + 4 * c)
            t = r32(k + 8) if k else 0
            orig += [r32(k + off) for off in (0x8c, 0x90, 0x94, 0x98)] + [3 if t == 0 else teams.index(t) if t in teams else 4] \
                if k else [0] * 5
        self.check(f'{what}: the commanders\' strikes (+0x8c..+0x98) and teams (+0x8)', orig, list(out))
        log = (U32 * 5000)()
        n = p.probe_sg_log(log, 5000)
        self.check(f'{what}: the interface\'s setPoint (71) and AddMech (72) calls, F\'s network rosters (73-75)', self.ilog,
                   [tuple(log[5 * k:5 * k + 5]) for k in range(min(n, 1000))])
        if self.server is not None:
            self.compare_net(what)
        for k, t in enumerate(teams):
            words = (U32 * 600)()
            n = p.probe_sg_team_roster(k, words, 600)
            if not t:
                self.check(f'{what}: team {k} made', False, n >= 0)
                continue
            size, table = tp.s32(r32(t + 0xc)), r32(t + 0x10)
            self.check(f'{what}: team {k}\'s roster size (+0xc)', size, n)
            self.check(f'{what}: team {k}\'s roster (+0x10)', hex(table), hex(words[0]))
            if table and size > 0:
                self.check(f'{what}: team {k}\'s roster\'s part ids', list(struct.unpack(f'<{size}I', o.read(table, 4 * size))),
                           list(words[1:1 + size]))

    def compare_net(self, what):
        o, p, net = self.o, self.probe, self.net
        message, checked, log = ctypes.create_string_buffer(16), (I32 * 6)(), (U32 * 50)()
        n = p.probe_sg_net_state(message, checked, log, 50)
        self.check(f'{what}: the check-in message', o.read(self.message, 16).hex(), message.raw.hex())
        self.check(f'{what}: checkedIn (+0x39c)', list(struct.unpack('<6i', o.read(net + 0x39c, 24))), list(checked))
        self.check(f'{what}: the chat callback (+0x408) ScenarioChatCallback', o.r32(net + 0x408) == CHAT_CALLBACK, n >= 0)
        n = n if n >= 0 else -1 - n
        self.check(f'{what}: the network calls', self.netlog, [tuple(log[5 * k:5 * k + 5]) for k in range(n)])

    def compare_groups(self, what):
        """Each commander's groups: block, id, count, its movers, point and disbandOnNoPoint."""
        o, p = self.o, self.probe
        r32 = o.r32
        out = (U32 * 17)()
        for c in range(tp.s32(r32(NUM_COMMANDERS))):
            commander = r32(COMMANDER_TABLE + 4 * c)
            for g in range(MAX_GROUPS):
                a = r32(commander + 0xc + 4 * g) if commander else 0
                made = p.probe_sg_group(c, g, out)
                self.check(f'{what}: commander {c}\'s group {g} made', bool(a), bool(made))
                if not a:
                    continue
                n = tp.s32(r32(a + 8))
                orig = [a, r32(a + 4), r32(a + 8)] + [r32(a + 0xc + 4 * k) for k in range(max(0, min(n, 12)))]
                orig += [r32(a + 0x3c), r32(a + 0x40)]
                port = list(out[0:3]) + list(out[3:3 + max(0, min(n, 12))]) + [out[15], out[16]]
                if orig != port:
                    raise Fail(f'{what}: commander {c}\'s group {g} (block, id, count, movers, point, '
                               f'disbandOnNoPoint): original {[hex(v) for v in orig]}, port {[hex(v) for v in port]}')


def objective(k):
    return (f'[Objective{k}]', f'st Name = "Objective {k}"', f'ul Type = {k % 3}', f'f TimeLeft = {k * 10.5}',
            f'ul Status = {k % 2}', f'l Points = {k * 100}', f'f Radius = {k * 25.25}')


def mates(*ids):
    return 'l[12] Mates = ' + ', '.join(str(v) for v in ids + (0,) * (12 - len(ids)))


def runs(every):
    """(what, mission, edits, extra files[, (team, player, isServer) for a network game]): the first campaign mission
    (or with --all every mission F loads), then the cases: the objectives' keys, the commanders' strikes and groups,
    the Output block, a part held back, and network games."""
    setk, blocks = tp.setk, tp.blocks
    names = [m for m in sw.missions() if m not in se.BROKEN | tp.BROKEN] if every else ('mis0101',)
    out = [(m, m, (), ()) for m in names]
    for what, edits in (
            ('NumObjectives 0', (setk('Objectives', 'NumObjectives', 'ul NumObjectives = 0'),)),
            ('NumObjectives 4 of 3 blocks', (setk('Objectives', 'NumObjectives', 'ul NumObjectives = 4'),)),
            ('nine objectives', (setk('Objectives', 'NumObjectives', 'ul NumObjectives = 9'),
                                 blocks(*[line for k in range(3, 9) for line in objective(k)]))),
            ('[Objectives] TimeLeft 600', (setk('Objectives', 'TimeLeft', 'l TimeLeft = 600'),)),
            ('[Objectives] renamed', (('edit', 'Objectives', None),)),
            ('[Objective0] Points out, [Objective1] Radius 250.5', (('edit', 'Objective0', 'Points'),
                                                                     setk('Objective1', 'Radius', 'f Radius = 250.5'))),
            ('[Objective2] Name, Type, TimeLeft and Status out', tuple(('edit', 'Objective2', key) for key in (
                'Name', 'Type', 'TimeLeft', 'Status'))),
            ('[Objective1] renamed', (('edit', 'Objective1', None),)),
            ('the commanders\' strikes', (blocks('[Commander:0]', 'l NumSmallStrikes = 2', 'l NumLargeStrikes = 1',
                                                  'l NumCameraDrones = 3', '[Commander:1]', 'l NumSensorStrikes = 4'),)),
            ('an [Output] block', (blocks('[Output]', 'l Kind = 1'),)),
            ('[Commander0Group:0] Mates 18, 0, 20, -3, 19', (setk('Commander0Group:0', 'Mates', mates(18, 0, 20, -3, 19)),)),
            ('[Part19] held back (Exists 0)', (setk('Part19', 'Exists', 'l Exists = 0'),)),
            ('[Part18] and [Part20] held back', (setk('Part18', 'Exists', 'l Exists = 0'),
                                                 setk('Part20', 'Exists', 'l Exists = 0'))),
            ('a group for commander 0 from commander 1\'s', (blocks('[Commander0Group:1]', mates(1, 2, 9)),)),
            ('[Commander1Group:0] Mates out', (setk('Commander1Group:0', 'Mates', 'l Other = 1'),)),  # (edit's pattern misses l[12])
            ('[Commander1Group:2] renamed', (('edit', 'Commander1Group:2', None),))):
        out.append((f'mis0101, {what}', 'mis0101', edits, ()))
    split = setk('Objectives', 'NumInnerSphereObjectives', 'ul NumInnerSphereObjectives = 2')
    for (t, pl, s), edits, what in (
            ((0, 0, 1), (), ''), ((1, 3, 0), (), ''),
            ((0, 2, 1), (split, setk('Objectives', 'NumClanObjectives', 'ul NumClanObjectives = 1')), ', 2 and 1 objectives'),
            ((1, 1, 0), (split, setk('Objectives', 'NumClanObjectives', 'ul NumClanObjectives = 2')), ', 2 and 2 of 3')):
        out.append((f'mis0101, a network game (team {t}, player {pl}, {"the server" if s else "a client"}){what}',
                    'mis0101', edits, (), (t, pl, s)))
    return out


def main():
    every = '--all' in sys.argv
    if '--run' in sys.argv:
        try:
            tp.run_one(int(sys.argv[sys.argv.index('--run') + 1]), every, Finish, runs)
        except Fail as e:
            print(f'FAIL {e}')
            sys.exit(1)
        print('ok')
        return
    names = runs(every)

    def one(k):
        r = subprocess.run([sys.executable, '-I', __file__, '--run', str(k)] + (['--all'] if every else []),
                           capture_output=True, text=True, env=os.environ)
        return r.returncode, (r.stdout.strip().splitlines() or [r.stderr.strip()[-500:]])[-1]
    failed = []
    with ThreadPoolExecutor(max(1, min(6, (os.cpu_count() or 2) // 2))) as pool:
        for (what, *_), (code, line) in zip(names, pool.map(one, range(len(names)))):
            print(f'{what}: {line}', flush=True)
            if code != 0:
                failed.append(what)
    if failed:
        raise SystemExit(f'FAIL: {len(failed)} of {len(names)} runs: {failed}')
    print(f'Scenario::init section G: {len(names)} runs from 0x0072ff50 to init\'s end: the port matched the original')


if __name__ == '__main__':
    main()
