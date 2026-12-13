"""The front end's solo menus (logistics/logmain.cpp, docs/logistics.md, M1) against the original x86 running the real
functions: ShowPreferences, CancelPrefs, WritePrefs, ReplayCinema, ReturnToGame, GameOverMan, Cancel, DoExit, CheckExit,
the two CD testers (and the never-called ReplayCDTester), the three volume sliders' and the brightness slider's events, the
three difficulty toggles and PrefScreenHandleEvent.

    .venv/bin/python tests/differential/test_logistics_menu.py [rounds] [seed]

Each of `rounds` (default 30) rounds sets the world at random (the options and the volumes, the screens' states, the
Logistics' fields, a multiplayer game or none, the CD in a drive or not, the registry's version check) and makes 40
random calls. After each: every call the functions made (the screens' switches, the registry check and write, the
music, the pilot's speech, the sample, the brightness, the exit, the window's message), the state they changed (the
options, the saved options, the volumes, the sliders and the difficulty buttons, the screens shown, the dialog and its
buttons' routines, nextGameState and the mission's state), the dialog and the screens as the dialogs' test compares them,
and WritePrefs' prefs.cfg byte for byte.

What the port stands in for (docs/fixes.md): the original's registry check, the sound, the screens' switches
(Logistics::setUpMainScreen and the others), destroyMultiplayer, leaveSession, killTheGame, the brightness and
PostMessageA are logged stubs on the original, and logged hooks on the port; the original's drive scan sees a CD drive
holding gtiles90.pak exactly when the game's folder has it (FIX (A): docs/fixes.md, NewCampaign). The tool buttons are
the original's own, drawn by its own draw: the test compares their states, not their pixels.
"""
import ctypes
import os
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_logistics_dialogs as td  # noqa: E402
import test_logistics_screens as ts  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from test_logistics_panes import LOBJECT  # noqa: E402
from winfiles import Files, IMPORTS  # noqa: E402

I32 = ctypes.c_int32
S = ctypes.c_char_p

LOGISTICS, APPLICATION, SOUND, MISSION = 0x00808634, 0x007aae80, 0x00809454, 0x008087a8
G_ONLY45, G_USE90, G_DIFFICULTY, G_FULL, G_F16, G_F32 = 0x007d870c, 0x007d8708, 0x007a5510, 0x007ab0e4, 0x0080a874, 0x0080a870
G_LOADING, G_WHACK, G_MPLAYER, G_LOBBY, G_NEXT = 0x00808660, 0x00808664, 0x007a9e2c, 0x0080a850, 0x00808790
GET_DRIVE_TYPE, POST_MESSAGE, FILE_EXISTS, WINDOW = 0x0077a0ec, 0x0077a298, 0x00645340, 0x006147c0
CHECK_REGISTRY, WRITE_REGISTRY = 0x00700840, 0x00700950
SET_UP = {10: 0x006f3780, 11: 0x006f43f0, 12: 0x006f3dc0, 13: 0x006f1a80}
KILL, DESTROY_MP, LEAVE = 0x00758d50, 0x006f0b60, 0x00608fc0
STOP_MUSIC, PLAY_MUSIC, SPEECH, SAMPLE, GAMMA = 0x0073ac10, 0x0073a2e0, 0x0073adc0, 0x0073a6f0, 0x00614da0
FUNCTIONS = {
    901: 0x007021f0, 902: 0x00702670, 903: 0x007026f0, 904: 0x00702890, 905: 0x00702bd0, 906: 0x00702c20, 907: 0x00703650,
    908: 0x00706290, 909: 0x007062d0, 910: 0x00700820, 911: 0x00700830, 912: 0x00702880, 913: 0x00706090, 914: 0x007060b0,
    915: 0x007060f0, 916: 0x00706130, 917: 0x00706170, 918: 0x007061d0, 919: 0x00706230, 920: 0x00706080,
}
NAMES = {901: 'ShowPreferences', 902: 'CancelPrefs', 903: 'WritePrefs', 904: 'ReplayCinema', 905: 'ReturnToGame',
         906: 'GameOverMan', 907: 'Cancel', 908: 'DoExit', 909: 'CheckExit', 910: 'PrefCampaignCDTester',
         911: 'CineCampaignCDTester', 912: 'ReplayCDTester', 913: 'SlideScreenBrightness', 914: 'SlideMusicVolume',
         915: 'SlideRadioVolume', 916: 'SlideFXVolume', 917: 'EasyToggle', 918: 'RegularToggle', 919: 'HardToggle',
         920: 'PrefScreenHandleEvent'}
