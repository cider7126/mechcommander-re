"""The BattleMechs, part 8 (docs/mechs.md "Damage, criticals and ejection", MC1-133): a mech takes hits, critical
damage and ejects its pilot, against the original x86. BattleMech::handleWeaponHit, hitInventoryItem,
destroyBodyLocation, calcCriticalHit, injureBodyLocation, handleCriticalHit, transferHitLocation, pilotingCheck,
handleEjection, relViewFacingTo, weaponLocked, isWeaponWorking and getTotalEffectiveness, MechWarrior::injure and
eject, Mover::ammoExplosion and getInventoryDamage, and (MC1-160) calcExpectedTargetDamage, each real on both sides.
On test_mechfire.py's world (the real
map, real pilots, mechs made from OBJECT2.PAK's BattleMechType packets with the disc's profiles).

    .venv/bin/python tests/differential/test_mechhits.py [rounds]   (3000 by default, about 4 minutes)

Each round draws a walker's damage state (its armor plates, body locations with their structure, state and CASE,
critical spaces hit or not, inventory health and breakage, ammunition counts and totals, the torso's turn, its status,
the engine's and the center torso's clocks, the salvage roll, its side), its pilot (wounds, status, whether it ejects,
piloting and jumping skills and points), SkillTry and SkillSuccess, PilotJumpMod, the CantTouchThis and
CantBlowSalvage cheats, MechSalvageChance, useSound, the smoke slots already taken, a network game (the server, a
client) or none, the random seed and whether createObject makes the sparks and the ejection's projectile laser. Now
and then a part the mech holds is changed in the master list for the round, on both sides: its gyroscope whole at 3
points (the disc's are whole at 1, so never part hit), or another part given a form none of the disc's mechs hold
(CASE, a jammer, forms 15 and 19). Half the pilots have a radio. Then one function on both sides: most
often handleWeaponHit, a shot from every side and angle (the attacker another walker standing as a mover or another
class, or none; a weapon or ammunition part of the mech's, none, -1, -4 or another part; damage of every size, NaN
and none; each of the 11 armor locations and -1). calcExpectedTargetDamage is asked of another walker, near enough
for the longest weapon most often, with the pilot's last target (that walker, another or none) and the time it was
set drawn, and now and then a weapon made a missile one (SRM, LRM or another type, of 1 to 40 missiles). Compared after: the answer (the floats within a tolerance), the
shot, both walkers with their parts and pilots, the types createObject was asked for and the objects made (owner,
hot spot, position, target position), the calls out (InterfaceObject::RemoveMech, the type's handleDestruction,
TacticalMap::AddSalvage and RemoveSalvage), BadGuy, friendlyDestroyed and enemyDestroyed, the chunks sent, the Fatal
reports and the seed; the whole world every 100 rounds.

Stood in for on both sides: createObject, RemoveMech, handleDestruction, AddSalvage and RemoveSalvage (logged).

Never drawn (tests/test_mechhits_bounds.cpp): a hit location outside the 11, a part past the master list, a critical
space past the location's, an item outside the inventory, an ammunition type outside the totals, no pilot, no vehicle
or no home team (the original reads or writes past its tables or through null), a missile cluster size of 0, and
calcExpectedTargetDamage with no pilot (every walker has one). The Game System window's lines are
printed only with that debug window open (none in this world: the bounds test prints them). The run fails unless
every block of the functions is reached but those NOT_REACHED lists.
"""
import ctypes
import math
import os
import random
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from unicorn import UC_HOOK_CODE, UcError  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EIP  # noqa: E402

from fastfiles import s32  # noqa: E402
from original import finish  # noqa: E402
from terrain import Fail, bits, f32  # noqa: E402
import test_effects as fx  # noqa: E402
from test_effects import F, I32, P, U64  # noqa: E402
from test_elementals import u32  # noqa: E402
from test_elemfire import SCENARIO_TIME  # noqa: E402
from test_elemshoot import CREATE_OBJECT, MASTER_LIST  # noqa: E402
from test_marines import RAND_SEED  # noqa: E402
from test_mechfire import STANDING, MechFire  # noqa: E402
from test_mechmove import ACTOR_FIELDS, MECH_TYPE_COLLISION, OBJECT_LIST, PILOTING_CHECK, WEAPON_HIT  # noqa: E402
from test_mechs import HIT_SLOT, MECH, PACKET_KIND, PROFILES, SPACES, VTABLE  # noqa: E402
from test_terrobjs import terrobj_world  # noqa: E402

FUNCTIONS = {0: (0x0067f940, 'handleWeaponHit'), 1: (0x0067e800, 'hitInventoryItem'),
             2: (0x0067ed10, 'destroyBodyLocation'), 3: (0x0067ee80, 'calcCriticalHit'),
             4: (0x0067f810, 'injureBodyLocation'), 5: (0x0067f080, 'handleCriticalHit'),
             6: (0x0067e580, 'transferHitLocation'), 7: (0x00678660, 'pilotingCheck'),
             8: (0x0067e6a0, 'handleEjection'), 9: (0x00676910, 'relViewFacingTo'), 10: (0x0067f900, 'weaponLocked'),
             11: (0x00682e10, 'isWeaponWorking'), 12: (0x00682e50, 'getTotalEffectiveness'),
             13: (0x006a2c10, 'injure'), 14: (0x006a2d50, 'eject'), 15: (0x0068cab0, 'ammoExplosion'),
             16: (0x00687f40, 'getInventoryDamage'), 17: (0x00682bd0, 'calcExpectedTargetDamage'),
             18: (0x00675380, 'BattleMechType::handleCollision'), 19: (0x00675f80, 'BattleMechType::handleDestruction')}
WEIGHTS = [0] * 40 + [1] * 8 + [2] * 5 + [3] * 6 + [4] * 5 + [5] * 4 + [6] * 2 + [7] * 6 + [8] * 3 + [9, 10, 11] * 2 + \
    [12] * 3 + [13] * 6 + [14] * 3 + [15] * 4 + [16] * 2 + [17] * 12 + [18] * 24 + [19] * 6
