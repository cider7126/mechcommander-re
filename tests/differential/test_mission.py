"""Mission (MC1-187, docs/mission.md): the game's flow between logistics and the missions, against the original x86,
on test_missionres.py's world (the widgets' heaps, application and screen, the exe's strings).

    .venv/bin/python tests/differential/test_mission.py

Mission::init on a mission file and its campaign file (each block and key taken out in turn, the demo flag, the wait
time, no movies, a game segment, a lobby game whose setup fails or not), initAgain, SetupNextSegment, the small init,
destroy, run in each of its states (the logistics screen and its music, the network's messages, the mission over,
the movies and the CD drives, the movie windows and the game states that follow, the close), playScenario and
RunMission's frame length. After each call: what it returned, Mission's words, its movie and scenario names, the
globals it reads and writes, the application's callbacks, and the calls it made to what isn't ported, logged.

Stood in for the same way on both sides (logged): Logistics (made as the original's block, its init, screens,
campaign, briefing and teardown), the lobby's failed dialog, the network (setupLobbyGame, processReceiveList), the
CD check, GetSystemTime, GetDriveTypeA and PostMessageA. Left out here: StartScenario and EndScenario (they run a
whole mission: test_mission_run.py), run's state 11 past its first test (StartScenario) and state 20 (the features
screen: the bounds tests), state 7 past its first tests (the results screen: test_mission_run.py), the window
status (the interface's windows: the bounds tests).
"""
import ctypes
import os
import struct
import sys
from pathlib import Path

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_EIP

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import scratch  # noqa: E402
from heaps import s32  # noqa: E402
from netsession import make_manager  # noqa: E402
from original import finish  # noqa: E402
from test_missionres import Results  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, P = ctypes.c_int32, ctypes.c_void_p
PI32 = ctypes.POINTER(I32)
SIGNATURES = {
    'probe_ms_setup': ([], None), 'probe_ms_next_logistics': ([I32, I32, I32, ctypes.c_char_p], None),
    'probe_ms_results': ([I32, I32, I32], None), 'probe_ms_now': ([ctypes.c_char_p], None),
    'probe_ms_global': ([I32, I32], None), 'probe_ms_globals': ([PI32], I32), 'probe_ms_mission': ([PI32], I32),
    'probe_ms_names': ([I32, ctypes.c_char_p, I32], I32), 'probe_ms_log': ([PI32, I32], I32),
    'probe_ms_text': ([ctypes.c_char_p, I32], I32), 'probe_ms_clear_log': ([], None),
    'probe_ms_callbacks': ([PI32], I32), 'probe_ms_callback_set': ([I32], I32), 'probe_ms_closed': ([], I32),
    'probe_ms_call': ([I32, ctypes.c_char_p, I32], I32), 'probe_ms_clock': ([ctypes.c_uint32] * 3, None),
    'probe_ms_frame_length': ([], ctypes.c_uint32), 'probe_ms_scenario': ([I32, I32], None),
    'probe_ms_set': ([I32, I32], None), 'probe_ms_make_logistics': ([], None), 'probe_ms_free': ([], None),
}
# The original's functions.
MISSION_INIT, INIT_AGAIN, SETUP_SEGMENT, SMALL_INIT, DESTROY, RUN = (0x00729b90, 0x0072a7a0, 0x0072ab70, 0x0072ac20,
                                                                    0x0072ac80, 0x0072af00)
