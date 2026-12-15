"""ABL's interpreter (abl\\Ablexec's run half, Ablxexpr, Ablxstmt, Ablxstd's dispatcher and the built-ins that need
none of the game's objects) against the original x86: every compiled module run tick after tick on both sides, as
the game runs them, and compared step by step. docs/abl.md, "Running a module".

    .venv/bin/python tests/differential/test_abl_run.py [ticks] [count]       (six missions and six other scripts)
    .venv/bin/python tests/differential/test_abl_run_all.py [ticks] [count]   (everything)

Each session is test_abl.py's (the libraries, the mission's script and its warriors' brains compiled and their
modules made, on both sides, compared). Then for each tick: the mission's clock, the warriors' statuses and the
tick count set; the mission's module run (Scenario::run's ABLModule::execute), each brain run (its module's execute,
and every other tick MechWarrior::runBrain itself on a pilot of the test's: the brain's selection globals compared at
each built-in and after),
and each brain's handler for one of the 17 alarms, in turn (findFunction, then the child execute, as checkAlarms
does). After each: its result, the module's return value, the stand-ins' calls (below), every ABL global, the module
instances and the three heaps (the stack, the static data, the symbol tables, the code) byte for byte.

The 130 game built-ins (MC1-54's) are stand-ins on both sides: each argument read as an expression, then a small
number for a function. On the original's side, each built-in's entry jumps to a stub (x86, below) that calls the
original's getCodeToken, execExpression, pop and pushInteger and reports to the test; on the port's, the probe's
standIn through ablGameRoutines. The state the ported built-ins read (the clock, the time limit, the warriors, the
timers, GetTickCount, relativePositionToPoint, rand's seed) is set the same on both sides. `ticks` (default 20; the
_all test 60) and `count` (the first sessions only).
"""
import ctypes
import os
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from test_abl import (I32, LIBRARIES, MISSION_PATH, STOPS, U32, WARRIOR_PATH, Abl, Fail,  # noqa: E402
                      s32)