MECH_COLLISION, ELM_DAMAGE = 0x007de64c, 0x007dd0c8  # (mech, object, tonnage thresholds, treeDeflection; DamageOnImpact)
COLLIDER_CLASSES = (2, 2, 2, 2, 3, 3, 4, 4, 0x10, 0x1b, 0x15, 0x1d, 1, 8)
REMOVE_MECH, MECH_DESTRUCTION, ADD_SALVAGE, REMOVE_SALVAGE = 0x006d05f0, 0x00675f80, 0x00745b00, 0x00745be0
PRJLASER_VT, PRJLASER_SIZE = 0x0077f4f0, 0x130
BAD_GUY, FRIENDLY_DESTROYED, ENEMY_DESTROYED = 0x007de668, 0x00809464, 0x00809468
PILOT_JUMP_MOD, CANT_TOUCH, CANT_BLOW, SALVAGE_CHANCE = 0x007e3700, 0x007ab0f0, 0x007ab0f4, 0x00790e3c
SKILL_TRY, SKILL_SUCCESS = 0x007dfe64, 0x007dfeb0
HOME_TEAM, USE_SOUND = 0x007e4944, 0x007a5460
GYRO_PARTS = 14  # (a gyroscope's form: the disc's are whole at 1 point, so none is ever part hit)
RARE_FORMS = (12, 15, 18, 19)  # (CASE, the two forms with nothing of their own, a jammer: none on the disc's mechs)
SIGNATURES = {
    'probe_mh_hooks': ([], None), 'probe_mh_unhook': ([], None),
    'probe_mh_set_body': ([P, I32, I32, F, I32, I32], None), 'probe_mh_globals': ([I32] * 4, None),
    'probe_mh_read': ([I32, ctypes.POINTER(U64)], None),
    'probe_mh_call': ([P, I32, P, I32, ctypes.POINTER(U64), ctypes.POINTER(U64)], I32),
    'probe_mh_fx': ([I32, ctypes.POINTER(U64)], I32), 'probe_mh_types': ([ctypes.POINTER(U64), I32], I32),
    'probe_mh_log': ([ctypes.POINTER(U64), I32], I32), 'probe_mh_first_list': ([I32, ctypes.POINTER(P)], None),
    'probe_mh_tail': ([], P), 'probe_mh_master': ([I32, I32, ctypes.c_char_p, I32], None),
    'probe_gu_sound': ([I32, I32], None), 'probe_mh_collision_world': ([ctypes.POINTER(F)], None), 'probe_mw_radio': ([P, I32], P),
}
# The original's basic blocks (a function's start, a jump's target and the instruction after a conditional one; the
# switches' cases from their tables at 0x67ecb0, 0x67ecd0, 0x67fecc and 0x67fee4).
BLOCKS = {
    'relViewFacingTo': (0x676910,), 'weaponLocked': (0x67f900,),
    'isWeaponWorking': (0x682e10, 0x682e31, 0x682e37),
    'getTotalEffectiveness': (0x682e50, 0x682e78, 0x682e8a, 0x682ec6, 0x682ed8, 0x682f7d, 0x682f84, 0x682fde, 0x682fe3),
    'pilotingCheck': (0x678660, 0x678670, 0x67867e, 0x67868c, 0x6786a4, 0x6786aa, 0x6786c3, 0x6786d6, 0x6786dc,
                      0x678704, 0x67870c, 0x678726, 0x67872c, 0x678745, 0x67874b, 0x678766, 0x67876c, 0x678777,
                      0x678792, 0x678799, 0x67879b, 0x6787b7, 0x6787ca, 0x6787df, 0x6787e6, 0x6787e8, 0x678804,
                      0x678817, 0x678819),
    'transferHitLocation': (0x67e580, 0x67e58b, 0x67e590, 0x67e5a7),
    'handleEjection': (0x67e6a0, 0x67e6b8, 0x67e6bf, 0x67e6c8, 0x67e706, 0x67e784, 0x67e792, 0x67e79a, 0x67e7a0,
                       0x67e7c9, 0x67e7de, 0x67e7e8),
    'hitInventoryItem': (0x67e800, 0x67e886, 0x67e891, 0x67e89a, 0x67e8a1, 0x67e8ac, 0x67e8c6, 0x67e8cb, 0x67e8e5,
                         0x67e8e8, 0x67e8f5, 0x67e8fa, 0x67e914, 0x67e928, 0x67e98a, 0x67e992, 0x67e997, 0x67e9df,
                         0x67e9fe, 0x67ea03, 0x67ea13, 0x67ea21, 0x67ea45, 0x67ea69, 0x67ea78, 0x67ea82, 0x67ea90,
                         0x67ea9a, 0x67eab8, 0x67ead6, 0x67eafa, 0x67eb15, 0x67eb21, 0x67eb2b, 0x67eb37, 0x67eb3b,
                         0x67eb54, 0x67eb59, 0x67eb64, 0x67eb6d, 0x67eb81, 0x67eb91, 0x67ebbe, 0x67ebcc, 0x67ebd4,
                         0x67ebda, 0x67ebe2, 0x67ebe7, 0x67ebf0, 0x67ebf2, 0x67ec24, 0x67ec27, 0x67ec35, 0x67ec45,
                         0x67ec4a, 0x67ec4f, 0x67ec68, 0x67ec70, 0x67ec75, 0x67ec91, 0x67eca3),
    'destroyBodyLocation': (0x67ed10, 0x67ed35, 0x67ed44, 0x67ed49, 0x67ed4e, 0x67ed57, 0x67ed6e, 0x67ed79, 0x67ed91,
                            0x67ed96, 0x67edae, 0x67edba, 0x67edc4, 0x67edd7, 0x67edea, 0x67edfd, 0x67ee0f, 0x67ee2f,
                            0x67ee34, 0x67ee46, 0x67ee4b, 0x67ee5d, 0x67ee62, 0x67ee6e, 0x67ee73, 0x67ee79),
    'calcCriticalHit': (0x67ee80, 0x67ee93, 0x67eea1, 0x67eeb9, 0x67eee8, 0x67eeef, 0x67eef6, 0x67ef01, 0x67ef08,
                        0x67ef11, 0x67ef1a, 0x67ef1f, 0x67ef27, 0x67ef36, 0x67ef39, 0x67ef5c, 0x67ef5f, 0x67ef68,
                        0x67ef99, 0x67efa0, 0x67efb0, 0x67efb7, 0x67efbc, 0x67efc3, 0x67efc5, 0x67efda, 0x67efe6,
                        0x67efed, 0x67efef, 0x67f027, 0x67f035, 0x67f042, 0x67f04b, 0x67f05f, 0x67f06b),
    'handleCriticalHit': (0x67f080, 0x67f08b, 0x67f09b),
    'injureBodyLocation': (0x67f810, 0x67f82b, 0x67f83e, 0x67f84a, 0x67f859, 0x67f85e, 0x67f867, 0x67f877, 0x67f892,
                           0x67f898, 0x67f89b, 0x67f8a0, 0x67f8a5, 0x67f8aa, 0x67f8c4, 0x67f8cb, 0x67f8de),
    'handleWeaponHit': (
        0x67f940, 0x67f953, 0x67f95c, 0x67f96f, 0x67f97a, 0x67f981, 0x67f990, 0x67f9ab, 0x67f9ba, 0x67f9cc, 0x67f9f9,
        0x67fa13, 0x67fa47, 0x67fa54, 0x67fa62, 0x67fa6f, 0x67fa7c, 0x67fa7e, 0x67fa80, 0x67fa8a, 0x67fa9b, 0x67faab,
        0x67fac0, 0x67fae4, 0x67faef, 0x67fb00, 0x67fb3e, 0x67fb73, 0x67fb78, 0x67fb7c, 0x67fb9d, 0x67fba7, 0x67fbab,
        0x67fbb4, 0x67fbb7, 0x67fbc7, 0x67fbcd, 0x67fbec, 0x67fbfa, 0x67fc1f, 0x67fc33, 0x67fc6d, 0x67fc74, 0x67fc83,
        0x67fc90, 0x67fc97, 0x67fc9e, 0x67fca3, 0x67fcb9, 0x67fcbf, 0x67fcc6, 0x67fcda, 0x67fcea, 0x67fcf3, 0x67fcfc,
        0x67fd04, 0x67fd25, 0x67fd33, 0x67fd45, 0x67fd51, 0x67fd65, 0x67fd6c, 0x67fd71, 0x67fd7e, 0x67fd85, 0x67fd8c,
        0x67fd91, 0x67fd9e, 0x67fdaa, 0x67fdb8, 0x67fdbd, 0x67fdc1, 0x67fde2, 0x67fdec, 0x67fdf0, 0x67fdf3, 0x67fdf9,
        0x67fdfc, 0x67fe05, 0x67fe0a, 0x67fe10, 0x67fe16, 0x67fe1b, 0x67fe21, 0x67fe29, 0x67fe2e, 0x67fe32, 0x67fe35,
        0x67fe37, 0x67fe39, 0x67fe5a, 0x67fe68, 0x67fe6c, 0x67fe74, 0x67fe79, 0x67fe7e, 0x67fe83, 0x67fe9a, 0x67fec0),
    'getInventoryDamage': (0x687f40, 0x687f68, 0x687f9a),
    'calcExpectedTargetDamage': (0x682bd0, 0x682bee, 0x682bfd, 0x682c08, 0x682c1e, 0x682c2d, 0x682c42, 0x682c53,
                                 0x682c68, 0x682c6f, 0x682c72, 0x682ca1, 0x682cb0, 0x682ccd, 0x682cdc, 0x682cef,
                                 0x682d19, 0x682d2c, 0x682d2f, 0x682d44, 0x682d46, 0x682d5b, 0x682d5c, 0x682d81,
                                 0x682d90, 0x682d96, 0x682dc5, 0x682dcd, 0x682dcf, 0x682dd5, 0x682df9),
    'ammoExplosion': (0x68cab0, 0x68cb78, 0x68cb7f, 0x68cb92, 0x68cba3),
    'injure': (0x6a2c10, 0x6a2c21, 0x6a2c31, 0x6a2c3a, 0x6a2c54, 0x6a2c78, 0x6a2c98, 0x6a2cc6, 0x6a2ccf, 0x6a2cd1,
               0x6a2ce1, 0x6a2cf3, 0x6a2cf7, 0x6a2d03, 0x6a2d0e, 0x6a2d20, 0x6a2d2b, 0x6a2d32, 0x6a2d3c),
    'eject': (0x6a2d50, 0x6a2d5a, 0x6a2d63, 0x6a2d73, 0x6a2d7f, 0x6a2d91, 0x6a2da3, 0x6a2db3, 0x6a2dbb, 0x6a2dc7,
              0x6a2dd2, 0x6a2de4, 0x6a2def, 0x6a2df6),
}
BLOCKS['BattleMechType::handleCollision'] = tuple(int(x, 16) for x in '''675380 675397 6753a5 6753d2 6753e1 6753ef 67540a 67554a 67556a 67557d 67558e 6755a1 6755ba 6755c9 6755cb 6755dd 6755f0 675609 675610 675612 67561b 67562e 675651 67565a 67565d 675664 67566b 67568f 6756a1 6756af 6756ca 67581b 675826 675846 675884 67588f 6758c3 6758cb 6758d0 675909 675953 67598e 6759c7 675a2e 675a4a 675a85 675abe 675aec 675b01 675b06 675b2a 675b5a 675b62 675b70 675b8b 675b9d 675c49 675c57 675c72 675cdd 675ce7 675d81 675d8f 675daa 675e32 675e43 675e54 675f23 675f25 675f2e 675f39'''.split())
BLOCKS['BattleMechType::handleDestruction'] = tuple(int(x, 16) for x in '''675f80 675f95 675fa4 675faf 675fbc 675fc6 675fcb 675fdf 67600d 676014 676019 67601b 676057 67606e 67608b 676095'''.split())
# Blocks the rounds don't reach, each with why.
DEBUG_LINES = "hitInventoryItem's Game System window lines (no debug window in this world: the bounds test)"
NOT_REACHED = {a: DEBUG_LINES for a in BLOCKS['hitInventoryItem'] if 0x67e886 <= a < 0x67e9df}
NOT_REACHED.update({
    0x675a4a: "BattleMechType::handleCollision's same-side scale on a plain bump: the same side returns before it "
              "unless a jump makes the bump",
    0x675f95: "BattleMechType::handleDestruction's Fatal with no pilot (the original tells address 0 after it; FIX "
              "(A))",
    0x67e590: "transferHitLocation's assert: a location outside the 8 (the bounds test)",
    0x682bee: "calcExpectedTargetDamage with no pilot: every walker has one (the bounds test)",
    0x67efc3: "calcCriticalHit's Assert on the body location: MechArmorToBodyLocation holds only 0 to 7",
    0x67efed: "calcCriticalHit's Assert on the space: a roll past the location's spaces (the original writes past "
              "them; the bounds test)",
    0x68cb92: "ammoExplosion's Fatal on an ammunition type of -1 (the original goes on writing before the totals; "
              "the bounds test)",
    0x6a2cc6: "injure's wounds back to 6 when the ejection fails: BattleMech::handleEjection always answers 1",
})
COVER = {a: f'{name} {a:#x}' for name, blocks in BLOCKS.items() for a in blocks if a not in NOT_REACHED}
FORMS_CHANGED = (3, 0xe)  # (forms 3 and 14: a piloting check)