PLAY_SCENARIO, RUN_MISSION, UPDATE_MOUSE = 0x00729ae0, 0x00729b40, 0x006c88a0
LOG_INIT, LOG_DESTROY, LOG_CURRENT, LOG_SHOW = 0x006edcc0, 0x006f0d90, 0x006fc810, 0x006f1a20
LOBBY_CONNECTION, RECEIVE_LIST, CD_CHECK, KILL_GAME = 0x00750c00, 0x006065e0, 0x00758da0, 0x00758d50
START_MOVIE = 0x00614390
LOBBY_DIALOG, LOBBY_DIALOG_END = 0x0072a319, 0x0072a3c7  # after cLoadString; ReusableDialog::activate's return
GET_SYSTEM_TIME, GET_DRIVE_TYPE, POST_MESSAGE = 0x0077a0f8, 0x0077a0ec, 0x0077a298
MISSION_GLOBAL, LOG_PTR, FRAME_LENGTH = 0x008087a8, 0x00808634, 0x00794730
STOP_TIME, PREV_START, COUNTS = 0x007a9e68, 0x007ab0d8, 0x007aa7c8
SCENARIO, APPLICATION = 0x00809404, 0x007aae80
# probe_ms_global's order: the original's address (or a key for the network's, the application's).
GLOBALS = [0x0080865c, 'mplayer', 0x00808794, 0x00808790, 0x007ab15c, 0x00808798, 0x0080879c, 0x008087a4,
           0x00809408, 0x007bbbcc, 0x007ab0e4, 0x007ab204, 0x007ab294, 0x008087ac, 0x007ab200, 0x008087a0,
           0x0080a850, 'components', 0x0080878c, 0x007a9e0c, 'session', 'held', 0x00807fe8, 'smacker_window',
           'smacker_movie']
NAMES = ['Solo', 'MPlayer', 'gameOver', 'nextGameState', 'globalGameSegment', 'InDemo', 'cheatsOn', 'lastScenario',
         'scenarioResult', 'keepScreenBlack', 'gFullScreen', 'escapedSmackerMovie', 'movieOver',
         'playingLogisticsMusic', 'featureScreenDone', 'featureMusicPlaying', 'launchedFromLobby',
         'MasterComponentList', 'EventsToMissionResultsScreen', 'isMPlayerGame', 'MPlayer +4', 'MPlayer +0x3d0',
         'CurPlanet', 'application +0xaec', 'application +0xaf0']
POINTERS = {1, 17, 20, 23, 24}
WORDS = ['state', 'NumMovies', 'SmackerMovieId', 'NumScenarios', 'ScenarioId', 'HeapSize', '+0x34', 'WaitTime',
         '+0x3c', 'over', 'results screen', 'its callback', 'its heap', 'its file', 'its logistics', 'globalLogPtr',
         'logistics showing', 'logistics on its main screen', 'logistics +0xc', 'logistics +0x224']
NOW = (2026, 12, 2, 8, 14, 5, 9, 250)


def fit(blocks):
    """A FIT file: blocks is [(name, [(type, key, value)])]."""
    lines = ['FITini']
    for name, keys in blocks:
        lines.append(f'[{name}]')
        lines += [f'{t} {k} = "{v}"' if t == 'st' else f'{t} {k} = {v}' for t, k, v in keys]
    return ('\r\n'.join(lines + ['FITend', '']) + '\r\n').encode('latin-1')


def campaign(movies=3, scenarios=4, in_demo=True, wait=True, segments=((0, 1, 2, 10), (11, 2, 1, 3)), last=True,
             heap=0x20000, drop=None):
    """The campaign file Mission::init reads after the mission file's CampaignFile. drop: a block or (block, key)."""
    movie_keys = [('ul', 'NumMovies', movies)] + ([('b', 'InDemo', 'TRUE')] if in_demo else [])
    movie_keys += [('st', f'Movie{k}', f'movie{k}x') for k in range(movies)] + ([('f', 'WaitTime', 37.5)] if wait else [])
    scen = [('ul', 'NumScenarios', scenarios)] + ([('ul', 'LastScenario', scenarios - 1)] if last else [])
    scen += [('st', f'Scenario{k}', f'mis{k:02d}scn') for k in range(scenarios)]
    blocks = [('HeapInfo', [('ul', 'HeapSize', heap)]), ('Movies', movie_keys), ('Scenarios', scen)]
    for k, (state, movie, scenario, nxt) in enumerate(segments):
        blocks.append((f'GameSegment{k}', [('ul', 'GameState', state), ('ul', 'SmackerMovieId', movie),
                                           ('ul', 'ScenarioId', scenario), ('ul', 'NextGameState', nxt)]))
    return dropped(blocks, drop)