ABLMODULE_EXECUTE, ABLMODULE_EXECUTE_CHILD, ABLMODULE_FIND_FUNCTION = 0x006224d0, 0x006226f0, 0x006229c0
ABLMODULE_DESTROY = 0x00622cb0
GET_CODE_TOKEN, EXEC_EXPRESSION, POP, PUSH_INTEGER = 0x00623310, 0x0062ec80, 0x00623300, 0x00623330
CODE_TOKEN, NUM_MODULE_INSTANCES, MODULE_INSTANCES = 0x007c3e28, 0x007c3df4, 0x007c3de8
TYPES = {1: 0x007d6ab0, 2: 0x007d6b1c, 3: 0x007d6b18}  # IntegerTypePtr, RealTypePtr, BooleanTypePtr
ACTUAL_TIME, SCENARIO, MPLAYER, APPLICATION = 0x008093f8, 0x00809404, 0x007a9e2c, 0x007aae80
GET_TIMER, GET_TICK_COUNT, REL_POS_TO_POINT, RAND_SEED = 0x00615fe0, 0x0077a09c, 0x006b8fb0, 0x007a7074
ALARM_NAMES, NUM_ALARMS = 0x007931e8, 17
# MechWarrior::runBrain (MC1-152) and the brain's selection: IsUnitOrder, CurGroup, CurWarrior, CurObject,
# CurObjectClass, CurContact (the probe's order).
MW_RUN_BRAIN = 0x006a2fd0
SELECTION = (0x007d86c0, 0x007d86c4, 0x007d86d0, 0x007d86c8, 0x007d86cc, 0x007d86d4)
ADD_CHUNK = 0x00605c10  # MultiPlayer::addMissionScriptMessageChunk (thiscall: code, param)
# print's chat window (execStdPrint, MC1-55): Terrain::terrainTacticalMap's +0x7bc, its processChatString
# (thiscall: 0, text, -1).
TACTICAL_MAP, PROCESS_CHAT_STRING = 0x00809ef4, 0x00618730
CFLTCVT_INIT = 0x0075f92b  # the runtime's float conversions (sprintf's %f), which its startup (_fpmath) sets up
# The game's built-ins (MC1-54's), by the original's function: (kind, its keys). kinds as the probe's standIn:
# 0 a procedure, 1 an integer function, 2 a real one, 3 a boolean one, 4 one whose type is none.
GAME_ROUTINES = {
    0x0062f8a0: (1, (0x13,)),  # execHbGetId
    0x0062f950: (1, (0x28,)),  # execHbGetTarget
    0x0062fa30: (0, (0x29,)),  # execHbSetTarget
    0x0062fc10: (1, (0x19,)),  # execHbSelectObject
    0x0062fc80: (1, (0x18,)),  # execHbSelectWarrior
    0x0062fd60: (1, (0x1a,)),  # execHbGetContacts
    0x0062fe10: (1, (0x1b,)),  # execHbGetEnemyCount
    0x0062ff40: (1, (0x1c,)),  # execHbSelectContact
    0x0062fff0: (1, (0x1e,)),  # execHbIsContact
    0x006300e0: (1, (0x1d,)),  # execHbGetContactId
    0x00630110: (1, (0x1f,)),  # execHbGetContactStatus
    0x006301a0: (1, (0x20,)),  # execHbGetContactRelativePosition
    0x00630290: (1, (0xa0,)),  # execHbSetPotentialContact
    0x006303f0: (1, (0x2a, 0x2b, 0x2c,)),  # execHbGetWeapons
    0x006304f0: (1, (0x2d,)),  # execHbGetWeaponShots
    0x00630550: (0, (0x2e,)),  # execHbGetWeaponRanges
    0x00630680: (1, (0x3e,)),  # execHbSetMoveGoal
    0x00630730: (1, (0x33,)),  # execHbGetChallenger
    0x006307b0: (4, (0x34,)),  # execHbGetFireRanges
    0x00630810: (1, (0x35,)),  # execHbGetAttackers
    0x00630890: (2, (0x36,)),  # execHbGetAttackerInfo
    0x006308f0: (2, (0x38,)),  # execHbGetTimeWithoutOrders
    0x00630940: (1, (0x37,)),  # execHbSetChallenger
    0x00630a20: (0, (0x3f,)),  # execHbSetMemoryInteger
    0x00630a70: (0, (0x40,)),  # execHbSetMemoryReal
    0x00630ad0: (3, (0x48,)),  # execHbHasMoveGoal
    0x00630b20: (3, (0x49,)),  # execHbHasMovePath
    0x00630b80: (0, (0x4a,)),  # execHbSortWeapons
    0x00630c30: (1, (0x2f,)),  # execHbGetObjectPosition
    0x00630d10: (2, (0x4d,)),  # execHbGetVisualRange
    0x00630d90: (1, (0x30,)),  # execHbGetMemoryInteger
    0x00630dc0: (2, (0x31,)),  # execHbGetMemoryReal
    0x00630df0: (1, (0x32,)),  # execHbGetAlarmTriggers
    0x00630e40: (1, (0x4e,)),  # execHbGetUnitMates
    0x00630ff0: (1, (0x4f,)),  # execHbGetTacOrder
    0x006310d0: (1, (0x50,)),  # execHbGetLastTacOrder
    0x006311f0: (1, (0x53,)),  # execHbWait
    0x00631290: (2, (0x66,)),  # execHbSetAttackRadius
    0x006312d0: (1, (0x54,)),  # execHbMoveToPoint
    0x006313a0: (1, (0x55,)),  # execHbMoveToObject
    0x00631480: (1, (0x56,)),  # execHbMoveToContact
    0x00631510: (1, (0x5a,)),  # execHbOrderPowerDown
    0x00631570: (1, (0x59,)),  # execHbOrderPowerUp
    0x006315d0: (1, (0x5b,)),  # execHbOrderAttackObject
    0x00631700: (1, (0x5c,)),  # execHbOrderAttackContact
    0x00631800: (0, (0x6a,)),  # execHbObjectChangeSides
    0x00631890: (2, (0x6b,)),  # execHbDistanceToObject
    0x00631b20: (2, (0x6c,)),  # execHbDistanceToPosition
    0x00631da0: (0, (0x6d,)),  # execHbObjectSuicide
    0x00631f20: (1, (0x6e,)),  # execHbObjectCreate
    0x00631fb0: (1, (0x6f,)),  # execHbObjectExists
    0x006320d0: (1, (0x70,)),  # execHbObjectStatus
    0x00632250: (4, (0x8a,)),  # execHbObjectStatusCount
    0x006323d0: (1, (0x71,)),  # execHbObjectVisible
    0x006324c0: (1, (0x73,)),  # execHbObjectSide
    0x00632530: (1, (0x74,)),  # execHbObjectCommander
    0x006325a0: (1, (0x72,)),  # execHbObjectClass
    0x00632600: (3, (0x8b,)),  # execHbInArea
    0x00632960: (1, (0x75,)),  # execHbSetTimer
    0x00632a60: (0, (0x77,)),  # execHbEndTimer
    0x00632aa0: (1, (0x78,)),  # execHbSetObjectiveTimer
    0x00632b10: (2, (0x79,)),  # execHbCheckObjectiveTimer
    0x00632b50: (1, (0x7a,)),  # execHbSetObjectiveStatus
    0x00632ba0: (1, (0x7b,)),  # execHbCheckObjectiveStatus
    0x00632be0: (1, (0x7c,)),  # execHbSetObjectiveType
    0x00632c30: (1, (0x7d,)),  # execHbCheckObjectiveType
    0x00632c70: (1, (0x7e,)),  # execHbPlayDigitalMusic
    0x00632cb0: (1, (0x7f,)),  # execHbStopMusic
    0x00632ce0: (1, (0x80,)),  # execHbPlaySoundEffect
    0x00632d20: (1, (0x81,)),  # execHbPlayVideo
    0x00632d60: (0, (0x39,)),  # execHbSetRadio
    0x00632e00: (1, (0x82,)),  # execHbPlaySpeech
    0x00632e80: (1, (0x83,)),  # execHbPlayBetty
    0x00632ec0: (1, (0x84,)),  # execHbSetObjActive
    0x00632fd0: (1, (0x61,)),  # execHbObjWithdraw
    0x00633070: (1, (0x85,)),  # execHbObjInWithdraw
    0x00633140: (1, (0x86,)),  # execHbObjTypeId
    0x00633230: (1, (0x89,)),  # execHbGetWeaponAmmo
    0x006332e0: (1, (0x8e,)),  # execHbGetSensors
    0x00633360: (1, (0x8f,)),  # execHbGetBRValue
    0x00633440: (1, (0x91,)),  # execHbGetArmor
    0x00633570: (1, (0x93,)),  # execHbGetPilotId
    0x006335f0: (2, (0x94,)),  # execHbGetPilotWounds
    0x00633670: (0, (0x95,)),  # execHbSetPilotWounds
    0x00633710: (1, (0x96,)),  # execHbGetObjActive
    0x006337e0: (1, (0x99,)),  # execHbGetObjDamage
    0x00633950: (1, (0x98,)),  # execHbGetObjDmgPts
    0x00633b70: (0, (0x9a,)),  # execHbSetObjDamage
    0x00633d20: (1, (0x65,)),  # execHbDamageObject
    0x006340e0: (0, (0x9d,)),  # execHbSetObjectivePos
    0x00634180: (0, (0xa2,)),  # execHbSetTonnage
    0x00634200: (0, (0xa1,)),  # execHbSetSensorRange
    0x00634320: (0, (0xa4,)),  # execHbSetExplDmg
    0x006343a0: (0, (0xa5,)),  # execHbSetExplRad
    0x00634420: (0, (0xa7,)),  # execHbSetSalvage
    0x00634530: (0, (0xa8,)),  # execHbSetSalvageStatus
    0x00634600: (0, (0xa9,)),  # execHbSetAnimation
    0x00634700: (0, (0xaa,)),  # execHbSetRevealed
    0x006347e0: (0, (0xa6,)),  # execHbGetSalvage
    0x006348f0: (0, (0xab,)),  # execHbRefit
    0x00634980: (0, (0xad,)),  # execHbSetCaptured
    0x006349c0: (0, (0xac,)),  # execHbCaptureObject
    0x00634a60: (0, (0xae,)),  # execHbSetCaptureable
    0x00634b40: (1, (0xaf,)),  # execHbIsCaptured
    0x00634c90: (3, (0xb0,)),  # execHbIsCapturable
    0x00634ce0: (3, (0xb1,)),  # execHbWasEverCapturable
    0x00634d80: (0, (0xb2,)),  # execHbSetBuildingName
    0x00634f90: (0, (0xb3,)),  # execHbCallStrike
    0x006350c0: (0, (0xbc,)),  # execHbCallStrikeEx
    0x00635220: (0, (0xb4,)),  # execHbLoadElementals
    0x00635290: (0, (0xb5,)),  # execHbDeployElementals
    0x006352e0: (1, (0xb6,)),  # execHbAddPrisoner
    0x006353f0: (0, (0xb7,)),  # execHbSetTrainSpeed
    0x00635490: (0, (0xb8,)),  # execHbLockGateOpen
    0x006354e0: (0, (0xb9,)),  # execHbLockGateClosed
    0x00635530: (0, (0xba,)),  # execHbReleaseGateLock
    0x00635580: (1, (0xbb,)),  # execHbIsGateOpen
    0x00635600: (2, (0xbd,)),  # execHbGetUnitStatus
    0x00635ce0: (0, (0x8d,)),  # execHbRelPosObject
    0x00635dd0: (0, (0xbe,)),  # execHbRepair
    0x00635f80: (1, (0xc0,)),  # execHbGetRepairState
    0x006360c0: (3, (0xc1,)),  # execHbIsTeamTargeting
    0x00636170: (1, (0xbf,)),  # execHbGetFixed
    0x006365c0: (1, (0xc6,)),  # execHbGetStrikes
    0x006366a0: (0, (0xc5,)),  # execHbSetStrikes
    0x00636780: (0, (0xc8,)),  # execHbAddStrikes
    0x006368d0: (1, (0xc4,)),  # execHbGetHomeTeam
}