def fl(v):
    return struct.unpack('<f', struct.pack('<I', v & 0xffffffff))[0]


def close(x, y, tol=1e-5):
    return x == y or (x != x and y != y) or abs(x - y) <= tol * max(1.0, abs(x))


class MechHits(MechFire):
    def __init__(self, rng):
        super().__init__(rng)
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.hit_on, self.hit_kind, self.hit_made, self.hit_types, self.hlog = False, 0, [], [], []
        self.hit_reached = {}

        def reach(uc, address, size, name):
            self.hit_reached[name] = self.hit_reached.get(name, 0) + 1
        for address, name in COVER.items():
            o.uc.hook_add(UC_HOOK_CODE, reach, name, begin=address, end=address)

    # The world.
    def hit_world(self, rng):
        """Every stand-in of the earlier parts taken off on both sides (the damage functions real), the calls out
        stood in for and logged, createObject's stand-in."""
        o, p = self.o, self.probe
        p.probe_bm_unhook()
        o.u32(VTABLE + HIT_SLOT, FUNCTIONS[1][0])
        for addr in (PILOTING_CHECK, WEAPON_HIT):
            o.stubs.pop(addr, None)
        o.stub_function(CREATE_OBJECT, self.make_object, 0, when=lambda orig: self.hit_on)
        o.stub_function(REMOVE_MECH, lambda o: self.hlog.append((88, o.arg(0), 0, 0)) or 0, 4)
        self.real_destruction = self.real_collision = False
        o.stub_when[MECH_TYPE_COLLISION] = lambda orig: not self.real_collision  # (test_mechmove's stand-in)
        o.stub_function(MECH_DESTRUCTION, lambda o: self.hlog.append((89, o.arg(0), 0, 0)) or 0, 8,
                        when=lambda orig: not self.real_destruction)
        o.stub_function(ADD_SALVAGE, lambda o: self.hlog.append((97, o.arg(0), 0, 0)) or 0, 4)
        o.stub_function(REMOVE_SALVAGE, lambda o: self.hlog.append((98, o.arg(0), o.arg(1), 0)) or 0, 8)
        p.probe_mh_hooks()
        for a in self.walkers[::2]:
            self.give_radio(self.pilot_of[a])
        self.smoke_twins = []
        for _ in range(4):
            twin = o.alloc(0x10)
            o.write(twin, bytes(0x10))
            self.smoke_twins.append(twin)
        self.patched = []
        if not o.r32(HOME_TEAM):
            raise Fail('no home team (test bug: handleEjection and disable read it)')
        self.saved_cls = {}
        self.compare_all('the hit world made')

    def make_object(self, o):
        number = o.arg(0) & 0xffffffff
        self.hit_types.append(number)
        if not self.hit_kind or number == 0x1c2:
            return 0
        made = o.alloc(PRJLASER_SIZE)
        o.write(made, bytes(PRJLASER_SIZE))
        o.u32(made, PRJLASER_VT)
        o.u32(made + 4, 0x1a)
        self.hit_made.append(made)
        return made

    # The draws.
    def draw_damage(self, rng, a):
        o, p, c = self.o, self.probe, self.o2p[a]
        r = rng.random
        clock = struct.unpack('<f', o.read(SCENARIO_TIME, 4))[0]
        ch = [(0x8e0, struct.pack('<f', f32(rng.choice((0.0, 0.0, 30.0, -45.0, 90.0, -91.0, rng.uniform(-180, 180))))))]
        ch.append((0x30, struct.pack('<i', rng.choice((0, 0, 0, 0, 0, 0, 1, 2, 4)))))
        ch.append((0x790, struct.pack('<i', rng.choice((0, 0, 0, 1)))))
        ch.append((0x1a8, struct.pack('<i', rng.choice((0, 0, 1)))))
        ch.append((0x170, struct.pack('<f', f32(rng.choice((-1.0, -1.0, -2.0, 0.0, clock - 1.0, clock + 3.0,
                                                             float('nan')))))))
        ch.append((0x8c4, struct.pack('<f', f32(rng.choice((-1.0, -1.0, 0.0, clock, clock - 2.0, clock + 2.0,
                                                             float('nan')))))))
        ch.append((0x898, struct.pack('<i', rng.choice((-999, -999, 0, 1)))))
        ch.append((0x34, struct.pack('<i', rng.choice((0, 1, 2)))))
        most = f32(rng.choice((0.0, 10.0, 25.0, rng.uniform(1, 60), rng.uniform(1, 60))))  # (+0x144, +0x148: getTotalEffectiveness divides them)
        ch.append((0x144, struct.pack('<2f', most, f32(rng.choice((0.0, most, most * 0.5, rng.uniform(0, most)))))))
        for off in (0x8c8, 0x8cc, 0x8d0, 0x8d4):
            ch.append((off, struct.pack('<i', rng.choice((0, 0, 1)))))
        full = rng.choice((0, 1, 2, 3, 4, 4))  # (smoke slots taken: the sparks' smoke goes in the next free one)
        ch.append((0x8fc, struct.pack('<4I', *[self.smoke_twins[k] if k < full else 0 for k in range(4)])))
        self.write_fields(a, ch)
        # (a gesture with hot spots: past the type's, the original's getPositionFromHS reads through 0)
        app = o.r32(a + 0x1c4)
        w = [s32(o.r32(app + off)) for off in ACTOR_FIELDS]
        w[0] = rng.choice(STANDING)
        o.u32(app + ACTOR_FIELDS[0], w[0])
        p.probe_bm_actor(c, 1, (I32 * 9)(*w))
        armor = o.r32(a + 0x10c)
        if armor:
            heavy = r() < 0.3
            for k in range(11):
                cur = f32(rng.choice((0.0, 0.0, 2.0, 5.0, 20.0, rng.uniform(0, 60), rng.uniform(0, 8))
                                     if heavy else (0.0, 3.0, 20.0, 40.0, rng.uniform(0, 60))))
                if r() < 0.01:
                    cur = float('nan')
                mx = rng.choice((9, 30, 60, 0)) if r() < 0.1 else o.read(armor + 8 * k + 4, 1)[0] or rng.choice((9, 30, 60))
                o.u32(armor + 8 * k, bits(cur))
                o.write(armor + 8 * k + 4, bytes([mx]))
                p.probe_bm_armor(c, k, cur, mx)
        body = o.r32(a + 0xf8)
        if body:
            for i in range(8):
                at = body + 0x14 * i
                case = rng.choice((0, 0, 0, 1))
                cur = f32(rng.choice((0.0, 1.0, 3.0, 8.0, 15.0, rng.uniform(0, 30), rng.uniform(0, 5))))
                if r() < 0.01:
                    cur = float('nan')
                most = rng.choice((5, 10, 20, 30, 0)) if r() < 0.5 else o.read(at + 0x11, 1)[0]
                state = rng.choice((0, 0, 0, 1, 2)) if cur > 0 else rng.choice((0, 2, 2))
                o.u32(at, case)
                o.u32(at + 0xc, bits(cur))
                o.write(at + 0x11, bytes([most]))
                o.write(at + 0x12, bytes([state]))
                p.probe_mh_set_body(c, i, case, cur, most, state)
                spaces = o.r32(at + 8)
                if spaces:
                    raw = bytearray(o.read(spaces, 8 * SPACES[i]))
                    for j in range(SPACES[i]):
                        struct.pack_into('<i', raw, 8 * j + 4, 1 if r() < 0.15 else 0)
                    o.write(spaces, bytes(raw))
                    p.probe_bm_set_crit(c, i, bytes(raw))
        self.patch_parts(rng, a)
        self.draw_items(rng, a)
        self.draw_crew(rng, a)
        use = rng.choice((0, 1))
        o.u32(USE_SOUND, use)
        p.probe_gu_sound(1, use)

    def patch_master(self, m, off, data):
        o = self.o
        at = o.r32(MASTER_LIST) + 0x84 * m + off
        self.patched.append((m, off, bytes(o.read(at, len(data)))))
        o.write(at, data)
        self.probe.probe_mh_master(m, off, data, len(data))

    def patch_parts(self, rng, a):
        """Now and then a part the mech holds made whole at 3 points (its gyroscope: hit, not yet broken) or given a
        form none of the disc's mechs hold, in the master list on both sides for the round."""
        o = self.o
        if not o.r32(a + 0x114):
            return
        items, other, _ = self.items(a)
        master = o.r32(MASTER_LIST)
        if rng.random() < 0.2:
            gyro = items[o.read(a + 0x8ae, 1)[0]][1][0] if o.read(a + 0x8ae, 1)[0] < len(items) else None
            if gyro is not None and o.r32(master + 0x84 * gyro + 8) == GYRO_PARTS:
                self.patch_master(gyro, 0x41, bytes([3]))
                self.count('a gyroscope whole at 3')
        if other and rng.random() < 0.15:
            m = items[rng.randrange(other)][1][0]
            if o.r32(master + 0x84 * m + 8) not in (1, 3, 4, GYRO_PARTS):  # (not a cockpit, actuator, engine or gyro)
                form = rng.choice(RARE_FORMS)
                self.patch_master(m, 8, struct.pack('<i', form))
                self.count(f'a part of form {form}')

    def unpatch(self):
        for m, off, data in reversed(self.patched):
            self.o.write(self.o.r32(MASTER_LIST) + 0x84 * m + off, data)
            self.probe.probe_mh_master(m, off, data, len(data))
        self.patched = []

    def draw_items(self, rng, a):
        o, p = self.o, self.probe
        if not o.r32(a + 0x114):
            return
        items, other, weapons = self.items(a)
        master = o.r32(MASTER_LIST)
        for i, item in items:
            m = item[0]
            full = struct.unpack_from('<b', o.read(master + 0x84 * m + 0x41, 1))[0]
            level = struct.unpack_from('<b', o.read(master + 0x84 * m + 0x4a, 1))[0]
            health = rng.choice((full, full, full, 0, 1, 2, max(0, full - level), max(0, full - level + 1)))

            def change(it):
                it[1] = health & 0xff
                struct.pack_into('<i', it, 4, rng.choice((0, 0, 0, 1)))
                if i >= other + weapons:
                    struct.pack_into('<h', it, 0xc, rng.choice((0, 1, 5, 20, 60)))
            self.set_item(a, i, change)
        totals = o.r32(a + 0x11c)
        ntypes = s32(o.r32(a + 0x120) << 24) >> 24
        if totals and ntypes > 0:
            for k in range(ntypes):
                v = rng.choice((0, 10, 40, 200))
                o.u32(totals + 12 * k + 4, v)
                p.probe_el_set_ammo_word(self.o2p[a], 3 * k + 1, v)

    def draw_crew(self, rng, a):
        pilot = self.pilot_of[a]
        wounds = f32(rng.choice((0.0, 0.0, 1.0, 3.0, 4.5, 5.0, 5.5, 6.0, 7.0, rng.uniform(0, 6))))
        self.pilot_write(pilot, 0x2c, struct.pack('<f', wounds))
        self.pilot_write(pilot, 0x34, struct.pack('<i', rng.choice((0, 0, 0, 0, 1, 3, 4))))
        self.pilot_write(pilot, 0x38, struct.pack('<i', rng.choice((0, 1, 1))))
        self.pilot_write(pilot, 0x21, bytes([rng.randrange(0, 100), rng.randrange(0, 100)]))
        self.pilot_write(pilot, 0x104, struct.pack('<2f', *[f32(rng.uniform(0, 50)) for _ in range(2)]))

    def draw_cheats(self, rng):
        o = self.o
        jump, cant, blow = rng.choice((0, 0, 10, -20)), rng.choice((0, 0, 0, 1)), rng.choice((0, 0, 1))
        chance = rng.choice((0, 50, 100, 30))
        o.u32(PILOT_JUMP_MOD, u32(jump))
        o.u32(CANT_TOUCH, cant)
        o.u32(CANT_BLOW, blow)
        o.u32(SALVAGE_CHANCE, chance)
        self.probe.probe_mh_globals(jump, cant, blow, chance)

    def attacker(self, rng, a, b):
        """None, or the other walker standing as a mover class (2, 3, 4, 8) or another."""
        if rng.random() < 0.15:
            return 0
        cls = rng.choice((2, 2, 2, 3, 4, 8, 1, 5, 0x10))
        if cls != 2:
            self.saved_cls[b] = self.o.r32(b + 4)
            self.write_fields(b, [(4, struct.pack('<i', cls))])
        return b

    def draw_collision(self, rng, a, b):
        """handleCollision(a, b): b standing as each class the switch takes (or another); both pilots' sides, orders
        (a ram, a jump, others) and targets; a's collision-free object and time; each mech's jump landing time
        (+0x8b0) and whether it is jumping (+0x8b4); the thresholds."""
        o = self.o
        clock = struct.unpack('<f', o.read(SCENARIO_TIME, 4))[0]
        cls = rng.choice(COLLIDER_CLASSES)
        if cls != 2:
            self.saved_cls[b] = o.r32(b + 4)
            self.write_fields(b, [(4, struct.pack('<i', cls))])
        for who, other in ((a, b), (b, a)):
            pilot = self.pilot_of[who]
            if rng.random() < 0.8:
                self.pilot_write(pilot, 0x68, bytes([rng.choice((0, 1))]))
            if rng.random() < 0.6:
                self.pilot_write(pilot, 0x964, struct.pack('<i', rng.choice((0x10, 0x10, 4, 4, 2, 0))))
                self.pilot_write(pilot, 0xa48, struct.pack('<i', rng.choice((2, 2, 1))))
                t = rng.choice((other, other, who, 0))
                self.pilot_write_pointer(pilot, 0xa68, t, self.o2p[t] if t else None)
            landed = rng.choice((-1.0, -1.0, -1.0, clock - 0.2, clock - 0.6, clock, float('nan')))
            self.write_fields(who, [(0x8b0, struct.pack('<f', f32(landed))),
                                    (0x8b4, struct.pack('<i', rng.choice((0, 0, 0, 1))))])  # (jumping)
        if rng.random() < 0.15:  # (a jump order onto itself, the other's a jump: the jumper's +0xf0 counted)
            for who, pilot in ((a, self.pilot_of[a]), (b, self.pilot_of[b])):
                self.pilot_write(pilot, 0x964, struct.pack('<i', 4))
                self.pilot_write_pointer(pilot, 0xa68, a, self.o2p[a])
            self.pilot_write(self.pilot_of[a], 0x68, bytes([0]))
            self.pilot_write(self.pilot_of[b], 0x68, bytes([1]))
        free_from = rng.choice((b, b, 0, rng.choice(self.walkers)))
        img, ptrs = ctypes.create_string_buffer(0x8a0), (U64 * 64)()
        self.probe.probe_mo_get(self.o2p[a], img, ptrs)
        ptrs[fx.POINTERS[0x4c]] = self.o2p[free_from] if free_from else 0
        self.probe.probe_mo_set(self.o2p[a], img.raw, ptrs)
        o.u32(a + 0x4c, free_from)
        free = rng.choice((clock - 1.0, clock + 1.0, clock, 0.0, float('nan')))
        self.write_fields(a, [(0x50, struct.pack('<f', f32(free)))])
        values = [f32(rng.choice((0.0, 1.0, 5.0, 30.0, rng.uniform(0, 20)))), f32(rng.choice((0.0, 5.0, 30.0))),
                  f32(rng.choice((0.0, 30.0, 50.0, 100.0, rng.uniform(20, 100)))),
                  f32(rng.choice((0.0, 15.0, rng.uniform(0, 45)))), f32(rng.choice((0.0, 2.0, 10.0, rng.uniform(0, 20))))]
        o.write(MECH_COLLISION, struct.pack('<4f', *values[:4]))
        o.write(ELM_DAMAGE, struct.pack('<f', values[4]))
        self.probe.probe_mh_collision_world((F * 5)(*values))
        self.count(f'handleCollision class {cls:#x}')
        return b, self.type_of(a), (a, b)

    def put_back(self):
        for b, cls in self.saved_cls.items():
            self.write_fields(b, [(4, struct.pack('<i', cls))])
        self.saved_cls = {}

    def first_list(self):
        o = self.o
        queue = o.r32(OBJECT_LIST)
        return o.r32(queue) if queue else 0

    # A round.
    def hit_round(self, rng, r):
        o, p = self.o, self.probe
        a = rng.choice(self.walkers)
        b = rng.choice([m for m in self.walkers if m != a])
        fn = rng.choice(WEIGHTS)
        address, name = FUNCTIONS[fn]
        what = f'round {r}: {name}, mech {a:#x}'
        self.draw(rng, b, 26)
        self.draw(rng, a, 26)
        self.set_network(0)
        self.draw_damage(rng, a)
        self.draw_globals(rng)
        self.draw_cheats(rng)
        items, other, weapons = self.items(a) if o.r32(a + 0x114) else ([], 0, 0)
        n_items = len(items)
        master = o.r32(MASTER_LIST)
        pilot = self.pilot_of[a]
        net = rng.choice((0, 0, 0, 0, 1, 2)) if fn in (0, 1, 2, 5, 7, 15) else 0  # (no network: no chunk asked)
        if fn == 3:
            net = rng.choice((0, 1, 1, 2))
        target = 0
        words, args, ecx = [], (), a
        shot = 0
        if fn == 0:
            target = self.attacker(rng, a, b)
            parts = [it[0] for _, it in items]
            m = rng.choice((-1, -1, -4, 0, rng.choice(parts) if parts else -1, rng.choice(parts) if parts else 0,
                            rng.randrange(max(1, min(s32(o.r32(0x007dd050)), 200)))))
            damage = f32(rng.choice((0.0, -1.0, 0.5, 2.0, 5.0, 10.0, 30.0, 100.0, rng.uniform(0, 40),
                                     rng.uniform(0, 40), float('nan'))))
            location = rng.choice((-1,) + tuple(range(11)) * 3)
            angle = f32(rng.choice((-180.0, -91.0, -90.5, -90.0, 0.0, 45.0, 90.0, 90.5, 91.0, 180.0,
                                    rng.uniform(-180, 180), rng.uniform(-180, 180))))
            chunk = rng.choice((0, 1)) if net else 0
            shot = o.alloc(0x14)
            o.write(shot, struct.pack('<IiIiI', target, m, bits(damage), location, bits(angle)))
            args = (shot, chunk)
            words = [u32(m), bits(damage), u32(location), bits(angle), chunk]
        elif fn in (1, 11, 15, 16):
            if not n_items:
                return self.count('idle: no items')
            if fn == 15:
                ammo = [i for i, it in items if i >= other + weapons]
                ntypes = s32(o.r32(a + 0x120) << 24) >> 24
                ammo = [i for i in ammo if 0 <= struct.unpack_from('<h', items[i][1], 0xe)[0] < ntypes]
                if not ammo:
                    return self.count('idle: no ammunition')
                i = rng.choice(ammo)
            elif fn == 16:
                i = rng.randrange(n_items + 2)
            else:
                i = rng.randrange(n_items)
            if fn == 1:
                target = self.attacker(rng, a, b)
                o.u32(BAD_GUY, target)
                p.probe_mh_read(1, (U64 * 4)(self.o2p[target] if target else 0, o.r32(FRIENDLY_DESTROYED),
                                             o.r32(ENEMY_DESTROYED)))
                args = (i, rng.choice((0, 0, 1)))
            else:
                args = (i,)
            words = list(args)
        elif fn in (2, 3):
            args = (rng.randrange(8),)  # (calcCriticalHit's only caller passes a body location)
            words = list(args)
        elif fn == 4:
            dmg = f32(rng.choice((0.0, 1.0, 3.0, 10.0, 50.0, rng.uniform(0, 20), float('nan'))))
            args = (rng.randrange(8), bits(dmg))
            words = list(args)
        elif fn == 5:
            loc = rng.randrange(8)
            spaces = o.r32(o.r32(a + 0xf8) + 0x14 * loc + 8) if o.r32(a + 0xf8) else 0
            held = [j for j in range(SPACES[loc]) if spaces and o.read(spaces + 8 * j, 1)[0] != 0xff]
            args = (loc, rng.choice((0xf, rng.choice(held))) if held else 0xf)  # (an empty space: the bounds test)
            words = list(args)
        elif fn == 6:
            args = (rng.randrange(8),)
            words = list(args)
        elif fn == 7:
            args = (rng.choice((0, 1, 2, 3)), bits(f32(rng.choice((0.0, 100.0)))))
            words = list(args)
        elif fn in (9, 10):
            x, y, z = self.position(a)
            d, ang = rng.uniform(0, 300), rng.uniform(0, 6.283)
            goal = (f32(x + d * math.cos(ang)), f32(y + d * math.sin(ang)), f32(z))
            if fn == 9:
                args = tuple(bits(v) for v in goal)
                words = list(args)
            else:
                if not n_items:
                    return self.count('idle: no items')
                w = rng.randrange(n_items)
                args = (w,) + tuple(bits(v) for v in goal)
                words = [bits(v) for v in goal] + [w]
        elif fn == 13:
            ecx = pilot
            dmg = f32(rng.choice((0.0, 1.0, 2.0, 6.0, 0.5, rng.uniform(0, 8))))
            args = (bits(dmg), rng.choice((0, 1)))
            words = list(args)
        elif fn == 14:
            ecx = pilot
        elif fn == 17:
            self.draw_pilot(rng, a)
            parts = [it[0] for _, it in items]
            weapons_held = [it[0] for i, it in items if other <= i < other + weapons]
            if weapons_held and rng.random() < 0.4:  # (a missile weapon: none of the disc's mechs holds an LRM here)
                m = rng.choice(weapons_held)
                self.patch_master(m, 8, struct.pack('<i', 9))
                self.patch_master(m, 0x60, struct.pack('<i', rng.choice((5, 10, 15, 20, rng.randrange(1, 40)))))
                self.patch_master(m, 0x64, bytes([rng.choice((1, 2, 2, 0, 3))]))
            if parts and rng.random() < 0.8:  # (near enough for the long-range weapon, mostly)
                self.place_near(rng, a, b, master + 0x84 * rng.choice(parts))
            target = self.attacker(rng, a, b)
            last = rng.choice((target, target, b, 0))
            self.pilot_write_pointer(pilot, 0x1e28, last, self.o2p[last] if last else None)
            self.pilot_write(pilot, 0x1e2c, struct.pack('<f', f32(rng.choice((0.0, 5.0, rng.uniform(0, 300))))))
            args = (target,)
        elif fn == 18:
            target, ecx, args = self.draw_collision(rng, a, b)
            self.real_collision = True
            net = rng.choice((0, 0, 0, 0, 1, 2))
        elif fn == 19:
            if rng.random() < 0.3:
                self.write_fields(a, [(0x79c, struct.pack('<i', rng.choice((0, 1))))])
            target = rng.choice((b, b, 0))
            ecx, args = self.type_of(a), (a, target)
            self.real_destruction = True
        self.net_on(rng, [a] + ([target] if target else []), net)
        what = f'{what} (args {[hex(x) for x in args]}, network {net})'
        self.hit_kind = rng.choice((0, 0x1a, 0x1a))
        self.hit_made, self.hit_types = [], []
        node = self.first_list()
        ends_o = (o.r32(node + 0xc), o.r32(node + 0x10)) if node else None
        ends_p = (P * 2)()
        p.probe_mh_first_list(0, ends_p)
        seed = rng.randrange(1 << 32)
        o.u32(RAND_SEED, seed)
        p.probe_mr_seed(1, seed)
        self.hit_on = True
        self.fatals_logged()
        out = (U64 * 12)()
        try:
            ans = self.call(address, ecx=ecx, args=args) & 0xffffffff
            st0 = o.st0() if fn in (9, 10, 12, 17) else None
            self.hit_on = False
            c = p.probe_mh_call(self.o2p[a], fn, self.o2p[target] if target else None, self.hit_kind,
                                (U64 * 12)(*words), out)
        except UcError as e:
            raise Fail(f'{what}: the original stopped ({e}) at {o.uc.reg_read(UC_X86_REG_EIP):#x}')
        finally:
            self.hit_on = self.real_destruction = self.real_collision = False
            self.fatals_ended()
        sent = self.net_off()
        # The answer.
        if fn in (9, 10, 12, 17):
            x, y = f32(float(st0)), fl(out[0])
            if not close(x, y):
                raise Fail(f'{what}: original {x!r}, port {y!r} (args {args})')
            self.count(f'{name}{" within tolerance" if x != y and x == x else ""}')
        elif fn in (0, 1, 4, 6, 8, 11, 13, 16, 18, 19):
            self.check(f'{what}: the answer (args {args})', s32(ans), c)
            self.count(f'{name} answers {c}')
        else:
            self.count(name)
        if fn == 0:
            after = struct.unpack('<IiIiI', bytes(o.read(shot, 0x14)))
            port = (self.p2o.get(out[0], out[0]) if out[0] else 0, s32(out[1]), out[2] & 0xffffffff, s32(out[3]),
                    out[4] & 0xffffffff)
            self.check(f'{what}: the shot after', after, port)
            if s32(m) == -4 or (s32(m) > 0 and m < s32(o.r32(0x007dd050)) and
                                o.r32(master + 0x84 * m + 8) == 0xa):
                self.count('handleWeaponHit: an internal hit')
        # What was made.
        buf = (U64 * 64)()
        n = p.probe_mh_types(buf, 64)
        self.check(f'{what}: the types createObject was asked for', self.hit_types, list(buf[:n]))
        fx = (U64 * 12)()
        count = p.probe_mh_fx(-1, fx)
        self.check(f'{what}: the objects made', len(self.hit_made), count)
        for k, made in enumerate(self.hit_made):
            p.probe_mh_fx(k, fx)
            owner = o.r32(made + 0x88)
            tp = o.r32(made + 0x98)
            orig = (owner, o.r32(made + 0x8c), bytes(o.read(made + 0x18, 12)).hex(), int(bool(tp)),
                    bytes(o.read(tp, 12)).hex() if tp else '')
            port = (self.p2o.get(fx[0], fx[0]) if fx[0] else 0, fx[1] & 0xffffffff,
                    struct.pack('<3I', *[fx[2 + j] & 0xffffffff for j in range(3)]).hex(), int(fx[5]),
                    struct.pack('<3I', *[fx[6 + j] & 0xffffffff for j in range(3)]).hex() if fx[5] else '')
            self.check(f'{what}: object {k} made (owner, hot spot, position, target position)', orig, port)
            self.count(f'{name}: {"a parachute" if owner else "sparks"} made')
        tail = o.r32(node + 0x10) if node else 0
        self.check(f'{what}: objects put on the first list', bool(node) and tail != ends_o[1],
                   (p.probe_mh_tail() or 0) != (ends_p[1] or 0))
        if node and tail != ends_o[1] and tail != self.hit_made[-1]:
            raise Fail(f'{what}: the first list\'s tail {tail:#x}, not the object made last (test bug)')
        if node:
            o.u32(node + 0xc, ends_o[0])
            o.u32(node + 0x10, ends_o[1])
            if ends_o[1]:
                o.u32(ends_o[1] + 0x10, 0)
        p.probe_mh_first_list(1, ends_p)
        # The calls out.
        lbuf = (U64 * 256)()
        n = p.probe_mh_log(lbuf, 256)
        port_log = [tuple(lbuf[i:i + 4]) for i in range(0, n, 4)]
        port_log = [(e[0], self.p2o.get(e[1], e[1]) if e[0] in (89, 97, 98) else e[1], e[2], e[3]) for e in port_log]
        orig_log, self.hlog = self.hlog, []
        self.check(f'{what}: the calls out', orig_log, port_log)
        for e in orig_log:
            self.count(f'{name}: call out {e[0]}')
        g = (U64 * 4)()
        p.probe_mh_read(0, g)
        self.check(f'{what}: BadGuy, friendlyDestroyed, enemyDestroyed',
                   (o.r32(BAD_GUY), o.r32(FRIENDLY_DESTROYED), o.r32(ENEMY_DESTROYED)),
                   (self.p2o.get(g[0], g[0]) if g[0] else 0, g[1] & 0xffffffff, g[2] & 0xffffffff))
        if sent is not None:
            self.check(f'{what}: the chunks sent', *sent)
            self.count(f'{name}: chunks sent {sent[0][0]} ({("none", "server", "client")[net]})')
        self.put_back()
        self.unpatch()
        self.check(f'{what}: the random seed', o.r32(RAND_SEED), p.probe_mr_seed(0, 0))
        self.compare_state(a, what)
        self.compare_state(b, f'{what}: the other walker')
        self.compare_pilots(what)
        self.compare_fatals(what)

    def round(self, rng, r):
        self.hit_round(rng, r)
        if r % 100 == 99:
            self.compare_all(f'round {r}: the world')


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    start = time.time()
    rng = random.Random(1331)
    t = MechHits(rng)
    o, p = t.o, t.probe
    counts = t.counts
    t.ident_of = {}
    done = 0
    try:
        terrobj_world(t, rng, PACKET_KIND)
        t.make_sides()
        p.probe_bd_hooks()
        t.setup_elementals()
        p.probe_bm_hooks()
        t.compare_all('the sides made')
        t.marine_world(rng)
        t.compare_all('the world made')
        for k in range(8):
            t.piece_world()
            a = t.make_mech(rng.choice(t.idents[MECH]), f'walker {k}', rng)
            if a:
                t.give_mprofile(a, rng.choice(PROFILES), f'walker {k}')
        t.set_network(0)
        t.prepare(rng)
        o.stubs.pop(0x0068bc40, None)  # (Mover::calcOptimalRange is ported: real on both sides)
        t.fire_world(rng)
        t.hit_world(rng)
        for r in range(rounds):
            t.round(rng, r)
            done += 1
        t.set_network(0)
        p.probe_mh_unhook()
        p.probe_bm_net_unhook()
        p.probe_bm_unhook()
        p.probe_mr_unhook()
        p.probe_el_unhook()
        p.probe_bd_unhook()
        p.probe_to_unhook()
        p.probe_tr_unhook()
        p.probe_fx_unhook()
        t.pilots_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e} (after {done} rounds: {counts})')
    except UcError as e:
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        finish(False, f'FAIL: the original stopped at {eip:#x} ({e}), after {done} rounds: {counts}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(counts.items(), key=str))
    if os.environ.get('MH_COUNTS'):
        print(sorted(t.hit_reached.items()), flush=True)
    missed = [n for n in COVER.values() if n not in t.hit_reached]
    finish(not missed, f'{"PASS" if not missed else "FAIL: never reached " + str(missed)}: {done} of {rounds} rounds '
                       f'({fns}); {time.time() - start:.0f}s')


if __name__ == '__main__':
    main()
