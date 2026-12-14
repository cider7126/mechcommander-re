"""The interface against the original x86 (docs/iface.md, MC1-190, MC1-214, MC1-215 and MC1-216): InterfaceObject's constructor, init
(iface.fit, the bar, the floating tags, the key table) and destroy; AddMech, ActivateMech, RemoveMech,
GetMechIconFromID and UpdateInterface; the control bar (AddButton through AddMech, both RemoveButtons,
GetButtonFromIndex and GetButtonFromID, PlaceButtons and DancingButtons frame by frame, resize, display, cleanUp,
InitLances, DestroyLances, GetLanceIconFromID); the lance icons (init from art.fst, getNumActiveMovers, ShowTest,
display); the unit buttons (init, SetID with their damage pictures, draw, display, enter, leave, drawBox, flash and
mechIconHandleEvent's grab, choose and order paths); the selection (IsSelected both ways, Select and Deselect of
units, enemies and lances, ClearMechSelection, IsOurs, JumperSelected, AnySelected, SelectVisibleMechs, setPoint);
the parser (AddSubject and RemoveSubject both ways, IsSubject, GetSubject, ClearSubjects, SendTacOrder sorted and
not, AddObjectLoc, PatrolUp, TraverseUp); the mouse and the cursor (UpdateMouseState over a camera window and
over the bar's buttons, setCursorOffset, refitCheck, getFixedCheck, JumpOK with order queues and lances), the cheats
(HealAll, DeadEye, Test3), CallStrike (sendPlayerArtillery's and GetPlayerNumber's calls logged), HideTags and
WhackTags; and handleEvent with every event kind (key down and up, button down and up, mouse move, 6, 0x1402,
0x1403, 0x1404 and kinds it passes over): the keys of the key table with and without their modifiers, the drag box
grabbed, stretched and let go over the units' screen points, and a click in every mouse class with the orders.

    .venv/bin/python tests/differential/test_iface.py [rounds] [seed]

Each round: a screen (test_gui.py's), 40 units at random (parts 0x200 on, in MoverRoster; their virtuals answer
from scripted words, their events and orders logged), the interface made and compared field by field, an iface.fit
written with random values (some keys left out; some rounds no Parameters block or no file), init on both sides,
four groups under HomeCommander (random ids, up to four units each), the lances made, the parser, then 120 steps of
random calls. After each: the result, the interface's and the parser's fields, the bar (its aBaseBar, its object
state and children in order), each button (its fields, object state, colors, and its three ports' pixels as CRC-32)
and lance, danceStep, danceFrames and moveCallback, the units' events and orders, and after display the screen's
pixels. Part 3's steps run over a world of the units' answers, a repair bay, the Clans', Inner Sphere's and the
object list's own lists, a map, a camera window and, some rounds, a network game with its player table; after each,
the application's cursor, the object under the mouse, the selected building, the first tag (colors, object, text),
every tag's showing, and the units' armor, body, inventory, ammo and pilot skills. Both sides read art.pak, ART.FST, the white font and a palette's fade tables.
Part 4's steps set handleEvent's world (jump mode and cursor, the button state, the drag target, the map shown or
not, the pause, the zoom and results flags, the network game, eye, the scenario, the active pane and grabbed object,
the press point, the cursor, the camera's scale, the map key's +0x24c) and make one event; the main holder, the tactical map (TacticalMap's
vtable with HideMe, IsHidden and handleEvent logged), its artillery and palette buttons, SetDisplayType
and sendPlayerOrder stand in on both sides (updateOrderPalette is the original's). After each, besides the above:
the drag target and box, scrollWait, forceRedraw, FirstReturn, the application's +0xae0, the active pane, the grabbed
object, the camera's scale, +0xb0 and position, the map's object, the buttons' armed, disabled and pushed, the groups
(MoverGroup's remove and disband, Mover's setGroup: the original's), each unit's group and each pilot's order queue.

The samples (0x73a6f0) are compared with the dance's start and end on the port's side; the parser's and the
buttons' samples are not (the port's SoundSystem plays them, off here).

Left out, as the original would crash or as other stories hold them (tests/test_iface_bounds.cpp runs most):
StartScenario and EndScenario (the tactical map's SetID is another story's), setUnit and the button's lance orders
0x29..0x2c (Commander::setGroup reaches the pilots), its tactical map order 0x33 (SetDisplayType, MC1-208), its
camera (event 6, order 0x4a), LanceIcon's handleEvent, enter and leave, AddSalvageIcon (its icon is never made),
the tags' pixels (the heap's first bytes differ), the jump order over a button (no camera), parts with no object chosen or put
on the bar, orders to groups of more than one unit (they go to the pilots' queues), jumps (CalcJumpGoals reads the
map), and what the port guards (docs/fixes.md). In handleEvent: order 0x4a (Camera::changeTarget updates the camera
and its terrain window), the click's lance assign 0x29..0x2c (setGroup), 0x1403 and 0x1404 with a scenario (the
part objects are Scenario's), the network chat key with no chat window, a jump click on a pane with no camera (the
original's way point is its stack's), and the events the original reads through 0 for (no event object, the
un-lance key over a part with no button or unit, a select click or the choose-visible key up over a part the object
list lacks). Class 0 is always a unit (UpdateMouseState gives it to units only): an order to the building under it
calls a unit's virtual on a building. Part 3 sometimes gives the enemy under the mouse contact and a disabled state,
so class 2's cursor runs.
"""
import atexit
import ctypes
import os
import random
import struct
import sys
import tempfile
import zlib
from pathlib import Path

from unicorn.x86_const import UC_X86_REG_ESP

sys.path.insert(0, str(Path(__file__).parent))
from netsession import make_manager  # noqa: E402
from heaps import SYSTEM_HEAP  # noqa: E402
from fastfiles import FAST_FILES, FF_INIT, MAX_FAST_FILES, NUM_FAST_FILES, archives, scratch  # noqa: E402
from original import ROOT, exe_path, finish  # noqa: E402
from test_cloadstring import LOADSTRINGA, table as string_table  # noqa: E402
from test_gui import Gui, OBJ_CTOR, SCREEN_WINDOW, fail, s32, u  # noqa: E402
from winfiles import fst_entries, install  # noqa: E402

I32, PI32, S = ctypes.c_int32, ctypes.POINTER(ctypes.c_int32), ctypes.c_char_p

IF_CTOR, IF_INIT, IF_DESTROY = 0x006cb820, 0x006cb920, 0x006cc450
ADD_MECH, ACTIVATE, REMOVE, UPDATE, GET_ICON = 0x006d0450, 0x006d05a0, 0x006d05f0, 0x006d0780, 0x006d34d0
BAR_DISPLAY, BAR_RESIZE, CLEAN_UP, REMOVE16, REMOVE_ID = 0x006ca090, 0x006ca2f0, 0x006ca330, 0x006ca420, 0x006ca4e0
FROM_INDEX, FROM_ID, PLACE, INIT_LANCES, DESTROY_LANCES = 0x006ca550, 0x006ca590, 0x006caba0, 0x006cae40, 0x006caf10
LANCE_FROM_ID, DANCE, ACTIVE_MOVERS, SHOW_TEST = 0x006caf50, 0x006ca610, 0x006cb7d0, 0x006cb790
PLAY_SAMPLE, PLAY_BETTY = 0x0073a6f0, 0x0073a9b0
# MC1-214: the selection, the parser, the buttons.
IS_SELECTED, IS_SELECTED_GROUP, SELECT_MECH, DESELECT_MECH = 0x006d0790, 0x006d07d0, 0x006d0810, 0x006d09c0
SELECT_ENEMY, DESELECT_ENEMY, SELECT_LANCE, DESELECT_LANCE = 0x006d0b10, 0x006d0b70, 0x006d0bb0, 0x006d0cc0
CLEAR_SELECTION, IS_OURS, JUMPER, ANY_SELECTED, SET_POINT = 0x006d0d70, 0x006d0e30, 0x006d2c00, 0x006d2f70, 0x006d3180
PARSER_CTOR, PARSER_INIT, ADD_PART, ADD_GROUP, GET_SUBJECT = 0x006d3530, 0x006d3580, 0x006d35d0, 0x006d3630, 0x006d3700
IS_PART, IS_GROUP, REMOVE_PART, REMOVE_GROUP, CLEAR_SUBJECTS = 0x006d3720, 0x006d3770, 0x006d37b0, 0x006d3960, 0x006d39d0
SEND_ORDER, ORDER_INIT, ORDER_INIT3, ORDER_DESTROY = 0x006d3b90, 0x006c54e0, 0x006c5510, 0x006c7a30
ICON_HANDLE_EVENT, DRAW_BOX, GROUP_GET_POINT, GROUP_ORDER = 0x006c7f90, 0x006c9840, 0x00658400, 0x00667f40
SELECT_VISIBLE, ADD_LOC, PATROL_UP, TRAVERSE_UP = 0x006d08a0, 0x006d3a00, 0x006d4000, 0x006d4090
CLAN_LIST, IS_LIST, HOME_TEAM = 0x007e371c, 0x007e3720, 0x007e4944
MOVER_ROSTER, GAME_PALETTE, ART_FILE, WHITE_FONT = 0x007dfec0, 0x007f09a8, 0x007ab20c, 0x007ab178
FILE_NEW, PAK_CTOR, PAK_OPEN = 0x006453a0, 0x0064d110, 0x0064d170
ORDER_SIZE, UNITS, HAZE = 0x138, 40, 2
GET_GROUP, GROUP_GET_ID = 0x007368a0, 0x006583e0
ICON_VTABLE, GET_SYSTEM_METRICS, SET_CAPTURE, RELEASE_CAPTURE = 0x00780ba4, 0x0077a248, 0x0077a284, 0x0077a288
SLOT_DRAW, SLOT_ENTER, SLOT_LEAVE, SLOT_DISPLAY = 0x40, 0xa4, 0xa8, 0xc8
THE_INTERFACE, HOME_COMMANDER, OBJECT_LIST, SOUND_SYSTEM = 0x007ab1dc, 0x007dd0a8, 0x007e3718, 0x00809454
INTERFACE_PATH, ART_PATH = 0x007aa7d4, 0x007ab080
DANCE_STEP, DANCE_FRAMES, MOVE_CALLBACK = 0x0080802c, 0x0080802e, 0x00808038
SLOT_X, SLOT_Y, SLOT_W, SLOT_H = 0x14, 0x18, 0x0c, 0x10
# MC1-215: the mouse, the cursor, the tags, the strikes, the cheats.
SET_CURSOR_OFFSET, REFIT_CHECK, GET_FIXED_CHECK, JUMP_OK = 0x006d31b0, 0x006d3330, 0x006d33c0, 0x006d2c60
HEAL_ALL, DEAD_EYE, TEST3, HIDE_TAGS, WHACK_TAGS = 0x006c88c0, 0x006c8a20, 0x006c8ac0, 0x006d2ba0, 0x006d2bd0
ADD_SALVAGE, UPDATE_MOUSE, CALL_STRIKE = 0x006d2b60, 0x006d0eb0, 0x006d2990
ORDER_PALETTE, SEND_ARTILLERY, GET_PLAYER = 0x00747410, 0x006076b0, 0x00754f20
DISTANCE_FROM, COMMANDER_GET_ID, COMMANDER_GET_TEAM = 0x00664e70, 0x00736860, 0x00736880
GAME_MAP, METERS_PER_VERTEX, ONE_OVER, METERS_PER_CELL = 0x00807fd8, 0x00809f2c, 0x00809f30, 0x00808014
VERTS_HALF, METERS_HALF, METERS_PER_WORLD_UNIT, TILE_ROWS, TILE_COLS = 0x00807ffc, 0x00808000, 0x007a1c20, \
    0x008035b8, 0x00803058
IS_SEEN, CLAN_SEEN, IS_TEAM, CLAN_TEAM, ALLIED_TEAM = 0x00809ef8, 0x00809f00, 0x007e4940, 0x007e4938, 0x007e493c
VISIBLE_PER_SIDE, USED_BLOCKS, TURN, COMMANDER_TABLE = 0x00809f20, 0x00809498, 0x007f09c0, 0x007dd090
MPLAYER, MASTER_LIST, SELECTED_BUILDING, TAC_MAP = 0x007a9e2c, 0x007dd054, 0x00808048, 0x00809ef4
SIDE, MASTER_SIZE = 32, 0x9b * 0x84
# MC1-216: handleEvent and its world.
HANDLE_EVENT, SET_DISPLAY_TYPE, SEND_PLAYER_ORDER = 0x006cc4c0, 0x00744e10, 0x00607220
MAIN_HOLDER, EYE, SCENARIO, DRAG_TARGET, BUNNY, PAUSED, ASKED = 0x007f0924, 0x007f0918, 0x00809404, 0x00808044, \
    0x007ab0f8, 0x007ab160, 0x007ab164
ONLY45, RESULTS, FIRST_RETURN, SCROLL_WAIT, FORCE_REDRAW = 0x007d870c, 0x0080878c, 0x007ab228, 0x007ab12c, 0x007a33f8
MAP_VTABLE, HOLDER_VTABLE, AOBJ_VTABLE = 0x00784280, 0x007803e4, 0x0077add4
PT_IN_RECT, FIND_PART = 0x0077a2ac, 0x0068e720  # (__imp__PtInRect@12, ObjectQueue::findObjectFromPart)
GROUP_REMOVE, GROUP_DISBAND, MOVER_SET_GROUP = 0x00667770, 0x00667820, 0x006874f0
# The key table's places handleEvent reads (+0x118 on: its key downs and ups), and those its key up reads.
KEY_OFFSETS = [0x1e8, 0x1e8, 0x1ec, 0x1f0, 0x1f4, 0x1f8, 0x11c, 0x120, 0x128, 0x12c, 0x130, 0x134, 0x150, 0x154, 0x158, 0x15c, 0x160, 0x164, 0x16c, 0x170,
               *range(0x174, 0x1d8, 4), 0x1e0, 0x1e8, 0x1ec, 0x1f0, 0x1f4, 0x1f8, 0x1fc, *range(0x200, 0x24c, 4)]
KEY_UPS = {0x128, 0x12c, 0x130, 0x134, 0x1bc, 0x1c0, 0x1c4, 0x1c8, 0x1d0, 0x1d4, 0x1d8, 0x1dc, 0x1e8, 0x244}
# The orders a click is tried with (left up's paths: tests/probe_iface.cpp's runHandleEvent).
CLICK_ORDERS = [0, 0, 1, 2, 3, 3, 9, 0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x11, 0x13, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a,
                0x1b, 0x1c, 0x1d, 0x1e, 0x1f, 0x29, 0x2a, 0x2b, 0x2c, 0x32, 0x33, 0x40]