SIGS = {
    'probe_mn_world': ([S, I32, I32], I32), 'probe_mn_set': ([I32, I32, I32], None), 'probe_mn_call': ([I32, I32, I32], None),
    'probe_mn_log': ([ctypes.POINTER(I32)], I32), 'probe_mn_dump': ([ctypes.POINTER(I32)], I32),
}
FIT = '''FITini

[Elements]
l numElements = 11

[Element0]
l ElementType = 0
l Left = 0
l Top = 0
l Width = 200
l Height = 150
st NormalArt = "g_bg.tga"
b UseBackPalette = F
'''


def prefs_fit():
    """The preferences screen as the game's prefScreen.fit lays it out (11 elements: the background, OK and cancel, the
    four sliders, a picture and the three difficulty tool buttons), with this test's pictures."""
    lines = ['FITini', '', '[Elements]', 'l numElements = 11', '']

    def element(n, kind, left, top, w, h, extra):
        lines.extend([f'[Element{n}]', f'l ElementType = {kind}', f'l Left = {left}', f'l Top = {top}', f'l Width = {w}',
                      f'l Height = {h}'] + extra + [''])

    button = lambda cb: ['st NormalArt = "g_up.tga"', 'st GreyArt = "g_gr.tga"', 'st OverArt = "g_ov.tga"',  # noqa: E731
                         'st PressArt = "g_dn.tga"', 'l OverSFX = 16', 'l PressSFX = 15', f'l Callback = {cb}']
    check = lambda cb: ['st NormalArt = "NONE"', 'st GreyArt = "NONE"', 'st OverArt = "NONE"', 'st PressArt = "g_dn.tga"',  # noqa: E731
                        'l OverSFX = -1', 'l PressSFX = 16', f'l Callback = {cb}']
    slide = lambda hi, cb: ['st NormalArt = "g_up.tga"', 'l MinValue = 0', f'l MaxValue = {hi}', f'l Callback = {cb}']  # noqa: E731
    element(0, 0, 0, 0, 200, 150, ['st NormalArt = "g_bg.tga"', 'b UseBackPalette = F'])
    element(1, 1, 100, 100, 40, 20, button(36))
    element(2, 1, 100, 60, 40, 20, button(35))
    element(3, 9, 20, 20, 96, 8, slide(3, 26))
    element(4, 9, 20, 40, 96, 8, slide(127, 27))
    element(5, 9, 20, 60, 96, 8, slide(127, 28))
    element(6, 9, 20, 80, 96, 8, slide(127, 29))
    element(7, 6, 5, 5, 120, 90, ['st NormalArt = "g_bg2.tga"', 'l OverSFX = -1', 'l PressSFX = -1'])
    element(8, 10, 10, 100, 7, 7, check(41))
    element(9, 10, 10, 110, 7, 7, check(42))
    element(10, 10, 10, 120, 7, 7, check(43))
    lines.append('FITend')
    return '\r\n'.join(lines) + '\r\n'


def split(log):
    """The calls in order, and the window's posted messages (the port drains them after the call) apart."""
    calls, posts, k = [], [], 0
    sizes = {10: 2, 11: 2, 12: 2, 13: 2, 21: 3, 22: 3, 23: 2, 24: 2, 25: 4}
    while k < len(log):
        n = sizes.get(log[k], 1)
        (posts if log[k] == 25 else calls).append(tuple(log[k:k + n]))
        k += n
    return calls, posts