def mission_file(campaigns=1, drop=None):
    blocks = [('Control', [('ul', 'NumCampaigns', campaigns)]),
              ('Campaign0', [('st', 'CampaignFile', 'data\\missions\\camp.fit')])]
    return dropped(blocks, drop)


def dropped(blocks, drop):
    if isinstance(drop, str):
        blocks = [b for b in blocks if b[0] != drop]
    elif drop:
        blocks = [(n, [k for k in keys if (n, k[1]) != drop]) for n, keys in blocks]
    return fit(blocks)


def file_time(st):
    """Win32's SystemTimeToFileTime: None for an invalid date."""
    import datetime
    y, mo, _, d, h, mi, s, ms = st
    try:
        t = datetime.datetime(y, mo, d, h, mi, s, ms * 1000)
    except ValueError:
        return None
    if ms > 999:
        return None
    delta = t - datetime.datetime(1601, 1, 1)
    return (delta.days * 86400 + delta.seconds) * 10_000_000 + delta.microseconds * 10


class MissionTest(Results):
    def __init__(self):
        super().__init__()
        self.mission_stubs()

    def mission_stubs(self):
        p, o = self.probe, self.o
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        if not hasattr(self, 'folder'):
            self.folder = scratch('test_mission')
        (self.folder / 'data' / 'missions').mkdir(parents=True, exist_ok=True)
        self.netblock = o.alloc(0x1000)
        o.write(self.netblock, bytes(0x1000))
        self.manager = make_manager(o)
        o.u32(self.manager + 0xb0, 0x10)  # (connectionType: setupLobbyGame reads no player list)
        self.mblock = o.alloc(0x48)
        self.mlog, self.mtext, self.closes = [], [], 0
        self.next = (0, 0, 0, b'')
        self.lobby, self.bridge, self.drive = 0, 0, 0
        self.calls = 0

        def log(*v):
            self.mlog.extend(s32(x) for x in v)

        # Logistics: the original's block is its own (operator new and the inline constructor); its init stand-in
        # gives it the test's screens, mission and network name.
        screen_vt = o.alloc(0x200)
        self.showing = {}
        o.stub_import(screen_vt + 0x104, lambda o_: (log(20), self.showing.get(o_.ecx, 0))[1], 0)
        o.stub_import(screen_vt + 0xfc, lambda o_: log(21, o_.arg(0)), 4)
        self.screens = [o.alloc(0x10), o.alloc(0x10)]
        for s in self.screens:
            o.u32(s, screen_vt)
        self.net_name = o.alloc(0x20)

        def log_init(o_):
            log(1)
            showing, on_main, mission, net = self.next
            a, b = self.screens
            self.showing[a] = self.showing[b] = showing
            o_.u32(o_.ecx + 0x4b4, a)
            o_.u32(o_.ecx + 0x4cc, a if on_main else b)
            o_.u32(o_.ecx + 0xc, u(mission))
            o_.u32(o_.ecx + 0x224, 0)
            o_.write(self.net_name, net + b'\0')
            o_.u32(o_.ecx + 0x1904, self.net_name)
            for off in (0x18c4, 0x18d4, 0x18e4):  # (the inline constructor's lists, empty)
                o_.write(o_.ecx + off, bytes(0x10))
            return 0
        o.stub_function(LOG_INIT, log_init, 0)
        o.stub_function(LOG_DESTROY, lambda o_: log(4), 0)
        o.stub_function(LOG_CURRENT, lambda o_: log(2), 0)
        o.stub_function(LOG_SHOW, lambda o_: log(3, o_.arg(0), o_.arg(1)), 8)
        o.stub_function(LOBBY_CONNECTION, lambda o_: (log(12), self.lobby)[1], 8)  # SetupLobbyConnection (N5)
        o.stub_function(RECEIVE_LIST, lambda o_: log(16), 0)
        o.stub_function(CD_CHECK, lambda o_: log(14, o_.arg(0), o_.arg(1)), 0)
        o.stub_function(KILL_GAME, lambda o_: log(15), 0)
        o.stub_function(START_MOVIE, lambda o_: -0x22222ffe, 16)  # (no movie on either side: SmackOpen fails)

        def lobby_dialog(uc, address, size, ud):
            log(8)
            self.mtext.append(self.cstr_at(uc.reg_read(UC_X86_REG_EBP) - 0x204))
            uc.reg_write(UC_X86_REG_EIP, LOBBY_DIALOG_END)
        o.uc.hook_add(UC_HOOK_CODE, lobby_dialog, begin=LOBBY_DIALOG, end=LOBBY_DIALOG)

        def system_time(o_):
            o_.write(o_.arg(0), struct.pack('<8H', *NOW))
            return 0
        o.stub_import(GET_SYSTEM_TIME, system_time, 4)
        p.probe_ms_now(struct.pack('<8H', *NOW))

        def drive_type(o_):
            root = o_.read(o_.arg(0), 3)
            log(19, *root)
            return 5 if root[0] == self.drive else 3
        o.stub_import(GET_DRIVE_TYPE, drive_type, 4)

        def post(o_):
            self.closes += o_.arg(1) == 0x10
            return 1
        o.stub_import(POST_MESSAGE, post, 16)

    # --- both sides ---
    def ms_start(self):
        o, p = self.o, self.probe
        o.write(self.mblock, bytes(0x48))
        o.u32(self.mblock + 0x3c, 1)
        o.u32(MISSION_GLOBAL, self.mblock)
        p.probe_ms_setup()
        o.u32(SCENARIO, 0)
        p.probe_ms_scenario(0, 0)
        self.mlog, self.mtext = [], []
        for k in range(len(GLOBALS)):
            self.put_global(k, 0)
        self.put_global(17, 1)  # (the parts list there: init skips GameSys)

    def fake_scenario(self, noise):
        a = self.o.alloc(0x300)
        self.o.write(a, bytes(0x300))
        self.o.u32(a + 0x29c, u(noise))
        return a

    def put_global(self, k, v):
        o, a = self.o, GLOBALS[k]
        app = o.r32(APPLICATION)
        if a == 'mplayer':
            o.u32(0x007a9e2c, self.netblock if v else 0)
        elif a == 'components':
            o.u32(0x007dd054, self.netblock if v else 0)
        elif a == 'session':
            o.u32(self.netblock + 4, self.manager if v else 0)
        elif a == 'held':
            o.u32(self.netblock + 0x3d0, u(v))
        elif a == 'smacker_window':
            o.u32(app + 0xaec, self.netblock if v else 0)
        elif a == 'smacker_movie':
            o.u32(app + 0xaf0, self.netblock if v else 0)
        else:
            o.u32(a, u(v))
        self.probe.probe_ms_global(k, v)

    def next_logistics(self, showing, on_main, mission, net=b'netmis'):
        self.next = (showing, on_main, mission, net)
        self.probe.probe_ms_next_logistics(showing, on_main, mission, net)

    def ms_results(self, lobby, bridge, drive):
        self.lobby, self.bridge, self.drive = lobby, bridge, drive
        self.probe.probe_ms_results(lobby, bridge, drive)

    def ms_set(self, k, v):
        off = (0, 0x14, 0x20, 0x44, 0x38)[k]
        self.o.u32(self.mblock + off, u(v))
        self.probe.probe_ms_set(k, v)

    def ms_write(self, name, data):
        (self.folder / 'data' / 'missions' / f'{name}.fit').write_bytes(data)

    def ms_remove(self, name):
        path = self.folder / 'data' / 'missions' / f'{name}.fit'
        if path.exists():
            path.unlink()

    def ms_call(self, which, name='', segment=0, what=''):
        o, p = self.o, self.probe
        m = self.mblock
        if which in (0, 1):
            a = s32(o.call((MISSION_INIT, INIT_AGAIN)[which], ecx=m, stack_args=(self.cstr(name),)))
        elif which == 2:
            a = s32(o.call(SETUP_SEGMENT, ecx=m, stack_args=(u(segment),)))
        elif which in (3, 4, 5):
            a = s32(o.call((SMALL_INIT, DESTROY, RUN)[which - 3], ecx=m))
            a = a if which != 4 else 0
        else:
            o.call((PLAY_SCENARIO, RUN_MISSION)[which - 6])
            a = 0
        c = p.probe_ms_call(which, name.encode(), segment)
        if which == 4:
            c = 0
        self.ms_compare(what, a, c)

    def orig_words(self):
        o, m = self.o, self.mblock
        r = lambda off: s32(o.r32(m + off))  # noqa: E731
        log = o.r32(m + 0x40)
        words = [r(0), r(0x10), r(0x14), r(0x1c), r(0x20), r(0x28), r(0x34), r(0x38), r(0x3c), r(0x44)]
        words += [int(o.r32(m + off) != 0) for off in (8, 0xc, 0x2c, 0x30, 0x40)]
        words.append(int(o.r32(LOG_PTR) == log))
        if log:
            words += [self.showing.get(o.r32(log + 0x4b4), 0), int(o.r32(log + 0x4b4) == o.r32(log + 0x4cc)),
                      s32(o.r32(log + 0xc)), s32(o.r32(log + 0x224))]
        else:
            words += [0, 0, 0, 0]
        return words

    def orig_names(self, which):
        o, m = self.o, self.mblock
        n, table = o.r32(m + (0x1c if which else 0x10)), o.r32(m + (0x24 if which else 0x18))
        if not table:
            return ''
        return ''.join((self.cstr_at(o.r32(table + 4 * k)) if o.r32(table + 4 * k) else '(null)') + '|'
                       for k in range(n))

    def orig_globals(self):
        o = self.o
        app = o.r32(APPLICATION)
        out = []
        for k, a in enumerate(GLOBALS):
            if a == 'mplayer':
                v = o.r32(0x007a9e2c)
            elif a == 'components':
                v = o.r32(0x007dd054)
            elif a == 'session':
                v = o.r32(self.netblock + 4)
            elif a == 'held':
                v = o.r32(self.netblock + 0x3d0)
            elif a == 'smacker_window':
                v = o.r32(app + 0xaec)
            elif a == 'smacker_movie':
                v = o.r32(app + 0xaf0)
            else:
                v = o.r32(a)
            out.append(int(v != 0) if k in POINTERS else s32(v))
        return out

    def orig_callbacks(self):
        o = self.o
        app = o.r32(APPLICATION)
        n = s32(o.r32(app + 0x910))
        names = {RUN_MISSION: 1, PLAY_SCENARIO: 2, UPDATE_MOUSE: 3}
        return [names.get(o.r32(o.r32(app + 0x914 + 4 * k) + 4), 0) for k in range(n)]

    def ms_compare(self, what, a, c):
        p = self.probe
        if a != c:
            raise Fail(f'{what}: returned: original {a:#x}, port {c:#x}')
        buf = (I32 * 64)()
        n = p.probe_ms_mission(buf)
        orig = self.orig_words()
        for k in range(n):
            if orig[k] != buf[k]:
                raise Fail(f'{what}: Mission\'s {WORDS[k]}: original {orig[k]:#x}, port {buf[k]:#x}')
        for which in (0, 1):
            s = ctypes.create_string_buffer(0x1000)
            if p.probe_ms_names(which, s, 0x1000) < 0:
                continue  # (the port's tables let go with initAgain's old heap: docs/fixes.md)
            mine = s.value.decode('latin-1')
            if mine != self.orig_names(which):
                raise Fail(f'{what}: the {("movies", "scenarios")[which]}: original {self.orig_names(which)!r}, '
                           f'port {mine!r}')
        n = p.probe_ms_globals(buf)
        orig = self.orig_globals()
        for k in range(n):
            if orig[k] != buf[k]:
                raise Fail(f'{what}: {NAMES[k]}: original {orig[k]:#x}, port {buf[k]:#x}')
        n = p.probe_ms_callbacks(buf)
        if list(buf[:n]) != self.orig_callbacks():
            raise Fail(f'{what}: the callbacks: original {self.orig_callbacks()}, port {list(buf[:n])}')
        big = (I32 * 4096)()
        n = p.probe_ms_log(big, 4096)
        if list(big[:n]) != self.mlog:
            raise Fail(f'{what}: the calls: original {self.mlog}, port {list(big[:n])}')
        s = ctypes.create_string_buffer(0x1000)
        p.probe_ms_text(s, 0x1000)
        orig = ''.join(t + '|' for t in self.mtext)
        if s.value.decode('latin-1') != orig:
            raise Fail(f'{what}: the names given: original {orig!r}, port {s.value!r}')
        closes = p.probe_ms_closed()
        if closes != self.closes:
            raise Fail(f'{what}: WM_CLOSE posted: original {self.closes}, port {closes}')
        self.closes = 0
        self.mlog, self.mtext = [], []
        p.probe_ms_clear_log()
        self.calls += 1

    def ms_end(self, what):
        """destroy on both sides (its file, heap, callbacks and logistics let go), then compared."""
        self.ms_call(4, what=f'{what}: destroy')
        self.o.u32(MISSION_GLOBAL, 0)
        self.probe.probe_ms_free()