SIGNATURES = {
    'probe_abl_run_setup': ([ctypes.POINTER(I32)], None), 'probe_abl_run_session': ([U32], None),
    'probe_abl_run_state': ([ctypes.c_float, I32, U32, ctypes.POINTER(I32), U32], None),
    'probe_abl_records': ([ctypes.POINTER(I32), I32], I32),
    'probe_abl_execute': ([U32, U32, ctypes.POINTER(I32)], ctypes.c_int),
    'probe_abl_execute_child': ([U32, U32, U32, U32, ctypes.POINTER(I32)], ctypes.c_int),
    'probe_abl_run_brain': ([U32, I32, ctypes.POINTER(I32)], ctypes.c_int),
    'probe_abl_run_server': ([ctypes.c_int], None),
    'probe_abl_param_list': ([I32, ctypes.POINTER(I32), ctypes.POINTER(I32), ctypes.POINTER(ctypes.c_float),
                              ctypes.POINTER(U32)], ctypes.c_int),
    'probe_abl_trace': ([U32, I32, I32, I32], None),
    'probe_abl_book': ([ctypes.c_int, I32, I32, ctypes.POINTER(U32)], ctypes.c_int),
    'probe_abl_find_symbol': ([U32, ctypes.c_char_p, U32, ctypes.c_int, ctypes.POINTER(U32)], ctypes.c_int),
    'probe_abl_set_static': ([U32, ctypes.c_int, ctypes.c_char_p, I32, ctypes.POINTER(U32), ctypes.POINTER(I32)],
                             ctypes.c_int),
    'probe_abl_destroy': ([U32], ctypes.c_int),
    'probe_abl_find_function': ([U32, ctypes.c_char_p, ctypes.c_int, ctypes.POINTER(U32)], ctypes.c_int),
}


