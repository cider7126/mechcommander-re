"""The appearances drawn (docs/appearance.md, "Drawing"): VFX appearances (effects, trees, lights, terrain objects;
the GV, pop-up and arm tests run this with their kinds) made as the objects make them, then stepped and drawn frame after frame, against the original x86.

    .venv/bin/python tests/differential/test_appearance_render.py

The appearance types are made as test_appearance.py makes them (appearance.py: the sprite manager, the type list).
For each VFX appearance id the objects name (every few; test_appearance_render_all.py does them all), a few
appearances: each made as Explosion::init makes one (Appearance::operator new, the base's fields cleared,
VFXAppearance::init(0, 0), then init with its type got by getAppearance) for an object stood in for on both sides
(on the original's, a block whose vtable's entries are little routines reading the test's answers from it; on the
port's, a GameObject whose virtual functions return them). Then frames: the camera put somewhere (zoomed in or out),
frameLength, the home team and drawTerrainGrid set; each object's answers changed (where it is on screen, its facing,
its class and draw offset, selected, status, side, captured, attackers, damage); its appearance's state, sub-state,
damage or loop sometimes set, and update called (the update pass); then each rendered, and sometimes recalcBounds
(with the camera and without), drawBars, drawSelectBox, drawSelectBrackets, getScreenPos and stateExists alone (the
render pass, which stops when the frames were all let go mid-frame and runs once more, as Camera::render does).
After every call: its result (but a void function's) and the appearance's fields (its 0x84 bytes; the two the
original leaves unwritten until update and setDamageLvl write them, masked until then); a Fatal the original calls
(" Frame Count wrong") must be the port's too, in the same call, and that appearance is called no more. After each
frame: the draw list (its groups and every element: lines, deltas, VFX shapes,
the health bars' polygons) and the screen with the elements drawn on it in the order made, pixel for pixel, and the
sprite manager (the frames loaded, the LRU list). Every few frames and at the end: every heap byte for byte. Then the
appearances deleted (each type let go as the objects do) and the heaps compared again.

The sub-states set are the type's own, and the types whose State3 has empty tables (EMPTY_STATE3) are kept out of
it: both read past the original's data, which the port guards (docs/appearance.md).

The original's draw list is stood in for (drawing.py's way): its groups and elements recorded, the elements in a
region of their own, drawn after by their own draw functions.
"""
import ctypes
import math
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from appearance import APPEARANCE_HEAP, EYE, RESTART_RENDER, Appearances, appearance_ids  # noqa: E402
from original import finish  # noqa: E402
from terrain import Fail, bits  # noqa: E402
from vfx import SIGNATURES as VFX_SIGNATURES  # noqa: E402

I32, U32, F, P = ctypes.c_int32, ctypes.c_uint32, ctypes.c_float, ctypes.c_void_p
PU8 = ctypes.c_char_p
SIGNATURES = {
    'probe_ar_setup': ([I32, I32, I32], None), 'probe_ar_world': ([F, I32, I32], None),
    'probe_ar_eye': ([PU8], None), 'probe_ar_object_new': ([], P), 'probe_ar_object_delete': ([P], None),
    'probe_ar_object_set': ([P, PU8], None), 'probe_ar_new': ([I32, P, P], P), 'probe_ar_delete': ([P], None),
    'probe_ar_call': ([P, I32, I32, I32], I32), 'probe_ar_screen_pos': ([P, I32, ctypes.POINTER(F)], None),
    'probe_ar_image': ([P, PU8], I32), 'probe_ar_frame': ([], None),
    'probe_ar_list': ([ctypes.POINTER(U32), I32], I32), 'probe_ar_draw': ([I32], None),
    'probe_appr_block': ([P], U32), 'probe_ar_palette': ([I32, I32, PU8], None),
    'probe_ar_block_put': ([P, I32, I32], None), 'probe_ar_fatal_hooks': ([], None), 'probe_ar_fatals': ([PU8], I32), 'probe_ar_restart': ([I32], I32),
    'probe_ar_object_heights': ([P, I32, I32, ctypes.POINTER(F)], None),
    'probe_ar_object_get': ([P, ctypes.POINTER(U32)], None), 'probe_ar_mech_globals': ([I32, I32, I32], None),
    'probe_ar_mech_jump': ([P, F, F, F], I32), 'probe_ar_calc_rotation': ([F, I32], I32),
    'probe_ar_destroy_shadows': ([I32, ctypes.POINTER(U32)], None), 'probe_ar_draw_box': ([F, F, F, F], None),
}


class OriginalFatal(Exception):
    """The original called Fatal (the game ends there): its code and message."""


# VFXAppearance (sprite\Actor.cpp) and Appearance (Appear\Appear.cpp).
APPR_NEW, APPR_SCREEN_POS, APPR_SELECT_BOX, APPR_SELECT_BRACKETS = 0x006ab820, 0x006ab870, 0x006ab950, 0x006abd10
VFX_INIT, VFX_BOUNDS, VFX_RENDER, VFX_DAMAGE = 0x006386d0, 0x00638750, 0x00638980, 0x00638dc0
VFX_UPDATE, VFX_STATE_EXISTS, VFX_BARS, VFX_SET_TYPE, VFX_DELETE = 0x00638e50, 0x00639010, 0x00639040, 0x00653110, \
    0x00653170
VFX_VTABLE, VFX_SIZE = 0x0077cd8c, 0x84
# GVAppearance (sprite\Gvactor.cpp).
GV_INIT, GV_BOUNDS, GV_RENDER, GV_UPDATE, GV_STATE_EXISTS = 0x0063b6e0, 0x0063b780, 0x0063b9e0, 0x0063c010, 0x0063c130
GV_BARS, GV_SET_TYPE, GV_DELETE, GV_VTABLE, GV_SIZE = 0x0063c170, 0x006511c0, 0x006511e0, 0x0077cae0, 0x98
# PUAppearance (sprite\puactor.cpp).
PU_INIT, PU_BOUNDS, PU_RENDER, PU_DESTROYED, PU_COMBAT = 0x00640a50, 0x00640ac0, 0x00640d70, 0x006410d0, 0x006410e0
PU_UPDATE, PU_STATE_EXISTS, PU_BARS, PU_SET_TYPE, PU_DELETE = 0x006411f0, 0x006412f0, 0x00641320, 0x006671e0, \
    0x00667200
PU_VTABLE, PU_SIZE = 0x0077e1a0, 0x78
# ArmAppearance (sprite\armactor.cpp; its drawBars is the base's).
ARM_INIT, ARM_BOUNDS, ARM_RENDER, ARM_UPDATE, ARM_DELETE = 0x006397b0, 0x00639820, 0x00639a50, 0x00639c80, 0x00655ce0
ARM_VTABLE, ARM_SIZE, APPR_BARS = 0x0077d180, 0x78, 0x006ab940
# VFXBuildingAppearance (sprite\Bactor.cpp).
BLD_INIT, BLD_BOUNDS, BLD_RENDER, BLD_UPDATE, BLD_DAMAGE = 0x0063a0f0, 0x0063a1c0, 0x0063a530, 0x0063a130, 0x0063a170
BLD_BARS, BLD_DELETE, BLD_VTABLE, BLD_SIZE = 0x0063a960, 0x006531c0, 0x0077cd50, 0x98
# ElementalActor (sprite\lactor.cpp).
ELM_INIT, ELM_BOUNDS, ELM_RENDER, ELM_UPDATE, ELM_DELETE = 0x0063c570, 0x0063c6f0, 0x0063c950, 0x0063cbc0, 0x0065bec0
ELM_BARS, ELM_SET_GESTURE, ELM_GOAL, ELM_SPEED, ELM_JUMP = 0x0063ce50, 0x0065be80, 0x0063c510, 0x0063c6c0, 0x0063c640
ELM_MAGNITUDE, ELM_FRAMES_IN, ELM_VELOCITY_OF, ELM_GET_GESTURE = 0x0063c690, 0x0063c480, 0x0063c4c0, 0x0065bea0
ELM_VTABLE, ELM_SIZE = 0x0077db24, 0xb8
# MechActor (sprite\Mactor.cpp).
MECH_INIT, MECH_BOUNDS, MECH_RENDER, MECH_UPDATE, MECH_DELETE = 0x0063d110, 0x0063d820, 0x0063df50, 0x0063eaa0, 0x00676e70
MECH_BARS, MECH_SET_GESTURE, MECH_GOAL, MECH_COMBAT, MECH_JUMP = 0x006400c0, 0x0063ce70, 0x0063cf70, 0x0063d520, 0x0063d5f0
MECH_MAGNITUDE, MECH_FRAMES_IN, MECH_VELOCITY_OF, MECH_HOT_SPOT = 0x0063d640, 0x0063ceb0, 0x0063cef0, 0x0063cf30
MECH_PATH, MECH_FORCE_STOP, MECH_CHECK_STOP, MECH_HIT, MECH_PRELOAD = 0x0063d770, 0x0063d7d0, 0x0063d7e0, 0x0063ce60, \
    0x0063cf50
MECH_SHADOWS_DESTROY, CALC_ROTATION, DRAW_BOX = 0x0063fef0, 0x0063daa0, 0x0063ff70
MECH_VTABLE, MECH_SIZE = 0x0077f038, 0x1ac
# What a mech's appearance calls outside it: BattleMech::createJumpFX, SoundSystem::playDigitalSample (through
# soundSystem); Mactor.cpp's globals, Scenario's step keys; the shadows' table and count.
JUMP_FX, PLAY_SAMPLE, SOUND_SYSTEM = 0x0067b140, 0x0073a6f0, 0x00809454
SINGLE_STEP, NEXT_STEP, PREV_STEP, SHADOW_SHAPES, NUM_SHADOWS = 0x0078db34, 0x00809430, 0x00809434, 0x007d8700, \
    0x007d8704
