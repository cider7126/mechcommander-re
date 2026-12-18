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
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_widgets as tw  # noqa: E402
import test_logistics_dialogs as td  # noqa: E402
import test_logistics_screens as ts  # noqa: E402
from heaps import s32  # noqa: E402
from original import finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from test_logistics_panes import LOBJECT, info  # noqa: E402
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
    930: 0x00701200, 931: 0x00701b10, 932: 0x00701e80, 933: 0x00702c50, 934: 0x00702d20, 935: 0x00702d60, 936: 0x00702dd0,
    937: 0x00702f50, 938: 0x00702fc0, 939: 0x00703310, 940: 0x00703470, 941: 0x007034c0, 942: 0x00705dd0, 943: 0x007007f0,
    944: 0x00700800, 945: 0x00700810,
}
LOAD_CAMPAIGN, SAVE_CAMPAIGN, LOAD_MISSION, SET_ATTRIBUTES = 0x006f4de0, 0x006f4dc0, 0x0070f290, 0x0077a0f0
LOGISTICS_SCREENS = {'A': 0x4d4, 'B': 0x4d8}
PROCESS_CHEAT, CHEAT_KEYS = 0x006ffa50, 0x00782210
G_DEMO, G_CHEATS, G_RESOURCE, G_SKILL, G_CUR, G_ACTIVE, G_NUMBER = (0x00808798, 0x0080879c, 0x00808638, 0x0080877c,
                                                                    0x00808648, 0x008085fc, 0x00797858)
CHEAT_CALLS = {0x0071c0f0: (51, 4), 0x0071c510: (52, 4), 0x0071b1e0: (56, 4), 0x0071b170: (57, 4), 0x0071b0a0: (58, 4)}
NAMES_C = [b'Bob', b'Scott', b'Bob']
CALLS_C = [b'Alpha', b'rooster', b'ROOSTER', b'Alpha', b'rOoStEr']
NAMES = {901: 'ShowPreferences', 902: 'CancelPrefs', 903: 'WritePrefs', 904: 'ReplayCinema', 905: 'ReturnToGame',
         906: 'GameOverMan', 907: 'Cancel', 908: 'DoExit', 909: 'CheckExit', 910: 'PrefCampaignCDTester',
         911: 'CineCampaignCDTester', 912: 'ReplayCDTester', 913: 'SlideScreenBrightness', 914: 'SlideMusicVolume',
         915: 'SlideRadioVolume', 916: 'SlideFXVolume', 917: 'EasyToggle', 918: 'RegularToggle', 919: 'HardToggle',
         920: 'PrefScreenHandleEvent', 930: 'SaveScreen', 931: 'LoadScreen', 932: 'SoloLoadScreen', 933: 'LoadGame',
         934: 'LoadMPGame', 935: 'SaveWorkedCallback', 936: 'SaveGameCallback', 937: 'ClearForSaveGameCallback',
         938: 'SaveGame', 939: 'DeleteCallbackTrue', 940: 'DeleteCallbackFalse', 941: 'DeleteGame',
         942: 'LoadSaveScreenHandleEvent', 943: 'SaveCampaignCDTester', 944: 'LoadCampaignCDTester',
         945: 'SoloCampaignCDTester'}