def f32(v):
    """v rounded to a single-precision float (as the probe's float() of a double)."""
    return struct.unpack('<f', struct.pack('<f', v))[0]


def assemble(at, host_begin, host_arg, host_end, host_value):
    """The original's side stand-in, at `at`: cdecl (routineIdPtr). host_* are the test's stubs (cdecl)."""
    code = bytearray()

    def call(target):
        code.extend(b'\xe8' + struct.pack('<i', target - (at + len(code) + 5)))

    def cmp_token(value):
        code.extend(b'\x83\x3d' + struct.pack('<I', CODE_TOKEN) + bytes([value]))

    code += b'\x53\x56\x8b\x74\x24\x0c'        # push ebx; push esi; mov esi, [esp+0xc]
    code += b'\x56'                            # push esi
    call(host_begin)
    code += b'\x83\xc4\x04'                    # add esp, 4
    call(GET_CODE_TOKEN)
    cmp_token(0x06)                            # "("
    code += b'\x75\x00'                        # jne noargs
    jne = len(code) - 1
    loop = len(code)
    call(GET_CODE_TOKEN)
    call(EXEC_EXPRESSION)
    code += b'\x50'                            # push eax (its type)
    call(host_arg)
    code += b'\x83\xc4\x04'
    call(POP)
    cmp_token(0x11)                            # ","
    code += b'\x74' + struct.pack('<b', loop - (len(code) + 2))  # je loop
    call(GET_CODE_TOKEN)
    code[jne] = len(code) - (jne + 1)
    code += b'\x56'                            # noargs: push esi
    call(host_end)                             # eax: the type (0 none)
    code += b'\x83\xc4\x04\x85\xc0\x74\x00'    # add esp, 4; test eax, eax; jz done
    jz = len(code) - 1
    code += b'\x89\xc3'                        # mov ebx, eax
    call(host_value)
    code += b'\x50'                            # push eax
    call(PUSH_INTEGER)
    code += b'\x83\xc4\x04\x89\xd8'            # add esp, 4; mov eax, ebx
    code[jz] = len(code) - (jz + 1)
    code += b'\x5e\x5b\xc3'                    # done: pop esi; pop ebx; ret
    return bytes(code)