class Menu(ts.Screens):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for addr in FUNCTIONS.values():  # the originals run, not the screens test's logging stubs
            o.stubs.pop(addr, None)
        files = Files(o)
        for name, fn in (('CreateFileA', files.create), ('GetFileSize', files.size), ('SetFilePointer', files.seek),
                         ('ReadFile', files.read), ('CloseHandle', files.close), ('WriteFile', files.write),
                         ('GetFileAttributesA', files.attributes), ('DeleteFileA', files.delete)):
            slot, pops = IMPORTS[name]
            o.stub_import(slot, fn, pops)
        art = Path(self.art_dir.name)
        made = random.Random(266)
        for name in ('bh_cancl', 'bg_cancl'):
            td.tga(art / f'{name}.tga', 0x3f, 0xe, made)
        (art / 'prefs.fit').write_bytes(prefs_fit().encode('latin-1'))
        self.mlog = []
        self.in_op = False
        self.disc = 0
        self.drive = 0
        self.registry = 1
        self.snd = o.alloc(0x400)
        self.mis = o.alloc(0x100)
        self.player = o.alloc(0x10)
        o.write(self.snd, bytes(0x400))
        o.write(self.mis, bytes(0x100))
        o.u32(SOUND, self.snd)
        o.u32(MISSION, self.mis)
        self.event = o.alloc(0x28)

        def logged(code, n=0):
            def fn(o_):
                self.mlog.extend([code] + [s32(o_.arg(k)) for k in range(n)])
                return 0
            return fn
        for code, addr in SET_UP.items():
            o.stub_function(addr, logged(code, 1), 4)
        o.stub_function(KILL, logged(14), 0)
        o.stub_function(DESTROY_MP, logged(15), 0)
        o.stub_function(LEAVE, logged(16), 0)

        def check_registry(o_):
            self.mlog.append(17)
            return self.registry
        o.stub_function(CHECK_REGISTRY, check_registry, 0)
        o.stub_function(WRITE_REGISTRY, logged(18), 0)
        o.stub_function(STOP_MUSIC, logged(20), 0)
        o.stub_function(PLAY_MUSIC, lambda o_: (self.mlog.extend([21, s32(o_.arg(0)), o_.arg(1) & 1]), 0)[1], 8)
        o.stub_function(SPEECH, lambda o_: (self.mlog.extend([22, self.sum(self.text(o_.arg(0))), s32(o_.arg(1))]), 0)[1], 8)

        def sample(o_):
            if [o_.arg(k) for k in range(1, 5)] != [1, 0, 0, 0]:
                self.fail(f'playDigitalSample: its other arguments {[o_.arg(k) for k in range(1, 5)]}')
            self.mlog.extend([23, s32(o_.arg(0))])
            return 0
        o.stub_function(SAMPLE, sample, 20)
        o.stub_function(GAMMA, logged(24, 1), 4)
        o.stub_import(tw.GET_CURSOR_POS, lambda o_: (o_.write(o_.arg(0), bytes(8)), 1)[1], 4)
        o.stub_import(POST_MESSAGE, lambda o_: (self.mlog.extend([25, s32(o_.arg(1)), s32(o_.arg(2)), s32(o_.arg(3))]), 1)[1], 16)
        o.stub_function(WINDOW, lambda o_: 0, 0)
        o.stub_import(GET_DRIVE_TYPE, lambda o_: 5 if o_.read(o_.arg(0), 1)[0] == self.drive else 3, 4)
        o.stub_function(FILE_EXISTS, lambda o_: self.disc, 0, when=lambda o_: self.in_op)
        self.dialog = self.make_d(td.REUSABLE, 0, 0, 200, 150)
        self.main = self.make_l(LOBJECT, 0, 0, 100, 100)
        self.prefs = self.make_prefs()
        got = self.probe.probe_mn_world(b'prefs.fit', self.main, self.dialog)
        if got != 0:
            self.fail('the port could not open the preferences screen')
        o.u32(self.logistics_at() + 0x4cc, self.made[self.main])
        o.u32(self.logistics_at() + 0x4dc, self.prefs)
        o.u32(self.logistics_at() + 0x18a8, self.made[self.dialog])
        self.seen.update(calls=0, logs=0)

    def logistics_at(self):
        return self.o.r32(LOGISTICS)

    def sum(self, text):
        h = 0
        for c in text:
            h = (h * 31 + c) & 0x7fffffff
        return h

    def text(self, addr):
        out = bytearray()
        while True:
            b = self.o.read(addr + len(out), 1)[0]
            if b == 0:
                return list(out)
            out.append(b)

    def make_prefs(self):
        """The original's MCSplashScreen from the FIT file, as Logistics::init makes the preferences screen."""
        o = self.o
        a = o.call(ts.LOBJ_NEW, stack_args=(ts.SIZE[ts.SPL],))
        o.call(tw.OBJ_CTOR, ecx=a)
        o.write(a + 0x4ac, bytes(ts.SIZE[ts.SPL] - 0x4ac))
        o.u32(a, ts.VTABLE[ts.SPL])
        o.call(ts.SPL_CTOR, ecx=a)
        fit = o.alloc(0x60)
        o.write(fit, bytes(0x60))
        o.call(ts.FIT_CTOR, ecx=fit)
        if s32(o.call(ts.FIT_OPEN, ecx=fit, stack_args=(self.cstr('prefs.fit'), 1, 0x32))) != 0:
            self.fail('the original could not open prefs.fit')
        o.call(ts.SPL_INIT, ecx=a, stack_args=(fit,))
        o.call(ts.FIT_CLOSE, ecx=fit)
        o.call(ts.FIT_DTOR, ecx=fit)
        return a

    # --- the world, set on both sides ---
    def element(self, index):
        return self.o.r32(self.o.r32(self.prefs + 0x4bc) + 4 * index)

    def setm(self, what, a, b=0):
        o = self.o
        lg = self.logistics_at()
        if what == 0:
            o.u32(self.app + 0x4c8, u(a))
        elif what == 1:
            o.u32(self.app + 0x7d0, u(a))
        elif what == 2:
            o.u32(G_ONLY45, u(a))
        elif what == 3:
            o.u32(G_DIFFICULTY, u(a))
        elif what in (4, 5, 6):
            o.write(self.snd + {4: 0x29a, 5: 0x299, 6: 0x298}[what], bytes([a & 0xff]))
        elif what in (7, 8, 9, 10, 11, 12, 18, 20):
            o.u32({7: G_FULL, 8: G_USE90, 9: G_F16, 10: G_F32, 11: G_LOADING, 12: G_WHACK, 18: G_LOBBY, 20: G_NEXT}[what], u(a))
        elif what in (13, 14, 15):
            o.u32(lg + {13: 0xc, 14: 0x228, 15: 0x224}[what], u(a))
        elif what == 16:
            o.u32(lg + 0x4b4, [0, self.made[self.main], self.prefs, self.made[self.dialog]][a])
        elif what == 17:
            o.u32(G_MPLAYER, self.player if a else 0)
        elif what == 19:
            self.registry = a
        elif what == 21:
            o.u32(self.mis, u(a))
        elif what == 22:
            o.u32(self.mis + 0x14, u(a))
        elif 23 <= what <= 29:
            o.u32(lg + 0x4ec + 4 * (what - 23), u(a))
        elif what == 30:
            o.u32(self.element(3 + a) + 0x4c4, u(b))
        elif what == 31:
            o.u32(self.element(8 + a) + 0x4e4, u(b))
        elif what == 32:
            o.u32(self.made[self.main] + 0x54, u(a))
        elif what == 33:
            o.u32(self.prefs + 0x54, u(a))
        self.probe.probe_mn_set(what, a, b)

    def set_disc(self, present, drive):
        """The CD: in a drive with the file, or a drive without it, or none; the game's folder has it or not."""
        self.disc, self.drive = present, ord('D') + drive if (present or drive >= 0) else 0
        path = Path('data/tiles/gtiles90.pak')
        if present:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'x')
        elif path.exists():
            path.unlink()

    # --- the compare ---
    def orig_dump(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        lg = self.logistics_at()
        mainobj, dlg = self.made[self.main], self.made[self.dialog]
        cur = o.r32(lg + 0x4b4)
        v = [0 if cur == 0 else 1 if cur == mainobj else 2 if cur == self.prefs else 3, r(lg + 0x224), r(lg + 0x228), r(lg + 0xc)]
        v += [r(lg + 0x4ec + 4 * k) for k in range(7)]
        v += [r(G_LOADING), r(G_WHACK), r(self.app + 0x4c8), r(self.app + 0x7d0), r(G_ONLY45), r(G_DIFFICULTY)]
        v += [o.read(self.snd + off, 1)[0] for off in (0x29a, 0x299, 0x298)]
        v += [r(G_FULL), r(G_USE90), r(G_F16), r(G_F32), r(G_NEXT), r(self.mis), r(self.mis + 0x14), int(o.r32(G_MPLAYER) != 0),
              r(G_LOBBY), r(mainobj + 0x54), r(self.prefs + 0x54)]
        v += [r(self.element(3 + k) + 0x4c4) for k in range(4)]
        v += [r(self.element(8 + k) + 0x4e4) for k in range(3)]
        routine = o.r32(dlg + 0x4c8)
        v.append(1 if routine == FUNCTIONS[910] else 2 if routine == FUNCTIONS[911] else 9 if routine else 0)
        for off in (0x4d8, 0x4dc):
            button = o.r32(dlg + off)
            v.append(int(o.r32(self.vcall_at(button, 0x144) + 4) == FUNCTIONS[908]))
        return v

    def check(self, what):
        got = (I32 * 8192)()
        n = self.probe.probe_mn_log(got)
        port_log, orig_log = list(got[:n]), self.mlog
        self.mlog = []
        if split(port_log) != split(orig_log):
            k = next((j for j in range(min(len(port_log), len(orig_log))) if port_log[j] != orig_log[j]),
                     min(len(port_log), len(orig_log)))
            self.fail(f'{what}: the calls differ at {k}: port {port_log}, original {orig_log}')
        self.seen['logs'] += len(orig_log)
        out = (I32 * 256)()
        n = self.probe.probe_mn_dump(out)
        want = self.orig_dump()
        have = list(out[:n])
        if have != want:
            k = next((j for j in range(min(len(have), len(want))) if have[j] != want[j]), min(len(have), len(want)))
            self.fail(f'{what}: the state differs at {k} of {len(have)}/{len(want)}: port {have}, original {want}')
        self.compare(what, pixels=False)

    # --- calls on both sides ---
    def run(self, op, a=0, b=0):
        o = self.o
        what = f'{NAMES[op]}({a}, {b})'
        self.in_op = True
        try:
            if 913 <= op <= 916 or op == 920:
                o.u32(self.event, u(a))
                slider = self.element(3 + b) if 0 <= b < 4 else 0
                o.call(FUNCTIONS[op], stack_args=(slider, self.event))
            elif op in (910, 911, 912):
                o.call(FUNCTIONS[op], stack_args=(u(a),))
            else:
                o.call(FUNCTIONS[op])
        finally:
            self.in_op = False
        prefs = None
        if op == 903:
            prefs = Path('prefs.cfg').read_bytes() if Path('prefs.cfg').exists() else None
            if prefs is not None:
                Path('prefs.cfg').unlink()
        self.probe.probe_mn_call(op, a, b)
        if op == 903:
            ported = Path('prefs.cfg').read_bytes() if Path('prefs.cfg').exists() else None
            if ported is not None:
                Path('prefs.cfg').unlink()
            if ported != prefs:
                self.fail(f'{what}: prefs.cfg: port {ported!r}, original {prefs!r}')
        self.seen['calls'] += 1
        self.check(what)


def random_world(t, r):
    t.set_disc(r.choice([0, 1, 1]), r.choice([-1, 0, 3, 11, 22]) if r.random() < 0.7 else -1)
    if t.disc and t.drive == 0:
        t.set_disc(1, r.choice([0, 3, 11, 22]))
    for what, values in ((0, (-1, 0, 1, 5)), (1, (0, 1, 2, 3)), (2, (0, 1)), (3, (0, 1, 2, 3)), (7, (0, 1, 7)), (8, (0, 1)),
                         (9, (0, 1)), (10, (0, 1)), (11, (0, 1)), (12, (0, 1)), (13, (-1, 0, 3)), (14, (0, 1, 2, 3, 4, 5)),
                         (15, (1, 2, 3, 4, 8, 9)), (16, (0, 1, 2, 3)), (17, (0, 1)), (18, (0, 1)), (19, (0, 1)),
                         (20, (0, 5, 10)), (21, (0, 3, 10)), (22, (0, 1, 7)), (32, (0, 1)), (33, (0, 1))):
        t.setm(what, r.choice(values))
    for what in (4, 5, 6):
        t.setm(what, r.choice([0, 1, 0x40, 0x7f, 0x80, 0xff, r.randrange(256)]))
    for k, what in enumerate(range(23, 30)):
        t.setm(what, r.choice([(-1, 0, 1, 5), (0, 1), (0, 1, 2, 3), (0, 0x7f, 0x80, 0xff, 200), (0, 0x7f, 0x80, 0xff, 3),
                               (0, 0x7f, 0x80, 0xff, 255), (0, 1, 2, 3)][k]))
    for k in range(4):
        t.setm(30, k, r.choice([0, 1, 2, 3, 0x40, 0x7f, 0x80, 0xff, r.randrange(256)]))
    for k in range(3):
        t.setm(31, k, r.choice([0, 1]))


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 266)
    t = Menu()
    try:
        for rnd in range(rounds):
            random_world(t, r)
            t.check(f'round {rnd}: the world')
            for k in range(40):
                op = r.choice(list(FUNCTIONS))
                if r.random() < 0.15:
                    random_world(t, r)
                    t.check(f'round {rnd}: the world again')
                a = r.choice([0, 1, 2, 4, 4, 4, 7]) if 913 <= op <= 916 or op == 920 else r.choice([0, 1, 1, 2])
                t.run(op, a, r.randrange(4))
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the solo menus, {s["calls"]} calls in {rounds} rounds ({s["logs"]} calls made by them), against the original')


if __name__ == '__main__':
    main()