# The words a mech's init leaves (the block's): the flips, firing, the transition's step, +0xe4, the jump's direction and
# distance, the gun pose's reset; the four kept in the block (the port's too).
MECH_LEFT = (0xa4, 0xa8, 0xac, 0xb0, 0xc4, 0xd8, 0xe4, 0x100, 0x104, 0x108, 0x110, 0x1a4)
MECH_HELD = (0x124, 0x128, 0x16c, 0x170)
# A mech's height tables (its type's +0x7c): 20 (the hot spots), 64 frames each.
HEIGHT_TABLES, HEIGHT_FRAMES = 20, 64
# The palette's fade tables (gamePalette's +0x7c numBitmapHazeLevels, +0x90 numFadeTables, +0x94 fadeTables): a
# pop-up's recolor table is fade table (its +0x60 + 2 * HAZE).
GAME_PALETTE, HAZE, FADE_TABLES, PALETTE_AT = 0x007f09a8, 4, 12, 0x58000000
# The draw list, stood in for; Fatal.
ELEMENT_NEW, LIST_ADD, OPEN_GROUP_AT, FATAL = 0x006b1930, 0x006b15b0, 0x006b1850, 0x00644180
ELEMENT_KINDS = {0x007806c8: 0, 0x007806d4: 3, 0x007806dc: 4, 0x007806d8: 6}
ELEMENT_WORDS = {0: 9, 3: 10, 4: 14, 6: 49}  # from +4
# Globals.
GLOBAL_PANE, ELEMENT_LIST, TEMP_BUFFER, UNIT_X = 0x007f09c8, 0x007f094c, 0x007f09bc, 0x007d8f30
FRAME_LENGTH, HOME_TEAM, DRAW_GRID = 0x00794730, 0x007e4944, 0x00809f68

WIDTH, HEIGHT = 640, 480
WINDOW_AT, BEFORE = 0x80101000, 0x100000
ELEMENTS_AT, ELEMENTS_SIZE = 0x50000000, 0x1000000
POOL_SIZE, MAX_ELEMENTS, MAX_GROUPS = 0x400000, 60000, 4096
OBJECT_SIZE = 0xa00
# The types whose State3 has tables of no shapes at some facings (docs/appearance.md, "Tables naming a frame let
# go"): such a frame's stale owner word makes the original crash when the frame is let go, so these are kept out of
# State3 here (whether the game puts them there is MC1-48's check).
EMPTY_STATE3 = (0x02000007, 0x020000c1, 0x020000c2, 0x020000c3, 0x020000c4)
# setTypeId, setDamageLvl, drawBars, drawSelectBox, drawSelectBrackets, setDestroyed, setVelocityPercentage
VOID_OPS = (3, 4, 5, 6, 7, 13, 18, 32, 39, 42, 43)
# Each kind (the appearance id's top byte): its functions, its size, the object classes that make it (VFX: some
# drawn shifted, one with a health bar, others; GV: a ground vehicle, the camera drone, a train car, a turret), the
# offsets of the frames it names, and its fields the original leaves as the heap's bytes until a call writes them
# (offset: the flag naming that call).
KINDS = {
    2: dict(name='VFX', init=VFX_INIT, bounds=VFX_BOUNDS, render=VFX_RENDER, update=VFX_UPDATE, bars=VFX_BARS,
            set_type=VFX_SET_TYPE, state_exists=VFX_STATE_EXISTS, delete=VFX_DELETE, vtable=VFX_VTABLE,
            size=VFX_SIZE, classes=(0x15, 0x16, 0x17, 0x1b, 0x0c, 0x21), shapes=(0x3c,),
            unwritten={0x50: 'updated', 0x6c: 'damaged'}),
    5: dict(name='GV', init=GV_INIT, bounds=GV_BOUNDS, render=GV_RENDER, update=GV_UPDATE, bars=GV_BARS,
            set_type=GV_SET_TYPE, state_exists=GV_STATE_EXISTS, delete=GV_DELETE, vtable=GV_VTABLE, size=GV_SIZE,
            classes=(3, 0x1c, 0x1d, 0x1e), shapes=(0x3c, 0x40),
            unwritten={0x54: 'rendered', 0x58: 'rendered', 0x7c: 'rendered', 0x84: 'never'}),
    # A pop-up's: a gate, a turret, a ground vehicle (the classes that make one). +0x60 is compared as render read
    # it (the port's from its block, put there as the original's held); +0x64 is never written.
    9: dict(name='PU', init=PU_INIT, bounds=PU_BOUNDS, render=PU_RENDER, update=PU_UPDATE, bars=PU_BARS,
            set_type=PU_SET_TYPE, state_exists=PU_STATE_EXISTS, delete=PU_DELETE, vtable=PU_VTABLE, size=PU_SIZE,
            classes=(0x1f, 0x1e, 3), shapes=(0x3c,), unwritten={0x64: 'never'}),
    # An arm's: a bullet, debris, a jet, a laser. +0x58 (the frame rate) is the heap's bytes until update sets it.
    6: dict(name='Arm', init=ARM_INIT, bounds=ARM_BOUNDS, render=ARM_RENDER, update=ARM_UPDATE, bars=APPR_BARS,
            set_type=None, state_exists=None, delete=ARM_DELETE, vtable=ARM_VTABLE, size=ARM_SIZE,
            classes=(0x12, 0x13, 0x19, 0x1a), shapes=(0x40,), unwritten={0x58: 'updated'}),
    # A building's. +0x50 is never written (its update isn't VFX's); +0x88 (the tile) is compared as render read
    # it (the port's from its block, put there as the original's held); +0x90 (the tile frame) is the block's word
    # until render writes it, before anything reads it.
    7: dict(name='Building', init=BLD_INIT, bounds=BLD_BOUNDS, render=BLD_RENDER, update=BLD_UPDATE, bars=BLD_BARS,
            set_type=None, state_exists=None, delete=BLD_DELETE, vtable=BLD_VTABLE, size=BLD_SIZE,
            classes=(0x10,), shapes=(0x3c, 0x90), unwritten={0x50: 'never', 0x90: 'rendered'}),
    # An elemental's (its object's class isn't read). +0x5c (the gesture asked for) is compared as the block holds
    # it (the port's from its block, put there as the original's held) till setGesture sets it, as
    # Scenario::createPartObject does at once; +0x68 and +0x88 are never written.
    # A mech's (its object a mech, class 2): its four parts' frames. Nothing is left unwritten in the comparison:
    # the words init leaves are put in the port's from the original's block when it is made.
    1: dict(name='Mech', init=MECH_INIT, bounds=MECH_BOUNDS, render=MECH_RENDER, update=MECH_UPDATE, bars=MECH_BARS,
            set_type=None, state_exists=None, delete=MECH_DELETE, vtable=MECH_VTABLE, size=MECH_SIZE,
            classes=(2,), shapes=(0x40, 0x44, 0x48, 0x4c), unwritten={}),
    8: dict(name='Elemental', init=ELM_INIT, bounds=ELM_BOUNDS, render=ELM_RENDER, update=ELM_UPDATE, bars=ELM_BARS,
            set_type=None, state_exists=None, delete=ELM_DELETE, vtable=ELM_VTABLE, size=ELM_SIZE,
            classes=(4,), shapes=(0x3c,), unwritten={0x68: 'never', 0x88: 'never'}),
}


def asm_int(off):  # mov eax, [ecx+off]; ret
    return b'\x8b\x81' + struct.pack('<I', off) + b'\xc3'


def asm_float(off):  # fld dword [ecx+off]; ret
    return b'\xd9\x81' + struct.pack('<I', off) + b'\xc3'


def asm_copy(src, words, pop):
    """A struct returned through the hidden pointer: `words` dwords from [ecx+src]; returns the pointer."""
    code = b'\x8b\x44\x24\x04'  # mov eax, [esp+4]
    for k in range(words):
        code += b'\x8b\x91' + struct.pack('<I', src + 4 * k)  # mov edx, [ecx+src+4k]
        code += b'\x89\x50' + bytes((4 * k,))                 # mov [eax+4k], edx
    return code + b'\xc2' + struct.pack('<H', pop)