class AblRun(Abl):
    def __init__(self, real=()):
        """real: the built-ins (by address) left as the original's on its side (test_abl_game.py's)."""
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        self.kinds = [-1] * 0xc9
        for _, (kind, keys) in GAME_ROUTINES.items():
            for k in keys:
                self.kinds[k] = kind
        p.probe_abl_run_setup((I32 * 0xc9)(*self.kinds))
        # The original's stand-in.
        hosts = o.alloc(0x40)
        o.stub_function(hosts, self.host_begin)
        o.stub_function(hosts + 0x10, self.host_arg)
        o.stub_function(hosts + 0x20, self.host_end)
        o.stub_function(hosts + 0x30, lambda o: self.value)
        stub = o.alloc(0x100)
        o.write(stub, assemble(stub, hosts, hosts + 0x10, hosts + 0x20, hosts + 0x30))
        for address in GAME_ROUTINES:
            if address not in real:
                o.write(address, b'\xe9' + struct.pack('<i', stub - (address + 5)))
        self.records, self.count_at = [], []
        self.brain_run, self.brain_pilot, self.brain_vehicle, self.brain_group = False, 0, 0, 0
        # The game's state, on the original's side.
        self.scenario = o.alloc(0x300)
        self.warrior_list = o.alloc(4 * 256)
        self.warriors = o.alloc(0x40 * 256)
        o.u32(SCENARIO, self.scenario)
        o.u32(self.scenario + 0x218, self.warrior_list)
        self.mplayer = o.alloc(0x300)
        o.u32(self.mplayer + 0x2e8, 1)
        o.u32(MPLAYER, 0)
        o.stub_function(ADD_CHUNK, lambda o: self.records.extend([-2, s32(o.arg(0)), s32(o.arg(1))]), 8)
        tactical_map = o.alloc(0x800)
        o.u32(tactical_map + 0x7bc, o.alloc(0x10))
        o.u32(TACTICAL_MAP, tactical_map)
        o.stub_function(PROCESS_CHAT_STRING, self.chat, 12)
        application = o.alloc(0xb00)
        o.u32(application + 0xae4, o.alloc(0x10))
        o.u32(APPLICATION, application)
        self.timer = o.alloc(8)
        o.stub_function(GET_TIMER, self.get_timer, 8)
        o.stub_import(GET_TICK_COUNT, lambda o: self.tick, 0)
        o.stub_function(REL_POS_TO_POINT, self.rel_pos_to_point)
        self.tick = 0
        self.call(CFLTCVT_INIT)
        self.alarms = [self.text(o.r32(ALARM_NAMES + 4 * k)) for k in range(NUM_ALARMS)]

    def chat(self, o):
        """print's text in the chat window: -3, the two other arguments, the text's length and bytes."""
        raw = self.text(o.arg(1)).encode('latin-1')
        self.records += [-3, s32(o.arg(0)), s32(o.arg(2)), len(raw)] + list(raw)

    # The stand-in's reports.
    def selection(self):
        """The original's selection globals, the pointers by what they name (the probe's named())."""
        o = self.o
        names = {0: 0, self.brain_pilot: 1, self.brain_vehicle: 2, self.brain_group: 3}
        v = [o.r32(a) for a in SELECTION]
        return [s32(v[0]), names.get(v[1], -1), names.get(v[2], -1), names.get(v[3], -1), s32(v[4]),
                names.get(v[5], -1)]

    def host_begin(self, o):
        key = s32(o.r32(o.arg(0) + 0x1c))
        if self.brain_run:
            self.records += [-4] + self.selection()
        self.records += [key, 0]
        self.count_at.append(len(self.records) - 1)  # (an argument may call another built-in)

    def host_arg(self, o):
        self.records += [s32(o.arg(0)), s32(o.r32(o.r32(0x007c3e48)))]
        self.records[self.count_at[-1]] += 1

    def host_end(self, o):
        key = s32(o.r32(o.arg(0) + 0x1c))
        self.count_at.pop()
        v = (self.calls_made * 7 + key * 3) % 4
        self.calls_made += 1
        kind = self.kinds[key]
        if kind == 1:
            t, self.value = o.r32(TYPES[1]), v
        elif kind == 2:
            t, self.value = o.r32(TYPES[2]), struct.unpack('<i', struct.pack('<f', v * 0.5))[0]
        elif kind == 3:
            t, self.value = o.r32(TYPES[3]), v & 1
        else:
            t, self.value = 0, 0
        self.records += [s32(t), s32(self.value)]
        return t

    def get_timer(self, o):
        ident = o.arg(1) & 0xffff
        if ident & 3 == 0:
            return 0
        o.u32(self.timer, ident * 1000)
        o.u32(self.timer + 4, 5000)
        return self.timer

    def rel_pos_to_point(self, o):
        result = o.arg(0)
        x, y, _, angle, distance = struct.unpack('<5f', struct.pack('<5I', *(o.arg(k) for k in range(1, 6))))
        o.write(result, struct.pack('<3f', f32(x + distance), f32(y + angle), float(o.arg(6) & 0xff)))
        return result

    # Running.
    def session(self, seed):
        self.calls_made = self.calls_before = 0
        self.records.clear()
        self.count_at.clear()
        self.o.u32(RAND_SEED, seed)
        self.probe.probe_abl_run_session(seed)
        self.server(False)

    def server(self, on):
        """A network game's server or not, on both sides (MPlayer and its +0x2e8)."""
        self.o.u32(MPLAYER, self.mplayer if on else 0)
        self.probe.probe_abl_run_server(1 if on else 0)

    def state(self, time, limit, statuses, tick):
        o = self.o
        o.write(ACTUAL_TIME, struct.pack('<f', time))
        o.u32(self.scenario + 0x290, limit)
        o.u32(self.scenario + 0x214, len(statuses) - 1)
        if len(statuses) > 256:
            raise Fail(f'{len(statuses) - 1} pilots: more than the test holds')
        for i in range(256):
            warrior = self.warriors + 0x40 * i if 0 < i < len(statuses) else 0
            o.u32(self.warrior_list + 4 * i, warrior)
            if warrior:
                o.u32(warrior + 0x34, statuses[i])
        self.tick = tick
        self.probe.probe_abl_run_state(time, limit, len(statuses) - 1, (I32 * 256)(*statuses), tick)

    def check_records(self, what):
        out = (I32 * 0x40000)()
        n = self.probe.probe_abl_records(out, len(out))
        if n > len(out):
            raise Fail(f'{what}: more than {len(out)} record words')
        self.check(f'{what}: the stand-ins\' calls (key, count, arguments, result)', self.records, list(out[:n]))
        calls = self.calls_made - self.calls_before
        self.calls_before = self.calls_made
        self.records.clear()
        if self.debug_mode:
            text = ctypes.create_string_buffer(0x10000)
            self.probe.probe_abl_debug_text(text, len(text))
            self.check(f'{what}: the debugger\'s lines', ''.join(f'{line}\n' for line in self.debug_lines),
                       text.value.decode('latin-1'))
            self.debug_lines.clear()
        return calls

    def execute(self, what, module, function=0, params=0, function_params=0):
        """ABLModule::execute on both sides (the child form for a function); compared after. Returns the stop kind
        and the stand-ins' calls."""
        o, p = self.o, self.probe
        result, port = [], (I32 * 1)()
        if function:
            kind, _ = self.both(what, lambda: result.append(s32(self.call(ABLMODULE_EXECUTE_CHILD, ecx=module,
                                                                          args=(params, function, function_params)))),
                                lambda: p.probe_abl_execute_child(module, params, function, function_params, port))
        else:
            kind, _ = self.both(what, lambda: result.append(s32(self.call(ABLMODULE_EXECUTE, ecx=module,
                                                                          args=(params,)))),
                                lambda: p.probe_abl_execute(module, params, port))
        calls = self.check_records(what)
        if kind == 0:
            self.check(f'{what}: its result', result[0], port[0])
            if result[0]:  # (a run refused for its parameters leaves returnVal as the heap had it)
                self.check(f'{what}: returnVal', s32(o.r32(module + 0x28)),
                           s32(struct.unpack('<i', ctypes.string_at(p.probe_abl_module(module), 0x2c)[0x28:])[0]))
        self.compare(f'{what}: after')
        return kind, calls

    def run_brain(self, what, module, cls):
        """MechWarrior::runBrain on both sides: a pilot of the test's with the brain module, its vehicle of class cls
        in a group; the selection compared at each built-in and after. Returns the stop kind and the stand-ins'
        calls."""
        o, p = self.o, self.probe
        if not self.brain_pilot:
            self.brain_pilot, self.brain_vehicle, self.brain_group = o.alloc(0x2000), o.alloc(0x400), o.alloc(8)
        o.write(self.brain_pilot, bytes(0x2000))
        o.write(self.brain_vehicle, bytes(0x400))
        o.u32(self.brain_pilot + 0x388, module)
        o.u32(self.brain_pilot + 0x64, self.brain_vehicle)
        o.u32(self.brain_vehicle + 0x4, cls)
        o.u32(self.brain_vehicle + 0x188, self.brain_group)
        result, port = [], (I32 * 7)()
        self.brain_run = True
        kind, _ = self.both(what, lambda: result.append(s32(self.call(MW_RUN_BRAIN, ecx=self.brain_pilot))),
                            lambda: p.probe_abl_run_brain(module, cls, port))
        self.brain_run = False
        calls = self.check_records(what)
        if kind == 0:
            self.check(f'{what}: its result', result[0], port[0])
            self.check(f'{what}: the selection after', self.selection(), list(port[1:]))
        self.compare(f'{what}: after')
        return kind, calls

    def find_function(self, what, module, name, search=1):
        o, p = self.o, self.probe
        raw = name.encode('latin-1') + b'\0'
        oname = o.alloc(len(raw) + 0x10)
        o.write(oname, raw)
        pname = ctypes.create_string_buffer(raw, len(raw))
        result, port = [], (U32 * 1)()
        kind, _ = self.both(f'{what}: findFunction({name})',
                            lambda: result.append(self.call(ABLMODULE_FIND_FUNCTION, ecx=module, args=(oname, search))),
                            lambda: p.probe_abl_find_function(module, pname, search, port))
        if kind:
            return kind, 0
        self.check(f'{what}: findFunction({name})', result[0], port[0])
        self.check(f'{what}: findFunction({name}): the name after', o.read(oname, len(raw)), pname.raw[:len(raw)])
        return 0, result[0]

    def last_module(self):
        o = self.o
        return o.r32(o.r32(MODULE_INSTANCES) + 4 * (s32(o.r32(NUM_MODULE_INSTANCES)) - 1))