def init_cases(t):
    cases = [('the campaign', mission_file(), campaign())]
    for drop in ('Control', ('Control', 'NumCampaigns'), 'Campaign0', ('Campaign0', 'CampaignFile')):
        cases.append((f'the mission file without {drop}', mission_file(drop=drop), campaign()))
    for drop in ('HeapInfo', ('HeapInfo', 'HeapSize'), 'Movies', ('Movies', 'NumMovies'), ('Movies', 'Movie1'),
                 'Scenarios', ('Scenarios', 'NumScenarios'), ('Scenarios', 'LastScenario'),
                 ('Scenarios', 'Scenario2'), 'GameSegment0', ('GameSegment0', 'GameState'),
                 ('GameSegment0', 'SmackerMovieId'), ('GameSegment0', 'ScenarioId'),
                 ('GameSegment0', 'NextGameState')):
        cases.append((f'the campaign without {drop}', mission_file(), campaign(drop=drop)))
    cases += [('no demo flag', mission_file(), campaign(in_demo=False)),
              ('no wait time', mission_file(), campaign(wait=False)),
              ('no movies', mission_file(), campaign(movies=0)),
              ('no scenarios', mission_file(), campaign(scenarios=0, last=True)),
              ('no campaign file', mission_file(), None),
              ('no mission file', None, campaign())]
    for what, mfile, cfile in cases:
        t.ms_start()
        t.next_logistics(0, 1, 3)
        t.ms_remove('msn'), t.ms_remove('camp')
        if mfile:
            t.ms_write('msn', mfile)
        if cfile:
            t.ms_write('camp', cfile)
        t.ms_call(0, 'msn', what=f'init: {what}')
        t.ms_end(what)
    # A lobby game: its setup failing (the dialog) or not.
    for lobby in (0, 1):
        t.ms_start()
        t.next_logistics(1, 0, 0)
        t.ms_write('msn', mission_file()), t.ms_write('camp', campaign())
        t.put_global(16, 1)
        t.put_global(1, 1)
        t.put_global(20, 1)
        t.ms_results(lobby, 0, 0)
        t.ms_call(0, 'msn', what=f'init: a lobby game, its setup returning {lobby}')
        t.put_global(1, 0)
        t.put_global(20, 0)
        t.ms_end(f'the lobby game {lobby}')
    t.ms_results(0, 0, 0)
    # A game segment: the campaign file named directly, its segment read.
    for seg, drop in ((1, None), (1, 'HeapInfo'), (1, ('Movies', 'Movie2')), (1, ('Scenarios', 'NumScenarios')),
                      (2, None), (1, ('Movies', 'NumMovies'))):
        t.ms_start()
        t.put_global(4, seg)
        t.ms_write('seg', campaign(drop=drop, movies=0 if drop == ('Movies', 'NumMovies') else 3))
        t.ms_call(0, 'seg', what=f'init: game segment {seg} without {drop}')
        t.ms_end(f'segment {seg}')