SIGS = {
    'probe_mn_world': ([S, I32, I32], I32), 'probe_mn_set': ([I32, I32, I32], None), 'probe_mn_call': ([I32, I32, I32, I32], None), 'probe_mn_text': ([I32, S], None),
    'probe_mn_log': ([ctypes.POINTER(I32)], I32), 'probe_mn_dump': ([ctypes.POINTER(I32)], I32),
    'probe_ch_build': ([ctypes.POINTER(I32)], None), 'probe_ch_set': ([I32, I32], None), 'probe_ch_key': ([I32], None),
    'probe_ch_dump': ([ctypes.POINTER(I32)], I32),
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
    sizes = {10: 2, 11: 2, 12: 2, 13: 2, 21: 3, 22: 3, 23: 2, 24: 2, 25: 4, 30: 5, 31: 2, 32: 3, 50: 2, 51: 3, 52: 3,
             53: 4, 54: 2, 55: 2, 56: 3, 57: 3, 58: 3, 59: 4, 60: 2}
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
        o.stub_function(FILE_EXISTS, lambda o_: self.disc, 0,
                        when=lambda o_: self.in_op and b'gtiles90' in bytes(self.text(o_.arg(0))))
        o.stub_import(SET_ATTRIBUTES, lambda o_: 1, 8)
        self.load_result = self.save_result = 0

        def load_campaign(o_):
            self.mlog.extend([30, self.sum(self.text(o_.arg(0))), self.sum(self.text(o_.arg(1))), s32(o_.arg(2)), s32(o_.arg(3))])
            return self.load_result
        o.stub_function(LOAD_CAMPAIGN, load_campaign, 16)

        def save_campaign(o_):
            name = bytes(self.text(o_.arg(0)))
            self.mlog.extend([31, self.sum(list(name))])
            if self.save_result == 0:
                self.probe.probe_ls_write_save(b's/' + name + b'.sav', 1, 3, 1000, 1)
            return self.save_result
        o.stub_function(SAVE_CAMPAIGN, save_campaign, 4)
        self.cblocks = []
        self.cscreens = {}
        self.cheat_state = []
        self.cheat_kinds = set()

        def block_call(code):
            def fn(o_):
                at = self.cblocks.index(o_.ecx) if o_.ecx in self.cblocks else -1
                self.mlog.extend([code, at, s32(o_.arg(0))])
            return fn
        for addr, (code, pops) in CHEAT_CALLS.items():
            o.stub_function(addr, block_call(code), pops)
        o.stub_function(0x007191b0,
                        lambda o_: self.mlog.extend([59, self.cblocks.index(o_.ecx) if o_.ecx in self.cblocks else -1,
                                                     s32(o_.arg(0)), int(o_.arg(1) != 0)]), 8)
        o.stub_function(0x0070a230, lambda o_: self.mlog.extend([53, self.cscreens.get(o_.ecx, 0), s32(o_.arg(0)),
                                                                  s32(o_.arg(1))]), 8)
        o.stub_function(0x006dbb10, lambda o_: self.mlog.extend([54, self.cscreens.get(o_.ecx, 0)]), 0)
        o.stub_function(0x00709a50, lambda o_: self.mlog.extend([55, self.cscreens.get(o_.ecx, 0)]), 0)
        o.stub_function(0x0073a5d0, lambda o_: self.mlog.extend([50, s32(o_.arg(0))]), 4)
        o.stub_function(0x00647f70, lambda o_: 12345, 0, when=lambda o_: self.in_cheat)
        o.stub_import(0x0077a294, lambda o_: self.mlog.extend([60, self.sum(self.text(o_.arg(1)))]), 8)
        self.in_cheat = False
        o.stub_function(LOAD_MISSION, lambda o_: (self.mlog.extend([32, int(o_.ecx != 0), self.sum(self.text(o_.arg(0)))]), 0)[1], 4)
        self.dialog = self.make_d(td.REUSABLE, 0, 0, 200, 150)
        self.main = self.make_l(LOBJECT, 0, 0, 100, 100)
        self.screens = {}
        self.panes = {}
        ts.write_folder(self, random.Random(266), None)
        self.op(506, -1, -1, 0, 0, 0, 0, what='the Logistics')
        for letter, seed in (('A', 8), ('B', 9)):
            script = f'save_{letter}.fit'
            lines = ['B|Elements', 'L|NumElements|4', 'B|Element0', 'L|ElementType|0', 'L|Left|0', 'L|Top|0', 'L|Width|200',
                     'L|Height|150', 'S|NormalArt|g_bg.tga', 'O|UseBackPalette|0']
            for n, cb in ((1, seed), (2, 10)):
                lines += [f'B|Element{n}', 'L|ElementType|1', f'L|Left|{100 + n * 10}', 'L|Top|100', 'L|Width|40', 'L|Height|20',
                          'S|NormalArt|g_up.tga', 'S|GreyArt|g_gr.tga', 'S|PressArt|g_dn.tga', 'S|OverArt|g_ov.tga', 'L|OverSFX|1',
                          'L|PressSFX|2', f'L|Callback|{cb}']
            lines += ['B|Element3', 'L|ElementType|5', 'L|Left|5', 'L|Top|5', 'L|Width|120', 'L|Height|80', 'S|NormalArt|g_up.tga',
                      f'O|SavePane|{1 if letter == "B" else 0}']
            self.probe.probe_ls_write_script(script.encode(), '\n'.join(lines).encode())
            k = self.make_s(ts.GEN, 0, 0, 0, 0, script=script)
            self.gen_kind[k] = 'list'
            self.screens[letter] = k
            pane = self.o.r32(self.made[k] + 0x4cc)
            self.panes[letter] = self.index(pane)
            self.probe.probe_mn_set(42 if letter == 'A' else 43, k, 0)
            o.u32(self.logistics_at() + LOGISTICS_SCREENS[letter], self.made[k])
        self.prefs = self.make_prefs()
        got = self.probe.probe_mn_world(b'prefs.fit', self.main, self.dialog)
        if got != 0:
            self.fail('the port could not open the preferences screen')
        o.u32(self.logistics_at() + 0x4cc, self.made[self.main])
        o.u32(self.logistics_at() + 0x4dc, self.prefs)
        o.u32(self.logistics_at() + 0x18a8, self.made[self.dialog])
        self.probe.probe_mn_set(45, self.main, 0)
        self.probe.probe_mn_set(46, 0, 0)
        o.u32(self.logistics_at() + 0x4e0, o.alloc(0x800))
        o.u32(self.logistics_at() + 0x4b8, self.made[self.main])
        self.seen.update(calls=0, logs=0)

    def logistics_at(self):
        return self.o.r32(LOGISTICS)

    def sum(self, text):
        h = 0
        for c in text:
            h = (h * 31 + c) & 0x7fffffff
        return h

    def psum(self, addr):
        return self.sum(self.text(addr)) if addr else -1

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
        elif what == 40:
            self.load_result = a
        elif what == 41:
            self.save_result = a
        elif what == 44:
            o.u32(lg + 0x4b4, self.made[self.screens['A' if a == 4 else 'B']])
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
        screens = {self.made[self.screens['A']]: 4, self.made[self.screens['B']]: 5}
        v = [0 if cur == 0 else 1 if cur == mainobj else 2 if cur == self.prefs else screens.get(cur, 3), r(lg + 0x224), r(lg + 0x228), r(lg + 0xc)]
        v += [r(lg + 0x4ec + 4 * k) for k in range(7)]
        v += [r(G_LOADING), r(G_WHACK), r(self.app + 0x4c8), r(self.app + 0x7d0), r(G_ONLY45), r(G_DIFFICULTY)]
        v += [o.read(self.snd + off, 1)[0] for off in (0x29a, 0x299, 0x298)]
        v += [r(G_FULL), r(G_USE90), r(G_F16), r(G_F32), r(G_NEXT), r(self.mis), r(self.mis + 0x14), int(o.r32(G_MPLAYER) != 0),
              r(G_LOBBY), r(mainobj + 0x54), r(self.prefs + 0x54)]
        v += [r(self.element(3 + k) + 0x4c4) for k in range(4)]
        v += [r(self.element(8 + k) + 0x4e4) for k in range(3)]
        routine = o.r32(dlg + 0x4c8)
        ids = {FUNCTIONS[910]: 1, FUNCTIONS[911]: 2, FUNCTIONS[943]: 3, FUNCTIONS[944]: 4, FUNCTIONS[945]: 5, FUNCTIONS[935]: 6}
        v.append(ids.get(routine, 9 if routine else 0))
        text = o.r32(dlg + 0x4c4)
        v += [r(dlg + 0x4bc), r(dlg + 0x4cc), r(dlg + 0x4d4), self.psum(text)]
        execs = {FUNCTIONS[908]: 1, FUNCTIONS[937]: 2, FUNCTIONS[939]: 3, FUNCTIONS[940]: 4}
        for off in (0x4d8, 0x4dc):
            button = o.r32(dlg + off)
            v.append(execs.get(o.r32(self.vcall_at(button, 0x144) + 4), 0))
        for letter in 'AB':
            screen = self.made[self.screens[letter]]
            pane = o.r32(screen + 0x4cc)
            count, names = r(pane + 0x538), 0
            for k in range(count):
                names = (names * 31 + self.psum(o.r32(o.r32(pane + 0x528) + 4 * k))) & 0x7fffffff
            edit = o.r32(pane + 0x548)
            v += [r(pane + 0x508), count, names, int(edit != 0), self.psum(o.r32(edit + 0x4c0)) if edit else -1,
                  r(o.r32(screen + 0x4d0) + 0x4d4), r(o.r32(screen + 0x4d4) + 0x4d4)]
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


    # --- the cheat codes ---
    def cset(self, what, value):
        o = self.o
        self.probe.probe_ch_set(what, value)
        if what == 0:
            o.u32(G_DEMO, u(value))
        elif what == 1:
            o.u32(G_CHEATS, u(value))
        elif what == 2:
            o.u32(G_MPLAYER, self.player if value else 0)
        elif what == 3:
            o.u32(G_RESOURCE, u(value))
        elif what == 4:
            o.u32(self.logistics_at() + 0x18bc, u(value))
        elif what == 5:
            o.u32(G_CUR, u(value))
        elif what == 6:
            o.write(G_NUMBER, bytes([value & 0xff]))
        elif what == 7:
            o.write(G_SKILL, struct.pack('<f', float(value)))
        else:
            o.u32(G_ACTIVE + 4 * (what - 8), u(value))

    def text_at(self, data):
        o = self.o
        at = o.alloc(16)
        o.write(at, bytes(16))
        o.write(at, data)
        return at

    def zeroed(self, size):
        at = self.o.alloc(size)
        self.o.write(at, bytes(size))
        return at

    def cheat_world(self, r):
        """Mechs with repair blocks and inventories, an inventory, two lists of pilots: the same in both memories."""
        o, lg = self.o, self.logistics_at()
        nw_b, nw_a = r.randrange(0, 4), r.randrange(0, 3)
        nm = max(r.randrange(0, 4), nw_b)
        if r.random() < 0.2:  # 0x6ffce8
            nw_b = nm = 0
        spec = [nm]
        self.cblocks = []
        mech_list = self.zeroed(16)
        tail = mech_list
        for m in range(nm):
            mech = self.zeroed(0x300)
            pilot = m if m < nw_b else -1
            o.u32(mech + 0xb4, u(pilot))
            spec.append(pilot)
            inv = self.zeroed(16)
            o.u32(mech + 0x8c, inv)
            block = self.zeroed(0x600)
            o.u32(block + 0x4bc, m + 3)
            o.u32(mech + 0x244, block)
            self.cblocks.append(block)
            items = r.randrange(0, 4)
            spec.append(items)
            item_tail = inv
            for _ in range(items):
                item = self.zeroed(0x48)
                count, nstats = r.randrange(0, 6), r.randrange(0, 3)
                o.u32(item + 0x2c, count)
                spec += [count, nstats]
                stat_tail = item + 0x38
                for _ in range(nstats):
                    stat = self.zeroed(0x1c)
                    hit = r.randrange(0, 4)
                    o.write(stat + 1, bytes([hit]))
                    spec.append(hit)
                    o.u32(stat_tail, stat)
                    stat_tail = stat + 0x18
                o.u32(item_tail, item)
                item_tail = item + 0x44
            o.u32(tail, mech)
            tail = mech + 0x254
        o.u32(lg + 0x1cc, mech_list)
        inv = self.zeroed(16)
        nv = r.randrange(0, 5)
        spec.append(nv)
        tail = inv
        for _ in range(nv):
            item = self.zeroed(0x48)
            count = r.randrange(0, 10)
            o.u32(item + 0x2c, count)
            spec.append(count)
            o.u32(tail, item)
            tail = item + 0x44
        o.u32(lg + 0x214, inv)
        spec += [nw_a, nw_b]
        for off, count in ((0x1bc, nw_a), (0x1c0, nw_b)):
            head = self.zeroed(16)
            tail = head
            for _ in range(count):
                pilot = self.zeroed(0x140)
                name, call = r.choice([0, 0, 1, 2]), r.choice([0, 1, 2, 3, 4, 3])
                skill, health, rank = r.randrange(0, 10), r.randrange(0, 7), r.randrange(0, 4)
                o.u32(pilot + 0x14, self.text_at(NAMES_C[name]))
                o.u32(pilot + 0x1c, self.text_at(CALLS_C[call]))
                for k in range(4):
                    o.write(pilot + 0x4c + k, bytes([skill]))
                o.write(pilot + 0x74, struct.pack('<f', float(health)))
                o.u32(pilot + 0x34, rank)
                spec += [name, call, skill, health, rank]
                o.u32(tail, pilot)
                tail = pilot + 0xc
            o.u32(lg + off, head)
        lab, purchase, brief = self.zeroed(64), self.zeroed(64), self.zeroed(64)
        self.cscreens = {lab: 1, purchase: 2, brief: 3}
        o.u32(lg + 0x4e8, lab)
        o.u32(lg + 0x4e4, purchase)
        o.u32(lg + 0x4e0, brief)
        which = r.randrange(0, 2)
        o.u32(lg + 0x4b4, lab if which == 0 else purchase)
        spec.append(which)
        arr = (I32 * len(spec))(*spec)
        self.probe.probe_ch_build(arr)
        self.cbrief = brief
        for what, value in ((0, 0), (1, 1), (2, 0), (3, r.randrange(0, 100000)), (4, 0), (5, 0), (6, 255),
                            (7, r.choice([0, 5, 9]))):
            self.cset(what, value)
        for k in range(7):
            self.cset(8 + k, 0)
        self.mlog = []
        self.probe.probe_mn_log((I32 * 8192)())
        self.cheat_state = self.cheat_dump()

    def cheat_dump(self):
        o = self.o
        r = lambda a: s32(o.r32(a))  # noqa: E731
        lg = self.logistics_at()
        v = [r(G_CUR)] + [r(G_ACTIVE + 4 * k) for k in range(7)]
        number = o.read(G_NUMBER, 1)[0]
        v += [number - 256 if number > 127 else number, r(G_RESOURCE), r(lg + 0x18bc)]
        mech = o.r32(o.r32(lg + 0x1cc))
        while mech:
            item = o.r32(o.r32(mech + 0x8c))
            while item:
                v.append(r(item + 0x2c))
                stat = o.r32(item + 0x38)
                while stat:
                    v.append(o.read(stat + 1, 1)[0])
                    stat = o.r32(stat + 0x18)
                item = o.r32(item + 0x44)
            mech = o.r32(mech + 0x254)
        item = o.r32(o.r32(lg + 0x214))
        while item:
            v.append(r(item + 0x2c))
            item = o.r32(item + 0x44)
        for off in (0x1bc, 0x1c0):
            pilot = o.r32(o.r32(lg + off))
            while pilot:
                skills = [o.read(pilot + 0x4c + k, 1)[0] for k in range(4)]
                v += [k - 256 if k > 127 else k for k in skills] + [r(pilot + 0x74), r(pilot + 0x34),
                                                                     self.psum(o.r32(pilot + 0x14)), self.psum(o.r32(pilot + 0x1c))]
                pilot = o.r32(pilot + 0xc)
        return v

    def cheat_key(self, key, what):
        o = self.o
        self.in_cheat = True
        try:
            o.call(PROCESS_CHEAT, ecx=self.logistics_at(), stack_args=(key,))
        except Exception as e:
            from unicorn.x86_const import UC_X86_REG_EIP
            self.fail(f'{what}: the original faulted at {o.uc.reg_read(UC_X86_REG_EIP):#x}: {e}')
        finally:
            self.in_cheat = False
        self.probe.probe_ch_key(key)
        got = (I32 * 8192)()
        n = self.probe.probe_mn_log(got)
        port_log, orig_log = list(got[:n]), self.mlog
        self.mlog = []
        if split(port_log) != split(orig_log):
            self.fail(f'{what}: the calls differ: port {port_log}, original {orig_log}')
        out = (I32 * 4096)()
        n = self.probe.probe_ch_dump(out)
        have, want = list(out[:n]), self.cheat_dump()
        if have != want:
            k = next((j for j in range(min(len(have), len(want))) if have[j] != want[j]), min(len(have), len(want)))
            self.fail(f'{what}: the state differs at {k} of {len(have)}/{len(want)}: port {have}, original {want}')
        self.seen['calls'] += 1
        self.seen['logs'] += len(orig_log)
        before = self.cheat_state
        if want != before:
            self.cheat_kinds.add(self.kind(orig_log, want, before))
        self.cheat_state = want

    def kind(self, log, want, before):
        return tuple(sorted({log[k] for k in range(len(log)) if log[k] in (50, 53, 55, 60)})) or (0,)

    # --- calls on both sides ---
    def snap(self):
        return {f: Path('s', f).read_bytes() for f in sorted(os.listdir('s'))}

    def restore(self, files):
        for f in os.listdir('s'):
            Path('s', f).unlink()
        for f, data in files.items():
            Path('s', f).write_bytes(data)

    def step(self, what, orig_fn, port_fn):
        """The original's call, then the saves folder put back, then the port's; the folders and everything else compared."""
        before = self.snap()
        self.in_op = True
        try:
            orig_fn()
        except Exception as e:
            from unicorn.x86_const import UC_X86_REG_EIP
            self.fail(f'{what}: the original faulted at {self.o.uc.reg_read(UC_X86_REG_EIP):#x}: {e}')
        finally:
            self.in_op = False
        prefs = None
        if Path('prefs.cfg').exists():
            prefs = Path('prefs.cfg').read_bytes()
            Path('prefs.cfg').unlink()
        after = self.snap()
        self.restore(before)
        port_fn()
        ported = Path('prefs.cfg').read_bytes() if Path('prefs.cfg').exists() else None
        if ported is not None:
            Path('prefs.cfg').unlink()
        if ported != prefs:
            self.fail(f'{what}: prefs.cfg: port {ported!r}, original {prefs!r}')
        if self.snap() != after:
            self.fail(f'{what}: the saves folder: port {sorted(self.snap())}, original {sorted(after)}')
        self.seen['calls'] += 1
        self.check(what)

    def run(self, op, a=0, b=0, c=0):
        o = self.o
        what = f'{NAMES[op]}({a}, {b}, {c})'

        def original():
            if 913 <= op <= 916 or op == 920:
                o.u32(self.event, u(a))
                slider = self.element(3 + b) if 0 <= b < 4 else 0
                o.call(FUNCTIONS[op], stack_args=(slider, self.event))
            elif op in (910, 911, 912, 935, 943, 944, 945):
                o.call(FUNCTIONS[op], stack_args=(u(a),))
            elif op == 942:
                o.u32(self.event, 0x1e)
                o.u32(self.event + 0x1c, u(b))
                o.call(FUNCTIONS[op], stack_args=(self.made[self.screens['A' if c == 4 else 'B']], self.event))
            else:
                o.call(FUNCTIONS[op])
        self.step(what, original, lambda: self.probe.probe_mn_call(op, a, b, c))

    def chosen(self, letter):
        o = self.o
        pane = o.r32(self.made[self.screens[letter]] + 0x4cc)
        return 0 <= s32(o.r32(pane + 0x508)) < s32(o.r32(pane + 0x538))

    def type_text(self, letter, text):
        o = self.o
        pane = o.r32(self.made[self.screens[letter]] + 0x4cc)
        edit = o.r32(pane + 0x548)
        if edit == 0 or o.r32(edit + 0x474) == 0:
            return

        def original():
            at = o.alloc(len(text) + 1)
            o.write(at, text + b'\0')
            o.call(0x006e1a20, ecx=edit, stack_args=(at,))
        self.step(f'typed {text!r} in {letter}', original, lambda: self.probe.probe_mn_text(4 if letter == 'A' else 5, text))

    def pane_op(self, what, op, letter, a=0, b=0, c=0, d=0, e=0, text=None):
        """A call on a file list that reads the folder but never changes it (a scan, a selection, a click that picks a row)."""
        self.op(op, self.panes[letter], a, b, c, d, e, text=text, what=what)
        self.check(what)


def random_world(t, r):
    t.set_disc(r.choice([0, 1, 1]), r.choice([-1, 0, 3, 11, 22]) if r.random() < 0.7 else -1)
    if t.disc and t.drive == 0:
        t.set_disc(1, r.choice([0, 3, 11, 22]))
    for what, values in ((0, (-1, 0, 1, 5)), (1, (0, 1, 2, 3)), (2, (0, 1)), (3, (0, 1, 2, 3)), (7, (0, 1, 7)), (8, (0, 1)),
                         (9, (0, 1)), (10, (0, 1)), (11, (0, 1)), (12, (0, 1)), (13, (-1, 0, 3)), (14, (0, 1, 2, 3, 4, 5)),
                         (15, (1, 2, 3, 4, 8, 9)), (16, (0, 1, 2, 3)), (17, (0, 1)), (18, (0, 1)), (19, (0, 1)),
                         (20, (0, 5, 10)), (21, (0, 3, 10)), (22, (0, 1, 7)), (32, (0, 1)), (33, (0, 1)),
                         (40, (0, 0, 1, -1)), (41, (0, 0, 1, -1)), (44, (4, 5))):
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


SAVE_WORDS = [b'alpha', b'beta', b'', b'gamma', b'x', b'a longer name than most', b'Zulu', b'save1']


def file_world(t, r):
    """The saves for a round, both file lists scanned, and the screens' lists given a selection."""
    ts.write_folder(t, r, None)
    for letter in 'AB':
        t.pane_op(f'the start folder of {letter}', 500, letter, text=b's/')
        ext = r.choice([b'.sav', b'.sav', b'.sol'])
        t.pane_op(f'the files of {letter}', 501, letter, r.choice([0, 1]), text=ext)


def pane_call(t, r, rnd):
    letter = r.choice('AB')
    pane = t.objs[t.panes[letter]]
    what = f'round {rnd}: pane {letter}'
    count = s32(t.o.r32(pane + 0x538))
    x = r.random()
    if x < 0.4:
        t.pane_op(f'{what} select', 502, letter, r.randrange(-1, count + 1))
    elif x < 0.7 and count > 0:
        c, gx, gy, w, h, _, _ = info(t, pane)
        lh = s32(t.o.r32(pane + 0x54c)) or 14
        t.pane_op(f'{what} click', 0, letter, 1, gx + 3, gy + lh * r.randrange(0, min(count, 3)) + 2, 0, 0)
    elif x < 0.85:
        t.type_text(letter, r.choice(SAVE_WORDS))
    else:
        file_world(t, r)


def cheat_round(t, r, rnd):
    t.cheat_world(r)
    rows = []
    for row in range(7):
        base = t.o.r32(CHEAT_KEYS + 36 * row)
        codes = []
        for k in range(18):
            code = struct.unpack('<h', t.o.read(CHEAT_KEYS + 36 * row + 2 * k, 2))[0]
            if code == 255:
                break
            codes.append(code)
        rows.append(codes)
    for k in range(r.randrange(4, 14)):
        row = r.choice(rows)
        keys = list(row) if r.random() < 0.75 else row[:r.randrange(0, len(row) + 1)]
        if r.random() < 0.3 and keys:
            keys.insert(r.randrange(0, len(keys)), r.randrange(0, 60))
        if r.random() < 0.2:
            keys = [r.randrange(0, 60) for _ in range(r.randrange(1, 6))]
        if r.random() < 0.15:
            t.cset(r.choice([0, 1, 2]), r.choice([0, 1]))
        for key in keys:
            t.cheat_key(key, f'cheat round {rnd}: key {key}')
        t.cset(0, 0)
        t.cset(1, 1)
        t.cset(2, 0)
    for case in (0, 1):  # 0x6ffce8, 0x6ffd80: repair and inventory on every round's world, empty lists included
        for key in [999] + rows[case]:
            t.cheat_key(key, f'cheat round {rnd}: case {case} key {key}')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 266)
    t = Menu()
    try:
        for rnd in range(rounds):
            random_world(t, r)
            file_world(t, r)
            t.check(f'round {rnd}: the world')
            if True:
                cheat_round(t, r, rnd)
            for k in range(40):
                if r.random() < 0.3:
                    pane_call(t, r, rnd)
                    continue
                op = r.choice(list(FUNCTIONS))
                if r.random() < 0.1:
                    random_world(t, r)
                    t.check(f'round {rnd}: the world again')
                if 913 <= op <= 916 or op == 920:
                    a = r.choice([0, 1, 2, 4, 4, 4, 7])
                elif op == 942:
                    a = 0
                else:
                    a = r.choice([0, 1, 1, 2])
                b = r.choice([1, 2, 5, 3]) if op == 942 else r.randrange(4)
                c = r.choice([4, 5])
                need = {933: 'A', 934: 'A', 936: 'B', 937: 'B', 938: 'B', 939: 'B', 940: 'B', 941: 'B'}.get(op)
                if need is not None and not t.chosen(need):
                    continue
                if op == 942 and not (t.chosen('A') and t.chosen('B')):
                    continue
                t.run(op, a, b, c)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: the solo menus, {s["calls"]} calls in {rounds} rounds ({s["logs"]} calls made by them; cheats seen: {sorted(t.cheat_kinds)}), against the original')


if __name__ == '__main__':
    main()