class Renders(Appearances):
    def __init__(self, rng):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        for name in ('probe_vfx_window', 'probe_vfx_pane'):
            fn = getattr(p, name)
            fn.argtypes, fn.restype = VFX_SIGNATURES[name]
        self.rng = rng
        # The screen (drawing.py's), the temp buffer, UnitX (made at the game's start).
        o.uc.mem_map(WINDOW_AT - 0x1000 - BEFORE, BEFORE + ((WIDTH * (HEIGHT + 2) + 0x2000 + 0xfff) & ~0xfff))
        self.pbuf = ctypes.create_string_buffer(WIDTH * HEIGHT)
        owindow, opane = o.alloc(20), o.alloc(20)
        o.write(owindow, struct.pack('<IiiII', WINDOW_AT, WIDTH - 1, HEIGHT - 1, 0, 0))
        o.write(opane, struct.pack('<Iiiii', owindow, 0, 0, WIDTH - 1, HEIGHT - 1))
        p.probe_vfx_window(0, self.pbuf, WIDTH - 1, HEIGHT - 1)
        p.probe_vfx_pane(0, 0, 0, 0, WIDTH - 1, HEIGHT - 1)
        o.u32(GLOBAL_PANE, opane)
        o.u32(TEMP_BUFFER, o.alloc(0x1fa40))
        o.write(UNIT_X, struct.pack('<3f', 1.0, 0.0, 0.0))
        self.team = o.alloc(0x20)
        o.u32(HOME_TEAM, self.team)
        # The palette's fade tables, the same bytes on both sides.
        tables = bytes(rng.randrange(256) for _ in range(FADE_TABLES * 0x100))
        # (in a region of their own, so the heaps' addresses stay as the other tests have them).
        o.uc.mem_map(PALETTE_AT, 0x10000)
        palette, self.fade_at = PALETTE_AT, PALETTE_AT + 0x100
        o.write(self.fade_at, tables)
        o.write(palette + 0x7c, struct.pack('<i', HAZE))
        o.write(palette + 0x90, struct.pack('<iI', FADE_TABLES, self.fade_at))
        o.u32(GAME_PALETTE, palette)
        self.probe.probe_ar_palette(HAZE, FADE_TABLES, tables)
        self.tints = {'fresh': 0, 'valid': 0, 'none': 0, 'past': 0, 'fresh blocks': 0, 'reused': 0}
        self.deleted = False
        self.reopened = {}
        self.arm_names = {}  # an arm element's type name: its owner's number, "unknown", or one filling all 8 bytes
        self.tiles = {'fresh blocks': 0, 'reused': 0, 'none': 0, 'a tile': 0, 'past': 0, 'drawn': 0,
                      'past their table': 0}
        self.gestures = {'fresh blocks': 0, 'reused': 0, 'goals set': 0, 'goals refused': 0, 'one past the last': 0,
                         'jumps set': 0, 'jumps landed': 0, 'status cleared': 0, 'rescaled': 0}

        # The draw list: groups and elements recorded, the elements in a region emptied each frame.
        o.uc.mem_map(ELEMENTS_AT, ELEMENTS_SIZE)
        self.groups, self.next_element = [], ELEMENTS_AT

        def element_new(o):
            at = self.next_element
            self.next_element += (o.arg(0) + 7) & ~7
            if self.next_element > ELEMENTS_AT + ELEMENTS_SIZE:
                raise Fail('the elements\' region is full (test bug)')
            return at

        def add(o):
            self.groups[-1][2].append(o.arg(0))
            return 0

        def open_group(o):
            # The group open till now sorted as the list sorts it (ElementGroup::sort: greatest depth first, by
            # swaps, so equal depths keep the order the swaps leave), then the next opened.
            _, sortable, made = self.groups[-1]
            if sortable and len(made) > 1:
                depth = lambda e: struct.unpack('<f', self.o.read(e + 4, 4))[0]
                for i in range(len(made)):
                    for j in range(i, len(made)):
                        if depth(made[i]) < depth(made[j]):
                            made[i], made[j] = made[j], made[i]
            if len(self.groups) >= MAX_GROUPS:
                raise Fail('the draw list\'s groups are all used (test bug)')
            self.groups.append((o.arg(0), o.arg(1), []))
            return 0

        def fatal(o):
            raise OriginalFatal(o.arg(0), self.text(o.arg(1)))
        o.stub_function(ELEMENT_NEW, element_new)
        o.stub_function(LIST_ADD, add, 4)
        o.stub_function(OPEN_GROUP_AT, open_group, 8)
        o.stub_function(FATAL, fatal)
        o.u32(ELEMENT_LIST, o.alloc(0x40))
        p.probe_ar_setup(POOL_SIZE, MAX_ELEMENTS, MAX_GROUPS)
        p.probe_ar_fatal_hooks()
        p.probe_heap_next_address(self.next_reserve)
        self.after_setup = (self.next_reserve,)

        # The objects' vtable: the slots the appearances call, each a routine reading the object's answer; any
        # other a trap.
        def trap(o):
            raise Fail('the original called an object\'s function the stand-in hasn\'t (test bug)')
        trap_at = o.code(b'\xcc' * 16)
        o.stub_function(trap_at, trap)
        self.vtable = o.alloc(0x400)
        for slot in range(0, 0x400, 4):
            o.u32(self.vtable + slot, trap_at)
        for slot, code in ((0x10, asm_int(0x14)), (0x6c, asm_copy(0x18, 3, 4)), (0xa4, asm_copy(0x100, 2, 8)),
                           (0xac, asm_copy(0x110, 9, 4)), (0xb8, asm_int(0x140)), (0xc0, asm_float(0x158)),
                           (0x144, asm_int(0x15c)), (0x174, asm_int(0x34)), (0x1b0, asm_float(0x14c)),
                           (0x1c0, asm_int(0x150)), (0x274, asm_float(0x154))):
            o.u32(self.vtable + slot, o.code(code))
        # A mech's: setFrame (9 floats to +0x110), isDestroyed (status 2), getPilot (+0x8f0), handleFall (recorded).
        set_frame = b'\x8b\x44\x24\x04' + b''.join(b'\x8b\x50' + bytes((4 * k,)) + b'\x89\x91' +
                                                    struct.pack('<I', 0x110 + 4 * k) for k in range(9)) + b'\xc2\x04\x00'
        for slot, code in ((0xb0, set_frame), (0xbc, b'\x31\xc0\x83\x79\x30\x02\x0f\x94\xc0\xc3'),
                           (0x110, asm_int(0x8f0))):
            o.u32(self.vtable + slot, o.code(code))
        self.mech_calls = {}  # each object's (falls, last fall, jump effects); the sounds (count, last)
        self.sounds = [0, 0xffffffff]

        def handle_fall(o):
            got = self.mech_calls.setdefault(o.ecx, [0, 0xffffffff, 0])
            got[0], got[1] = got[0] + 1, o.arg(0)
            return 0

        def jump_fx(o):
            self.mech_calls.setdefault(o.ecx, [0, 0xffffffff, 0])[2] += 1
            return 0

        def play_sample(o):
            self.sounds[0] += 1
            self.sounds[1] = o.arg(0)
            return 0
        fall_at = o.code(b'\xcc' * 16)
        o.stub_function(fall_at, handle_fall, 4)
        o.u32(self.vtable + 0x37c, fall_at)
        o.stub_function(JUMP_FX, jump_fx)
        o.stub_function(PLAY_SAMPLE, play_sample, 0x14)
        o.u32(SOUND_SYSTEM, o.alloc(0x40))
        self.mech_counts = {'goals set': 0, 'goals refused': 0, 'jumps set': 0, 'gestures': set(), 'states': set(),
                            'falls told': 0, 'jump effects': 0, 'sounds': 0, 'turned round': 0, 'gun poses': 0,
                            'single steps': 0, 'paths': 0}
        self.objects = []      # (original's block, port's)
        self.heights = {}      # a mech object's height tables: (pointers, values)
        self.single_step = 0
        self.appearances = []  # dicts: ident, type (a, c), block, port, obj, updated, damaged
        self.fatal_text = ctypes.create_string_buffer(512)
        self.counts = {'empty frames': 0, 'unchecked frames': 0, 'restarts': 0, 'freed draws': 0, 'fatals': 0, 'calls': 0, 'elements': 0, 'drawn': 0, 'pixels': 0, 'frames': 0, 'past tables': 0}
        self.eye_words = bytearray(0x100)

    # The world.
    def set_eye(self):
        r, w = self.rng, bytearray(0x100)
        angle = r.choice((30.0, 45.0, r.uniform(0, 360)))
        for off, v in ((0x0c, math.sin(math.radians(angle))), (0x10, math.cos(math.radians(angle))),
                       (0x14, WIDTH), (0x18, HEIGHT), (0x1c, WIDTH / 2), (0x20, HEIGHT / 2),
                       (0xbc, r.uniform(-3000, 3000)), (0xc0, r.uniform(-3000, 3000)), (0xc4, r.uniform(-50, 200))):
            struct.pack_into('<f', w, off, v)
        if r.random() < 0.1:
            struct.pack_into('<2f', w, 0x14, r.uniform(-10, 900), r.uniform(-10, 700))
        struct.pack_into('<i', w, 0xd0, r.randrange(1, 4))
        struct.pack_into('<i', w, 0xe0, r.choice((1, 100, 1, 100, 50)))
        self.o.write(self.orig_eye, bytes(w))
        self.o.u32(EYE, self.orig_eye)
        self.probe.probe_ar_eye(bytes(w))
        self.eye_words = w

    def set_world(self):
        r = self.rng
        length = r.choice((0.0, 0.016, 0.05, 0.05, 0.1, 0.25, 1.0, r.uniform(0, 0.3)))
        home, grid = r.randrange(0, 3), int(r.random() < 0.1)
        self.o.write(FRAME_LENGTH, struct.pack('<f', length))
        self.o.u32(self.team + 8, home)
        self.o.u32(DRAW_GRID, grid)
        self.probe.probe_ar_world(length, home, grid)
        # Mactor.cpp's single step (the FIT's SingleStep, 1 in the exe) and Scenario's step keys: stepped mostly by
        # time, sometimes by the keys.
        single = int(r.random() < 0.15)
        nxt, prev = (int(r.random() < 0.5), int(r.random() < 0.3)) if single else (0, 0)
        for addr, v in ((SINGLE_STEP, single), (NEXT_STEP, nxt), (PREV_STEP, prev)):
            self.o.u32(addr, v)
        self.probe.probe_ar_mech_globals(single, nxt, prev)
        self.single_step = single

    def set_object(self, k, first=False):
        r, (ob, pb, kind) = self.rng, self.objects[k]
        img = bytearray(self.o.read(ob, OBJECT_SIZE)) if not first else bytearray(OBJECT_SIZE)
        img[0:4] = struct.pack('<I', self.vtable)
        if first or r.random() < 0.2:
            struct.pack_into('<i', img, 4, r.choice(KINDS[kind]['classes']))
            struct.pack_into('<2i', img, 0x8c, r.randrange(-60, 61), r.randrange(-60, 61))
            struct.pack_into('<i', img, 0x164, r.randrange(0, 2000) if kind != 6 or r.random() < 0.9 else
                             r.choice((1234567, 12345678, -123456, -1234567, -0x80000000, 0x7fffffff)))
            struct.pack_into('<i', img, 0x190, r.choice((0, 1, 10, 40, 100, r.randrange(0, 500))))
        struct.pack_into('<I', img, 0x14, ob + 0x160)
        struct.pack_into('<3f', img, 0x18, r.uniform(-3000, 3000), r.uniform(-3000, 3000), r.uniform(-20, 80))
        struct.pack_into('<i', img, 0x28, r.choice((0, 0, 0, 1, 1, 2)))
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 1, 2, 0x102, 3)))
        struct.pack_into('<i', img, 0x34, r.randrange(0, 3))
        struct.pack_into('<2f', img, 0x100, r.uniform(-120, WIDTH + 120), r.uniform(-120, HEIGHT + 120))
        a = r.choice((0.0, 90.0, 180.0, -90.0, r.uniform(-360, 360), r.uniform(-360, 360)))
        x, y = math.cos(math.radians(a)), math.sin(math.radians(a))
        if r.random() < 0.05:
            x, y = r.choice(((1.0000001, 0.0), (-1.0000001, -0.0), (1.0000001, -1e-7)))
        struct.pack_into('<9f', img, 0x110, x, y, 0.0, -y, x, 0.0, 0.0, 0.0, 1.0)
        struct.pack_into('<i', img, 0x140, r.randrange(0, 2))
        damage_level = struct.unpack_from('<i', img, 0x190)[0]
        struct.pack_into('<f', img, 0x158, r.uniform(-5, max(damage_level, 1) * 1.3))
        struct.pack_into('<i', img, 0x15c, int(r.random() < 0.1))
        struct.pack_into('<f', img, 0x14c, r.uniform(0, 50))
        struct.pack_into('<i', img, 0x150, r.choice((0, 0, 0, 1, 2)))
        struct.pack_into('<f', img, 0x154, r.uniform(0, 1))
        # The vehicles': a camera drone's +0x94, a turret's facing, a refit vehicle's flag and full load, a vehicle's
        # turret angle, a train car's type's bar length.
        struct.pack_into('<i', img, 0x94, r.choice((0, 1, -1, 7)))
        struct.pack_into('<f', img, 0xd8, r.choice((0.0, 180.0, -180.0, r.uniform(-400, 400), r.uniform(-400, 400))))
        struct.pack_into('<I', img, 0x10c, ob + 0x1c0)
        img[0x1e4] = r.choice((0, 1, 20, 40, r.randrange(256)))
        struct.pack_into('<f', img, 0x8ac, r.choice((0.0, r.uniform(-200, 200), r.uniform(-600, 600))))
        struct.pack_into('<i', img, 0x8c8, r.choice((0, 0, 1)))
        # A turret's +0xe4 (its bar drawn or not), a mover's +0x144 and +0x148 (a pop-up's bar drawn while +0x148
        # is from 0 to +0x144).
        struct.pack_into('<i', img, 0xe4, r.choice((0, 1, 1, 5)))
        struct.pack_into('<2f', img, 0x144, r.choice((0.0, 1.0, r.uniform(-5, 20))), r.choice((0.0, -1.0, r.uniform(-5, 20))))
        if first or r.random() < 0.2:
            struct.pack_into('<i', img, 0x1a4, r.choice((0, 1, 10, 100, r.randrange(0, 500))))
        if kind == 1:
            self.mech_object(k, img, first)
        if self.nan and r.random() < self.nan:
            self.nan_answer(img, kind)
        self.o.write(ob, bytes(img))
        self.probe.probe_ar_object_set(pb, bytes(img))

    def nan_answer(self, img, kind):
        """A NaN in one of the object's answers (test_appearance_nan.py): where it is on screen, its facing (not a
        vehicle's: the original's turret loop never ends on a NaN, docs/fixes.md), its damage, a pop-up's bar
        values, a mech's torso or arm turn or its place (the jump's direction)."""
        r, nan = self.rng, float('nan')
        offs = [0x100, 0x104, 0x158, 0x144, 0x148]
        if kind != 5:
            offs += [0x110, 0x114, 0x110]
        if kind == 1:
            offs += [0x8e0, 0x8e4, 0x8e8, 0x18]
        off = r.choice(offs)
        struct.pack_into('<f', img, off, nan)
        self.nans[off] = self.nans.get(off, 0) + 1

    def mech_object(self, k, img, first):
        """A mech's answers: its status (4, which a stop keeps, and 5, a park's), its torso's and arms' turns, the
        damage scale, its pilot (+0x8f0; its +0x964 and +0xa74) and its type's height tables (+0x7c)."""
        r, o, ob = self.rng, self.o, self.objects[k][0]
        struct.pack_into('<i', img, 0x30, r.choice((0, 0, 0, 1, 2, 4, 4, 5, 0x104)))
        struct.pack_into('<i', img, 0x140, int(r.random() < 0.15))
        if first or r.random() < 0.15:
            for off in (0x8e0, 0x8e4, 0x8e8):
                struct.pack_into('<f', img, off, r.choice((0.0, 0.0, 30.0, -45.0, 180.0, r.uniform(-200, 200))))
            struct.pack_into('<f', img, 0x934, r.choice((1.0, 10.0, r.uniform(0.5, 100))))
        if first:
            pilot = o.alloc(0xa80)
            o.write(pilot, bytes(0xa80))
            struct.pack_into('<I', img, 0x8f0, pilot)
            # The tables: the jump's (hot spot 16) a crouch, a rise and a fall; others flat, a jump or noise.
            values = []
            for t in range(HEIGHT_TABLES):
                shape = 'jump' if t == 16 and r.random() < 0.85 else r.choice(('flat', 'jump', 'noise', 'jump'))
                if shape == 'flat':
                    table = [0.0] * HEIGHT_FRAMES
                elif shape == 'noise':
                    table = [r.uniform(-2, 10) for _ in range(HEIGHT_FRAMES)]
                else:
                    down, up = r.randrange(0, 6), r.randrange(2, 14)
                    table = [-0.5 * i for i in range(down)] + [-0.5 * down + 2.0 * i for i in range(up)]
                    top = table[-1]
                    table += [max(top - 1.5 * i, 0.0) for i in range(1, HEIGHT_FRAMES - len(table) + 1)]
                values += table[:HEIGHT_FRAMES]
            data = o.floats(values)
            ptrs = o.alloc(4 * HEIGHT_TABLES)
            for t in range(HEIGHT_TABLES):
                o.u32(ptrs + 4 * t, data + 4 * HEIGHT_FRAMES * t)
            self.heights[ob] = (ptrs, data)
            struct.pack_into('<I', img, 0x160 + 0x7c, ptrs)
            self.probe.probe_ar_object_heights(self.objects[k][1], HEIGHT_TABLES, HEIGHT_FRAMES,
                                               (F * len(values))(*values))
        pilot = struct.unpack_from('<I', img, 0x8f0)[0]
        if first or r.random() < 0.1:
            o.u32(pilot + 0x964, r.choice((4, 4, 0, 3)))
        struct.pack_into('<i', img, 0x940, o.r32(pilot + 0x964))
        img[0x944] = o.read(pilot + 0xa74, 1)[0]

    def compare_object(self, ap, what):
        """What a mech's appearance did to its object: its frame (turned round), its turns (put straight), its
        status, its pilot's +0xa74, the falls, jump effects and sounds it was told of."""
        o, ob = self.o, ap['obj']
        out = (U32 * 19)()
        k = next(i for i, x in enumerate(self.objects) if x[0] == ob)
        self.probe.probe_ar_object_get(self.objects[k][1], out)
        pilot = o.r32(ob + 0x8f0)
        calls = self.mech_calls.get(ob, [0, 0xffffffff, 0])
        orig = list(struct.unpack('<9I', o.read(ob + 0x110, 36))) + \
            list(struct.unpack('<3I', o.read(ob + 0x8e0, 12))) + \
            [o.r32(ob + 0x30), o.read(pilot + 0xa74, 1)[0]] + calls + self.sounds
        self.check(f'{ap["ident"]:#x} {what}: the mech (frame, turns, status, pilot, falls, jumps, sounds)',
                   [hex(v) for v in orig], [hex(v) for v in out])

    # The appearances.
    def make(self, ident):
        o, p = self.o, self.probe
        got = self.get(ident, 0)
        if got is None:
            return None
        a, c = got
        kind = KINDS[ident >> 24]
        if ident >> 24 == 5 and o.r32(a + 0x34) not in (1, 2):
            raise Fail(f'{ident:#x}: {o.r32(a + 0x34)} parts (the port draws one or two)')
        ob = o.alloc(OBJECT_SIZE)
        self.objects.append((ob, p.probe_ar_object_new(), ident >> 24))
        self.set_object(len(self.objects) - 1, first=True)
        block = self.call(APPR_NEW, args=(kind['size'],)) & 0xffffffff
        if block and kind['name'] == 'Elemental':
            # The gesture asked for (+0x5c) as its block holds it: a fresh block's -1 till setGesture.
            self.gestures['fresh blocks' if o.r32(block + 0x5c) == 0xffffffff else 'reused'] += 1
        if block and kind['name'] == 'Building':
            # A building's tile (+0x88) as its block holds it: a fresh block's -1 (none) till a hit sets it.
            self.tiles['fresh blocks' if o.r32(block + 0x88) == 0xffffffff else 'reused'] += 1
        if block and kind['name'] == 'PU':
            if not self.deleted:
                # Nothing let go in the list's heap yet: a fresh block, whose +0x60 is -1 (UserHeap::init fills the
                # heap with 0xff), so no table.
                self.check(f'{ident:#x}: a fresh block\'s +0x60', o.r32(block + 0x60), 0xffffffff)
                self.tints['fresh blocks'] += 1
            elif o.r32(block + 0x60) != 0xffffffff:
                self.tints['reused'] += 1  # a block that held something else at +0x60 before
        if block:
            o.u32(block + 4, 0x70000000)
            o.write(block + 8, bytes(0x34 - 4))
            o.u32(block, kind['vtable'])
            self.call(kind['init'], ecx=block, args=(0, 0))
            if kind['name'] == 'Arm':
                o.u32(block + 0x38, 0)  # the constructor: no owner
            if kind['name'] == 'Mech':
                o.u32(block + 0x38, ob)  # BattleMech::init's: the mech
            self.check(f'{ident:#x}: init', self.call(kind['init'], ecx=block, args=(a, ob)), 0)
        cp = p.probe_ar_new(ident >> 24, c, self.objects[-1][1])
        self.check(f'{ident:#x}: the appearance\'s block', block, p.probe_appr_user_block(cp) if cp else 0)
        if not block:
            self.full_heap_users += 1
            return None
        ap = {'ident': ident, 'kind': kind, 'a': a, 'c': c, 'block': block, 'port': cp, 'obj': ob,
              'updated': False, 'damaged': False, 'rendered': False, 'never': False, 'dead': False}
        self.appearances.append(ap)
        self.users_made.append((ident, a, c, block, cp))
        if kind['name'] == 'Arm' and self.rng.random() < 0.5:
            # A bullet's or a laser's: the owner, the object itself (Bullet::init, ProjectileLaser::init).
            o.u32(block + 0x38, ob)
            p.probe_ar_call(cp, 14, 1, 0)
        if kind['name'] == 'PU':
            # +0x60 as the original's block holds it, in the port's (its own block's bytes differ: tint()).
            p.probe_ar_block_put(cp, 0x60, struct.unpack('<i', o.read(block + 0x60, 4))[0])
        if kind['name'] == 'Building':
            p.probe_ar_block_put(cp, 0x88, struct.unpack('<i', o.read(block + 0x88, 4))[0])
        if kind['name'] == 'Elemental':
            p.probe_ar_block_put(cp, 0x5c, struct.unpack('<i', o.read(block + 0x5c, 4))[0])
        if kind['name'] == 'Mech':
            # The words init leaves, as the original's block holds them.
            for off in MECH_LEFT:
                p.probe_ar_call(cp, 41, off, struct.unpack('<i', o.read(block + off, 4))[0])
            for off in MECH_HELD:
                p.probe_ar_block_put(cp, off, struct.unpack('<i', o.read(block + off, 4))[0])
        self.compare_fields(ap, 'init')
        if kind['name'] == 'Mech':
            # Parked or standing (a walk or run now and then), as the mech's start sets it.
            g = self.rng.choice((0, 2, 2, 4, 7))
            self.op(ap, f'setGesture({g})', 30, MECH_SET_GESTURE, (g,), g)
        if kind['name'] == 'Elemental':
            # Scenario::createPartObject's: the part's gesture set at once.
            g = self.rng.randrange(max(o.r32(a + 0x30), 1))
            self.op(ap, f'setGesture({g})', 16, ELM_SET_GESTURE, (g,), g)
        return ap

    def compare_fields(self, ap, what):
        o, size = self.o, ap['kind']['size']
        orig = bytearray(o.read(ap['block'], size))
        img = ctypes.create_string_buffer(0x200)
        self.probe.probe_ar_image(ap['port'], img)
        port = bytearray(img.raw[:size])
        obj = struct.unpack_from('<I', orig, 0x10)[0]
        if obj != ap['obj']:
            raise Fail(f'{ap["ident"]:#x} {what}: the object: {obj:#x}, not the one given')
        orig[0:4], orig[0x10:0x14] = bytes(4), bytes(4)
        if ap['kind']['name'] == 'Arm':
            owner = struct.unpack_from('<I', orig, 0x38)[0]
            if owner not in (0, ap['obj']):
                raise Fail(f'{ap["ident"]:#x} {what}: the owner: {owner:#x}, not set')
            orig[0x38:0x3c] = struct.pack('<I', int(owner != 0))
        if ap['kind']['name'] == 'Mech':
            mech = struct.unpack_from('<I', orig, 0x38)[0]
            if mech not in (0, ap['obj']):
                raise Fail(f'{ap["ident"]:#x} {what}: the mech: {mech:#x}, not set')
            orig[0x38:0x3c] = struct.pack('<I', int(mech != 0))
            # The height table: 1 + its index in the type's tables.
            table = struct.unpack_from('<I', orig, 0xe8)[0]
            if table:
                ptrs = self.heights[ap['obj']][0]
                index = next((t for t in range(HEIGHT_TABLES) if o.r32(ptrs + 4 * t) == table), None)
                table = index + 1 if index is not None else 0xffffffff
            orig[0xe8:0xec] = struct.pack('<I', table)
        if ap['kind']['name'] in ('VFX', 'Building'):
            orig[0x65:0x68] = bytes(3)  # the sub-state byte's padding
            orig[0x68:0x6c] = struct.pack('<I', int(orig[0x68:0x6c] != bytes(4)))
        for off, flag in ap['kind']['unwritten'].items():
            if not ap[flag]:
                orig[off:off + 4] = port[off:off + 4] = bytes(4)
        self.counts['calls'] += 1
        if orig != port:
            k = next(i for i in range(size) if orig[i] != port[i]) & ~3
            raise Fail(f'{ap["ident"]:#x} {what}: the appearance differs at +{k:#x}: original '
                       f'{orig[k:k + 4].hex()}, port {port[k:k + 4].hex()} (original {orig.hex()}, port '
                       f'{port.hex()})')

    def op(self, ap, what, op, addr, args, x=0, y=0):
        """One call on both sides, its result and the fields compared. A Fatal must be the port's too, on the same
        call: the game ends there, so the appearance is called no more (None)."""
        try:
            a = self.call(addr, ecx=ap['block'], args=args) & 0xffffffff
            fatal = None
        except OriginalFatal as e:
            fatal = e.args
        c = self.probe.probe_ar_call(ap['port'], op, x, y) & 0xffffffff
        n = self.probe.probe_ar_fatals(self.fatal_text)
        port = self.fatal_text.value.decode('latin-1')
        if fatal is not None:
            line = f'{fatal[0]:08X} - {fatal[1]}'
            if n != 1 or line not in port:
                raise Fail(f'{ap["ident"]:#x} {what}: the original called Fatal ({line!r}); the port reported {n} '
                           f'({port[:200]!r})')
            ap['dead'] = True
            self.counts['fatals'] += 1
            return None
        if n:
            raise Fail(f'{ap["ident"]:#x} {what}: the port called Fatal ({port[:200]!r}); the original didn\'t')
        if self.empty_frame(ap):
            # A frame from a table of no shapes (a tree's State3 at some facings, docs/appearance.md): the original
            # reads its bounds and draws from past the table, the port nothing there (FIX (A)). This frame's list
            # and screen aren't compared, and the appearance is called no more.
            ap['dead'] = True
            self.unchecked = True
            self.counts['empty frames'] += 1
            return None
        if op not in VOID_OPS:  # a void function's eax is whatever it left there
            self.check(f'{ap["ident"]:#x} {what}', a, c)
        self.compare_fields(ap, what)
        return a

    def step(self, ap, k):
        """The update pass, one appearance: its object's answers changed, its state sometimes set, update. Then
        what its render does this frame chosen (the depth, a call more), so a second pass repeats it."""
        r, o = self.rng, self.o
        if ap['dead']:
            return
        self.set_object(k)
        roll, kind = r.random(), ap['kind']
        if kind['name'] == 'PU':
            if roll < 0.08:
                state = r.randrange(-1, 7)
                self.op(ap, f'setTypeId({state})', 3, PU_SET_TYPE, (state & 0xffffffff,), state)
            elif roll < 0.3:
                combat = r.choice((0, 1, 1, 2))
                was = o.r32(ap['block'] + 0x58)
                if self.op(ap, f'setCombatMode({combat})', 12, PU_COMBAT, (combat,), combat) is not None and \
                        was == 3 and o.r32(ap['block'] + 0x58) == 1:
                    # Reopened mid-close: the frame from how far it had closed (docs/appearance.md).
                    frame = struct.unpack('<i', o.read(ap['block'] + 0x40, 4))[0]
                    opening = o.r32(o.r32(ap['a'] + 0x2c) + 0x14 + 8)
                    key = 'negative' if frame < 0 else 'past the end' if frame >= opening else 'inside'
                    self.reopened[key] = self.reopened.get(key, 0) + 1
            elif roll < 0.32:
                self.op(ap, 'setDestroyed', 13, PU_DESTROYED, ())
        elif kind['name'] == 'GV':
            if roll < 0.12:
                state = r.randrange(-1, 6)
                self.op(ap, f'setTypeId({state})', 3, GV_SET_TYPE, (state & 0xffffffff,), state)
        elif kind['name'] == 'Arm':
            pass  # no state: only update
        elif kind['name'] == 'Elemental':
            self.elemental(ap, roll)
        elif kind['name'] == 'Mech':
            if self.mech(ap, roll) is None and ap['dead']:
                return
        elif kind['name'] == 'Building':
            if roll < 0.12:
                # Building::setDamage's: the damage rounded, at most 15 (any below 0 too).
                damage = r.choice((0, 1, 2, 3, 7, 15, -1, -6, r.randrange(0, 16)))
                ap['damaged'] = True
                self.op(ap, f'setDamageLvl({damage})', 4, BLD_DAMAGE, (damage & 0xffffffff,), damage)
            elif roll < 0.2:
                # A tile put in both blocks: one the type has, one past them, none, a large one.
                tile = r.choice((0, 1, r.randrange(0, 10), 9, 10, -1, 0x7fffffff))
                o.write(ap['block'] + 0x88, struct.pack('<i', tile))
                self.probe.probe_ar_block_put(ap['port'], 0x88, tile)
                self.compare_fields(ap, f'tile {tile}')
            elif roll < 0.23:
                # +0x08, which a building's update reads (a captured building's box flashes only when it is set).
                word = r.choice((0, 1))
                o.u32(ap['block'] + 8, word)
                self.probe.probe_ar_call(ap['port'], 15, word, 0)
                self.compare_fields(ap, f'+0x08 {word}')
        elif roll < 0.08:
            # A sub-state the type has (or none): the objects name only those, and one past the type's table reads
            # past its block.
            subs = self.sub_states(ap['a'])
            state, sub = r.randrange(-1, 7), r.choice((0xff, 0xff) + ((0, subs - 1, r.randrange(subs)) if subs else ()))
            if ap['ident'] in EMPTY_STATE3 and state == 3:
                state = 1
            self.op(ap, f'setTypeId({state}, {sub})', 3, VFX_SET_TYPE, (state & 0xffffffff, sub), state, sub)
        elif roll < 0.14 and ap['ident'] not in EMPTY_STATE3:  # setDamageLvl can choose State3
            damage = r.choice((0, 1, 3, 7, 12, 30, 80, r.randrange(0, 200)))
            ap['damaged'] = True
            self.op(ap, f'setDamageLvl({damage})', 4, VFX_DAMAGE, (damage,), damage)
        elif roll < 0.18:
            # A loop: nothing in the exe sets one (init's -1 and -1 stay), so the test writes the fields on both
            # sides to reach update's loop code. A loop with an end and no start (-1) would send the frame to -1,
            # which the original's shape draw reads before the table (docs/appearance.md): not a state play makes.
            start, end = r.randrange(-1, 6), r.choice((-1, r.randrange(0, 12)))
            if end != -1 and start == -1:
                start = 0
            o.write(ap['block'] + 0x58, struct.pack('<2i', start, end))
            self.probe.probe_ar_call(ap['port'], 11, start, end)
            self.compare_fields(ap, f'loop {start}..{end}')
        ap['updated'] = True
        before = (o.r32(ap['block'] + 0x58), o.r32(ap['obj'] + 0x30), o.r32(ap['block'] + 0x4c))
        turn_due = o.r32(ap['block'] + 0x164) | o.r32(ap['block'] + 0x168) if kind['name'] == 'Mech' else 0
        if self.op(ap, 'update', 0, kind['update'], ()) is None:
            return
        if kind['name'] == 'Mech':
            self.compare_object(ap, 'update')
            m = self.mech_counts
            # A half turn made (a turn due, +0x164 or +0x168, cleared); the gun up, raising or lowering.
            m['turned round'] += bool(turn_due) and not (o.r32(ap['block'] + 0x164) | o.r32(ap['block'] + 0x168))
            m['gun poses'] += bool(o.r32(ap['block'] + 0x198) | o.r32(ap['block'] + 0x19c) | o.r32(ap['block'] + 0x1a0))
            m['gestures'].add(o.r32(ap['block'] + 0xcc))
            m['states'].add(o.r32(ap['block'] + 0xd4))
            m['single steps'] += self.single_step
        if kind['name'] == 'Elemental':
            # A new gesture clears the object's status when it isn't disabled.
            status = o.r32(ap['obj'] + 0x30)
            self.check(f'{ap["ident"]:#x} update: the object\'s status', status,
                       self.probe.probe_ar_call(ap['port'], 24, 0, 0) & 0xffffffff)
            if before[1] != 0 and status == 0:
                self.gestures['status cleared'] += 1
            if before[0] == 2 and o.r32(ap['block'] + 0x58) != 2:
                self.gestures['jumps landed'] += 1
            if before[0] != o.r32(ap['block'] + 0x58) and before[2] != o.r32(ap['block'] + 0x4c):
                self.gestures['rescaled'] += 1
        ap['depth'] = r.choice((0, 100, 5000, -300, r.randrange(-100000, 100000)))
        ap['more'] = (r.random(), r.random() < 0.7, r.randrange(256), r.randrange(-2, 8))

    def elemental(self, ap, roll):
        """An elemental's calls, as the objects make them: a goal (one of each refusal, and one past the last
        gesture, which is let through: set back at once, as update would read past the table), a gesture, a speed,
        a jump, and its answers."""
        r, o, ident = self.rng, self.o, ap['ident']
        n = o.r32(ap['a'] + 0x30)
        if roll < 0.12:
            g = r.choice((0, 1, 2, 0, 1, -1, n, n + 1, r.randrange(max(n, 1))))
            got = self.op(ap, f'setGestureGoal({g})', 17, ELM_GOAL, (g & 0xffffffff,), g)
            self.gestures['goals set' if got == 0 else 'goals refused'] += 1
            if got == 0 and g >= n:
                self.gestures['one past the last'] += 1
                g = r.randrange(max(n, 1))
                self.op(ap, f'setGesture({g})', 16, ELM_SET_GESTURE, (g,), g)
        elif roll < 0.16:
            g = r.randrange(max(n, 1))
            self.op(ap, f'setGesture({g})', 16, ELM_SET_GESTURE, (g,), g)
        elif roll < 0.2:
            pct = r.choice((1.0, 0.5, 2.0, 0.75, r.uniform(0.2, 3.0)))
            bits = struct.unpack('<i', struct.pack('<f', pct))[0]
            self.op(ap, f'setVelocityPercentage({pct})', 18, ELM_SPEED, (bits & 0xffffffff,), bits)
        elif roll < 0.26 and n >= 3:
            dist = r.choice((0.0, 50.0, r.uniform(1, 400)))
            bits = struct.unpack('<i', struct.pack('<f', dist))[0]
            if self.op(ap, f'setJumpParameters({dist})', 19, ELM_JUMP, (bits & 0xffffffff,), bits) == 0:
                self.gestures['jumps set'] += 1
        elif roll < 0.28:
            # The jump's frames held (+0x8c), on both sides.
            word = r.choice((0, 1, 1))
            o.u32(ap['block'] + 0x8c, word)
            self.probe.probe_ar_call(ap['port'], 25, word, 0)
            self.compare_fields(ap, f'+0x8c {word}')
        elif roll < 0.34:
            # The answers: a float's (st0) or the gesture.
            which = r.randrange(4)
            g = r.choice((0, 1, 2, n - 1, n + 1, r.randrange(max(n, 1))))
            if g == n:
                g = n + 1  # one past the last is let through, and read past the table (FIX (A) in the port)
            if which == 3:
                self.op(ap, 'getGesture', 23, ELM_GET_GESTURE, ())
                return
            addr, op, args, what = ((ELM_MAGNITUDE, 20, (), 'getVelocityMagnitude'),
                                    (ELM_FRAMES_IN, 21, (g & 0xffffffff,), f'getNumFramesInGesture({g})'),
                                    (ELM_VELOCITY_OF, 22, (g & 0xffffffff,), f'getVelocityOfGesture({g})'))[which]
            self.call(addr, ecx=ap['block'], args=args)
            a = struct.pack('<f', o.st0())
            c = struct.pack('<i', self.probe.probe_ar_call(ap['port'], op, g, 0))
            self.check(f'{ident:#x} {what}', a.hex(), c.hex())
            self.compare_fields(ap, what)

    def mech(self, ap, roll):
        """A mech's calls, as BattleMech makes them: a goal (each state; the jump after its parameters), a gesture
        (refused after the first), the gun raised or lowered, a path, its answers; and the fields its mech sets (an
        arm or torso shot off, destroyed, the recolor table) put on both sides."""
        r, o, ident, block = self.rng, self.o, ap['ident'], ap['block']
        m = self.mech_counts
        if roll < 0.16:
            g = r.choice((0, 1, 2, 3, 4, 5, 6, 6, 7, 8, r.randrange(9), -1, 9))
            if o.r32(block + 0xd4) == 3 and r.random() < 0.5:
                g = 8  # the one way to gesture 0x10 (state 3's fall, transitionArray)
            if g == 6 and r.random() < 0.7:
                x, y, z = r.uniform(-400, 400), r.uniform(-400, 400), r.choice((0.0, r.uniform(-20, 20)))
                if self.nan and r.random() < self.nan:
                    # A NaN goal across: the jump's length NaN, its direction left undivided (0x0063f0e2, C3).
                    x = float('nan')
                    self.nans['jump x'] = self.nans.get('jump x', 0) + 1
                vec = o.floats((x, y, z))
                a = self.call(MECH_JUMP, ecx=block, args=(vec, 0)) & 0xffffffff
                c = self.probe.probe_ar_mech_jump(ap['port'], x, y, z) & 0xffffffff
                self.check(f'{ident:#x} setJumpParameters', a, c)
                self.compare_fields(ap, 'setJumpParameters')
                m['jumps set'] += a == 0
            got = self.op(ap, f'setGestureGoal({g})', 31, MECH_GOAL, (g & 0xffffffff,), g)
            m['goals set' if got == 0 else 'goals refused'] += 1
        elif roll < 0.18:
            g = r.choice((0, 2, 4, 7))
            self.op(ap, f'setGesture({g})', 30, MECH_SET_GESTURE, (g,), g)
        elif roll < 0.24:
            on = r.choice((0, 1, 1))
            self.op(ap, f'setCombatMode({on})', 32, MECH_COMBAT, (on,), on)
        elif roll < 0.3:
            steps = r.choice((-1, 0, 3, 3, 5))
            cur = r.choice((0, 1, 4, 5)) if steps >= 0 else 0
            path = 0
            if steps >= 0:
                path = o.alloc(0x24)
                o.write(path, bytes(0x18) + struct.pack('<3i', steps, 0, cur))
            self.op(ap, f'setMovePath({steps}, {cur})', 37, MECH_PATH, (path,), steps, cur)
            m['paths'] += steps > cur
        elif roll < 0.36:
            which = r.randrange(7)
            g = r.randrange(0x1c)
            if which < 3:
                addr, op, args, what = ((MECH_MAGNITUDE, 33, (), 'getVelocityMagnitude'),
                                        (MECH_FRAMES_IN, 34, (g,), f'getNumFramesInGesture({g})'),
                                        (MECH_VELOCITY_OF, 35, (g,), f'getVelocityOfGesture({g})'))[which]
                self.call(addr, ecx=block, args=args)
                a = struct.pack('<f', o.st0())
                c = struct.pack('<i', self.probe.probe_ar_call(ap['port'], op, g, 0))
                self.check(f'{ident:#x} {what}', a.hex(), c.hex())
                self.compare_fields(ap, what)
            else:
                addr, op, what = ((MECH_HOT_SPOT, 36, f'getHotSpotIndex({g})'), (MECH_CHECK_STOP, 38, 'checkStop'),
                                  (MECH_FORCE_STOP, 39, 'forceStop'), (MECH_HIT, 40, f'hitMech({g})'))[which - 3]
                result = self.op(ap, what, op, addr, (g,) if op in (36, 40) else (), g)
                if op == 39 and result is not None:
                    pass  # void: its eax isn't compared (VOID_OPS) only through the fields
        elif roll < 0.4:
            # A field the mech sets, put on both sides: an arm gone, destroyed, the recolor table (nothing in the
            # exe sets it but its init), the hold flags, the never-stop flag.
            off = r.choice((0x12c, 0x130, 0x18c, 0x18c, 0x158, 0x14c, 0x150, 0x1a8))
            v = r.choice((0, 1)) if off != 0x158 else r.choice((-1, 0, 1, FADE_TABLES - 2 * HAZE - 1))
            o.write(block + off, struct.pack('<i', v))
            self.probe.probe_ar_call(ap['port'], 41, off, v)
            self.compare_fields(ap, f'+{off:#x} {v}')
        elif roll < 0.405:
            self.op(ap, 'preloadGestures', 42, MECH_PRELOAD, (0, 0), 0)
        return True

    def stand_in_frame(self, table, frame):
        """Whether `frame` of the shape table at `table` is a tile stand-in's second frame: a table of two whose
        first frame's box is inverted (no pixels), the second's header at the table's end, so in the block's slack
        (docs/appearance.md, "A building's tile")."""
        o = self.o
        if frame < 1 or o.r32(table + 4) != 2:
            return False
        x0, y0, x1, y1 = struct.unpack('<4i', o.read(table + o.r32(table + 8) + 8, 16))
        return x0 > x1 or y0 > y1

    def empty_frame(self, ap):
        """Whether the original's appearance names a frame from a shape table of no shapes."""
        for off in ap['kind']['shapes']:
            flag = ap['kind']['unwritten'].get(off)
            if flag and not ap[flag]:
                continue  # still the block's word (a building's +0x90 before its first render)
            shape = self.o.r32(ap['block'] + off)
            table = self.o.r32(shape) if shape else 0
            if table != 0 and self.o.r32(table + 4) == 0:
                return True
        return False

    def sub_states(self, a):
        """The sub-states of the original's type at `a`: its table's block (the data heap's) in 0x14-byte entries."""
        table = self.o.r32(a + 0x30)
        if not table:
            return 0
        got = self.taken(self.o.r32(self.sm + 4), [table])
        return got[0][1] // 0x14 if got else 0

    def render(self, ap):
        """The render pass, one appearance: render, and the call more chosen."""
        o, ident, depth, kind = self.o, ap['ident'], ap['depth'], ap['kind']
        ap['rendered'] = True
        if kind['name'] == 'PU':
            self.tint(ap)
        if kind['name'] == 'Building':
            tile = o.r32(ap['block'] + 0x88)
            self.tiles['none' if tile == 0xffffffff else 'a tile' if tile < 10 else 'past'] += 1
        self.op(ap, f'render({depth})', 1, kind['render'], (depth & 0xffffffff,), depth)
        roll, cam, color, state = ap['more']
        if ap['dead']:
            pass
        elif roll < 0.15:
            self.op(ap, f'recalcBounds({"eye" if cam else "none"})', 2, kind['bounds'],
                    (self.orig_eye if cam else 0,), int(cam))
        elif roll < 0.2:
            self.op(ap, 'drawBars', 5, kind['bars'], ())
        elif roll < 0.23:
            self.op(ap, f'drawSelectBox({color})', 6, APPR_SELECT_BOX, (color,), color)
        elif roll < 0.26:
            self.op(ap, f'drawSelectBrackets({color})', 7, APPR_SELECT_BRACKETS, (color,), color)
        elif roll < 0.3 and kind['state_exists']:
            self.op(ap, f'stateExists({state})', 8, kind['state_exists'], (state & 0xffffffff,), state)
        elif roll < 0.35:
            out = o.alloc(8)
            self.call(APPR_SCREEN_POS, ecx=ap['block'], args=(out, self.orig_eye if cam else 0))
            got = (F * 2)()
            self.probe.probe_ar_screen_pos(ap['port'], int(cam), got)
            self.check(f'{ident:#x} getScreenPos({"eye" if cam else "none"})', o.read(out, 8),
                       struct.pack('<2f', *got))

    def tint(self, ap):
        """A pop-up's +0x60, the recolor table's index nothing writes (docs/appearance.md, "A pop-up's tint"): what
        the original's block holds put in the port's; sometimes first one of each kind of value put in both: 0, a
        table's, none (negative: a fresh block's -1), past the tables."""
        r, o = self.rng, self.o
        if r.random() < 0.25:
            valid = FADE_TABLES - 2 * HAZE
            word = r.choice((0, r.randrange(1, valid), -1, r.choice((-2, -0x80000000)), valid,
                             r.choice((valid + 1, 1000, 0x3f800000, 0x00ffffff - 2 * HAZE))))
            o.write(ap['block'] + 0x60, struct.pack('<i', word))
        word = struct.unpack('<i', o.read(ap['block'] + 0x60, 4))[0]
        self.probe.probe_ar_block_put(ap['port'], 0x60, word)
        valid = FADE_TABLES - 2 * HAZE
        self.tints['fresh' if word == 0 else 'none' if word < 0 else 'valid' if word < valid else 'past'] += 1

    def restart(self, what):
        """gRestartRender on both sides (the frames were all let go mid-frame), the same."""
        a, c = self.o.r32(RESTART_RENDER), self.probe.probe_ar_restart(0)
        self.check(f'{what}: gRestartRender', a, c)
        return a

    def reset_list(self):
        self.groups[:] = [(0, 1, [])]  # reset's group
        self.next_element = ELEMENTS_AT
        self.probe.probe_ar_frame()

    def render_pass(self, what):
        """ObjectQueue::render's: each object rendered, till the frames are all let go (gRestartRender)."""
        for ap in self.appearances:
            if not ap['dead'] and 'depth' in ap:
                self.render(ap)
                if self.restart(f'{what}: after {ap["ident"]:#x}\'s render'):
                    return

    def frame(self, what):
        """A frame as the game makes one: the objects updated, then Camera::render: the list reset, the objects
        rendered, and when that let go of every frame (gRestartRender), the flag cleared, the list reset and the
        objects rendered once more; then the list drawn."""
        o = self.o
        self.counts['frames'] += 1
        self.set_eye()
        self.set_world()
        for k, ap in enumerate(self.appearances):
            ap.pop('depth', None)
            self.step(ap, k)
        self.unchecked = False
        self.past_elements = set()
        self.reset_list()
        self.render_pass(what)
        if self.restart(what):
            self.counts['restarts'] += 1
            o.u32(RESTART_RENDER, 0)
            self.probe.probe_ar_restart(1)
            self.reset_list()
            self.render_pass(f'{what} (again)')
        if self.unchecked:
            self.counts['unchecked frames'] += 1
        else:
            self.compare_draw_list(what)
        if self.unchecked:
            pass
        elif self.restart(what):
            # Let go again: the original draws frames from blocks the shape heap let go, which the port reads as
            # empty (docs/appearance.md, "Drawing"); the list is compared, the pixels not.
            self.counts['freed draws'] += 1
        else:
            self.draw(what)
        self.compare_manager(what)

    def compare_draw_list(self, what):
        o = self.o
        room = 8 + 3 * 64 + 52 * MAX_ELEMENTS
        out = (U32 * room)()
        n = self.probe.probe_ar_list(out, room)
        port, k = list(out)[:n], 1
        self.check(f'{what}: the draw list\'s groups', len(self.groups), port[0])
        elements = []
        for depth, sortable, made in self.groups:
            got = port[k:k + 3]
            self.check(f'{what}: a group (depth, sortable, count)', [depth & 0xffffffff, sortable, len(made)],
                       [int(struct.unpack('<f', struct.pack('<I', got[0]))[0]) & 0xffffffff, got[1], got[2]])
            k += 3
            elements += made
        self.check(f'{what}: the elements', len(elements), port[k])
        k += 1
        for i, e in enumerate(elements):
            kind = ELEMENT_KINDS.get(o.r32(e))
            if kind is None:
                raise Fail(f'{what}: element {i}: vtable {o.r32(e):#x} (test bug)')
            words = ELEMENT_WORDS[kind]
            orig = list(struct.unpack(f'<{words}I', o.read(e + 4, 4 * words)))
            got = port[k + 1:k + 1 + words]
            if port[k] != kind:
                raise Fail(f'{what}: element {i}: kind original {kind}, port {port[k]}')
            if kind == 0:
                orig[8] = 0  # the table: none
            elif kind in (3, 4):
                # The recolor table: 1 + its offset in the fade tables (a pop-up's), else set or not.
                t = orig[7]
                orig[7] = t - self.fade_at + 1 if self.fade_at <= t < self.fade_at + FADE_TABLES * 0x100 else \
                    0xffffffff if t else 0
                if orig[7] == 0xffffffff and got[7] == 0:
                    # A pop-up's index past the fade tables: the original reads past them, the port draws with
                    # none (FIX (A)); that element isn't drawn.
                    orig[7] = 0
                    self.past_elements.add(i)
                if kind == 4 and not struct.pack('<2I', *got[10:12]).startswith(
                        (b'actor1\0', b'actor2\0', b'gvactor\0', b'armweap\0', b'bactor', b'mactor\0',
                                b'mshad')):
                    # No name written (a pop-up's): on both sides the element region's old bytes.
                    orig[10:14] = got[10:14] = [0, 0, 0, 0]
                if kind == 4:
                    # The name: strcpy'd, so past its end the pool's bytes; the type's: never written, but an
                    # arm's (its owner's type number, or "unknown"). A string filling all 8 bytes runs on past
                    # the element in the original (into the test's slack), the port keeps 8 (FIX (A)).
                    arm = struct.pack('<2I', *got[10:12]) in (b'armweap\0', b'mactor\0\0')
                    arm = arm or struct.pack('<2I', *got[10:12]).startswith(b'mactor\0')
                    if struct.pack('<2I', *got[10:12]) in (b'bactor1\0', b'bactor2\0'):
                        self.tiles['drawn'] += 1
                        if self.stand_in_frame(o.r32(e + 0xc), o.r32(e + 0x10)):
                            # Tiles 1 to 9 of most buildings are stand-ins whose zoomed-out frame lies past their
                            # bytes (only a reused block's tile names one): both sides read the block's slack, and
                            # the original once wrote through the wild pointer it gave. The element is compared, not
                            # drawn (docs/appearance.md).
                            self.tiles['past their table'] += 1
                            self.past_elements.add(i)
                    for w in (orig, got):
                        name = struct.pack('<4I', *w[10:14])
                        cut = lambda b: b[:b.index(0) + 1].ljust(8, b'\0') if 0 in b else b
                        w[10:14] = list(struct.unpack('<4I', cut(name[:8]) + (cut(name[8:]) if arm else bytes(8))))
                    if arm:
                        typed = struct.pack('<2I', *got[12:14])
                        key = 'unknown' if typed == b'unknown\0' else 'number' if 0 in typed else 'filling 8 bytes'
                        self.arm_names[key] = self.arm_names.get(key, 0) + 1
            else:
                # The health bar's polygon: only the count, the first two vertices' x and y and the flags are
                # written (vertex 0 at +0x10, vertex 1 at +0x28); the rest is the original's stack. The texture and
                # table: set or not.
                keep = {0, 1, 2, 3, 4, 9, 10} | set(range(2 + 0x94 // 4, 2 + 0xbc // 4))
                orig = [v if j in keep else 0 for j, v in enumerate(orig)]
                got = [v if j in keep else 0 for j, v in enumerate(got)]
                for j in (2 + 0xac // 4, 2 + 0xb8 // 4):
                    orig[j] = int(orig[j] != 0)
            if orig != got:
                j = next(x for x in range(words) if orig[x] != got[x])
                raise Fail(f'{what}: element {i} (kind {kind}): word +{4 * j + 4:#x}: original {orig[j]:#x}, port '
                           f'{got[j]:#x} (original {[hex(v) for v in orig]}, port {[hex(v) for v in got]})')
            k += 1 + words
        self.counts['elements'] += len(elements)
        self.drawn_elements = elements

    def draw(self, what):
        """The frame's elements drawn in the order made, on a screen of noise the same on both sides."""
        o, p = self.o, self.probe
        noise = bytes(self.rng.randrange(256) for _ in range(256)) * (WIDTH * HEIGHT // 256)
        o.write(WINDOW_AT, noise)
        ctypes.memmove(self.pbuf, noise, len(noise))
        for i, e in enumerate(self.drawn_elements):
            if i in self.past_elements:
                self.counts['past tables'] += 1
                continue
            self.call(o.r32(o.r32(e)), ecx=e)
            if self.past_elements:
                p.probe_ar_draw(i)
        if not self.past_elements:
            p.probe_ar_draw(-1)
        a, c = o.read(WINDOW_AT, WIDTH * HEIGHT), self.pbuf.raw
        if a != c:
            k = next(i for i in range(len(a)) if a[i] != c[i])
            diff = sum(1 for i in range(len(a)) if a[i] != c[i])
            # The first element drawn differently, each alone on the same noise.
            first = None
            for i, e in enumerate(self.drawn_elements):
                if i in self.past_elements:
                    continue
                o.write(WINDOW_AT, noise)
                ctypes.memmove(self.pbuf, noise, len(noise))
                self.call(o.r32(o.r32(e)), ecx=e)
                p.probe_ar_draw(i)
                if o.read(WINDOW_AT, WIDTH * HEIGHT) != self.pbuf.raw:
                    first = f'element {i} (vtable {o.r32(e):#x}: {o.read(e, 0x3c).hex()})'
                    break
            raise Fail(f'{what}: the screen differs at ({k % WIDTH}, {k // WIDTH}): original {a[k]}, port {c[k]} '
                       f'({diff} pixels); drawn alone, {first or "none differs"}')
        self.counts['drawn'] += len(self.drawn_elements)
        self.counts['pixels'] += sum(1 for i in range(0, len(a), 97) if a[i] != noise[i])

    def delete(self, ap):
        self.deleted = True
        self.call(ap['kind']['delete'], ecx=ap['block'], args=(1,))
        self.probe.probe_ar_delete(ap['port'])
        self.appearances.remove(ap)
        self.types = [t for t in self.types if self.in_list(t[1])]


def run(pick, per_type, count, heaps_every, seed, shape_size=0x400000, data_size=0x200000, heap_size=0x40000,
        kinds=(2,), nan=0.0):
    start = time.time()
    rng = random.Random(seed)
    t = Renders(rng)
    t.nan, t.nans = nan, {}
    t.probe.probe_set_heaps(None, None)
    ids = pick([i for i in appearance_ids(t.probe) if i >> 24 in kinds])
    t.probe.probe_set_heaps(t.sys_port, None)
    try:
        if t.init_manager(shape_size, data_size) != 0 or t.init_list(heap_size) != 0:
            raise Fail('init failed on both sides')
        made = 0
        for g, ident in enumerate(ids):
            t.set_turn(g + 2)
            for _ in range(per_type):
                made += t.make(ident) is not None
            for f in range(count):
                t.set_turn(t.turn + 1)
                t.frame(f'{ident:#x} frame {f}')
                if heaps_every and f % heaps_every == heaps_every - 1:
                    t.compare_all_heaps(f'{ident:#x} frame {f}')
            # Let go of all but one of them (each type's last user takes it from the list).
            for ap in list(t.appearances):
                if ap['ident'] == ident and rng.random() < 0.7:
                    t.delete(ap)
            t.compare_types(f'after {ident:#x}')
            t.compare_all_heaps(f'after {ident:#x}')
        for ap in list(t.appearances):
            t.delete(ap)
        t.compare_types('at the end')
        t.compare_all_heaps('at the end')
        if 1 in kinds:
            # The game's end: the shadows let go (the table too, when there were any).
            t.call(MECH_SHADOWS_DESTROY)
            out = (U32 * 2)()
            t.probe.probe_ar_destroy_shadows(1, out)
            t.check('destroyShadows: the table, the count', [t.o.r32(SHADOW_SHAPES), t.o.r32(NUM_SHADOWS)], list(out))
            t.compare_all_heaps('after destroyShadows')
        t.destroy()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    c = t.counts
    names = '+'.join(KINDS[k]['name'] for k in kinds)
    arms = f'; arm element names {t.arm_names}' if 6 in kinds else ''
    arms += f'; building tiles {t.tiles}' if 7 in kinds else ''
    arms += f'; elemental gestures {t.gestures}' if 8 in kinds else ''
    if 1 in kinds:
        m = dict(t.mech_counts)
        m['gestures'], m['states'] = sorted(m['gestures']), sorted(m['states'])
        m['falls told'] = sum(v[0] for v in t.mech_calls.values())
        m['jump effects'] = sum(v[2] for v in t.mech_calls.values())
        m['sounds'] = t.sounds[0]
        arms += f'; mechs {m}'
    finish(True, f'PASS: {len(ids)} {names} appearance ids, {made} appearances, {c["frames"]} frames, {c["calls"]} calls '
                 f'compared, {c["elements"]} elements ({c["drawn"]} drawn), {c["fatals"]} Fatal on both sides, {c["empty frames"]} frames from '
                 f'empty tables ({c["unchecked frames"]} frames\' list and screen not compared), {c["restarts"]} renders restarted ({c["freed draws"]} '
                 f'drawing let-go frames, pixels not compared), '
                 f'{t.full_heap_users} refused by a full heap'
                 + (f'; pop-up tints {t.tints}, {c["past tables"]} elements past the fade tables not drawn, '
                    f'reopened mid-close {t.reopened}'
                    if 9 in kinds else '') + arms
           + (f'; NaN answers by offset {dict(sorted((hex(k) if isinstance(k, int) else k, v) for k, v in t.nans.items()))}' if nan else '')
           + f'; {time.time() - start:.0f}s')


def main():
    run(lambda ids: ids[::7], per_type=3, count=12, heaps_every=4, seed=4801)


if __name__ == '__main__':
    main()