def again_cases(t):
    for drop in (None, 'HeapInfo', ('Movies', 'NumMovies'), ('Movies', 'Movie0'), ('Movies', 'WaitTime'),
                 'Scenarios', ('Scenarios', 'LastScenario'), ('Scenarios', 'Scenario3')):
        t.ms_start()
        t.next_logistics(0, 1, 2)
        t.ms_write('msn', mission_file()), t.ms_write('camp', campaign())
        t.ms_call(0, 'msn', what='initAgain\'s init')
        t.ms_write('camp2', campaign(movies=2, scenarios=6, heap=0x18000, drop=drop))
        t.ms_call(1, 'camp2', what=f'initAgain without {drop}')
        t.ms_call(2, segment=1, what='a segment after initAgain')
        t.ms_end(f'initAgain {drop}')
    t.ms_start()
    t.next_logistics(0, 1, 2)
    t.ms_write('msn', mission_file()), t.ms_write('camp', campaign())
    t.ms_call(0, 'msn', what='initAgain\'s init')
    t.ms_write('camp2', campaign(movies=0))
    t.ms_call(1, 'camp2', what='initAgain with no movies')
    t.ms_remove('camp2')
    t.ms_call(1, 'camp2', what='initAgain with no file')
    for seg in (0, 1, 2, 7):
        for g in (0, 1):
            t.put_global(4, g)
            t.ms_call(2, segment=seg, what=f'SetupNextSegment({seg}), globalGameSegment {g}')
    t.put_global(4, 0)
    t.ms_end('SetupNextSegment')