# CallStrike's way points (tests/probe_iface.cpp's): its c argument picks one, -1 none.
STRIKE_POINTS = [(-1500.0, 1200.0, 3.0), (100.5, -700.25, 0.0), (0.0, 0.0, 0.0), (1700.0, -1650.0, 12.0)]
STRIKE_TYPES = [0xf8, 0xf9, 0xfa, 0x1fb, 0x1fc, 0x1fd, 0x204, 0, 0xf7, 0x200]

OPS = ['AddMech', 'ActivateMech', 'RemoveMech', 'GetMechIconFromID', 'PlaceButtons', 'DancingButtons',
       'RemoveButton16', 'RemoveButtonId', 'GetButtonFromID', 'set528', 'highlight', 'display', 'InitLances',
       'getNumActiveMovers', 'ShowTest', 'UpdateInterface', 'disable', 'cleanUp', 'GetLanceIconFromID', 'resize',
       'IsSelected', 'GetButtonFromIndex', 'parser', 'select', 'SelectMech', 'DeselectMech', 'SelectEnemy',
       'DeselectEnemy', 'SelectLance', 'DeselectLance', 'ClearMechSelection', 'IsOurs', 'JumperSelected', 'AnySelected',
       'setPoint', 'IsSelectedGroup', 'AddSubject', 'AddSubjectGroup', 'RemoveSubject', 'RemoveSubjectGroup',
       'IsSubject', 'IsSubjectGroup', 'ClearSubjects', 'GetSubject', 'SendTacOrder', 'iconDraw', 'iconDisplay',
       'iconEnter', 'iconLeave', 'tick', 'event', 'drawBox', 'flash', 'SelectVisibleMechs', 'AddObjectLoc',
       'PatrolUp', 'TraverseUp', 'setCursorOffset', 'refitCheck', 'getFixedCheck', 'JumpOK', 'HealAll', 'DeadEye',
       'Test3', 'HideTags', 'WhackTags', 'AddSalvageIcon', 'UpdateMouseState', 'CallStrike', 'lanceWhole', 'hstate',
       'handleEvent']
SIGNATURES = {
    'probe_if_world': ([PI32, PI32], None), 'probe_if_make': ([], None), 'probe_if_init': ([S], I32),
    'probe_if_fields': ([PI32], I32), 'probe_if_bar': ([PI32], I32), 'probe_if_log': ([PI32], I32),
    'probe_if_op': ([I32] * 5, I32), 'probe_if_destroy': ([], None), 'probe_tmap_art_fast': ([S], I32),
    'probe_aobj_pixels': ([I32, S], I32), 'probe_if_unit': ([I32, PI32], None), 'probe_if_tick': ([ctypes.c_uint32], None),
    'probe_if_art': ([ctypes.c_void_p, S, I32, I32, S, I32], None), 'probe_pak_new': ([], ctypes.c_void_p),
    'probe_pak_open': ([ctypes.c_void_p, S, I32], I32), 'probe_if_lists': ([PI32, I32, I32, I32], None),
    'probe_if_answers': ([I32, PI32], None), 'probe_if_queue': ([I32, PI32], None),
    'probe_if_world3': ([PI32, S], None), 'probe_if_net': ([I32], None),
    'probe_if_refit': ([I32, ctypes.c_float, I32], None),
    'probe_if_place': ([ctypes.c_float, ctypes.c_float, I32, I32], None), 'probe_if_state3': ([PI32], I32), 'probe_ag_strings': ([S], I32),
    'probe_if_world4': ([PI32], None), 'probe_if_unhook': ([], None),
}
# Orders the parser's SendTacOrder is given here (no jump, so no jump goals: CalcJumpGoals is the map's).
ORDER_CODES = [0xa, 0xc, 0xd, 0xf, 0x10, 0x12, 0x16]
# Unit k's layout for probe_if_unit (its offsets in the original's object; scratch words from +0x300 answer the
# virtuals): see unit().
U_DISABLED, U_VISIBLE, U_REFIT, U_JUMP, U_REFIT_POINTS, U_EFFECT, U_NAME, U_TYPE, U_WHERE = (
    0x300, 0x304, 0x308, 0x30c, 0x310, 0x314, 0x318, 0x31c, 0x320)
# MC1-215's answers (past a BattleMech's 0x8b0 bytes): answers() and tests/probe_iface.cpp's Scripted.
U_TEAM, U_CONTACT, U_TAGGED, U_DESTROYED, U_BUILDING, U_CAPTUREABLE, U_AWAKE, U_CAPTURED = (
    0x900, 0x904, 0x908, 0x90c, 0x910, 0x914, 0x918, 0x91c)
U_ALIGN, U_REVEALED, U_BLOCKER, U_SX, U_SY, U_APP, U_JUMP_RANGE = 0x920, 0x924, 0x928, 0x92c, 0x930, 0x934, 0x938
UNIT_SIZE, PILOT_SIZE = 0xa00, 0xe00
NAMES = [b'Alpha', b'Bravo Two', b'', b'Hunchback IIC']
KEYS = ['Drag Distance', 'Scroll Speed', 'Tac Scroll Speed', 'Scroll Start', 'Shuffle Frames']


def s16(v):
    v &= 0xffff
    return v - 0x10000 if v & 0x8000 else v