def run(everything):
    ticks = int(sys.argv[1]) if len(sys.argv) > 1 else (60 if everything else 20)
    limit = int(sys.argv[2]) if len(sys.argv) > 2 else None
    t = AblRun()
    used = set()
    for _, libraries, script, brains in t.missions:
        used.add((MISSION_PATH + script + '.abl').lower())
        used.update((WARRIOR_PATH + b + '.abl').lower() for b in brains)
    sessions = [(f'mission {m}', libraries, [(MISSION_PATH + script + '.abl', 'Scenario', 1)] +
                 [(WARRIOR_PATH + b + '.abl', f'Pilot {b}', 0) for b in brains])
                for m, libraries, script, brains in t.missions]
    others = [(name, LIBRARIES, [(name, 'Scenario', 0)]) for name in t.scripts if name.lower() not in used]
    sessions = sessions + others if everything else sessions[:6] + others[:6]
    runs = stops = calls = handlers = not_compiled = 0
    try:
        for number, (what, libraries, scripts) in enumerate(sessions[:limit]):
            if os.environ.get('ABL_VERBOSE'):
                print(number, what, flush=True)
            t.init()
            t.session(number + 1)
            stopped = False
            for lib in libraries:
                result, kind = t.preprocess(MISSION_PATH + lib + '.abx', library=True)
                if kind or result != 0:
                    raise Fail(f'{what}: {lib}: ABLi_loadLibrary gave {result}, {STOPS[kind]}')
            modules = []
            for name, module, scenario in scripts:
                result, kind = t.preprocess(name)
                if not kind:
                    kind = t.start_module(f'{what}: {name}', result, module, scenario)
                if kind:
                    # (test_abl.py checks the compile's stops; this session has nothing to run)
                    t.after_stop()
                    not_compiled += 1
                    stopped = True
                    break
                modules.append((name, t.last_module()))
            t.compare(f'{what}: compiled')
            statuses = [0] * (len(modules))  # pilot numbers 1 .. the brains
            for tick in range(ticks):
                if stopped:
                    break
                for i in range(1, len(statuses)):
                    statuses[i] = (i + tick) % 4
                t.state(tick * 0.25, 600 if number % 2 == 0 else -1, statuses, 100000 + 250 * tick)
                for i, (name, module) in enumerate(modules):
                    if i > 0 and tick % 2:  # (a brain's run through runBrain every other tick)
                        kind, n = t.run_brain(f'{what}: tick {tick}: {name}: runBrain', module, (2, 3, 8, 9)[tick % 4])
                    else:
                        kind, n = t.execute(f'{what}: tick {tick}: {name}', module)
                    runs += 1
                    calls += n
                    if not kind and i > 0:
                        alarm = t.alarms[(tick + i) % NUM_ALARMS]
                        kind, function = t.find_function(f'{what}: tick {tick}: {name}', module, alarm)
                        if not kind and function:
                            kind, n = t.execute(f'{what}: tick {tick}: {name}: {alarm}', module, function)
                            handlers += 1
                            calls += n
                    if kind:
                        if os.environ.get('ABL_VERBOSE'):
                            print(what, tick, name, STOPS[kind], t.last_stop)
                        stops += 1
                        t.after_stop()
                        stopped = True
                        break
            if not stopped:
                t.close()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    os.chdir(t.folder.parent)
    shutil.rmtree(t.folder, ignore_errors=True)
    finish(True, f'ok: {len(sessions[:limit])} sessions ({"every" if everything else "six"} mission and '
                 f'{"every" if everything else "six"} other), {ticks} ticks: {runs} module runs and {handlers} alarm '
                 f'handlers as the original ({stops} stopped as it did, {not_compiled} sessions not compiled), '
                 f'{calls} stand-in calls, the heaps, globals and records compared after each ({t.calls} calls)')


if __name__ == '__main__':
    run(False)