def run_cases(t):
    def loaded(showing=0, on_main=1, mission=2):
        t.ms_start()
        t.next_logistics(showing, on_main, mission)
        t.ms_write('msn', mission_file()), t.ms_write('camp', campaign())
        t.ms_call(0, 'msn', what='run\'s init')

    # State 0: the movie, the next state, the full screen off.
    for movie, nxt, seg in ((-1, 0, 0), (1, 10, 0), (1, 3, 0), (1, 3, 1)):
        loaded()
        t.ms_set(0, 0), t.ms_set(1, movie)
        t.put_global(3, nxt), t.put_global(4, seg)
        t.ms_call(5, what=f'run 0: movie {movie}, next {nxt}, segment {seg}')
        t.put_global(4, 0)
        t.ms_end('run 0')
    # State 3: the logistics screen showing or not, on its main screen or not, the music, the network.
    for showing in (0, 1):
        for on_main in (0, 1):
            for music in (0, 1, 2):
                for net in (0, 1):
                    loaded(showing, on_main)
                    t.ms_set(0, 3)
                    t.put_global(13, music), t.put_global(1, net), t.put_global(11, 1), t.put_global(12, 1)
                    t.ms_call(5, what=f'run 3: showing {showing}, main {on_main}, music {music}, network {net}')
                    t.put_global(1, 0)
                    t.ms_end('run 3')
    t.ms_start()  # (no logistics)
    t.ms_set(0, 3)
    t.put_global(1, 1)
    t.ms_call(5, what='run 3 with no logistics')
    t.put_global(1, 0)
    t.ms_end('run 3 none')
    # State 6: the network's messages.
    for net, session in ((0, 0), (1, 0), (1, 1)):
        t.ms_start()
        t.ms_set(0, 6)
        t.put_global(1, net), t.put_global(20, session)
        t.ms_call(5, what=f'run 6: network {net}, session {session}')
        t.put_global(1, 0), t.put_global(20, 0)
        t.ms_end('run 6')
    # State 7's first tests (no result, not over; the scenario's noise).
    for result, over, noise in ((0, 0, 0), (0, 0, 1), (3, 0, 1), (0, 1, 1)):
        t.ms_start()
        t.ms_set(0, 7), t.ms_set(3, over)
        t.put_global(8, result)
        t.o.u32(SCENARIO, t.fake_scenario(noise))
        t.probe.probe_ms_scenario(1, noise)
        t.ms_call(5, what=f'run 7: result {result}, over {over}, noise {noise}')
        t.o.u32(SCENARIO, 0)
        t.probe.probe_ms_scenario(0, 0)
        t.ms_end('run 7')
    # State 10: the movie (none on the disc here: the CD drives looked through for movie 1), or escaped.
    for movie in (-1, 0, 1, 2):
        for drive in (0, ord('E'), ord('Z')):
            loaded()
            t.ms_results(0, 0, drive)
            t.ms_set(0, 10), t.ms_set(1, movie)
            t.ms_call(5, what=f'run 10: movie {movie}, CD drive {drive}')
            t.ms_end('run 10')
    t.ms_results(0, 0, 0)
    for over, seg in ((0, 0), (1, 0), (0, 1)):
        loaded()
        t.ms_set(0, 10), t.ms_set(1, 2)
        t.put_global(11, 1), t.put_global(2, over), t.put_global(4, seg)
        t.ms_call(5, what=f'run 10 escaped: game over {over}, segment {seg}')
        t.put_global(4, 0)
        t.ms_end('run 10 escaped')
    # State 11's first test.
    t.ms_start()
    t.ms_set(0, 11), t.ms_set(2, -1)
    t.ms_call(5, what='run 11: no scenario')
    t.ms_end('run 11')
    # States 8 and 13: the movie windows, the next state, the movie counts, the demo, game over.
    for state in (8, 13):
        for window in (0, 1):
            for nxt in (10, 3):
                for movie in (0, 1, 2, 3, 4, 5):
                    for demo, over in ((0, 0), (1, 0), (0, 1)):
                        loaded()
                        t.ms_set(0, state), t.ms_set(1, movie)
                        t.put_global(23 if state == 8 else 24, window)
                        t.put_global(3, nxt), t.put_global(5, demo), t.put_global(2, over)
                        t.ms_call(5, what=f'run {state}: window {window}, next {nxt}, movie {movie}, demo {demo}, '
                                       f'over {over}')
                        t.put_global(23, 0), t.put_global(24, 0)
                        t.ms_end(f'run {state}')
    # State 16 and the ones run does nothing in.
    for state in (16, 1, 2, 4, 5, 9, 12, 14, 15, 17, 18, 19, 21, 0x7fffffff, -1):
        t.ms_start()
        t.ms_set(0, state)
        t.put_global(9, 1)
        t.ms_call(5, what=f'run {state}')
        t.ms_end(f'run {state}')