class Iface(Gui):
    def __init__(self, folder):
        super().__init__()
        o, p = self.o, self.p
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.folder = folder
        self.files = install(o)
        self.log, self.samples = [], []
        self.seen = dict(rounds=0, calls=0, frames=0, dances=0, removed=0, lance_removals=0, displays=0, inits_ok=0,
                         fit_missing=0, refused=0, reserve=0, orders=0)
        self.seen['unit events'] = 0
        o.stub_function(PLAY_SAMPLE, lambda o_: self.samples.append(o_.arg(0)) or 0, 0x14)
        o.stub_function(PLAY_BETTY, lambda o_: self.samples.append(0x1000 | o_.arg(0)) or 0, 4)
        o.stub_import(GET_SYSTEM_METRICS, lambda o_: 4, 4)
        o.stub_import(SET_CAPTURE, lambda o_: 0, 4)
        o.stub_import(RELEASE_CAPTURE, lambda o_: 1, 0)
        o.u32(SOUND_SYSTEM, o.alloc(0x40))
        # The object list: only MoverRoster's parts are looked up (below 0x1000 it reads nothing of the list).
        o.u32(OBJECT_LIST, o.alloc(0x40))
        # HomeCommander: the exe's getGroup over four groups (the exe's getId and getPoint), each over four units.
        self.commander, cvt = o.alloc(0x100), o.alloc(0x100)
        o.u32(self.commander, cvt)
        o.u32(cvt + 0x18, GET_GROUP)
        self.groups, gvt = [o.alloc(0x60) for _ in range(4)], o.alloc(0x40)
        o.u32(gvt + 8, GROUP_GET_ID)
        o.u32(gvt + 0x24, GROUP_GET_POINT)
        o.u32(gvt + 0x34, GROUP_ORDER)  # (only for a group of none here: orders_ok)
        o.u32(gvt + 0x14, GROUP_REMOVE)  # (the un-lance key's: MC1-216)
        o.u32(gvt + 0x1c, GROUP_DISBAND)
        for g in range(4):
            o.u32(self.groups[g], gvt)
            o.u32(self.commander + 0xc + 4 * g, self.groups[g])
        o.u32(HOME_COMMANDER, self.commander)
        # The units: their virtuals read the answers from the object's scratch words; events and orders logged.
        mvt = o.alloc(0x400)
        def word(off):
            return struct.pack('<I', off)
        get = lambda off, pop=0: o.code(b'\x8b\x81' + word(off) + (b'\xc2' + struct.pack('<H', pop) if pop else b'\xc3'))  # noqa: E731
        for slot, off in ((0x10, U_TYPE), (0xb8, U_DISABLED), (0x110, 0x124), (0x18c, U_VISIBLE), (0x33c, U_JUMP),
                          (0x368, U_NAME)):
            o.u32(mvt + slot, get(off))
        o.u32(mvt + 0x1b0, o.code(b'\xd9\x81' + word(U_REFIT_POINTS) + b'\xc3'))
        o.u32(mvt + 0x274, o.code(b'\xd9\x81' + word(U_EFFECT) + b'\xc3'))
        o.u32(mvt + 0x6c, o.code(b'\x8b\x44\x24\x04' + b''.join(
            b'\x8b\x91' + word(U_WHERE + k) + b'\x89\x50' + bytes([k]) for k in (0, 4, 8)) + b'\xc2\x04\x00'))
        o.stub_import(mvt + 0x24, self.unit_event, 4)
        o.stub_import(mvt + 0x1e8, self.unit_order, ORDER_SIZE + 8)
        # MC1-215's: the scripted answers (the building's too), needsRefit's and the weapon calls logged.
        for slot, off in ((0x20, U_APP), (0x68, U_TEAM), (0xbc, U_DESTROYED), (0x114, U_BUILDING),
                          (0x120, U_CAPTUREABLE), (0x128, U_AWAKE), (0x144, U_CAPTURED), (0x174, U_ALIGN),
                          (0x190, U_REVEALED)):
            o.u32(mvt + slot, get(off))
        o.u32(mvt + 0x9c, o.code(b'\x8b\x44\x24\x08\x8b\x91' + word(U_TAGGED) + b'\x89\x10\x8b\x81' + word(U_CONTACT)
                                 + b'\xc2\x08\x00'))
        o.u32(mvt + 0xa4, o.code(b'\x8b\x44\x24\x04\x8b\x91' + word(U_SX) + b'\x89\x10\x8b\x91' + word(U_SY)
                                 + b'\x89\x50\x04\xc2\x08\x00'))
        o.u32(mvt + 0x194, o.code(b'\x8b\x81' + word(U_BLOCKER) + b'\x85\xc0\x74\x02\x89\xc8\xc2\x04\x00'))
        o.u32(mvt + 0x340, o.code(b'\xd9\x81' + word(U_JUMP_RANGE) + b'\xc2\x08\x00'))
        o.u32(mvt + 0xd8, DISTANCE_FROM)
        o.u32(mvt + 0x23c, MOVER_SET_GROUP)
        part = lambda o_: s32(o_.r32(o_.ecx + 0xc))  # noqa: E731
        o.stub_import(mvt + 0xfc, lambda o_: self.log.extend([0xfc, part(o_), s32(o_.arg(0))]) or 0, 4)
        o.stub_import(mvt + 0x2f8, lambda o_: self.log.extend([0x2f8, part(o_), s32(o_.arg(0))])
                      or o_.r32(o_.ecx + U_REFIT), 4)
        o.stub_import(mvt + 0x2ac, lambda o_: self.log.extend([0x2ac, part(o_), s32(o_.arg(0))]) or 0, 4)
        o.stub_import(mvt + 0x2b0, lambda o_: self.log.extend([0x2b0, part(o_)]) or 0, 0)
        self.mvt = mvt
        self.units, self.pilots = [o.alloc(UNIT_SIZE) for _ in range(UNITS)], [o.alloc(PILOT_SIZE) for _ in range(UNITS)]
        self.pictures = [self.cstr(f'PILOT{n:02d}.tga') for n in range(20)]
        self.names = []
        for name in NAMES:
            self.names.append(o.alloc(16))
            o.write(self.names[-1], name + b'\0')
        for k in range(UNITS):
            a = self.units[k]
            o.u32(a, mvt)
            o.u32(a + 0xf8, o.alloc(8 * 0x14))
            o.u32(a + 0x10c, o.alloc(16 * 8))
            o.u32(a + U_TYPE, o.alloc(0x40))
        self.by_op = {}
        o.u32(HOME_COMMANDER, self.commander)
        # ART.FST for the lance icons' pictures, on both sides.
        art_fst = str(archives()['ART.FST'])
        slots = o.alloc(8)
        o.u32(FAST_FILES, slots)
        o.u32(MAX_FAST_FILES, 1)
        o.u32(NUM_FAST_FILES, 0)
        a = s32(o.call(FF_INIT, stack_args=(self.cstr(art_fst),)))
        c = p.probe_tmap_art_fast(art_fst.encode())
        if a != c:
            fail(f'FastFileInit ART.FST: port {c}, original {a}')
        o.write(ART_PATH, b'data\\art\\\0')
        # The damage pictures there: mechs' mi%02i.shp, the others' vi%i.shp.
        names = {n.split('\\')[-1].lower() for _, _, _, n in fst_entries(art_fst)}
        self.mech_icons = sorted(int(n[2:4]) for n in names if n.startswith('mi') and n.endswith('.shp') and n[2:4].isdigit())
        self.vehicle_icons = sorted(int(n[2:-4]) for n in names if n.startswith('vi') and n.endswith('.shp') and n[2:-4].isdigit())
        if not self.mech_icons or not self.vehicle_icons or 'guiub00.tga' not in names:
            fail(f'ART.FST: mech pictures {self.mech_icons}, vehicle pictures {self.vehicle_icons}')
        # art.pak (the buttons' pictures), the white font, the palette's fade tables, on both sides.
        art = str(next(f for f in (ROOT / 'game' / 'install' / 'data' / 'art').iterdir() if f.name.upper() == 'ART.PAK'))
        o.u32(SYSTEM_HEAP, o.alloc(0x40))  # (its malloc is test_gui.py's stand-in: the table's block)
        pak = o.call(FILE_NEW, stack_args=(0x6c,))
        o.call(PAK_CTOR, ecx=pak)
        a = s32(o.call(PAK_OPEN, ecx=pak, stack_args=(self.cstr(art), 1, 50)))
        port_pak = p.probe_pak_new()
        b = p.probe_pak_open(port_pak, art.encode(), 1)
        if a != b or a != 0:
            fail(f'open art.pak: original {a}, port {b}')
        o.u32(ART_FILE, pak)
        font = dict(self.fonts())['white.fnt']
        f, d = o.alloc(0x104), o.alloc(len(font) + 0x10000)
        o.write(d, font)
        o.u32(f, d)
        o.write(f + 4, bytes(range(256)))
        o.u32(WHITE_FONT, f)
        fades = bytes(random.Random(214).randrange(256) for _ in range(0x4000))
        palette, ftab = o.alloc(0x100), o.alloc(len(fades))
        o.write(ftab, fades)
        o.u32(palette + 0x7c, HAZE)
        o.u32(palette + 0x94, ftab)
        o.u32(GAME_PALETTE, palette)
        p.probe_if_art(port_pak, font, len(font), HAZE, fades, len(fades))
        self.init3()
        self.init4()

    def cstr(self, text):
        b = text.encode('latin-1') + b'\0'
        a = self.o.alloc(len(b))
        self.o.write(a, b)
        return a

    # --- the units
    def unit_event(self, o_):
        e = o_.arg(0)
        self.seen['unit events'] += 1
        self.log.extend([0x24, s32(o_.r32(o_.ecx + 0xc)), s32(o_.r32(e + 0xc)), s32(o_.r32(e + 0x54))])
        return 0

    def unit_order(self, o_):
        o = self.o
        esp = o.uc.reg_read(UC_X86_REG_ESP)
        at = esp + 4
        i32 = lambda off: s32(o.r32(at + off))  # noqa: E731
        self.seen['orders'] += 1
        target = o.r32(at + 0x11c)
        self.log.extend([0x1e8, s32(o.r32(o_.ecx + 0xc)), i32(0x18), s32(o.r32(target + 0xc)) if target else -1,
                         i32(0xfc), i32(0x100), i32(0x108), o.read(at + 0xd8, 1)[0], i32(0xec), i32(0x124),
                         i32(0x24), i32(0x28), i32(0x2c), s32(o.r32(at + ORDER_SIZE)), s32(o.r32(at + ORDER_SIZE + 4)),
                         i32(0x104), i32(0xf8), i32(0xf0)])
        return 0

    def unit(self, r, k):
        """Unit k (part 0x200 + k) made at random on both sides: its class, picture, body and armor, the answers its
        virtuals give, its pilot."""
        o = self.o
        f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
        exists = int(k < 16 or r.random() < 0.9)  # (a lance's units are all in the world)
        cls = r.choice([2, 2, 2, 3, 4, 8])
        icon = r.choice(self.mech_icons if cls == 2 else self.vehicle_icons)
        parts = r.randrange(1, 9) if cls == 2 else r.randrange(1, 6)
        v = [exists, cls, icon, parts, r.choice([0, 0, 0, 1, 2]), r.choice([0, 0, 2, 5]), r.choice([-1, 0, 3]),
             int(r.random() < 0.15), r.choice([0, 7, 7]), int(r.random() < 0.3), int(r.random() < 0.5),
             f(r.choice([0.0, 5.0, 40.0])), f(r.choice([0.0, 0.0005, 0.05, 0.2, 0.21, 0.4, 0.5, 0.75, 1.0, 1.3])),
             r.choice([-1, 0, 1, 2, 3]), int(r.random() < 0.85), f(r.choice([0.0, 0.0, 1.0, 2.5, 6.0, 9.0])),
             r.choice([0, 0, 3, 5, 6, 1]), r.choice([-1, 0, 1, 3])]
        v += [f(r.uniform(-500, 500)) for _ in range(3)]
        for _ in range(8):
            most = r.randrange(1, 40)
            v += [f(r.choice([most, most, r.uniform(0, most), 0.0])), most, r.choice([0, 0, 1, 2])]
        for _ in range(16):
            most = r.randrange(1, 60)
            v += [f(r.choice([most, most, r.uniform(0, most), 0.0, most * 0.76, most * 0.5])), most]
        v.append(r.randrange(20))  # its pilot's picture, PILOTnn.tga (every pilot has one: MechWarrior's init)
        self.exists[k] = exists
        a, pilot = self.units[k], self.pilots[k]
        o.u32(MOVER_ROSTER + 4 * k, a if exists else 0)
        o.u32(a + 4, cls)
        o.u32(a + 0xc, 0x200 + k)
        o.u32(a + 0x30, v[4])
        o.write(a + 0xfc, struct.pack('<b', parts))
        o.write(a + 0x119, bytes([v[5]]))
        o.u32(a + 0x1d8, u(v[6]))
        for off, x in zip((U_DISABLED, U_VISIBLE, U_REFIT, U_JUMP, U_REFIT_POINTS, U_EFFECT), v[7:13]):
            o.u32(a + off, u(x))
        o.u32(a + U_NAME, self.names[v[13]] if v[13] >= 0 else 0)
        o.u32(o.r32(a + U_TYPE) + 0x28, icon)
        o.u32(a + 0x124, pilot if v[14] else 0)
        o.u32(pilot + 0x2c, u(v[15]))
        o.u32(pilot + 0x34, v[16])
        o.u32(pilot + 4, self.names[v[17]] if v[17] >= 0 else 0)
        o.u32(pilot + 8, self.pictures[v[77]])
        for i in range(3):
            o.u32(a + U_WHERE + 4 * i, u(v[18 + i]))
        o.u32(a + 0x188, 0)
        o.u32(a + 0x18c, u(-1))
        body, armor = o.r32(a + 0xf8), o.r32(a + 0x10c)
        for i in range(8):
            o.u32(body + 0x14 * i + 0xc, u(v[21 + 3 * i]))
            o.write(body + 0x14 * i + 0x11, bytes([v[22 + 3 * i], v[23 + 3 * i]]))
        for i in range(16):
            o.u32(armor + 8 * i, u(v[45 + 2 * i]))
            o.write(armor + 8 * i + 4, bytes([v[46 + 2 * i]]))
        self.p.probe_if_unit(k, (I32 * len(v))(*v))

    def group_id(self, g):
        return s32(self.o.r32(g + 4)) if g else -1

    def port_sum(self, port):
        o = self.o
        if not port or not o.r32(port + 0xc) or not o.r32(o.r32(port + 0xc)):
            return -1
        return s32(zlib.crc32(o.read(o.r32(o.r32(port + 0xc)), s32(o.r32(port + 4)) * s32(o.r32(port + 8)))))

    # --- the original's state, in the probe's order
    def vslot(self, obj, slot, *args):
        return s32(self.o.call(self.o.r32(self.o.r32(obj) + slot), ecx=obj, stack_args=[u(a) for a in args]))

    def part(self, icon):
        return s32(self.o.r32(icon + 0x4ac)) if icon else -1

    def orig_fields(self):
        o, f = self.o, self.iface
        i32 = lambda off: s32(o.r32(f + off))  # noqa: E731
        i16 = lambda off: s16(o.r32(f + off))  # noqa: E731
        out = [i32(0), i32(4), i32(8), i16(0xc), i16(0xe), i32(0x10), i32(0x14), i32(0x18), i16(0x1c), i32(0x20),
               i32(0x24), i32(0x28), int(i32(0x2c) != 0), int(i32(0x30) != 0)]
        out += [self.part(o.r32(f + 0x34 + 4 * k)) for k in range(24)]
        out += [i32(0x94), i32(0x98), int(i32(0x9c) != 0), i32(0xa0), i32(0xa4), i16(0xa8), i16(0xaa), i16(0xac),
                i16(0xae), i32(0xb0), i32(0xb4)]
        out += [i32(0xb8 + 4 * k) for k in range(12)] + [self.group_id(o.r32(f + 0xe8 + 4 * k)) for k in range(4)]
        enemy = o.r32(f + 0x114)
        out += [i16(0xf8), i32(0xfc), i32(0x100), i32(0x104), i32(0x108), i32(0x10c), int(i32(0x110) != 0),
                s32(o.r32(enemy + 0xc)) if enemy else -1]
        out += [i32(0x118 + 4 * k) for k in range(77)]
        out += [i32(0x24c), int(i32(0x250) != 0)] + [int(i32(0x254 + 4 * k) != 0) for k in range(12)]
        out += [i32(0x284), i32(0x288)]
        q = o.r32(f + 0x2c)
        if q:
            out += [s32(o.r32(q + 4 * k)) for k in range(12)] + [self.group_id(o.r32(q + 0x30 + 4 * k)) for k in range(4)]
            out += [o.r32(q + 0x48) & 0xffff, o.r32(q + 0x48) >> 16, int(o.r32(q + 0x4c) != 0)]
        return out

    def port_fields(self):
        out = (I32 * 400)()
        n = self.p.probe_if_fields(out)
        return list(out[:n])

    def bar(self):
        return self.o.r32(self.iface + 0x30)

    def child_kind(self, c):
        bar = self.bar()
        for i in range(4):
            if c and self.o.r32(bar + 0x4e4 + 4 * i) == c:
                return 100 + i
        return self.part(c) if c and self.o.r32(c) == ICON_VTABLE else -1

    def object_state(self, a):
        o = self.o
        out = [self.vslot(a, SLOT_X), self.vslot(a, SLOT_Y), self.vslot(a, SLOT_W), self.vslot(a, SLOT_H),
               s32(o.r32(a + 0x1c)), s32(o.r32(a + 0x54)), s32(o.r32(a + 0x470))]
        return out + [self.child_kind(o.r32(a + 0x74 + 4 * k)) for k in range(min(max(out[-1], 0), 255))]

    def orig_bar(self):
        o, bar = self.o, self.bar()
        base = bar + 0x4f4
        out = [s16(o.r32(base))] + [s32(o.r32(base + k)) for k in (4, 8, 0xc, 0x10, 0x14, 0x18, 0x1c)]
        out += [s32(o.r32(bar + 0x4b0))] + self.object_state(bar)
        for k in range(12):
            icon = o.r32(bar + 0x4b4 + 4 * k)
            if not icon:
                out.append(-1)
                continue
            out += [s32(o.r32(icon + off)) for off in (0x4ac, 0x51c, 0x518, 0x520, 0x524, 0x528)]
            out += self.object_state(icon)
            unit = o.r32(icon + 0x4b0)
            out.append(s32(o.r32(unit + 0xc)) if unit else -1)
            out += [s32(o.r32(icon + off)) for off in (0x4b4, 0x500, 0x508, 0x50c, 0x504, 0x530, 0x534)]
            colors = o.read(icon + 0x4b8, 8)
            out += [x for i in range(8) for x in (colors[i], s32(o.r32(icon + 0x4c0 + 4 * i)),
                                                  s32(o.r32(icon + 0x4e0 + 4 * i)))]
            out += [self.port_sum(o.r32(icon + off)) for off in (0x498, 0x510, 0x52c)]
        for k in range(4):
            lance = o.r32(bar + 0x4e4 + 4 * k)
            if not lance:
                out.append(-1)
                continue
            g = o.r32(lance + 0x4ac)
            out += [s32(o.r32(lance + 0x4b0)), s32(o.r32(g + 4)) if g else -1, s32(o.r32(lance + 0x4b4)),
                    s32(o.r32(lance + 0x4cc))]
            out += self.object_state(lance)
        return out + [o.read(DANCE_STEP, 1)[0], s16(o.r32(DANCE_FRAMES)), int(o.r32(MOVE_CALLBACK) != 0)]

    def port_bar(self):
        out = (I32 * 2000)()
        n = self.p.probe_if_bar(out)
        return list(out[:n])

    def compare(self, what, pixels=False):
        a, b = self.orig_fields(), self.port_fields()
        if a != b:
            diffs = [f'#{k}: port {b[k]} original {a[k]}' for k in range(min(len(a), len(b))) if a[k] != b[k]]
            fail(f'{what}: the interface: {"; ".join(diffs[:8]) or f"lengths {len(b)} / {len(a)}"}')
        if self.bar():
            a, b = self.orig_bar(), self.port_bar()
            if a != b:
                diffs = [f'#{k}: port {b[k]} original {a[k]}' for k in range(min(len(a), len(b))) if a[k] != b[k]]
                fail(f'{what}: the bar: {"; ".join(diffs[:8]) or f"lengths {len(b)} / {len(a)}"}\n'
                     f'  port {b}\n  orig {a}')
        out = (I32 * 4000)()
        n = self.p.probe_if_log(out)
        if list(out[:n]) != self.log:
            fail(f'{what}: calls: port {list(out[:n])}, original {self.log}')
        self.log = []
        if pixels:
            want = self.orig_pixels(-1)
            got = ctypes.create_string_buffer(len(want))
            self.p.probe_aobj_pixels(-1, got)
            if got.raw != want:
                k = next(i for i in range(len(want)) if got.raw[i] != want[i])
                fail(f'{what}: the screen differs first at ({k % self.w}, {k // self.w}): port {got.raw[k]}, '
                     f'original {want[k]}')

    # --- one call on both sides
    def op(self, name, a=0, b=0, c=0, d=0):
        o, f, bar = self.o, self.iface, self.bar()
        k = OPS.index(name)
        want = 0
        if name == 'AddMech':
            want = s32(o.call(ADD_MECH, ecx=f, stack_args=[u(a), u(b), u(c), u(d)]))
        elif name in ('ActivateMech', 'RemoveMech'):
            o.call(ACTIVATE if name == 'ActivateMech' else REMOVE, ecx=f, stack_args=[u(a)])
        elif name == 'GetMechIconFromID':
            want = self.part(o.call(GET_ICON, ecx=f, stack_args=[u(a)]))
        elif name == 'PlaceButtons':
            o.call(PLACE, ecx=bar, stack_args=[a])
        elif name == 'DancingButtons':
            o.call(DANCE)
        elif name in ('RemoveButton16', 'RemoveButtonId'):
            want = s32(o.call(REMOVE16 if name == 'RemoveButton16' else REMOVE_ID, ecx=bar, stack_args=[u(a)]))
        elif name == 'GetButtonFromID':
            want = self.part(o.call(FROM_ID, ecx=bar, stack_args=[u(a)]))
        elif name == 'set528':
            icon = o.call(FROM_ID, ecx=bar, stack_args=[u(a)])
            if icon:
                o.u32(icon + 0x528, u(b))
        elif name == 'highlight':
            o.u32(bar + 0x4f4 + 8, u(a))
            o.u32(bar + 0x4f4 + 0xc, u(b))
        elif name == 'display':
            o.call(BAR_DISPLAY, ecx=bar)
        elif name == 'InitLances':
            want = s32(o.call(INIT_LANCES, ecx=bar))
        elif name in ('getNumActiveMovers', 'ShowTest'):
            lance = o.r32(bar + 0x4e4 + 4 * a)
            if not lance:
                want = -9 if name == 'getNumActiveMovers' else 0
            else:
                want = s32(o.call(ACTIVE_MOVERS if name == 'getNumActiveMovers' else SHOW_TEST, ecx=lance))
                if name == 'ShowTest':
                    want = 0
        elif name == 'UpdateInterface':
            o.call(UPDATE, ecx=f)
        elif name == 'disable':
            o.u32(self.units[4 * a + b] + U_DISABLED, c)
        elif name == 'cleanUp':
            o.call(CLEAN_UP if a == 0 else DESTROY_LANCES, ecx=bar)
        elif name == 'GetLanceIconFromID':
            lance = o.call(LANCE_FROM_ID, ecx=bar, stack_args=[u(a)])
            want = next((i for i in range(4) if lance and o.r32(bar + 0x4e4 + 4 * i) == lance), -1)
        elif name == 'resize':
            o.call(BAR_RESIZE, ecx=bar, stack_args=[u(a), u(b)])
        elif name in ('IsSelected', 'SelectMech', 'DeselectMech', 'SelectEnemy', 'IsOurs', 'AnySelected', 'setPoint'):
            fn = dict(IsSelected=IS_SELECTED, SelectMech=SELECT_MECH, DeselectMech=DESELECT_MECH, SelectEnemy=SELECT_ENEMY,
                      IsOurs=IS_OURS, AnySelected=ANY_SELECTED, setPoint=SET_POINT)[name]
            want = s32(o.call(fn, ecx=f, stack_args=[u(a), u(b)] if name == 'setPoint' else [u(a)]))
            if name in ('SelectMech', 'DeselectMech', 'SelectEnemy', 'setPoint'):
                want = 0
        elif name == 'DeselectEnemy':
            o.u32(f + 0x114, o.r32(MOVER_ROSTER + 4 * (a - 0x200)) if a else 0)
            o.call(DESELECT_ENEMY, ecx=f)
        elif name in ('SelectLance', 'DeselectLance', 'IsSelectedGroup'):
            fn = dict(SelectLance=SELECT_LANCE, DeselectLance=DESELECT_LANCE, IsSelectedGroup=IS_SELECTED_GROUP)[name]
            want = s32(o.call(fn, ecx=f, stack_args=[self.groups[a]]))
            if name != 'IsSelectedGroup':
                want = 0
        elif name in ('ClearMechSelection', 'JumperSelected'):
            want = s32(o.call(CLEAR_SELECTION if name == 'ClearMechSelection' else JUMPER, ecx=f))
            if name == 'ClearMechSelection':
                want = 0
        elif name in ('AddSubject', 'AddSubjectGroup', 'RemoveSubject', 'RemoveSubjectGroup', 'IsSubject',
                      'IsSubjectGroup', 'ClearSubjects', 'GetSubject'):
            q = o.r32(f + 0x2c)
            fn = dict(AddSubject=ADD_PART, AddSubjectGroup=ADD_GROUP, RemoveSubject=REMOVE_PART,
                      RemoveSubjectGroup=REMOVE_GROUP, IsSubject=IS_PART, IsSubjectGroup=IS_GROUP,
                      ClearSubjects=CLEAR_SUBJECTS, GetSubject=GET_SUBJECT)[name]
            first = self.groups[a] if name.endswith('Group') else u(a)
            args = {'AddSubject': [first, u(b)], 'AddSubjectGroup': [first, u(b)], 'ClearSubjects': []}.get(name, [first])
            want = s32(o.call(fn, ecx=q, stack_args=args))
            if name in ('RemoveSubject', 'RemoveSubjectGroup', 'ClearSubjects'):
                want = 0
        elif name == 'SendTacOrder':
            order = o.alloc(ORDER_SIZE)
            o.call(ORDER_INIT, ecx=order)
            o.call(ORDER_INIT3, ecx=order, stack_args=[0, a, 0])
            o.u32(order + 0x11c, o.r32(MOVER_ROSTER + 4 * (b - 0x200)) if b else 0)
            o.u32(order + 0xfc, u(c))
            words = list(struct.unpack(f'<{ORDER_SIZE // 4}I', o.read(order, ORDER_SIZE)))
            want = s32(o.call(SEND_ORDER, ecx=o.r32(f + 0x2c), stack_args=words + [u(d)]))
            o.call(ORDER_DESTROY, ecx=order)
        elif name in ('iconDraw', 'iconDisplay', 'iconEnter', 'iconLeave', 'event', 'drawBox', 'flash'):
            icon = o.call(FROM_INDEX, ecx=bar, stack_args=[u(a)])
            if not icon:
                want = -1
            elif name == 'event':
                o.u32(f + 0xa0, u(c))
                ev = o.alloc(0x28)
                o.u32(ev, u(b))
                o.write(ev + 0xd, bytes([d & 0xff]))
                o.call(ICON_HANDLE_EVENT, stack_args=[icon, ev])
            elif name == 'drawBox':
                o.call(DRAW_BOX, ecx=icon, stack_args=[b & 0xff, u(-1), u(-1), u(-1), u(-1)])
            elif name == 'flash':
                o.u32(icon + 0x4b4, u(b))
            else:
                slot = dict(iconDraw=SLOT_DRAW, iconDisplay=SLOT_DISPLAY, iconEnter=SLOT_ENTER, iconLeave=SLOT_LEAVE)[name]
                o.call(o.r32(o.r32(icon) + slot), ecx=icon)
        elif name == 'tick':
            self.tick = a
        elif name == 'SelectVisibleMechs':
            o.call(SELECT_VISIBLE, ecx=f)
        elif name == 'AddObjectLoc':
            want = s32(o.call(ADD_LOC, ecx=o.r32(f + 0x2c), stack_args=[u(a), u(b), u(c), u(d)]))
        elif name in ('PatrolUp', 'TraverseUp'):
            o.call(PATROL_UP if name == 'PatrolUp' else TRAVERSE_UP, ecx=o.r32(f + 0x2c))
        elif name == 'GetButtonFromIndex':
            icon = o.call(FROM_INDEX, ecx=bar, stack_args=[u(a)])
            want = next((i for i in range(12) if icon and o.r32(bar + 0x4b4 + 4 * i) == icon), -1)
        elif name == 'parser':
            q = 0
            if a:
                q = o.alloc(0x50)
                o.call(PARSER_CTOR, ecx=q)
                o.call(PARSER_INIT, ecx=q)
            o.u32(f + 0x2c, q)
        elif name == 'select':
            o.u32(f + 0xb8 + 4 * a, u(b))
            o.write(f + 0xc, struct.pack('<h', c))
        elif name == 'setCursorOffset':
            o.call(SET_CURSOR_OFFSET, ecx=f, stack_args=[u(a), u(b)])
            want = s32(o.r32(f + 0x28))
        elif name in ('refitCheck', 'getFixedCheck'):
            want = s32(o.call(REFIT_CHECK if name == 'refitCheck' else GET_FIXED_CHECK, ecx=f, stack_args=[self.obj(a)]))
        elif name == 'JumpOK':
            want = s32(o.call(JUMP_OK, ecx=f, stack_args=[u(a), u(b), u(c), self.obj(d & 0xffff), d >> 16]))
        elif name in ('HealAll', 'DeadEye', 'Test3'):
            o.call(dict(HealAll=HEAL_ALL, DeadEye=DEAD_EYE, Test3=TEST3)[name])
        elif name in ('HideTags', 'WhackTags'):
            o.call(HIDE_TAGS if name == 'HideTags' else WHACK_TAGS, ecx=f)
        elif name == 'AddSalvageIcon':
            o.call(ADD_SALVAGE, ecx=f, stack_args=[self.obj(a)])
        elif name == 'UpdateMouseState':
            over = self.window if c == 0 else o.call(FROM_INDEX, ecx=bar, stack_args=[u(c - 1)])
            if not over:
                want = -1
            else:
                o.u32(f + 0xa0, d & 0xff)
                o.u32(f + 0x284, (d >> 8) & 0xff)
                o.u32(f + 0x110, self.obj(d >> 16))
                ev = o.alloc(0x28)
                o.u32(ev + 4, over)
                o.u32(ev + 0x14, u(a))
                o.u32(ev + 0x18, u(b))
                o.call(UPDATE_MOUSE, ecx=f, stack_args=[ev])
        elif name == 'lanceWhole':
            lance = o.r32(bar + 0x4e4 + 4 * a)
            if lance:
                o.u32(lance + 0x4cc, u(b))
        elif name == 'hstate':
            self.hstate(a, b, c, d)
        elif name == 'handleEvent':
            self.handle_event(a, b, c, d)
        elif name == 'CallStrike':
            time = struct.unpack('<I', struct.pack('<f', (d >> 2) * 0.75))[0]
            o.call(CALL_STRIKE, ecx=f, stack_args=[u(a), self.strike_points[c & 3] if c >= 0 else 0, self.obj(b), d & 1,
                                                   (d >> 1) & 1, time])
        got = self.p.probe_if_op(k, a, b, c, d)
        return want, got

    def check(self, what, name, *args, pixels=False):
        before = self.port_bar()[-1] if self.bar() else 0
        want, got = self.op(name, *args)
        if want != got:
            fail(f'{what}: {name}{args}: port {got}, original {want}')
        self.seen['calls'] += 1
        self.by_op[name] = self.by_op.get(name, 0) + 1
        after = self.port_bar()[-1] if self.bar() else 0
        expect = ([0x42] if not before and after else []) + ([0x43] if before and not after else [])
        if OPS.index(name) >= OPS.index('SelectMech') or name == 'parser':
            expect = self.samples  # (the parser's and the buttons' samples play on the port's real SoundSystem)
        if self.samples != expect:
            fail(f'{what}: {name}{args}: samples: original {[hex(s) for s in self.samples]}, port '
                 f'{[hex(s) for s in expect]}')
        self.samples = []
        self.compare(f'{what}: {name}{args}', pixels)
        return got

    def part2(self, r, w, num, part):
        """One of MC1-214's calls (the selection, the parser, a button's drawing and events); False when none fits."""
        o = self.o
        q = o.r32(self.iface + 0x2c)
        g = r.randrange(4)
        k = r.random()
        if k < 0.25:
            name = r.choice(['SelectMech', 'SelectMech', 'DeselectMech', 'IsSelected', 'SelectEnemy', 'DeselectEnemy',
                             'IsOurs', 'setPoint'])
            if name == 'SelectMech':  # (a part with no object: the original asks it isDisabled through 0)
                part = 0x200 + r.choice([k for k in range(UNITS) if self.exists[k]])
            self.check(w, name, part if name != 'DeselectEnemy' or r.random() < 0.8 else 0, r.choice([0, 1]))
        elif k < 0.40:
            name = r.choice(['SelectLance', 'DeselectLance', 'IsSelectedGroup', 'ClearMechSelection', 'JumperSelected',
                             'AnySelected'])
            if name in ('SelectLance', 'DeselectLance') and not q:
                return False  # (both call the parser through 0 without one, as the original)
            if name == 'JumperSelected' and not self.selection_real():
                return False  # (a chosen part with no object: the original asks it through 0)
            self.check(w, name, g if 'Lance' in name or 'Group' in name else r.choice([0, 1, -1]))
        elif k < 0.62:
            if not q:
                self.check(w, 'parser', 1)
                return True
            name = r.choice(['AddSubject', 'AddSubject', 'AddSubjectGroup', 'RemoveSubject', 'RemoveSubjectGroup',
                             'IsSubject', 'IsSubjectGroup', 'ClearSubjects', 'GetSubject'])
            a = g if name.endswith('Group') else r.randrange(12) if name == 'GetSubject' else part
            self.check(w, name, a, r.choice([0, 1, -1]))
        elif k < 0.70:
            if not q or not self.orders_ok():
                return False
            pick = r.random()
            if pick < 0.6:
                self.check(w, 'SendTacOrder', r.choice(ORDER_CODES), r.choice([0, part]), 0, r.choice([0, 1, -1]))
            elif pick < 0.85:
                f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
                self.check(w, 'AddObjectLoc', f(r.uniform(-900, 900)), f(r.uniform(-900, 900)), f(r.uniform(-50, 50)),
                           r.choice([0, 1]))
            else:
                self.check(w, r.choice(['PatrolUp', 'TraverseUp']))
        elif k < 0.72:
            self.lists(r)
            self.check(w, 'SelectVisibleMechs')
        elif num:
            i = r.randrange(num)
            if k < 0.78:
                self.check(w, 'tick', self.tick + r.choice([0, 100, 501, 1000]))
                self.check(w, r.choice(['iconDraw', 'iconDisplay']), i, pixels=r.random() < 0.2)
            elif k < 0.84:
                self.check(w, r.choice(['iconEnter', 'iconLeave']), i)
            elif k < 0.88:
                self.check(w, r.choice(['drawBox', 'flash']), i, r.choice([0, 1, 0x1f, 0xef]))
            else:
                if not q or not self.orders_ok():
                    return False
                order = r.choice([0, 1, 2, 9, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x13, 0x15, 0x16, 0x17, 0x1e])
                shift = 1 if order == 0 else r.choice([0, 1])
                self.check(w, 'event', i, 1, order, shift)
                self.check(w, 'event', i, 4, order, shift)
        else:
            return False
        return True

    def lists(self, r):
        """The Clans' or the Inner Sphere's mech list (some of the world's units, at random) and homeTeam's side."""
        o = self.o
        ks = r.sample([k for k in range(UNITS) if self.exists[k]], r.randrange(0, 14))
        clan, alignment = r.choice([0, 1]), r.choice([-1, 1])
        nodes = [o.alloc(0x20), o.alloc(0x20)]
        for node in nodes:
            o.u32(node + 0x14, u(-1))  # (ObjectQueueNode's constructor's, the port's lists')
        at = nodes[0 if clan else 1] + 0xc
        for k in ks:
            o.u32(at, self.units[k])
            at = self.units[k] + 0x10
        o.u32(at, 0)
        o.u32(CLAN_LIST, nodes[0])
        o.u32(IS_LIST, nodes[1])
        team = o.alloc(0x40)
        o.u32(team + 8, u(alignment))
        o.u32(HOME_TEAM, team)
        self.p.probe_if_lists((I32 * max(len(ks), 1))(*ks), len(ks), clan, alignment)

    def selection_real(self):
        o = self.o
        n = s16(o.r32(self.iface + 0xc))
        ids = [s32(o.r32(self.iface + 0xb8 + 4 * i)) for i in range(max(0, min(n, 12)))]
        return all(0x200 <= i < 0x200 + UNITS and self.exists[i - 0x200] for i in ids)

    def orders_ok(self):
        """The parser's groups each of one unit at most (a group of more hands the order to its pilots' queues,
        MechWarrior's: not here)."""
        o = self.o
        q = o.r32(self.iface + 0x2c)
        groups = [o.r32(q + 0x30 + 4 * k) for k in range((o.r32(q + 0x48) >> 16) & 0xffff)]
        return all(s32(o.r32(gp + 8)) <= 1 for gp in groups if gp)  # (none: MoverGroup's own, returning at once)

    # --- MC1-215: the mouse, the cursor, the tags, the strikes, the cheats
    def init3(self):
        """The part-3 world's blocks on the original's side (filled each round by world3()), the string table and
        the stand-ins: TacticalMap::updateOrderPalette with no map (the port skips it, FIX (A)), MultiPlayer's
        sendPlayerArtillery and SessionManager::GetPlayerNumber logged as the port's hooks log them."""
        o, p = self.o, self.p
        here = os.getcwd()
        strings = string_table(scratch('test_iface'))
        os.chdir(here)

        def load_string(o_):
            sid, buf, size = o_.arg(1), o_.arg(2), o_.arg(3)
            text = strings.get(sid & 0xffff, b'') if sid < 0x10000 else b''
            n = min(len(text), max(size - 1, 0))
            if size:
                o_.write(buf, text[:n] + b'\0')
            return n
        o.stub_import(LOADSTRINGA, load_string, 16)
        if not p.probe_ag_strings(str(exe_path()).encode()):
            fail('the port could not read the exe\'s strings')
        o.stub_function(ORDER_PALETTE, lambda o_: 0 if o_.ecx == 0 else fail('updateOrderPalette with a map'), 0,
                        when=lambda o_: o_.ecx != getattr(self, 'tac', 0))  # (handleEvent's map: the real one)

        def artillery(o_):
            self.log.extend([SEND_ARTILLERY] + [s32(o_.arg(i)) for i in range(6)])
            return 0
        o.stub_function(SEND_ARTILLERY, artillery, 0x18)

        self.teams = [o.alloc(0x40) for _ in range(3)]
        self.tiles = o.alloc(SIDE * SIDE * 8)
        self.sight = [(o.alloc(0x20), o.alloc(0x20), o.alloc(SIDE * SIDE)) for _ in range(2)]
        self.terrain_window, self.camera = o.alloc(0x40), o.alloc(0x200)
        self.window = o.alloc(0x500)
        o.call(OBJ_CTOR, ecx=self.window)
        wvt = o.alloc(0x200)
        o.write(wvt, o.read(o.r32(self.window), 0x200))
        o.u32(wvt + 0x100, o.code(b'\xb8' + struct.pack('<I', self.camera) + b'\xc3'))
        o.u32(self.window, wvt)
        self.empty_node, self.mech_nodes = o.alloc(0x20), [o.alloc(0x20), o.alloc(0x20)]
        self.commanders = [o.alloc(0xa0) for _ in range(2)]
        self.mplayer, self.master = o.alloc(0x400), o.alloc(MASTER_SIZE)
        # Its session manager: players numbered 0 to 5 but 4, named "....Player <n>".
        self.manager = make_manager(o, [(r + 1, r, b'....Player %d' % r) for r in range(6) if r != 4])
        self.building = o.alloc(UNIT_SIZE)
        o.u32(self.building, self.mvt)
        o.u32(self.building + U_TYPE, o.alloc(0x40))
        avt = o.alloc(0x40)
        o.u32(avt + 0x14, o.code(b'\x31\xc0\xc3'))
        o.u32(avt + 0x1c, o.code(b'\x31\xc0\xc2\x04\x00'))
        self.apps = [o.alloc(0x40) for _ in range(UNITS + 1)]
        for a in self.apps:
            o.u32(a, avt)
        self.inventories = [o.alloc(16 * 0x1c) for _ in range(UNITS)]
        self.ammo = [o.alloc(48) for _ in range(UNITS)]
        self.queues = [o.alloc(16 * 0x18) for _ in range(UNITS)]
        self.strike_points = []
        for x, y, z in STRIKE_POINTS:
            self.strike_points.append(o.alloc(12))
            o.write(self.strike_points[-1], struct.pack('<3f', x, y, z))
        # (a commander's own getId and getTeam, for CallStrike's commander's strikes)
        cvt = o.r32(self.commander)
        o.u32(cvt + 8, COMMANDER_GET_ID)
        o.u32(cvt + 0x10, COMMANDER_GET_TEAM)
        self.seen3 = dict(worlds=0, mouse=0, camera=0, strikes=0, heals=0, heal_skips=0, jumps=0)

    def net(self, on):
        """MPlayer, the world's (world3's) or none: only the mouse and the strikes are run in a network game."""
        self.o.u32(MPLAYER, self.mplayer if on else 0)
        self.p.probe_if_net(int(on))
        self.networked = on

    def obj(self, a):
        return self.building if a == 1 else self.units[a - 0x200] if 0x200 <= a < 0x200 + UNITS else 0

    def code_of(self, addr):
        if not addr:
            return -1
        return 1 if addr == self.building else s32(self.o.r32(addr + 0xc))

    def answers(self, r, k, force=None):
        """Unit k's (-1: the building's) answers to MC1-215's virtuals, on both sides, at random (force: some of the
        first answers given)."""
        o = self.o
        f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
        a = self.building if k < 0 else self.units[k]
        app = self.apps[UNITS if k < 0 else k]
        bx, by = r.randrange(0, 600), r.randrange(0, 440)
        box = [f(float(v)) for v in (bx, by, bx + r.randrange(0, 120), by + r.randrange(0, 90))]
        if k >= 0 and not o.r32(a + 0x124):
            box = [f(-9000.0)] * 2 + [f(-8990.0)] * 2  # (no pilot: its tag's name reads it through 0 on both sides)
        v = [r.choice([0, 1, 1, 2]), r.choice([0, 0, 1]), int(r.random() < 0.15), int(k < 0), int(r.random() < 0.3),
             int(r.random() < 0.8), int(r.random() < 0.2), r.choice([1, -1]), int(r.random() < 0.7),
             int(r.random() < 0.3), r.choice([0, 1, 1, 2, 3]), f(r.uniform(-50, 700)), f(r.uniform(-50, 500)),
             r.choice([0, 1, 1, 1])] + box
        for i, x in (force or {}).items():
            v[i] = x
        for off, x in zip((U_CONTACT, U_TAGGED, U_DESTROYED, U_BUILDING, U_CAPTUREABLE, U_AWAKE, U_CAPTURED, U_ALIGN,
                           U_REVEALED, U_BLOCKER), v):
            o.u32(a + off, u(x))
        o.u32(a + U_TEAM, self.teams[v[10] - 1] if v[10] else 0)
        o.u32(a + U_SX, u(v[11]))
        o.u32(a + U_SY, u(v[12]))
        o.u32(a + U_APP, app)
        o.u32(app + 0x10, a)  # (getScreenPos's owner)
        o.u32(app + 8, v[13])
        o.write(app + 0x28, struct.pack('<4i', *box))
        where = [r.uniform(-1900, 1700), r.uniform(-1700, 1900), r.uniform(-20, 60)]
        if k < 0 and r.random() < 0.6:
            near = self.units[r.randrange(UNITS)]
            x, y = (struct.unpack('<f', o.read(near + U_WHERE + 4 * i, 4))[0] for i in range(2))
            where[:2] = [min(max(x + r.uniform(-90, 90), -1900), 1700), min(max(y + r.uniform(-90, 90), -1700), 1900)]
        if k < 0:
            cls = 0x1b
            extra = [cls, f(r.choice([0.0, 0.0, 25.0, 400.0])), r.choice([-1, 0, 1, 3]), r.choice([0, 1]),
                     int(r.random() < 0.2), r.choice([0, 7, 7]), *(f(x) for x in where)]
            o.u32(a + 4, cls)
            o.u32(a + 0xc, 0x3000)
            o.u32(a + U_REFIT_POINTS, u(extra[1]))
            o.u32(a + 0x118, self.names[extra[2]] if extra[2] >= 0 else 0)
            o.u32(a + 0x130, extra[3])
            o.u32(a + U_DISABLED, extra[4])
            o.u32(a + U_VISIBLE, extra[5])
            for i in range(3):
                o.u32(a + U_WHERE + 4 * i, u(extra[6 + i]))
                o.u32(a + 0x18 + 4 * i, u(extra[6 + i]))
            v += extra
        else:
            pilot = o.r32(a + 0x124)
            num_other = r.randrange(0, 12)
            num_ammo = r.choice([0, 0, 1, 2, 4])
            inventory = bytearray(r.randrange(256) for _ in range(16 * 0x1c))
            for i in range(16):
                inventory[0x1c * i + 0x18:0x1c * i + 0x1c] = bytes(4)
            ammo_on = int(num_ammo > 0 or r.random() < 0.5)
            ammo = [r.choice([0, 3, 50, 9999, r.randrange(-5, 200)]) for _ in range(12)]
            legs = [r.choice([0, 1]) for _ in range(2)]
            if not pilot and r.random() < 0.5:
                legs = r.choice([[2, 2], [0, 1], [1, 0]])
            v += [f(r.choice([0.0, 120.0, 400.0, 1000.0, 5000.0])), r.choice([0, 1]), r.randrange(0, 17), num_other,
                  num_ammo]
            v += list(struct.unpack('<112i', bytes(inventory)))
            v += [ammo_on] + ammo + [r.choice([0, 2, 3]), r.choice([0, 1])]
            skills = bytes(r.randrange(256) for _ in range(4))
            v += [struct.unpack('<i', skills)[0]] + legs
            o.u32(a + U_JUMP_RANGE, u(v[18]))
            o.u32(a + 0x7c4, v[19])
            o.write(a + 0x110, bytes([v[20]]))
            o.write(a + 0x118, bytes([num_other]))
            o.write(a + 0x120, bytes([num_ammo]))
            o.write(self.inventories[k], bytes(inventory))
            o.u32(a + 0x114, self.inventories[k])
            o.write(self.ammo[k], struct.pack('<12i', *ammo))
            o.u32(a + 0x11c, self.ammo[k] if ammo_on else 0)
            o.write(a + 0x8a8, struct.pack('<bb', v[148], v[149]))
            for i in range(3):
                o.u32(a + 0x18 + 4 * i, o.r32(a + U_WHERE + 4 * i))
            o.write(self.pilots[k] + 0x21, skills)
            body = o.r32(a + 0xf8)
            o.write(body + 0x14 * 6 + 0x12, bytes([legs[0]]))
            o.write(body + 0x14 * 7 + 0x12, bytes([legs[1]]))
        self.p.probe_if_answers(k, (I32 * len(v))(*v))

    def queue(self, r, k):
        """Pilot k's orders, as getTacOrderQueue reads them (16 at most in all: JumpOK's own room)."""
        o = self.o
        f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
        pilot = self.pilots[k]
        d74 = int(r.random() < 0.5)
        count = r.choice([0, 0, 1, 3, 14, 15, 16 - d74]) if r.random() < 0.9 else 15 - d74
        count = min(count, 16 - d74)
        point = lambda: [f(r.uniform(-1900, 1700)), f(r.uniform(-1700, 1900)), f(r.uniform(-20, 60))]  # noqa: E731
        v = [d74, r.randrange(1000), *point(), r.randrange(-5, 5), r.randrange(1 << 31), count]
        entries = []
        for _ in range(16):
            entries += [r.randrange(1000), *point(), r.randrange(-5, 5), r.randrange(1 << 31)]
        v += entries
        o.u32(pilot + 0xd74, v[0])
        o.u32(pilot + 0x5a4, v[1])
        for i in range(3):
            o.u32(pilot + 0x5c8 + 4 * i, u(v[2 + i]))
        o.u32(pilot + 0x6d4, u(v[5]))
        o.u32(pilot + 0x6d8, u(v[6]))
        o.write(pilot + 0xd80, bytes([count]))
        o.u32(pilot + 0xd84, self.queues[k])
        o.write(self.queues[k], struct.pack('<96i', *[s32(x) for x in entries]))
        self.p.probe_if_queue(k, (I32 * len(v))(*[s32(x) for x in v]))

    def world3(self, r):
        """The map (SIDE tiles a side, 128 meters a vertex), what each side sees, the teams, homeTeam, the camera
        window (its terrain window empty: inverseProject answers its corner), the turn, the mech lists (units and
        the building, at random), the commanders (no strikes left), MPlayer or none, the master list; then each
        object's answers and pilot's orders."""
        o = self.o
        f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
        self.seen3['worlds'] += 1
        unit_scale = r.choice([1.0, 0.75])
        w = [SIDE, f(128.0), f(1 / 128), f(float(struct.unpack('<f', struct.pack('<f', 128.0 * 0.33333334))[0])),
             f(SIDE / 2), f(SIDE * 64.0), f(unit_scale)]
        rows = [f(SIDE * 64.0 - i * 128.0) for i in range(SIDE)]
        cols = [f(i * 128.0 - SIDE * 64.0) for i in range(SIDE)]
        w += rows + cols
        for name, bits_ in ((METERS_PER_VERTEX, w[1]), (ONE_OVER, w[2]), (METERS_PER_CELL, w[3]), (VERTS_HALF, w[4]),
                            (METERS_HALF, w[5]), (METERS_PER_WORLD_UNIT, w[6])):
            o.u32(name, u(bits_))
        o.write(TILE_ROWS, struct.pack(f'<{SIDE}i', *rows))
        o.write(TILE_COLS, struct.pack(f'<{SIDE}i', *cols))
        tiles = [r.randrange(1 << 32) if r.random() < 0.8 else 0 for _ in range(SIDE * SIDE * 2)]
        o.write(self.tiles, struct.pack(f'<{SIDE * SIDE * 2}I', *tiles))
        smap = o.alloc(0x980)
        o.u32(smap, self.tiles)
        o.u32(smap + 4, SIDE)
        o.u32(smap + 8, SIDE)
        o.u32(GAME_MAP, smap)
        w += [s32(t) for t in tiles]
        for (flag, heap, data), at in zip(self.sight, (IS_SEEN, CLAN_SEEN)):
            seen = [r.choice([0, 0, 0xff, 1]) for _ in range(SIDE * SIDE)]
            o.write(data, bytes(seen))
            o.write(heap, struct.pack('<5I', 0, data, 1, SIDE * SIDE, SIDE * SIDE))
            o.write(flag, struct.pack('<5I', heap, SIDE, SIDE, SIDE * SIDE, SIDE * SIDE))
            o.u32(at, flag)
            w += seen
        for t, team in enumerate(self.teams):
            o.u32(team + 4, t)
            o.u32(team + 8, u(-1 if t == 1 else 1))
        o.u32(IS_TEAM, self.teams[0])
        o.u32(CLAN_TEAM, self.teams[1])
        o.u32(ALLIED_TEAM, self.teams[2])
        home = r.choice([0, 0, 1, 2])
        o.u32(HOME_TEAM, self.teams[home])
        top = [f(-1e7 + r.uniform(-1800, 1600)), f(1e7 + r.uniform(-1600, 1800))]
        scale, per_side, turn = r.choice([1, 2]), r.choice([20, 33]), r.randrange(0, 6)
        w += [home] + top + [scale, per_side, turn]
        o.write(self.terrain_window, bytes(0x40))
        o.write(self.terrain_window + 0x2c, struct.pack('<2i', *top))
        o.write(self.camera, bytes(0x200))
        o.u32(self.camera + 0xb8, self.terrain_window)
        o.u32(self.camera + 0xe0, scale)
        o.u32(VISIBLE_PER_SIDE, per_side)
        o.u32(USED_BLOCKS, u(-1))
        o.u32(o.r32(OBJECT_LIST), self.empty_node)
        o.u32(o.r32(OBJECT_LIST) + 4, self.empty_node)
        o.u32(TURN, turn)
        # (units with a pilot: its callsign is read through it)
        members = [k for k in range(UNITS) if o.r32(self.units[k] + 0x124)] + [-1]
        r.shuffle(members)
        cuts = sorted(r.randrange(len(members) + 1) for _ in range(2))
        parts = (members[:cuts[0]], members[cuts[0]:cuts[1]], members[cuts[1]:])
        # (the Clans' list, the Inner Sphere's, and the object list's one: findObjectFromEvent's last, dead ones too)
        for node, chosen in zip(self.mech_nodes + [self.empty_node], (c[:r.randrange(1, 12)] for c in parts)):
            o.u32(node + 0x14, u(-1))
            at = node + 0xc
            for k in chosen:
                obj = self.building if k < 0 else self.units[k]
                o.u32(at, obj)
                at = obj + 0x10
            o.u32(at, 0)
            w += [len(chosen)] + chosen
        o.u32(CLAN_LIST, self.mech_nodes[0])
        o.u32(IS_LIST, self.mech_nodes[1])
        for c, cmd in enumerate(self.commanders):
            o.write(cmd, bytes(0xa0))
            o.u32(cmd + 4, c)
            o.u32(COMMANDER_TABLE + 4 * c, cmd)
        cid, cteam = r.choice([0, 1]), r.choice([0, 1])  # (the allies' id reads the next row: CallArtillery's Fatal)
        o.u32(self.commander + 4, cid)
        o.u32(self.commander + 8, self.teams[cteam])
        w += [cid, cteam]
        net = 1  # (on for some of the mouse's and the strikes' calls: net())
        w.append(net)
        if net:
            mp = self.mplayer
            o.write(mp, bytes(0x400))
            server, field20 = int(r.random() < 0.3), r.randrange(8)
            o.u32(mp + 4, self.manager)
            o.u32(mp + 0x2e8, server)
            o.u32(mp + 0x20, field20)
            w += [server, field20]
            ks = list(range(UNITS))
            r.shuffle(ks)
            for row in range(6):
                for i in range(12):
                    k = ks.pop() if ks and r.random() < 0.8 else -1
                    o.u32(mp + 0xc4 + 0x30 * row + 4 * i, self.units[k] if k >= 0 else 0)
                    w.append(k)
        self.network = net
        o.u32(MPLAYER, 0)
        master = bytes(r.randrange(256) for _ in range(MASTER_SIZE))
        o.write(self.master, master)
        o.u32(MASTER_LIST, self.master)
        o.u32(self.app + 0xae0, 0)
        o.u32(self.app + 0xb08, 0)
        o.u32(self.app + 0xadc, 0)
        o.u32(SELECTED_BUILDING, 0)
        o.u32(TAC_MAP, 0)
        self.p.probe_if_world3((I32 * len(w))(*[s32(x) for x in w]), master)
        self.answers(r, -1)
        for k in range(UNITS):
            self.answers(r, k)
            self.queue(r, k)
        self.world4(r)

    def orig_state3(self):
        o, f = self.o, self.iface
        out = [s32(o.r32(self.app + 0xb08)), s32(o.r32(self.app + 0xadc)), self.code_of(o.r32(f + 0x110)),
               self.code_of(o.r32(SELECTED_BUILDING))]
        tag = o.r32(f + 0x254)
        if tag:
            out += self.object_state(tag)
            out += [s32(o.r32(tag + 0x494)), o.read(tag + 0x4f0, 1)[0], self.code_of(o.r32(tag + 0x4ec))]
            out += list(struct.unpack('<16i', o.read(tag + 0x4ac, 0x40)))
            out.append(int(self.port_sum(o.r32(tag + 0x498)) != -1))  # (its pixels: never drawn here)
        for i in range(12):
            t = o.r32(f + 0x254 + 4 * i)
            out.append(s32(o.r32(t + 0x54)) if t else -2)
        for k in range(UNITS):
            a = self.units[k]
            armor, body = o.r32(a + 0x10c), o.r32(a + 0xf8)
            out += [s32(o.r32(armor + 8 * i)) for i in range(16)]
            out += [s32(o.r32(body + 0x14 * i + 0xc)) for i in range(8)]
            out += list(struct.unpack('<bb', o.read(a + 0x8a8, 2)))
            inv = o.read(self.inventories[k], 16 * 0x1c)
            for i in range(16):
                out += list(struct.unpack('<6i', inv[0x1c * i:0x1c * i + 24]))
            out += list(struct.unpack('<12i', o.read(self.ammo[k], 48)))
            out += list(struct.unpack('<i', o.read(self.pilots[k] + 0x21, 4)))
        icon = o.r32(f + 0x250)
        node = o.r32(icon + 0x4ac) if icon else 0
        while node:
            out.append(self.code_of(o.r32(node)))
            node = o.r32(node + 4)
        # MC1-216: what handleEvent leaves.
        out.append(self.pane_code(o.r32(DRAG_TARGET)))
        out += [s32(o.r32(self.window + 0x4c0 + 4 * i)) for i in range(4)]
        out += [s32(o.r32(SCROLL_WAIT)), s32(o.r32(FORCE_REDRAW)), s32(o.r32(FIRST_RETURN)), s32(o.r32(self.app + 0xae0)),
                self.pane_code(self.active), self.pane_code(o.r32(self.app + 0xaa0))]
        out += [s32(o.r32(self.camera + off)) for off in (0xe0, 0xb0, 0xbc, 0xc0, 0xc4)]
        out.append(self.code_of(o.r32(self.tac + 0x748)))
        for g in self.groups:
            out += [s32(o.r32(g + 8))] + [self.code_of(o.r32(g + 0xc + 4 * m)) for m in range(4)] + [self.code_of(o.r32(g + 0x3c))]
        out += [self.group_id(o.r32(unit + 0x188)) for unit in self.units]
        out += [s32(o.r32(o.r32(self.tac + 0x74c + 4 * i) + 0x500)) for i in range(4)]
        out += [s32(o.r32(pal + off)) for pal in self.pals for off in (0x4c0, 0x4c8)]
        for k in range(UNITS):
            pilot = self.pilots[k]
            out += [o.read(pilot + 0xd80, 1)[0], s32(o.r32(pilot + 0xd7c)), s32(o.r32(pilot + 0xd88))]
            q = o.r32(pilot + 0xd84)
            out += [s32(x) for x in struct.unpack('<96I', o.read(q, 16 * 0x18))] if q else [0] * 96
        return out

    def compare3(self, what):
        a = self.orig_state3()
        out = (I32 * 20000)()
        b = list(out[:self.p.probe_if_state3(out)])
        if a != b:
            diffs = [f'#{k}: port {b[k]} original {a[k]}' for k in range(min(len(a), len(b))) if a[k] != b[k]]
            fail(f'{what}: part 3\'s state: {"; ".join(diffs[:8]) or f"lengths {len(b)} / {len(a)}"}')

    def unlisted_mech(self):
        """Whether a unit in the home side's mech list is missing from the object list."""
        o = self.o
        at = o.r32(self.mech_nodes[0 if s32(o.r32(o.r32(HOME_TEAM) + 8)) == -1 else 1] + 0xc)
        while at:
            if not o.call(FIND_PART, ecx=o.r32(OBJECT_LIST), stack_args=[o.r32(at + 0xc)]):
                return True
            at = o.r32(at + 0x10)
        return False

    def aim(self, r, x, y):
        """A point in the box of one of the objects findObjectFromEvent searches (the enemies' list), or (x, y)."""
        o = self.o
        found = []
        for node in (self.mech_nodes[1 if s32(o.r32(o.r32(HOME_TEAM) + 8)) == -1 else 0], self.empty_node):
            at = o.r32(node + 0xc)
            while at:
                if at == self.building or o.r32(at + 0x124):  # (a unit with no pilot: answers' box off the screen)
                    found.append(at)
                at = o.r32(at + 0x10)
        self.aimed = 0
        if not found:
            return x, y
        self.aimed = r.choice(found)
        box = struct.unpack('<4f', o.read(o.r32(self.aimed + U_APP) + 0x28, 16))
        return r.randint(int(box[0]), int(box[2])), r.randint(int(box[1]), int(box[3]))

    def near(self, r, k):
        """A point within unit k's jump range or so of its position or its pilot's last order (on the map)."""
        o = self.o
        pilot = self.pilots[k]
        n = int(o.r32(pilot + 0xd74) != 0) + o.read(pilot + 0xd80, 1)[0]
        at = self.units[k] + 0x18
        if n and r.random() < 0.7:
            at = self.queues[k] + 0x18 * (n - 1 - int(o.r32(pilot + 0xd74) != 0)) + 4 if n > 1 or not o.r32(
                pilot + 0xd74) else pilot + 0x5c8
        x, y, z = struct.unpack('<3f', o.read(at, 12))
        reach = struct.unpack('<f', o.read(self.units[k] + U_JUMP_RANGE, 4))[0] * r.choice([0.5, 0.9, 1.1, 2.0])
        reach = min(reach, 1500)
        x = min(max(x + r.uniform(-reach, reach) * 0.7, -1900), 1700)
        y = min(max(y + r.uniform(-reach, reach) * 0.7, -1700), 1900)
        return x, y, z

    def select_one(self, r, name):
        """One unit chosen (the interface's selection): for refitCheck a vehicle that can refit, for getFixedCheck the
        unit nearest the building."""
        o = self.o
        live = [k for k in range(UNITS) if self.exists[k]]
        if name == 'refitCheck':
            fit = [k for k in live if o.r32(self.units[k] + 4) == 3]
            k = r.choice(fit or live)
            o.u32(self.units[k] + U_REFIT_POINTS, u(struct.unpack('<i', struct.pack('<f', 40.0))[0]))
            self.p.probe_if_refit(k, 40.0, o.r32(self.units[k] + U_REFIT))
        elif name == 'jump':
            k = r.choice([k for k in live if o.r32(self.units[k] + 0x124)] or live)
        else:
            bx, by = struct.unpack('<2f', o.read(self.building + 0x18, 8))
            k = min(live, key=lambda i: sum((a - b) ** 2 for a, b in zip(
                struct.unpack('<2f', o.read(self.units[i] + 0x18, 8)), (bx, by))))
            o.u32(self.units[k] + U_REFIT, 1)
            o.u32(self.building + U_REFIT_POINTS, u(struct.unpack('<i', struct.pack('<f', 25.0))[0]))
            ux, uy = struct.unpack('<2f', o.read(self.units[k] + 0x18, 8))
            spot = [ux + r.uniform(-1, 1) * r.choice([60, 60, 140]), uy + r.uniform(-1, 1) * r.choice([60, 60, 140])]
            align = s32(o.r32(o.r32(HOME_TEAM) + 8)) if r.random() < 0.8 else r.choice([1, -1])
            bay = int(o.r32(self.units[k] + 4) == 2) if r.random() < 0.8 else r.choice([0, 1])
            o.write(self.building + 0x18, struct.pack('<2f', *spot))
            o.write(self.building + U_WHERE, struct.pack('<2f', *spot))
            o.u32(self.building + U_ALIGN, u(align))
            o.u32(self.building + 0x130, bay)
            self.p.probe_if_place(spot[0], spot[1], align, bay)
            self.p.probe_if_refit(k, struct.unpack('<f', o.read(self.units[k] + U_REFIT_POINTS, 4))[0], 1)
            self.p.probe_if_refit(-1, 25.0, 0)
        self.check('select', 'select', 0, 0x200 + k, 1)
        return k

    def heal_ok(self):
        """No live unit on the bar whose legs calcLegStatus would tell its pilot about (the pilot's alarms and radio are
        other stories'), nor a pilotless one it would call through 0 (the port's FIX (A))."""
        o, bar = self.o, self.bar()
        for i in range(s32(o.r32(bar + 0x4f4 + 4))):
            unit = o.r32(o.r32(bar + 0x4b4 + 4 * i) + 0x4b0)
            if not unit or o.r32(unit + U_DISABLED) or o.r32(unit + 4) != 2:
                continue
            body = o.r32(unit + 0xf8)
            left, right = o.read(body + 0x14 * 6 + 0x12, 1)[0], o.read(body + 0x14 * 7 + 0x12, 1)[0]
            if (left == 2 or right == 2) and (o.r32(unit + 0x124) or (left, right) != (2, 2)):
                if not (right == 2 and left != 2 and s32(o.read(unit + 0x8a8, 1)[0]) == 2):
                    return False
        return True

    def part3(self, r, w, num, part):
        """One of MC1-215's calls; False when none fits."""
        o = self.o
        f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
        k = r.random()
        if k < 0.04:
            self.world3(r)
            return True
        objects = [0, 1] + [0x200 + i for i in range(UNITS) if self.exists[i]]
        if k < 0.14:
            self.check(w, 'setCursorOffset', f(r.uniform(-100, 700)), f(r.uniform(-100, 500)))
        elif k < 0.22:
            name = r.choice(['refitCheck', 'getFixedCheck'])
            if r.random() < 0.6:
                self.select_one(r, name)
            self.check(w, name, 1 if name == 'getFixedCheck' and r.random() < 0.7 else r.choice(objects))
        elif k < 0.34:
            if not self.selection_real():
                return False  # (a chosen part with no object: the original asks it through 0)
            self.seen3['jumps'] += 1
            x, y, z = STRIKE_POINTS[r.randrange(4)] if r.random() < 0.3 else (
                r.uniform(-1900, 1700), r.uniform(-1700, 1900), r.uniform(-20, 60))
            queued = r.choice([0, 1])
            pick = r.random()
            if pick < 0.45:
                k = self.select_one(r, 'jump')
                x, y, z = self.near(r, k)
            elif pick < 0.85 and o.r32(self.iface + 0x2c):
                self.check(w, 'select', 0, 0, 0)
                ones = [g for g in range(4) if self.counts[g] == 1]
                g = r.choice(ones) if ones and r.random() < 0.7 else r.randrange(4)
                for i in range(4):
                    self.check(w, 'lanceWhole', i, 1)  # (setUnit's, another story's)
                self.check(w, 'SelectLance', g)
                self.check(w, 'select', 0, 0, 0)  # (the lance's units chosen too: left to its own loop)
                if self.counts[g]:
                    x, y, z = self.near(r, 4 * g + r.randrange(self.counts[g]))
                queued = 0
            target = r.choice(objects)
            self.check(w, 'JumpOK', f(x), f(y), f(z), (target & 0xffff) | queued << 16)
        elif k < 0.40:
            if not self.heal_ok():
                self.seen3['heal_skips'] += 1
                return False
            self.seen3['heals'] += 1
            self.check(w, r.choice(['HealAll', 'DeadEye', 'Test3']))
        elif k < 0.44:
            name = 'HideTags' if r.random() < 0.8 else 'AddSalvageIcon'  # (WhackTags: the round's last call)
            if name == 'AddSalvageIcon' and not o.r32(self.iface + 0x250):
                return False  # (no salvage icon: both reach its list through 0)
            self.check(w, name, r.choice(objects))
        elif k < 0.85:
            if not self.selection_real():
                return False
            order = r.choice([0, 0, 3, 9, 0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 0x10, 0x11, 0x13, 0x17, 0x1a, 0x1e, 0x1f, 0x33,
                              0x4a])
            jump = int(r.random() < 0.25)
            if jump:
                order = r.choice([0x11, 0x11, 3, order])
                if r.random() < 0.6:
                    self.select_one(r, 'jump')
            over = 0 if r.random() < 0.75 or not num else 1 + r.randrange(num)
            if over and order == 0x11:
                order = 0x10  # (a button has no camera: the original projects through 0, the port's FIX (A))
            self.seen3['mouse'] += 1
            self.seen3['camera'] += over == 0
            self.net(r.random() < 0.5)
            x, y = r.randrange(-5, 650), r.randrange(-5, 490)
            if not over and r.random() < 0.8:
                x, y = self.aim(r, x, y)
                if self.aimed in self.units and r.random() < 0.4:
                    k = self.units.index(self.aimed)
                    if r.random() < 0.5:
                        self.answers(r, k, force={0: 1, 2: 0, 6: 0})  # (in contact, not destroyed or captured)
                        box = struct.unpack('<4f', o.read(o.r32(self.aimed + U_APP) + 0x28, 16))
                        x, y = r.randint(int(box[0]), int(box[2])), r.randint(int(box[1]), int(box[3]))
                        if r.random() < 0.5 and not jump:
                            order = 0x13
                    self.check(w, 'disable', k // 4, k % 4, int(r.random() < 0.7))
            self.check(w, 'UpdateMouseState', x, y, over, order | jump << 8)
            self.net(False)
        else:
            mp = r.random() < 0.6
            d = r.choice([0, 1, 2]) | r.randrange(0, 20) << 2
            if mp and d & 3 == 2:
                return False  # (a Clan strike in a network game: the original's Fatal)
            self.seen3['strikes'] += 1
            self.net(mp)
            self.check(w, 'CallStrike', r.choice(STRIKE_TYPES), r.choice(objects), r.choice([-1, 0, 1, 2, 3]), d)
            self.net(False)
        self.compare3(w)
        return True

    # --- MC1-216: handleEvent
    def init4(self):
        """handleEvent's stand-ins on the original's side, as tests/probe_iface.cpp makes them: the main holder (its
        GetActivePane and SetActivePane), the tactical map (TacticalMap's vtable with HideMe, IsHidden and handleEvent
        and IsShowing logged), its four artillery buttons (handleEvent, draw), its zoom button (draw), and SetDisplayType
        and MultiPlayer::sendPlayerOrder logged."""
        o = self.o

        def stand(fn, pop):
            addr = o.code(b'\xc3')
            o.stub_function(addr, fn, pop)
            return addr

        def vtable(base, slots, over):
            vt = o.alloc(4 * slots)
            o.write(vt, o.read(base, 4 * slots))
            for off, addr in over.items():
                o.u32(vt + off, addr)
            return vt

        self.active = 0
        self.tac_hidden = 0
        self.holder = o.alloc(0x500)
        o.call(OBJ_CTOR, ecx=self.holder)

        def set_active(o_):
            self.log.extend([0x160, self.pane_code(o_.arg(0))])
            self.active = o_.arg(0)
            return 0
        o.u32(self.holder, vtable(HOLDER_VTABLE, 0x60, {0x154: stand(lambda o_: self.active, 0),
                                                         0x160: stand(set_active, 4)}))
        self.tac = o.alloc(0x820)
        o.call(OBJ_CTOR, ecx=self.tac)

        def hidden(o_):
            self.log.append(0x10c)
            return self.tac_hidden


        def toggle_shows(o_):
            if o_.r32(o_.uc.reg_read(UC_X86_REG_ESP)) == 0x7438e4:
                return o_.r32(self.tac + 0x54)  # (TacticalMap::draw's own call: not logged, the port's draw is a stand-in)
            self.log.append(0x104)
            return 0
        o.u32(self.tac, vtable(MAP_VTABLE, 0x48, {
            0x54: stand(lambda o_: self.log.extend([0x54, s32(o_.r32(o_.arg(0)))]) or 0, 4),
            0x108: stand(lambda o_: self.log.extend([0x108, s32(o_.arg(0))]) or 0, 4), 0x10c: stand(hidden, 0),
            0x104: stand(toggle_shows, 0)}))  # (TogglePalette's first call: not showing, it ends)
        self.arts = []
        for i in range(4):
            art = o.alloc(0x520)
            o.u32(art, vtable(AOBJ_VTABLE, 0x48, {
                0x40: stand(lambda o_, i=i: self.log.append(0x4000 + i) or 0, 0),
                0x54: stand(lambda o_, i=i: self.log.extend([0x5400 + i, s32(o_.r32(o_.arg(0))),
                                                             o_.read(o_.arg(0) + 0xe, 1)[0]]) or 0, 4)}))
            o.u32(self.tac + 0x74c + 4 * i, art)
            self.arts.append(art)
        self.pals = []
        for i in range(8):
            pal = o.alloc(0x4e0)
            o.u32(pal, vtable(AOBJ_VTABLE, 0x48, {0x40: stand(lambda o_, i=i: self.log.append(0x7600 + i) or 0, 0)}))
            o.u32(self.tac + 0x760 + 4 * i, pal)
            self.pals.append(pal)
        self.zoom = self.pals[7]
        o.stub_function(SET_DISPLAY_TYPE, lambda o_: self.log.extend([0x744e10, s32(o_.arg(0))]) or 0, 4)

        def send_player_order(o_):
            order, n, parts = o_.arg(1), s32(o_.arg(3)), o_.arg(4)
            self.log.extend([SEND_PLAYER_ORDER, s32(o_.arg(0)), s32(o_.arg(2)), n])
            self.log.extend(s32(o_.r32(parts + 4 * i)) for i in range(n))
            self.log.extend([s32(o_.arg(5)), s32(o_.arg(7)), s32(o_.r32(order + 0x18)), s32(o_.r32(order + 0x10)),
                             o_.read(order + 0xd8, 1)[0], s32(o_.r32(order + 0xec)), s32(o_.r32(order + 0xf0)),
                             s32(o_.r32(order + 0x1c)), s32(o_.r32(order + 0x24)), s32(o_.r32(order + 0x28)),
                             s32(o_.r32(order + 0x2c)), s32(o_.r32(order)), s32(o_.r32(order + 0xf8)),
                             s32(o_.r32(order + 0xfc)), s32(o_.r32(order + 0x100)), s32(o_.r32(order + 0x104)),
                             s32(o_.r32(order + 0x108)), self.code_of(o_.r32(order + 0x11c))])
            return 0
        o.stub_function(SEND_PLAYER_ORDER, send_player_order, 0x20)

        def pt_in_rect(o_):  # (Windows' PtInRect: right and bottom outside)
            left, top, right, bottom = (s32(o_.r32(o_.arg(0) + 4 * i)) for i in range(4))
            x, y = s32(o_.arg(1)), s32(o_.arg(2))
            return int(left <= x < right and top <= y < bottom)
        o.stub_import(PT_IN_RECT, pt_in_rect, 12)
        self.scenario_dummy = o.alloc(0x10)
        self.seen4 = dict(keys=0, clicks=0, downs=0, moves=0, drags=0, releases=0, others=0, classes=[0] * 8)

    def world4(self, r):
        """A round's handleEvent world: the holder as mainHolder, the map's buttons let go, its +0x7c4 0 (SetID only
        notes the object), no chat window, the pilots' +0x464 set (no executeTacOrderQueue: the pilots' story)."""
        o = self.o
        o.u32(MAIN_HOLDER, self.holder)
        for pilot in self.pilots:
            o.u32(pilot + 0x464, 1)
        for off in (0x748, 0x7bc, 0x7c4):
            o.u32(self.tac + off, 0)
        for art in self.arts:
            o.u32(art + 0x500, 0)
        orders = [r.choice([1, 2, 3, 9, 0xa, 0x11, 0x11, 0x1f, 0x17, 0x32]) for _ in range(8)]
        for pal, order in zip(self.pals, orders):
            for off, v in ((0x4c0, 0), (0x4c8, 0), (0x4d8, order)):
                o.u32(pal + off, v)
        o.u32(self.iface + 0x9c, self.tac)
        self.p.probe_if_world4((I32 * 8)(*orders))
        atexit.register(self.p.probe_if_unhook)  # the seam (tacticalMapHooks.setDisplayType) let go at exit

    def pane_code(self, pane):
        if not pane:
            return 0
        if pane == self.window:
            return 1
        if pane == self.holder:
            return 2
        bar = self.bar()
        for i in range(12):
            if bar and self.o.r32(bar + 0x4b4 + 4 * i) == pane:
                return 3 + i
        return -1

    def hstate(self, a, b, c, d):
        """tests/probe_iface.cpp's setHandleState, on the original's side."""
        o, f = self.o, self.iface
        o.u32(f + 0x284, a & 1)
        o.u32(f + 0x288, u(((a >> 1) & 3) - 1))
        o.u32(f + 0x104, (a >> 3) & 1)
        o.u32(DRAG_TARGET, self.window if (a >> 4) & 1 else 0)
        self.tac_hidden = (a >> 5) & 1
        for at, bit in ((BUNNY, 6), (PAUSED, 7), (ASKED, 8), (ONLY45, 9), (RESULTS, 10)):
            o.u32(at, (a >> bit) & 1)
        o.u32(TAC_MAP, self.tac if (a >> 11) & 1 else 0)
        o.u32(MPLAYER, self.mplayer if (a >> 12) & 1 else 0)
        o.u32(EYE, self.camera if (a >> 13) & 1 else 0)
        o.u32(SCENARIO, self.scenario_dummy if (a >> 14) & 1 else 0)
        active = (a >> 15) & 3
        self.active = self.window if active == 0 else o.call(FROM_INDEX, ecx=self.bar(), stack_args=[0]) if active == 2 else 0
        o.u32(f + 0xfc, u(b))
        o.u32(f + 0x100, u(c))
        o.u32(self.app + 0xae0, d & 1)
        o.u32(self.app + 0xb08, (d >> 1) & 0x1f)
        o.u32(self.app + 0xaa0, self.window if (a >> 17) & 1 else 0)
        o.u32(self.camera + 0xe0, [1, 100, 50, 2][(d >> 8) & 3])
        o.u32(self.camera + 0xb0, (d >> 10) & 1)
        o.u32(self.iface + 0x24c, (d >> 11) & 1)

    def handle_event(self, a, b, c, d):
        """tests/probe_iface.cpp's runHandleEvent, on the original's side."""
        o, f = self.o, self.iface
        ev = o.alloc(0x28)
        o.write(ev, bytes(0x28))
        o.u32(ev, a & 0xffff)
        o.write(ev + 0xb, bytes([(a >> 16) & 1, (a >> 17) & 1, (a >> 18) & 1]))
        o.write(ev + 8, bytes([(a >> 19) & 1]))
        sel = (a >> 20) & 3
        o.u32(ev + 4, 0 if sel == 0 else o.call(FROM_INDEX, ecx=self.bar(), stack_args=[0]) if sel == 3 else self.window)
        o.u32(self.window + 0x474, self.holder if sel == 2 else 0)
        o.write(ev + 0x10, struct.pack('<h', s16(b)))
        o.u32(ev + 0x14, u(b))
        o.u32(ev + 0x18, u(c))
        o.u32(ev + 0x1c, u(b))
        o.u32(f + 0xa0, d & 0xff)
        o.u32(f + 0x10c, (d >> 8) & 7)
        o.u32(f + 0x110, self.obj(d >> 16))
        o.call(HANDLE_EVENT, ecx=f, stack_args=[ev])

    def random_hstate(self, r, map_on=None, scenario=None, net=False):
        f = lambda x: struct.unpack('<i', struct.pack('<f', x))[0]  # noqa: E731
        a = (int(r.random() < 0.6) | r.randrange(4) << 1 | int(r.random() < 0.5) << 3 | int(r.random() < 0.25) << 4
             | int(r.random() < 0.5) << 5 | int(r.random() < 0.3) << 6 | int(r.random() < 0.15) << 7
             | int(r.random() < 0.15) << 8 | int(r.random() < 0.15) << 9 | int(r.random() < 0.1) << 10
             | int(r.random() < 0.9 if map_on is None else map_on) << 11 | int(net) << 12
             | int(r.random() < 0.85) << 13 | int(r.random() < 0.9 if scenario is None else scenario) << 14
             | r.choice([0, 0, 0, 0, 1, 2]) << 15 | int(r.random() < 0.1) << 17)
        b, c = f(float(r.randrange(-5, 650))), f(float(r.randrange(-5, 490)))
        d = (int(r.random() < 0.3) | r.choice([0, 0, 0xd, 3]) << 1 | r.randrange(4) << 8 | int(r.random() < 0.5) << 10
             | int(r.random() < 0.5) << 11)
        return a, b, c, d

    def key_code(self, r):
        """A scan code, its modifiers and the key table's place (+0x118 on, or 0): one handleEvent reads mostly."""
        o = self.o
        if r.random() < 0.85:
            off = r.choice(KEY_OFFSETS)
            code = o.r32(self.iface + off)
            scan = code & 0xffff
            if scan in (0x38, 0x1d) and r.random() < 0.5:
                scan += 0x100
            return scan, (code >> 24) & 1, (code >> 20) & 1, (code >> 16) & 1, off
        scan = r.choice([0x1d, 0x11d, 0x138, 0x38, r.randrange(0, 0x160), 0xffff])
        return scan, int(r.random() < 0.2), int(r.random() < 0.3), int(r.random() < 0.3), 0

    def part4(self, r, w):
        """One handleEvent: a key down or up, a button down, a move, a button up (a drag let go or an order by what
        is under the mouse), event 6 or the 0x14xx kinds; False when none fits."""
        o, f = self.o, self.iface
        if not self.selection_real() or not self.orders_ok():
            return False
        scale, b0, was_net = o.r32(self.camera + 0xe0), o.r32(self.camera + 0xb0), bool(o.r32(MPLAYER))
        k = r.random()
        units = [0x200 + i for i in range(UNITS) if self.exists[i]]
        objects = units + [1]
        net = False
        mp = self.mplayer
        client = not o.r32(mp + 0x2e8)
        if k < 0.45:
            scan, alt, ctrl, shift, off = self.key_code(r)
            kind = 8 if (off in KEY_UPS and r.random() < 0.7) or r.random() < 0.2 else 9
            code = (s16(scan) & 0xffff) | shift << 16 | ctrl << 20 | alt << 24
            keys = {off: o.r32(f + off) for off in range(0x118, 0x24c, 4)}
            if kind == 9 and code in (keys[0x194], keys[0x198]) and s16(o.r32(f + 0xc)) == 1:
                unit = self.obj(s32(o.r32(f + 0xb8)))
                if unit and o.r32(unit + 4) == 3:
                    return False  # (a vehicle's +0x8d8: the port's unit is a BattleMech: tests/test_iface_bounds.cpp)
            if kind == 9 and code == keys[0x1cc]:
                for i in range(max(0, min(s16(o.r32(f + 0xc)), 12))):
                    button = o.call(FROM_ID, ecx=self.bar(), stack_args=[o.r32(f + 0xb8 + 4 * i)])
                    if not button or not o.r32(button + 0x4b0):
                        return False  # (the original reads through 0: the port's FIX (A), tests/test_iface_bounds.cpp)
            net = r.random() < 0.2 and code != keys[0x248]
            a, b, c, d = self.random_hstate(r, net=net)
            if kind == 9 and code in (keys[0x1ec], keys[0x1f4], keys[0x1f0], keys[0x1f8], keys[0x23c]):
                a |= 1 << 11  # (toggleZoom and TogglePalette are the map's: with none both call through 0)
                if r.random() < 0.7:
                    a = (a | 1 << 13) & ~(7 << 7) & ~(1 << 12)  # (a camera; not paused, asked, only45 or networked)
            if kind == 8 and code == keys[0x244] and self.unlisted_mech():
                a &= ~(1 << 14)  # (SelectMech of a part not in the object list: the original reads through 0)
            sel = r.choice([0, 1, 1, 2, 3])
            self.check(w, 'hstate', a, b, c, d)
            self.seen4['keys'] += 1
            self.check(w, 'handleEvent', kind | alt << 16 | ctrl << 17 | shift << 18 | sel << 20, s16(scan),
                       0, r.randrange(0, 0x60) | r.choice(objects + [0]) << 16)
        elif k < 0.85:
            kind = r.choice([1, 1, 7, 7, 7, 4, 4, 4, 4])
            a, b, c, d = self.random_hstate(r, map_on=True)
            order = r.choice(CLICK_ORDERS)
            cls = r.randrange(8)
            target = r.choice(objects) if cls < 7 or r.random() < 0.5 else 0
            if cls < 7 and not target:
                target = 1
            if cls == 0 and target == 1:
                if not units:
                    return False
                target = r.choice(units)  # (class 0 is a unit's: UpdateMouseState's, MC1-215)
            if kind == 4 and r.random() < 0.25:
                order = r.randrange(0x17, 0x1f)  # (a called shot: a mech's, else 0xb)
                mechs = [t for t in units if o.r32(self.obj(t) + 4) == 2]
                if mechs and cls < 7:
                    target = r.choice(mechs)
            if cls == 0 and kind == 4 and not o.call(FIND_PART, ecx=o.r32(OBJECT_LIST),
                                                     stack_args=[o.r32(self.obj(target) + 0xc)]):
                return False  # (SelectMech's part not in the list: the original reads through 0, the port's MC1-214 guard)
            if 0x29 <= order <= 0x2c and cls == 0:
                order = 0  # (the lance's setUnit reaches the pilots' groups: setGroup, not here)
            if order == 0x11 and not client:
                order = 0x10  # (a jump's goals are the map's: CalcJumpGoals)
            if order == 0x11 and client:
                net = True
            if kind == 1 and (a >> 1) & 3 and a & 1:
                net = r.random() < 0.3
            a |= int(net) << 12
            # (no object, or button 0 with none: the original's UpdateMouseState reads through 0, the port's FIX (A))
            sel = r.choice([1, 1, 1, 1, 2, 3])
            if sel == 3 and not o.call(FROM_INDEX, ecx=self.bar(), stack_args=[0]):
                sel = 1
            if kind == 1 and a & 1 and ((a >> 1) & 3) != 0 and (sel == 3 or (a >> 15) & 3 != 0):
                sel = 1  # (a jump's point on a pane with no camera is the original's stack: the port's FIX (A))
                a &= ~(3 << 15)
            if kind == 4 and r.random() < 0.7:
                a = (a | 1 << 3) & ~(3 << 15)  # (a press kept, on the window: an order by what is under the mouse)
                if r.random() < 0.8:
                    a &= ~(1 << 4)
                if sel == 3:
                    sel = 1
            x, y = r.randrange(-5, 650), r.randrange(-5, 490)
            if kind == 7 and not (a >> 3) & 1:
                x, y = self.aim(r, x, y)
            elif kind == 7 and r.random() < 0.25:
                x = int(struct.unpack('<f', struct.pack('<i', b))[0])  # (a box no wider than a line)
            self.check(w, 'hstate', a, b, c, d)
            self.seen4[{1: 'downs', 7: 'moves', 4: 'clicks'}[kind]] += 1
            if kind == 4:
                self.seen4['classes'][cls] += 1
                self.seen4['releases'] += (a >> 4) & 1
            self.check(w, 'handleEvent', kind | int(r.random() < 0.5) << 18 | int(r.random() < 0.7) << 19 | sel << 20,
                       x, y, order | cls << 8 | target << 16)
            if kind == 7 and o.r32(DRAG_TARGET):
                self.seen4['drags'] += 1
        else:
            kind = r.choice([6, 6, 0x1402, 0x1403, 0x1404, 2, 3, 5, 0xa, 0x13, 0x1405])
            a, b, c, d = self.random_hstate(r, scenario=False)
            self.check(w, 'hstate', a, b, c, d)
            self.seen4['others'] += 1
            self.check(w, 'handleEvent', kind | 1 << 20, r.choice(objects + [0x2ff]), 0, 0)
        self.compare3(w)
        # (no map, eye or scenario left for the other calls; the world's camera scale, +0xb0 and network game back,
        # the same on both sides)
        self.check(w, 'hstate', 0, 0, 0, (3 << 8 if scale == 2 else 0) | (1 << 10 if b0 else 0))
        self.net(was_net)
        return True

    # --- a round
    def write_fit(self, r):
        # Each round in a folder of its own, made the working folder: an init that stops at seekBlock leaves its
        # FitIniFile open on both sides (the original's leak, kept), and Windows won't remove an open file (MC1-323).
        self.fits = getattr(self, 'fits', 0) + 1
        here = os.path.join(self.folder, f'round{self.fits}')
        os.makedirs(here)
        os.chdir(here)
        path = os.path.join(here, 'iface.fit')
        kind = r.random()
        if kind < 0.06:
            self.seen['fit_missing'] += 1
            return
        lines = ['FITini', '']
        lines.append('[Info]' if kind < 0.12 else '[Parameters]')
        values = {'Drag Distance': r.randrange(1, 30), 'Scroll Speed': r.randrange(1, 12),
                  'Tac Scroll Speed': r.randrange(1, 12), 'Scroll Start': r.randrange(0, 2000),
                  'Shuffle Frames': r.choice([1, 2, 3, 5, 8, 15, 20])}
        for key in KEYS:
            if r.random() < 0.85:
                lines.append(f's {key}={values[key]}')
        lines += ['FITend', '']
        Path(path).write_text('\r\n'.join(lines), encoding='latin-1')

    def run_round(self, r, rnd):
        o, p = self.o, self.p
        self.reset_objects(1, 640, 480, r.randrange(256))
        want, got = Gui.op(self, 'init', 0, 0, 0, 640, 480)
        if want != got:
            fail(f'round {rnd}: the screen window init: {got}, original {want}')
        ids = r.sample(range(0, 6), 4)
        counts = [r.randrange(0, 5) for _ in range(4)]
        self.exists = [0] * UNITS
        for k in range(UNITS):
            self.unit(r, k)
        for g in range(4):
            o.u32(self.groups[g] + 4, ids[g])
            o.u32(self.groups[g] + 8, counts[g])
            for m in range(4):
                unit = self.units[4 * g + m]
                o.u32(self.groups[g] + 0xc + 4 * m, unit if m < counts[g] else 0)
                if m < counts[g]:
                    o.u32(unit + 0x188, self.groups[g])
            o.u32(self.groups[g] + 0x3c, self.units[4 * g] if counts[g] else 0)
        self.counts = counts
        self.tick = 0
        p.probe_if_tick(0)
        o.u32(MOVE_CALLBACK, 0)
        o.write(DANCE_STEP, b'\0')
        o.write(DANCE_FRAMES, b'\0\0')
        p.probe_if_world((I32 * 4)(*ids), (I32 * 4)(*counts))
        self.log, self.samples = [], []
        # Made.
        self.iface = o.alloc(0x28c)
        o.call(IF_CTOR, ecx=self.iface)
        o.u32(THE_INTERFACE, self.iface)
        p.probe_if_make()
        what = f'round {rnd}'
        self.compare(f'{what}: made')
        # init.
        self.write_fit(r)
        # (interfacePath is 80 characters: the file is read from the working folder, the round's own)
        o.write(INTERFACE_PATH, b'\0')
        want = s32(o.call(IF_INIT, ecx=self.iface))
        got = p.probe_if_init(b'')
        if want != got:
            fail(f'{what}: init: port {got}, original {want}')
        self.compare(f'{what}: init')
        if want != 0:
            o.call(IF_DESTROY, ecx=self.iface)
            p.probe_if_destroy()
            return
        self.seen['inits_ok'] += 1
        self.check(what, 'InitLances')
        # (the mission's parser, as StartScenario makes it: without one the original calls it through 0)
        self.check(what, 'parser', 1)
        self.world3(r)
        # (a button for a part with no object draws through 0 in the original: AddMech is given the world's parts)
        parts = [0x200 + k for k in range(UNITS) if self.exists[k]]
        r.shuffle(parts)
        made = []
        for step in range(120):
            w = f'{what} step {step}'
            bar = self.bar()
            num = s32(o.r32(bar + 0x4f4 + 4))
            on_bar = [s32(o.r32(o.r32(bar + 0x4b4 + 4 * k) + 0x4ac)) for k in range(num)]
            dancing = o.r32(MOVE_CALLBACK) != 0
            if dancing:
                self.seen['frames'] += 1
                self.check(w, 'DancingButtons', pixels=r.random() < 0.05)
                continue
            lances_up = all(o.r32(bar + 0x4e4 + 4 * k) for k in range(4))
            pick = r.random()
            any_part = r.choice(made + [0x2ff, 0x200 + r.randrange(UNITS)]) if made else 0x2ff
            if r.random() < 0.25 and self.part4(r, w):
                continue
            if r.random() < 0.3 and self.part3(r, w, num, any_part):
                continue
            if r.random() < 0.45 and self.part2(r, w, num, any_part):
                continue
            if pick < 0.22 and parts:
                part = parts.pop()
                reserve = s32(o.r32(self.iface + 0x94))
                onbar = 1 if r.random() < 0.85 or reserve >= 20 else 0
                if num >= 12 and onbar:
                    self.seen['refused'] += 1
                self.seen['reserve'] += 1 - onbar
                lance = r.choice(ids + [r.randrange(0, 6)])
                self.check(w, 'AddMech', part, lance, int(r.random() < 0.7), onbar)
                made.append(part)
            elif pick < 0.30:
                self.check(w, 'ActivateMech', any_part)
            elif pick < 0.38 and lances_up:
                if self.check(w, 'PlaceButtons', 1 if r.random() < 0.6 else 0) == 0 and o.r32(MOVE_CALLBACK):
                    self.seen['dances'] += 1
            elif pick < 0.46:
                part = any_part
                icon = o.call(FROM_ID, ecx=bar, stack_args=[u(part)])
                if icon and o.r32(icon + 0x528):
                    lance = o.call(LANCE_FROM_ID, ecx=bar, stack_args=[o.r32(icon + 0x51c)])
                    if not lance:
                        continue  # (the original's Assert: an icon whose lance has no lance icon)
                    self.seen['lance_removals'] += 1
                self.check(w, 'RemoveMech', part)
                self.seen['removed'] += 1
            elif pick < 0.50:
                self.check(w, 'set528', r.choice(on_bar) if on_bar else 99, r.choice([0, 1]))
            elif pick < 0.54:
                self.check(w, 'disable', r.randrange(4), r.randrange(4), r.choice([0, 1]))
            elif pick < 0.58:
                self.check(w, 'select', r.randrange(12), r.choice(made + [0]) if made else 0, r.randrange(0, 13))
            elif pick < 0.61:
                self.check(w, 'IsSelected', any_part)
            elif pick < 0.64:
                self.check(w, 'parser', 1)
            elif pick < 0.70 and lances_up:
                ids_shown = on_bar + [-1, 99]
                self.check(w, 'highlight', r.choice(ids_shown), r.choice(ids_shown), r.choice(ids_shown))
                self.seen['displays'] += 1
                self.check(w, 'display', pixels=True)
            elif pick < 0.74:
                self.check(w, 'RemoveButton16', r.randrange(0, 14))  # (below 0 both crash: buttons[-1] is dancing)
            elif pick < 0.77:
                self.check(w, 'RemoveButtonId', any_part)
            elif pick < 0.81:
                self.check(w, 'GetButtonFromID', any_part)
            elif pick < 0.84:
                self.check(w, 'GetMechIconFromID', any_part)
            elif pick < 0.87:
                self.check(w, 'GetButtonFromIndex', r.randrange(-2, 14))
            elif pick < 0.90 and lances_up:
                self.check(w, r.choice(['getNumActiveMovers', 'ShowTest']), r.randrange(4))
            elif pick < 0.92:
                self.check(w, 'GetLanceIconFromID', r.randrange(-1, 7))
            elif pick < 0.94:
                self.check(w, 'resize', r.randrange(-5, 700), r.randrange(-5, 100))
            elif pick < 0.97:
                self.check(w, 'UpdateInterface')
            elif not o.r32(MOVE_CALLBACK):
                self.check(w, 'cleanUp', 1)
                self.check(w, 'InitLances')
        while o.r32(MOVE_CALLBACK):
            self.seen['frames'] += 1
            self.check(f'{what} last dance', 'DancingButtons')
        self.check(what, 'cleanUp', 0)
        self.check(what, 'WhackTags')  # (the tags' pictures go: drawn after, the original wipes through 0)
        self.compare3(what)
        o.call(IF_DESTROY, ecx=self.iface)
        p.probe_if_destroy()
        o.u32(self.iface + 0x30, 0)


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 190)
    with tempfile.TemporaryDirectory(prefix='mcg-iface-', dir=os.environ.get('MCG_TEST_TMP'), ignore_cleanup_errors=True) as folder:
        t = Iface(folder)
        os.chdir(folder)
        room = t.o.heap_next  # (the original's allocations never free: each round's go back, zeroed, after it)
        for rnd in range(rounds):
            t.run_round(r, rnd)
            t.seen['rounds'] += 1
            t.o.write(room, bytes(t.o.heap_next - room))
            t.o.heap_next = room
    s = t.seen
    finish(True, f'OK: {s["calls"]} calls in {s["rounds"]} rounds ({s["inits_ok"]} inits read a file, '
                 f'{s["fit_missing"]} with none; {s["dances"]} dances over {s["frames"]} frames; {s["removed"]} '
                 f'removals, {s["lance_removals"]} by the lance; {s["displays"]} displays; {s["refused"]} buttons '
                 f'past twelve, {s["reserve"]} in reserve); {s["orders"]} orders and {s["unit events"]} events to the '
                 f'units; MC1-214\'s calls: '
                 + ', '.join(f'{k} {v}' for k, v in t.by_op.items() if OPS.index('SelectMech') <= OPS.index(k) < OPS.index('hstate'))
                 + '; MC1-215\'s: ' + ', '.join(f'{k} {v}' for k, v in t.seen3.items())
                 + '; MC1-216\'s handleEvent: ' + ', '.join(f'{k} {v}' for k, v in t.seen4.items()) + ', against the original')


if __name__ == '__main__':
    main()