def play_cases(t):
    t.ms_start()
    t.ms_call(6, what='playScenario with no scenario')
    for stop, prev, counts in ((1000, 400, 300), (5, 0xfffffff0, 7), (0, 0, 1), (0x80000000, 0, 0x7fffffff),
                               (123456789, 23456789, 0xfffffffe)):
        t.o.u32(STOP_TIME, stop), t.o.u32(STOP_TIME + 4, 0x55)
        t.o.u32(PREV_START, prev), t.o.u32(PREV_START + 4, 0x66)
        t.o.u32(COUNTS, counts), t.o.u32(COUNTS + 4, 0x77)
        t.probe.probe_ms_clock(stop, prev, counts)
        t.ms_set(0, 1)
        t.ms_call(7, what=f'RunMission: {stop}, {prev}, {counts}')
        a, c = t.o.r32(FRAME_LENGTH), t.probe.probe_ms_frame_length()
        if a != c:
            raise Fail(f'RunMission ({stop}, {prev}, {counts}): frameLength: original {a:#x}, port {c:#x}')
    t.ms_end('RunMission')


def small_cases(t):
    t.ms_start()
    t.ms_call(3, what='the small init')
    t.ms_call(3, what='the small init again (its callback kept)')
    t.ms_call(4, what='destroy')
    t.ms_call(4, what='destroy again')
    t.ms_end('the small init')


def main():
    t = MissionTest()
    try:
        small_cases(t)
        init_cases(t)
        again_cases(t)
        run_cases(t)
        play_cases(t)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'OK: Mission\'s init, initAgain, SetupNextSegment, destroy, run, playScenario and RunMission, '
                 f'{t.calls} calls against the original')


if __name__ == '__main__':
    os.environ.setdefault('SDL_AUDIO_DRIVER', 'dummy')
    main()
