# Pilots

Every unit has a pilot: the original's `MechWarrior` (`L:\mcx\Object\Warrior.cpp`, 0x1e5c bytes, made beside its
block in `systemHeap`). The pilot holds the unit's orders and the path it is following, and decides where its unit
goes. The original's file has 138 functions. MC1-96 (part 1) ported the pilot's core and its movement to
`src/Object/warrior.cpp`. Parts 2 (orders, tactical orders, alarms) and 3 (the decision trees, combat, the brain)
follow.

## What part 1 ported

| What | Functions |
|---|---|
| Making a pilot | `operator new` `0x006a17d0` (systemHeap; FIX (A): none with no heap), `operator delete` `0x006a17f0`, `lobotomy` `0x006a1810`, `init` `0x006a1850` (the fields), `init(file)` `0x006a1b60` (the profile), `destroy` `0x006a2450` |
| The unit and side | `getGroup`, `getPoint`, `onHomeTeam`, `underHomeCommand` (`0x006a2b10` to `0x006a2b70`), `setTeam` `0x006a2e00`, `setVehicle` `0x006a2e20`, `getVehicleStatus` `0x006a3050`, `isJumping` `0x006a36e0` |
| The move orders | `_MoveOrders::init` `0x006a2160`, `clearMoveOrders` `0x006a3380`, `setMoveGoal` `0x006a3410`, `pausePath`, `resumePath`, `rethinkPath`, `getMoveDistanceLeft` (`0x006a3520` to `0x006a3660`), `getMovePath` `0x006a3700`, `setMoveWayPath`, `addMoveWayPoint`, `setMoveGlobalPath`, `requestMovePath` (`0x006a38c0` to `0x006a3a00`), `calcMovePath` `0x006a3a30`, `getNextWayPoint` `0x006a4ce0`, `calcWithdrawGoal` `0x006a5840`, `movingOverBlownBridge` `0x006a5b40`, `setMoveSpeedType` `0x006a84f0`, `setMoveSpeedVelocity` `0x006a8500` |
| Helpers | `vectorOffset` `0x006a55a0` |
| The pilots' list | `MechWarriorManager::init` `0x006ab610`, `set` `0x006ab660`, `get` `0x006ab680`, `destroy` `0x006ab560` |

### The TacticalOrder subset

A `TacticalOrder` (0x138 bytes, `warrior.h`; its 15 way points at +0x24) is an order the pilot holds: three of them
(general, the player's, the alarm's: `tacOrder[3]`), the last one and the current one. Part 1 ported what the pilot's
movement needs: `init` `0x006c54e0`, `init(origin, code, unitOrder)` `0x006c5510`, `getWayPoint` `0x006c5650`,
`setWayPoint` `0x006c5690` (FIX (A): an index outside the 15 reads the origin and writes nothing), `isMoveOrder`
`0x006c5780`, `isWayPathOrder` `0x006c57a0`, `destroy` `0x006c7a30`, the copy constructor `0x00602ea0`.

Part 2a (MC1-98) ported the rest but `execute`, `status` and `DoRefit` (2c): `operator new` `0x006c54a0` (a block of the
size asked in `systemHeap`, only ever a whole order's 0x138 bytes; FIX (A): none with no heap), `operator delete` `0x006c54c0`, `operator=` `0x006a6b50` (every
field but the pad at +0x12a), `initWayPath` `0x006c55e0`, `addWayPoint` `0x006c56c0`, `getRamTarget` `0x006c5720`,
`getJumpTarget` `0x006c5740`, `isGroupOrder` `0x006c5750`, `isCombatOrder` `0x006c5760`, `isJumpOrder` `0x006c57c0`,
`setId` `0x006c57e0` (the pilot's next id, 1 to 255 and round), `getParamData` `0x006c5830`, `pack` `0x006c59a0`,
`unpack` `0x006c5c50`, `setGroupFlag` `0x006c5f60`, `getGroup` `0x006c5fa0`.

Part 2c (MC1-100) ported `execute` `0x006c6030` and `status` `0x006c6b80` for codes 1 to 0x14 (below, "Carrying an
order out"). Their codes 0x15 to 0x19 (capture, the refits, a carrier's load and unload) and `DoRefit` `0x006c7a40` are
part 2e (MC1-108, below, "What part 2e ported").

## What part 2a ported

| What | Functions |
|---|---|
| The queue | `enableTacOrderQueue` `0x006a25a0`, `peekQueuedTacOrder` `0x006a27f0`, `clearTacOrderQueue` `0x006a2890` |
| The orders | `clearCurTacOrder` `0x006a66e0`, `setGeneralTacOrder` `0x006a6ed0`, `setAlarmTacOrder` `0x006a7160` |
| The alarms | `triggerAlarm` `0x006a72c0`, `handleAlarm` `0x006a7310`, `getAlarmTriggers` `0x006a7410`, `clearAlarm` `0x006a7440` |
| The unit's fate | `handleOwnVehicleIncapacitation` `0x006aada0`, `handleOwnVehicleDestruction` `0x006aae60`, `handleOwnVehicleWithdrawn` `0x006aae90` |
| The target | `getLastTarget` `0x006a3180`, `setLastTarget` `0x006a3240`, `clearAttackOrders` `0x006a3350`, `_AttackOrders::init` `0x006a2250` |
| Rank and radio | `calcRank` `0x006ab190`, `radioMessage` `0x006a2280` |

`getAlarmTriggers` wasn't in the story's list; `handleAlarm`'s brain functions read it, so it came along (34 bytes).

## What part 2b ported

| What | Functions |
|---|---|
| Moving | `orderWait` `0x006a8630`, `orderStop` `0x006a87c0`, `orderMoveToPoint` `0x006a8830`, `orderMoveToObject` `0x006a8ab0`, `orderTraversePath` `0x006a9220`, `orderPatrolPath` `0x006a9420`, `orderUseSpeed` `0x006a9990` |
| Jumping | `orderJumpToPoint` `0x006a8d40`, `orderJumpToObject` `0x006a8f80` |
| Power | `orderPowerUp` `0x006a9610`, `orderPowerDown` `0x006a97f0` |
| Attacking | `orderAttackObject` `0x006a9a10`, `orderAttackPoint` `0x006a9d90`, `setAttackTarget` `0x006a3160`, `setAttackTargetPoint` `0x006aa0d0`, `orderUseFireRange` `0x006aa450`, `orderUseFireOdds` `0x006aa480` (`FireOddsTable` `0x007931d4`: 20, 35, 50, 65, 80) |
| Leaving | `orderWithdraw` `0x006aa100`, `orderEject` `0x006aa2e0` |
| Debug | `openStatusWindow` `0x006a8550` (the `WarriorStatusWindow` below), `closeStatusWindow` `0x006a8610` |
| Empty, never called (preserved) | `orderOrbitPoint` `0x006a99e0`, the free functions `orderOrbitObject` `0x006a99f0` and `orderUseOrbitRange` `0x006a9a00`: each answers 1 |

`Mover::setAwake` now calls `orderPowerUp` directly (its hook is gone). The five big orders (`orderRefit`,
`orderGetFixed`, `orderLoadIntoCarrier`, `orderDeployElementals`, `orderCapture`) are part 2f (MC1-116, below, "What
part 2f ported").

## The pilot's status window (MC1-145)

`openStatusWindow` (`0x006a8550`) makes a `WarriorStatusWindow` (`0x007801d0`): an `aTitleWindow` 0x4c4 bytes long with the
pilot at +0x4c0, kept at +0x1e48, set to back color 0, drawn and added to the screen window. A vehicle opens it 0x1e
in from its own window (docs/vehicles.md). Its `init` (`0x006ab690`), `resize` (`0x006ab6d0`), `handleEvent`
(`0x006ab6c0`, aObject's), `getWarrior` (`0x006a85d0`, a new slot at +0x134) and deleting destructor (`0x006a85e0`) are
the vehicle window's without the close message. `draw` (`0x006ab7d0`) sets the title "callsign - name"; `display`
(`0x006ab6f0`) wipes the port, sets it, and writes "Wounds:" at (0x7d, 0x14) and the wounds to one decimal at
(0xbc, 0x14) in the system font.

## What part 2c ported

| What | Functions |
|---|---|
| Carrying an order out | `TacticalOrder::execute` `0x006c6030`, codes 1 to 0x14 |
| Its progress | `TacticalOrder::status` `0x006c6b80`, codes 1 to 0x14 |
| The radio, from the unit | `Mover::playMessage` `0x00687d20` (its pilot's `radioMessage`; only code 0x19 calls it, so never yet) |

Mover's +0x7cc is now named: `refitPartner`, the unit or building a refit pairs it with.

## What part 2d ported

| What | Functions |
|---|---|
| Each round's alarms | `checkAlarms` `0x006a7460` |
| The alarms' own handlers | `handleTargetOfWeaponFire` `0x006aace0`, `handleHitByWeaponFire` `0x006aad00`, `handleCollision` `0x006aad20`, `handleUnitMateDeath` `0x006aad50`, `handleMoraleBreak` `0x006aaec0`, `handleKilledTarget` `0x006aaf30`, `handlePlayerOrder` `0x006ab090`, `handleNoMovePath` `0x006ab0c0` |
| Empty, answering 0 | `handleDamageTakenRate` `0x006aad40`, `handleFriendlyVehicleCrippled` `0x006aad80`, `handleFriendlyVehicleDestruction` `0x006aad90`, `handleUnitMateFiredWeapon` `0x006ab080`, `handleGateClosing` `0x006ab0f0`; `handleCollisionAlert` `0x006aaf20` (never called: `checkAlarms` has no case for its alarm; preserved) |
| The brain's settings | `loadBrainParameters` `0x006ab200` |
| Never called (preserved) | `missionLog` `0x006ab100` (it never returns: "The mission log") |
| Mover.obj's table | `KillSkill` `0x007e36d0` (`mover.h`) |

`checkAlarms` wasn't in the story's list: it is the only caller of all but three of the handlers (`handleAlarm` calls
the unit's-fate three), so it came along (480 bytes).
Its callers are the network controls' updates (`MechNetControl` and `GroundVehicleNetControl`, the port's
`pilotThink` in `control.cpp`) and `mainDecisionTree` (MC1-153, after the weapons' status and the brain). The network
controls call it directly, and `test_control.py`'s pilots are real ones.

## What part 2f ported

Part 2f (MC1-116) ported the five orders that give codes 0x15 to 0x19, each with the gates that refuse it (each answers
1 when refused and 0 when given; the order is passed to `setGeneralTacOrder` only when `origin` is 1):

| Order | Code | Refused when |
|---|---|---|
| `orderCapture` `0x006aab20` | 0x15 | no target; the target's `isCaptureable` (slot 0x120) answers nonzero; the target is on the pilot's side (`getAlignment`, slot 0x174); the target's `getCaptureBlocker` (slot 0x194) for the pilot's side names a unit |
| `orderRefit` `0x006aa4a0` | 0x16 | no target, or a target that is not a mech (class 2) |
| `orderGetFixed` `0x006aa630` | 0x17 | no target; a target that is not a repair bay (class 0x1b) and has no refit points (a NaN counts as none); the unit is a mech (class 2) and the bay's +0x130 is 0 (a vehicle's bay), or the unit is a vehicle (class 3) and the bay's +0x130 is 1 (a mech's bay) |
| `orderLoadIntoCarrier` `0x006aa800` | 0x18 | the unit is not an elemental (class 4); no target, or a target that is not a vehicle (class 3) or cannot carry elementals (+0x8e8) |
| `orderDeployElementals` `0x006aa9a0` | 0x19 | the unit is not a vehicle that can carry elementals |

The four with a target put it in the order (+0x11c), with -1 in +0x124, the pilot's run flag (bit 0 of the flags) in
+0xd8, 1 in +0xe8 and 0 in +0xec; the unload has only +0xd8 and +0xec. A capture is refused when its target answers
`isCaptureable`; `status` for code 0x15 refuses the other way round (`docs/discoveries.md`).

The pilots' hooks for these five stay in `ablgame.h` (`docs/abl.md`).

## What part 2e ported

Part 2e (MC1-108) ported the five orders the rest of the pilots left, with what they reach:

- `TacticalOrder::execute` and `status`, codes 0x15 to 0x19 (below, "Capture, refit and carrying");
- `DoRefit` `0x006c7a40`, which mends a unit a round at a time (armor, then structure, then ammo);
- `Mover::needsRefit` `0x0068c310` and `Mover::calcOptimalRange` `0x0068bc40` (`docs/movers.md`, "Refit");
- `BattleMech::calcLegStatus` `0x006785b0`, `calcTorsoStatus` `0x00678630` and `isCaptureable` `0x00682a80`
  (`docs/mechs.md`); the three `GroundVehicle` slots (`isCaptureable` `0x0066a340`, `getRefitPoints` `0x0066a390`,
  `burnRefitPoints` `0x0066a3b0`, `docs/vehicles.md`);
- `TacticalMap::AddSalvage` `0x00745b00` (`src/Terrain/terrmap.cpp`) and both `MultiPlayer::addWeaponHitChunk`
  `0x00605f50` and `0x00606040` (`src/network/multplyr.cpp`, the refit's network messages);
- the Refit globals: `RefitRange` `0x007dfe60`, `RefitCostArray` `0x007dfe74` (3 by 2 floats), `RefitTime`
  `0x007dfe8c`, `RefitAmount` `0x007dfe94`.

The fields past a plain unit's 0x8a0 bytes these read are real now: a vehicle's refit flag (+0x8cc), carried list
(+0x8ec) and seats (+0x914, +0x924), an elemental's carrier (+0x8d4), a repair bay's refitting unit (+0x134), a
building's prisoners. The hooks `executeUnitOrder`, `unitOrderStatus`, `endRefit` and `carrierOf` are gone.

## What part 3a ported

Part 3a (MC1-152) ported the order functions the decision tree (`mainDecisionTree` `0x006a7690`, MC1-153) calls:

| What | Functions |
|---|---|
| Taking an order | `setCurTacOrder` `0x006a6c70`, `setPlayerTacOrder` `0x006a7010`, `TacticalOrder::copyAttackParams` (`_TacOrderAttackParams`' copy, `0x006a8130`) |
| The queue | `removeQueuedTacOrder` `0x006a26f0`, `executeTacOrderQueue` `0x006a28a0` |
| The brain and the round's actions | `runBrain` `0x006a2fd0`, `updateActions` `0x006a7640` |

`removeQueuedTacOrder` and `setPlayerTacOrder` were added to the story (the queue's run needs both).
`copyAttackParams` copies the attack's 0x24 bytes at +0xf8 (+0xf8 to +0x11b, not the target at +0x11c); the
decision tree and the interface's `handleEvent` (`0x006cc4c0`) call it.

## What part 3b ported: the decision tree

Part 3b (MC1-153) ported `mainDecisionTree` (`0x006a7690`), which an AI unit's control (`pilotThink` in
`control.cpp`) runs each frame the unit is fit, and the functions only it needs: `calcWeaponsStatus` (`0x006a4d60`),
`getAggressiveness` (`0x006a2560`), the unit's `getWeaponAmmoLevel` (`0x0068b7d0`, slot 0x2a8) and the unnamed
12-byte slot 0x2c4 (`0x0068c150`, `getFireRange(-2)`: the longest-range weapon's reach; the port's
`getLongestFireRange`). `BrainUpdateFrequency` (`0x007932b8`, 2.0) is new with it: the tree is its only reader.

The tree, in order:

1. On the machine that runs the game (no network game, or its server) with no current order: a queue under way
   (+0xd7c) with an order in it (+0xd80) and no player's order waiting takes the queue's next order.
2. A current order its status calls done: on a client the game asserts (" MechWarrior.mainDecisionTree: client! ",
   said and gone on from); a player's order with the queue under way takes the next queued order; then the order
   is dropped (`clearCurTacOrder(1, 0)`), the pilot falling back to the order below it.
3. A pilot on the home team (`onHomeTeam`) with no order, whose idle time (+0x124) is unset (below 0), starts it
   now.
4. When any of the brain's, combat's or movement's next times (+0x3d0, +0x3d4, +0x3d8) has come (a NaN counts as
   come): the weapons' status against the last target, or with none and an attack on a point (code 0x11), against
   that point.
5. The brain's time come: the brain runs unless the pilot's side is -1 and `Duh` is set; its next time is the last
   one plus `BrainUpdateFrequency`, not now plus it, so a brain that fell behind runs every frame until it catches up.
6. A target set this very moment (+0x1e2c equal to the clock, a NaN counting as equal) has its weapons' status
   worked out again. Then `checkAlarms`.
7. Which order to take, by whose order the pilot follows (+0x1e3c) and the three new-order flags (+0x460 general,
   +0x464 player, +0x468 alarm):
   - following the general order: a new alarm order drops the current one and takes the alarm's; else a player's
     order clears the general one and is taken; else a new general order is taken;
   - following the player's: a new alarm order is taken; else a new player's order (the general one cleared);
   - following an alarm: a new player's order clears the alarm order and its priority and is taken, but the pilot
     still counts as following the alarm (+0x1e3c stays 2: kept as the original has it); else a new alarm order.
8. An order taken: the move paths are emptied (only the second for a move, codes 2 and 3), the move orders reset
   with the running flag, move mode and paths kept, the waiting path request dropped, the attack orders reset, the
   order carried out (on a copy), its radio message sent when it is the player's, and it becomes the current order
   with the idle time unset (-1).
9. The flags cleared, then `updateActions` (the combat and movement trees, MC1-193).

`calcWeaponsStatus(target, status, point)`: -1 when the unit can't fire (only an elemental mid-jump), -2 with no
target and no point, -3 when the longest-range weapon can't reach (a NaN distance counts as out of reach). Else
one cell a weapon: -1 not ready, -2 no shots, -3 out of its range bands, -4 outside the fire arc (a NaN facing passes),
and otherwise the chance to hit, as a whole number (`_ftol`). The weapon counts as worth firing, and the call's answer
goes up by one, when the chance plus the pilot's lean ((aggressiveness - 50) / 5, a fight's order raising the
aggressiveness halfway to 100) plus the ammo modifier is above 0: -10 below 20% ammo, -5 below 50%
(`AmmoConservationModifiers`), and its cell holds the plain chance, without the lean or the modifier; otherwise the
cell is -5. Two quirks kept: the attack chance is asked with the clock as its range argument (the original's
`Mover::calcAttackChance` never reads that argument), and the
cells run on past the 32 at +0x3dc into +0x45c (the status count the tree stores there) and the three order flags
(docs/fixes.md for past +0x46c).

Tests: `test_mover_paths.py`'s `decide` rounds run the tree on both sides for one to four turns with the clock moving
on, the three orders made ready by `carry_call`, the queue, the target, the times, the side, `Duh` and the alarms
(`alarms_round` with the tree in place of `checkAlarms`) drawn; its `weaponsStatus` rounds call `calcWeaponsStatus`
directly. The units' weapons (their master parts' missile type and ranges, readiness, the ammo left) are drawn by
`arm`. Orders the original makes on its stack (the queue's, an alarm's, a general one) keep its stack bytes in the
current and last orders when the tree takes them on in the same call: those ranges are carried to the port. An aimed
shot (any aim but -1) at a point with no target reads the target's class through address 0 in the original
(`0x0068c95f`; `attackChanceExact`'s FIX (A)): the test's point attacks are unaimed. Three things the new rounds
brought out in the test itself: a step's orders now have their stack bytes carried before the step's comparison
(`rethinkPath` → `clearCurTacOrder` → an eject order's general order); an alarm count past 10, which only the test
made (`triggerAlarm` stops at exactly 10, `0x006a72db`), let later causes walk on past the records (since MC1-193 the
port stops at 10 or more, a FIX (A), and `alarms_round` draws counts up to 10); and after `mover_world` the port's `MPlayer` is the test's `MultiPlayer` again
(`probe_mo_world` points it at a 4-byte marker, which a queued order's roster lookup read past). `test_control.py` runs the real
tree on the port's pilot; the original's pilot there is a block of the test's, so its tree is a stand-in doing what the
port's does to that pilot (checkAlarms, the brain's next time, and since MC1-193 `updateActions`' combat tree: its
next time, and its Assert on the pilot's missing unit, counted on the port's side).

## What part 3c ported: the combat and movement trees (MC1-193)

`updateActions` runs `combatDecisionTree` (`0x006a5000`) once the pilot's +0x3d4 time has come, then
`movementDecisionTree` (`0x006a5c70`) every time.

`combatDecisionTree`, answering 0 when the unit was told to fire, else -1:

1. Its next time: `CombatUpdateFrequency` (0.25) past now. An Assert on a pilot with no unit.
2. Unless the pilot has already said so (+0x1e58), whether one of the unit's ammo types is spent (`getNumAmmoTypes`,
   `getAmmoTypeTotal`).
3. The last target; the attack type (+0xf8 of a fight's order, else 1, or 3 when +0x1e38 is set), the aim (+0x104 of a
   fight's order, else -1) and, for an attack on a point (0x11), the attack orders' point.
4. Outside a fight's order, a target farther than the attack radius (+0x2bc) is dropped (`setLastTarget(0)`). With no
   target and no point attack, it stops (-1); a destroyed target, or a disabled one not kept (+0x1e30), stops it too.
5. With the debug flag (+0x1e44 bit 0): why it can't fire, printed through `debugPrint` (`0x006a81d0`: the ABL
   debugger's print, none without the debugger). The jump table at `0x006a5590` picks the line for +0x45c's -3 to 0.
6. The ammo radio message (0x24) once, outside attack type 3.
7. A unit that can fire with weapons worth firing (+0x45c above 0): the "firing" radio message (0x25) with a target,
   then each weapon whose cell (+0x3dc on) is above 0 is fired (`fireWeapon`, slot +0x328, with the target's set time,
   the attack type, aim and point); under attack type 3 only weapons with endless shots (9999). The answer is 0.
8. Under attack type 3, when no weapon fired with an answer of 0: if none of the weapons has endless shots and works,
   the "can't fire" message (0x1b), the target dropped and the order cleared.

`movementDecisionTree`, always answering 1:

1. A reroute time (+0x1db4) more than `MoveTimeOut` (30) old: the move orders cleared; a move or way-path order given
   more than `MoveTimeOut` ago is given up (radio 0x1a, the order cleared); alarm 15 raised with cause -10.
2. An elemental that can't jump (+0x8cc) whose path crosses a closed gate in its next two steps: its way path and
   paths emptied, the move reset (mode 1, timers -1), its global path dropped and its path request taken back.
3. A yield (+0x1dc4) that has run out: the next one `MoveYieldTime` (1.5) on; a new path (flags 0x201, kind 3) on a
   bridge tile whose area is closed, else three times in four (`RandomNumber(100) < 75`), and on a path that crosses a
   bridge only then or when `movingOverBlownBridge` says so.
4. On a long route with steps to go, the next path empty and no request waiting: the next leg asked for (1, kind 4).
5. Then only when its +0x3d8 time has come (next time `MovementUpdateFrequency`, 5, on). No order or 0xb: +0x1dbc 5
   with a target. With no goal (+0xda4 -1): a withdrawal (0x13) heads 1000 m away (`calcWithdrawGoal`); a fight's order
   heads for the target or the point (a ram, attack kind 2, straight at the target), stands without the pursue flag
   (+0x1df4), and else moves only when the goal is outside its fire range for the order (+0x100) by more than
   2 × metersPerWorldUnit × metersPerVertex either way, when the weapons can't reach (+0x45c -3), or when every weapon
   is ready and the unit can fire none (flags 8; or 0x400 for a vehicle following a unit); else, with weapons unlocked
   or too hot, it stands (+0x1dbc 5) when it has no path. A range freshly worked out (`calcOptimalRange` changed it,
   the unit's +0x1b8 older than the target's +0x1b4) moves it in any case. With a place as the goal (0): a path asked
   for once nothing holds it (no yield, jump, wait, path or request). With a unit as the goal: it follows when the unit
   has moved more than 50 from where it was, else, when that unit is its target, fights as above.

The weapon counts read the status cells as `calcWeaponsStatus` wrote them; past +0x46c they read 0 (docs/fixes.md).
`calcOptimalRange` is the unit's own (slot 0x2b8), its answer returned (MC1-194 removed the hook that stood in).

Tests: `test_mover_paths.py`'s `trees` rounds run `updateActions` (both trees) for one to eight turns with the clock
moving on, the current order (none, a move, a way path, 0xb, a withdrawal, an attack on a unit or a point, a ram)
given now or long ago, its attack type, kind, aim and range, the last target, the attack radius, the status
cells and count, the move goal (none, a place, a unit that moved or not), the timers, the long route's step, the debug
and pursue flags and the range times drawn; now and then the unit is put inside its fire band (its optimal range set
to the distance, give or take the band), a bridge is put under it or on its path's next steps (on tiles in an area:
on one in none the original reads before the area table, the FIX (A) above), the target is destroyed or disabled or
isn't a mover, and the unit's old range (+0x14c) is set to 0 or NaN now and then, so the real `calcOptimalRange`
(run on both sides) answers both unchanged and changed. A third
of the turns set up a fight in the band (a fight's order, pursuing, the movement time come, no goal or the target as
it stood). The unit's class is drawn each turn from 2, 3 and 8 (3 only with no refit partner: an order carried out for a
class 3 unit with one clears a ground vehicle's +0x8cc, `0x006c6061`, past a plain mover's bytes), and now and then
it is captured. The `decide` and `actions` rounds now run the real
trees too. A ram at a point with no target (the original reads the
target through 0 at `0x006a6060`) is sent on at `0x006a6099` in the original, as the port's FIX (A) goes on, and
counted. In all three rounds a plain test unit is never class 4 (the movement tree reads an elemental's +0x8cc,
past a plain mover's 0x8a0 bytes; a hook on the original fails the run if a plain mover reaches that read), so the class-4 blocks (`0x006a5d12` on, `0x006a61c7`, `0x006a65bb`) are reached only
with a real elemental: `test_warrior_bounds.cpp`'s gate test is the port's side of the first. A plain mover can always
fire (`canFireWeapons`), so the combat tree's "can't fire" line (`0x006a5284`) is reached only by an elemental in a
jump. The combat tree's lines for a destroyed target, or a disabled one not kept (`0x006a51c3` to
`0x006a525f`), are never reached: `getLastTarget`, just before, has already dropped such a target.

## Calls still to come (`warriorHooks`, `warrior.h`)

The pilot's calls into later parts are hooks, unset doing nothing (0, or none):

- `jumpLanded`: a unit's jump flag at +0x8b4 set and its appearance's jump at +0xec over (the mechs'). The real one is
  installed by `installGameHooks` (`ablgamereal.cpp`, MC1-225): +0x8b4 is `BattleMech::jumping`, `GroundVehicle::field8b4` or
  the bits of `Elemental::jumpGoal.z`; +0xec is `MechActor::jumping`. The other appearances (and the other classes' words)
  are shorter than that: read as 0 (docs/fixes.md). Its test, `pilot_hooks_jump_landed_reads_the_units_words`, follows the
  asm (0x006c6d8f), not the original run: nothing yet gives the original real units there.
- `getAttackerInfo`, `getAttackers` (`MechWarrior`, 0x006a30c0, 0x006a3100): the list at +0x128 (50 records of the attacker's
  id and the scenario time it last attacked) and its count at +0x2b8; against the original in `diff_attackers`.
- `activateMech` (`ablGameHooks`, `InterfaceObject::ActivateMech` `0x006d05a0`): a captured mech's part id told to the
  interface (status 0x15, class 2; hooked until the interface is ported);
- `addSalvageString` and `refreshWindow` (`tacticalMapHooks`, `TacticalMap::AddSalvageString` `0x00745830` and the
  tactical map window's redraw, vtable +0x40): the salvage list's text and window (hooked until the interface is
  ported);
- MPlayer's commanders' table (+0xc4, `networkCommanderMover`, for `getGroup`), read flat as the original reads it:
  commander × 12 + index, so a point pilot's index of 12 to 14 names the next commander's movers (MC1-152). The network game itself is the real `MultiPlayer`
  (`events.MPlayer`, `0x007a9e2c`): a network game when it is set, the server when its +0x2e8 is, and the roster's movers
  from its +0x64 table (`inNetworkGame`, `isNetworkServer`, `networkRosterMover`: `src/network/multplyr.cpp`);
- `addRadioChunk`, `Mover::addRadioChunk` `0x00687bb0`: the server sends a radio message on to the others.
- `objectAttacked`, `InterfaceObject::ObjectAttacked` `0x006d0ea0` on `theInterface`: the player's unit is under fire
  (`handleTargetOfWeaponFire`, the unit's part id);
- `addPilotKillStat`, `MultiPlayer::addPilotKillStat` `0x00605e70`: a network game's server counts a kill
  (`handleKilledTarget`: the unit and the kill's kind, 0 to 4 a mech by its class, 5 a vehicle, 6 an elemental).

The mission scripts' state built-ins (`ablxgame.cpp`) call `getLastTarget`, `setCurrentTarget`, `setMoveGoal`,
`getMovePath`, `getAlarmTriggers`, `radioMessage` and `TacticalOrder::getParamData` directly since MC1-106 (`docs/abl.md`,
"The pilots' state and orders"), as do the seven orders (`orderWait`, `orderMoveToPoint`, `orderMoveToObject`,
`orderPowerUp`, `orderPowerDown`, `orderAttackObject`, `orderWithdraw`) since MC1-138; the refit, repair, carrier and
elemental orders and a unit's group orders are still hooks.

Mover's and the contact code's calls into the pilot (`clearCurTacOrder`, `handleAlarm`, `getLastTarget`, the sensor
skill, `radioMessage`) now go straight to the port.

### The long-range map

`calcMovePath` and `movingOverBlownBridge` call the long-range map (`GlobalMap`, `docs/pathfinding.md`) on
`GlobalMoveMap` directly (MC1-101; hooks stood in for it until MC1-72 was merged):

| Call | The original's |
|---|---|
| the route | `GlobalMap::calcPath(startArea, goalArea, path)` `0x006bfef0` |
| a step's start | `GlobalMap::getDoorWorldPos(row, col, cell)` `0x006bf830` (the pilot passes -1, -1: the cell's position) |
| an area closed, its type | the area table, `GlobalMoveMap` +0x34: an area's closed flag (+0x19) and type (+0x08) |
| a door open | the door table, `GlobalMoveMap` +0x38: a door's open flag (+0x07) |
| a step's path | the unit's vtable +0x280, `Mover::calcMovePath`'s door overload `0x0068b110` (`docs/movers.md`); neither the mech nor the vehicle overrides it |

## calcMovePath

`calcMovePath(selectionIndex, moveParams, initPos)` finds the path to the pilot's move goal. The path goes in
`movePath[0]` when the unit is following none, else in `movePath[1]` (the next). It is one of three kinds:

- an escape path (move params bit 13);
- a short path, when the goal is within `SimpleMovePathRange` tiles, or when the team's long-range routes are off
  (`LongRangeMovementEnabled`), toward a point that far along the way. A short path not found falls to the long
  route when the team has them;
- otherwise a long-range route through the long-range map's areas, a step at a time. Each step's path runs to the
  door out of its area. The last step's path runs to the goal.

Its settings are the exe's defaults until `loadMoverGameSystem` (`0x00683e00`) reads `gamesys.fit`'s
`[Pathfinding]` block over them. The shipped file (in `MISSION.FST`) sets:

| Setting | Address | Exe's default | `gamesys.fit` | What it is |
|---|---|--:|--:|---|
| `SimpleMovePathRange` (`SimplePathTileRange`) | `0x0079482c` | 7 | 10 | the short path's reach, in tiles each way (and `PathFindMap`'s size, `2n + 1`) |
| `MoveMarginOfError[2]` | `0x00790e34` | 5.0, 10.0 | 3.0, 4.0 | [0] a path step's (the movers'), [1] the goal's: within it, the unit is there |
| `GroupMoveTrailLen[2]` (`GroupMoveTrailLength`) | `0x007932fc` | 0, 1 | 1, 3 | a group's trail: [0] steps taken off per [1] places in the selection |

**Quirk (kept):** the loader reads `GroupMoveTrailLength` twice (`docs/movers.md`, "gamesys.fit's mover settings"). The
differential tests use the exe's defaults, as the original's memory holds them.

Failing, it puts its answer in `LastMoveCalcErr` and raises alarm 0xf with it:

| Answer | Why |
|--:|---|
| -1 | no goal |
| -2 | the goal object is gone |
| -3 | the vehicle's `calcMoveGoal` failed (never: `Mover`'s always answers 0) |
| -4 | already there (within `MoveMarginOfError[1]`; a NaN distance counts as there), or a group's trail left no steps |
| -5 | no escape path, or no short path |
| -7 | no long-range route |
| -8 | a step's path wasn't found (-12 when the search gave up, its -999) |
| -11 | the door ahead is shut: the route is dropped and asked for again |
| -13 | no way from where the unit stands (no area under it, its area closed, or the route search failing): the goal goes back to the pilot as an alarm move order (`setAlarmTacOrder`) |

## vectorOffset

From a crossable start it answers that point with the ground's height. Otherwise it walks half-cell steps (from
`from` toward `to`, or back from `to` when reversed) through uncrossable cells, and answers a step past the first
crossable one. **Quirk (kept):** the cell tested is the one before the step. It stops once the walk covers the whole
distance (from `from` to `to`, heights included). FIX (A): it also stops at the first tile past the map's memory,
where the original read on past the map (`docs/fixes.md`).

## calcWithdrawGoal and the x87 NaN

`calcWithdrawGoal(range)` walks the unit away from the enemy along the enemy team's escape vector, half a cell at a
time, stopping at the map's edge, at a tile with no crossable cell, or once it has gone `range`. **Quirk (kept):** the
original's compares test one x87 flag (`test ah, 0x40` after the length's `fcomp`; `test ah, 1` in the walk), and a
NaN sets it too. A NaN length happens when a unit of the other side stands exactly on this one (0/0 in
`calcEscapeVector`). The original then counts the length as zero and answers the unit's own place. A NaN range walks
on. The port reads both as the original does (`!(len < 0 || len > 0)`, `!(gone >= range)`).

The same single-flag compares are kept in two more places:

- `setMoveGoal` (`0x006a3434`, `0x006a34cd`): a goal under -10 high is put on the ground, and so is one whose height
  is NaN (`test ah, 1`).
- `vectorOffset`: a NaN length isn't divided by (`0x006a560a`, `test ah, 0x40`); a NaN step answers `from`
  (`0x006a5655`), so a NaN or infinite x or y never reaches the walk; and a NaN distance walks on (`0x006a5743`,
  `test ah, 1`). The distance includes the heights, so a NaN height walks on to a crossable cell, past `to` if it
  must. The first of these can't change the answer on its own: a NaN length comes from a NaN step, which the
  second answers with `from` either way.

## Tactical orders

`clearCurTacOrder(set)` drops the current order. With `set` 0 the pilot stops: its move orders cleared and alarm 15
raised (cause -14). With `set` 1 it takes up the order below the one it was following (the alarm's falls to the
player's, the player's to the general one) and carries it out; a fight's order going counts one fewer pilot in combat
(`numWarriorsInCombat`, which the original asserts never goes below 0). Quirk (kept): following the general order, the
pilot "takes up" a blank order, not the general one. The paths it follows are kept and their steps dropped, its path
manager's request removed.

`setGeneralTacOrder` stores the general order; `setAlarmTacOrder` stores the alarm's only at the priority it holds
(+0xd70) or above.

The queue: `TacOrderQueue` (`0x007e4960`, 2000 places of 24 bytes: an id, a point, `pack`'s two words) is shared;
each pilot that asks (`enableTacOrderQueue`) gets 16 places from `TacOrderQueuePos`, none once fewer than 16 are left.
`peekQueuedTacOrder` unpacks the first into an order: 1 with no queue, 2 with nothing queued, else 0.
`removeQueuedTacOrder` takes the first out the same way and moves the rest down a place; the count is a signed byte,
so a count of 0x80 or more (negative) moves nothing and still counts one fewer. `executeTacOrderQueue` (its +0xd7c
flag set while anything is queued) hands the order taken out to `setPlayerTacOrder` as queued. `setPlayerTacOrder`
stores the player's order (+0x5a4, its flag +0x464), +0xd74 whether it came from the queue; one that didn't clears
the queue. `setCurTacOrder` makes an order the current and the last one, a fight's order (0x10, 0x11) counting one
more pilot in combat.

`runBrain` runs the pilot's brain (+0x388; none answers 0) with the brain's selection set: `IsUnitOrder` 0,
`CurGroup` its unit's group, `CurWarrior` the pilot, `CurObject` its unit and `CurObjectClass` the unit's class,
`CurContact` none; all six are cleared after, and the module's return value (+0x28) is the answer.
`updateActions` drops a captured unit's current order (`clearCurTacOrder(1, 0)`) and its target; otherwise it runs
the two decision trees.

`getParamData` gives the brain an order as numbers: its time, then its code, origin, whether it's a unit's order, its
target's part id, the target's class, 0, +0x124; a move (2, 10) adds its run flag, +0xec and the first way point
(truncated, `_ftol`), a code 3 order its run flag, +0xec and +0xe8, an attack (0x10) adds the run flag, +0xf8, its kind,
range, +0x104 and two flags.

## The orders

Each order builds its `TacticalOrder` where the original does, on its stack: `init()`, then `init(origin, code,
unitOrder)`, its own fields, and a question to `TacticalOrder::status` (part 2c). An answer of 1 means
the order is refused: nothing else happens and the order answers 1. Otherwise it acts, and a player's order (origin 1)
is kept as the general order (`setGeneralTacOrder`); the move, way path and jump orders keep it only when given now
and `status` said 0.
The order's fields `init(origin, code, unitOrder)` leaves alone (way points 2 to 15, the run flags after the first,
the pad at +0x12a, `pack`'s words) are zeros in the port and the stack's old bytes in the original (FIX (A), as for
the alarm order `calcMovePath` builds). Codes and what each does:

| Order | Code | What it does |
|---|---|---|
| `orderWait` | 1 | Until `seconds` from now (+0x08, `fild`/`fadd` in double). Its moves and attack are cleared and a player's order kept *before* `status` is asked, whatever it answers (quirk, kept). `clearTarget` lets go of the target. |
| `orderStop` | 0xb | Origin 0: the queue, moves, attack and target cleared. |
| `orderMoveToPoint` | 2 | The goal in way point 1. Flags: 1 run (+0xd8 and the move orders' `running`), 2 (+0xec), 8 (+0xf0), 0x40 (+0xf4 and the path request's 0x2000). The old goal and way path dropped, the new goal set, the reroute time now; given now, the attack is cleared. The path manager is asked for a path (0x101, at priority 255, init position 0xf), with 0x1000 (at once) for a player's own order to a unit that leads its group or has none. |
| `orderMoveToObject` | 3 | No object: 1. Its place is the goal (`setMoveGoal` with its part id), and `goalTargetPos`. Flag 4 (+0xe8) asks the path with 0x101, else 0x100; init position 0xc. |
| `orderJumpToPoint`, `orderJumpToObject` | 4 | Only within the unit's jump range (`getJumpRange`, a NaN distance passes) and, for a mech, onto a cell it can stand in. Not onto a unit or building of its own team. Given now, its moves and attack are cleared. Always answers 1. |
| `orderTraversePath`, `orderPatrolPath` | 6, 7 | The way path (0xcc bytes) copied whole over the order's +0x1c; the goal its first point, the way path set (patrol: round and round), the path asked for (init position 0xd, 0xe). Traverse's flag 8: +0xf0. |
| `orderPowerUp` | 0xc | Only a unit shut down (status 5); it starts up if it can (`canPowerUp`). An alarm's (origin 2, `Mover::setAwake`) is kept as the alarm order at priority 255. |
| `orderPowerDown` | 0xd | Not a unit shut down or shutting down (status 5, 4); it shuts down. |
| `orderAttackObject` | 0x10 | No target, or a unit with no weapons not ramming (method 2): the attack cleared, 1. Ramming fires at range -3. Flag 0x10 pursues (`orderMoveToObject` with flag 4 added), else its moves are cleared; 0x20 keeps at a disabled target. The fire range set, the target and its time, `field1e0c` 1, the last target set. Answers 0. |
| `orderAttackPoint` | 0x11 | At a point (+0x110), no target (`attackOrders.field1c` -1). Flag 0x10 moves there (`orderMoveToPoint`). Answers 0. |
| `orderWithdraw` | 0x13 | `status` isn't asked. A run to `calcWithdrawGoal(1000)` (`orderMoveToPoint`, its answer) and the unit may then leave by the map's edge (`checkMapEdge`). The goal given is only kept in the order; the current order's code becomes 0x13. |
| `orderEject` | 0xf | `status` isn't asked: the unit ejects (`handleEjection`). Quirk (kept): its assert text is `orderWithdraw`'s. |

`orderUseSpeed` sets the move speed and asks the unit for the sprite state and speed percent it moves at
(`calcSpriteSpeed`). `orderUseFireRange` keeps the unit's fire range for a range code (+0x1e14), `orderUseFireOdds`
the odds it fires at, 20 to 80 (+0x1e18).

The attack orders print three lines to the "Game System" debug window (`GameSystemWindow` `0x0080a81c`, made only by
the debugger, so never in play): the pilot's name, its longest-range weapon and that weapon's long range, and its
optimal range. As the original prints them, a pilot with no name prints as "(null)", and a weapon whose name fills
all 30 letters runs on into its abbreviation (the table leaves the name no room for its end).

## Carrying an order out

`execute(pilot, message)` gives the pilot the order (`clearCurTacOrder` takes up the order below the one it drops
through it) and hands back the radio message the pilot says (-1 none); `status(pilot)` answers 1 when the order is
done, 0 while it is under way. Both read the order's own fields, as the order functions (part 2b) filled them.

`execute` first ends any refit under way: the unit's partner lets go of it (+0x7cc for a unit of class 2, 3, 4 or 8,
a repair bay's +0x134 for class 0x1b) and it of its partner. Then, by code:

| Code | `execute` | `status` |
|---|---|---|
| 1 wait | nothing | done once the game time is past its time (+0x08) |
| 2 move to a point | when its delay (+0x08, -1 none) has come: `orderMoveToPoint` with the order's flags (1 +0xd8, 2 +0xec, 8 +0xf0, 0x40 +0xf4) and selection index (+0x124) | a delay whose time has come is carried out first; done within the move margin of its goal (8 meters with a move queued next), and then with +0xec set it turns into a wait (code 1) instead |
| 3 move to a unit | `orderMoveToObject` (flags 1, 4 +0xe8, 8) | done near the target (the move margin) and, with +0xe8 set, facing it within the unit's fire arc |
| 4, 5 jump | when its delay has come: `orderJumpToPoint`, `orderJumpToObject` (5 with no target: answers 1 at once); a refused jump says message 2 | 4: done when +0x128 is 3; 5: done when the unit's jump is over (`jumpLanded`) |
| 6, 7 way paths | `orderTraversePath` (flag 8 +0xf0), `orderPatrolPath`, the way path the order's own from +0x1c; message 0 | 6: done when +0x128 is 2; 7: never |
| 0xa | sets +0xf8 1, the kind 0, +0x108 1, the range -1; message 0 | never done |
| 0xb stop | `orderStop`; message 3 | done |
| 0xc, 0xd power | message 0x10; when the time has come, `orderPowerUp`, `orderPowerDown` | as `execute`'s delay, then 0xc done when the unit's status is 0, 0xd never |
| 0xf eject | `orderEject` | done |
| 0x10 attack a unit | message 0x1b; an elemental riding a carrier is aimed at through its carrier (an elemental's +0x8d4); `calcOptimalRange`; +0x120 the target's class, +0x10c whether it is disabled; a target not destroyed is attacked (`orderAttackObject`, flags 0x20 disabled, 0x10 +0x108) and the message says how (below). No target: as 0x11 | no target, or the target destroyed: done; an elemental riding a carrier is looked at through its carrier (the order's target becomes the carrier); not disabled: under way; disabled: done unless +0x10c |
| 0x11 attack a point | message 0x1b; the last target let go, `calcOptimalRange` with none, `orderAttackPoint` at +0x110; given: message 5 with a fire range (not -1 or -4), else -1 with +0x108, else 6 | never done |
| 0x12 | `orderWait` with no time; message 3 | never done |
| 0x13 withdraw | `orderWithdraw` to way point 1 | never done |
| 8, 9, 0xe, 0x14 | nothing | 8, 9: done; 0xe never; 0x14 never (it measures the distance to way point 1 and drops it) |

An attack on a unit says, once given: 7 ramming (kind 2), 8 kind 1, 5 with a fire range, 9 with +0x104 not -1, 6
without +0x108, else 4. A refused attack keeps 0x1b, and `execute` answers the order's answer (-1 when it never got
that far).

Last, a pilot's own order (origin 0) raises alarm 14 with the order's code; any other order's message is dropped
(-1). Every order but a withdrawal clears the unit's off-map flag (`checkMapEdge`), unless the unit is destroyed.
`execute`'s early returns (a delay not yet come, a jump to no target) skip both.

The comparisons follow the x87's: a distance or facing that is NaN counts as at the goal or within the arc, a delay
that is NaN as none.

FIX (A): a pilot with no unit has nothing to measure from: `execute` skips the refit and the off-map flag, `status`
answers done for the moves (codes 2 and 3) and under way for the jump (5) and code 0x14 (the original reads the unit through address 0, which play never
does), and codes 0x10 and 0x11 work out no fire range (the original calls the unit's `calcOptimalRange` through 0).
An attack on an elemental riding a carrier aims at the carrier (the elemental's +0x8d4): `inTransport` is true only
with a carrier, so the original's carrier is never none for it; the port's guard for none can't be reached by a real
elemental.

### Capture, refit and carrying (codes 0x15 to 0x19, MC1-108)

| Code | `execute` | `status` |
|---|---|---|
| 0x15 capture | a move to the target with the order's flags; refused (message 0xb, the order dropped) for a target something blocks the capture of, or a prison with no vehicle with seats | blocked: done, message 0xb. Within 30 meters of a target that is capturable: a mech takes the unit's first seated pilot (it wakes, and the interface activates it: hooked; not on a bridge); a vehicle is captured (salvage listed, message 0xd; not on a bridge); a building or repair bay is captured, takes the unit's side and commander, lists its salvage, and a prison hands its prisoners to the seats (message 0xc) |
| 0x16 refit by a vehicle | the target is a mech that needs a refit and the unit a refit vehicle with points and no partner: a move to the mech, the two named as each other's partner (message 0xe); else the order is dropped | state 1: within `RefitRange` of the mech; 2: the mech powers down and waits three seconds; 3: `DoRefit` each round with the vehicle's points (`burnRefitPoints`), the mech powers up when done; 4: the partners let go. Asserts if the partners don't point at each other |
| 0x17 refit in a bay | the target is a repair bay with points and no unit in it, a mech bay for a mech or the other for a vehicle: a move to the tile below the bay's middle (message 0xe), the unit and bay named as partners | the same states, the bay's points burned; the unit walks out below the bay at the end |
| 0x18 load | an elemental's order to a vehicle that can carry: the carrier's pilot is told to come (flags 4, message 0x27) | states 1 to 3: the carrier and the group come within 200 meters, wait three seconds, then each elemental rides: its carrier is set and the first free slot of the carrier's ten holds it |
| 0x19 unload | the carrier's first elemental says message 0x26 (not sent on); five seconds are set | five seconds on, the carried are set down around the carrier, `cos ± sin` of a step of 72 degrees each (below), their carrier let go |

The original's unload positions are `cos + sin` and `cos - sin`, not `cos` and `sin`: the riders land on two
diagonals, not a circle. Kept (`docs/discoveries.md`).

`DoRefit(unit, points, used, ammoOnly)` takes a third of `RefitAmount` as the round's share, spreads it over the
locations that are short (armor at `RefitCostArray` row 0's cost, structure at row 1's, a mech's destroyed arms,
locations 4 and 5, skipped), then loads ammo at row 2's cost; `used` is what it took, to the nearest quarter (a little taken counts as a quarter). A
location whose state changes works out the mech's leg (6, 7) or torso (1) status again. For the local player's unit
(`localMoverId` not -1): given no points, Betty says sample 0x15 (and the answer is 1); when the unit needs no more,
the pilot radios 0xf and Betty says sample 0x14. The answer is 1 once the unit needs nothing more, else 0.

FIX (A), in this part: a pilot with no unit or a target that isn't there is done (the original reads them through
address 0); a vehicle that isn't a ground vehicle has no refit flag to set; a group past its table is cut to it; the capture's seats are
capped at the four the array holds; a mech with no pilot is not told to power down or up; a
carrier with no pilot is not told; `DoRefit`'s pilot message is skipped with no pilot, and its destroyed-location test
stays inside the body list; a captured object's bridge test with no map or no object record says it's on a bridge
(not captured); no tactical map, no salvage list. All in `docs/fixes.md`.

## Packing an order

`pack` writes an order as two words for the network (+0x130, +0x134); `unpack` reads them back. Word 1, from the low
bit: the code (5 bits; an "object or place" order, 0xa, with no target is sent as 0x1f), the origin (2), the unit
flag (1), the group's 12 bits, the point's index (4), +0xf8 (2), the attack kind (2), then +0x104 + 2 in the top 4.
Word 2: the attack range + 4 (3 bits), five flags, the run flag, then the target, shifted up one: a place is its
cell (row << 10 | column), a unit its roster index << 2, a building or other object its part id split into the map's
blocks with a type in the low 2 bits. Which the code takes is the original's jump table (`0x006c5f28`): a place for
2 and 4; an object for 3, 5, 0x10, 0x15 to 0x17; either for 0xa; 0x11's point (+0x110, its height from the ground when
unpacked); nothing for the rest. FIX (A): `pack` of an object order with no target sends none (the original read the
null's class). The unpacked shifts are arithmetic, as the original's. `getGroup` lists the commander's movers whose
bits are set (in a network game only); a point index of 15 is none.

## Way points past the fifteenth

`initWayPath` with a longer list reports it (Fatal, " Way Path Too Long "), skips the sixteenth and goes on writing
the 17th on, 12 bytes each, past the 15 places. `addWayPoint` at 15 reports it and writes the sixteenth anyway. The
original's writes run over the run flags, the target and the order's later fields, then past the order. The port
keeps each store that lands before the target (+0x11c), a word at a time as the original writes them, where its
fields sit where the original's do; FIX (A): from the target on, nothing (a way point's bits taken as a pointer
would only crash; `tests/test_warrior_bounds.cpp`).

## Alarms

A pilot has 17 alarms (+0xa84, 0x2c each), numbered by their callers: 6 the unit incapacitated, 7 destroyed, 8
withdrawn, 15 a move that can't go on (the cause its error, such as -11 a door shut, -13 no way there, -14 stopped). Each
keeps the first 10 causes in a round (`triggerAlarm`, -1 once full); `getAlarmTriggers` copies them out and
`clearAlarm` empties them. `handleAlarm` lets an awake pilot handle its unit's fate first (6: the pilot ejects when
the cause is 0, 1 or 0x42, its orders dropped and its target let go; 8: the pilot marks itself withdrawn, +0x34 = 2),
then runs the brain's function for the alarm (+0x388's table) with the ABL's globals set, except on a network game's
clients. `CurAlarm` stays set after, as in the original. FIX (A): with no vehicle it handles nothing (the original
asserted, then called through 0).

`calcMovePath`'s -13 gives the pilot an alarm order to move to the goal (`setAlarmTacOrder`, priority 255) and raises
alarm 15. The -11 case (a door shut) raises it with the error read back from `LastMoveCalcErr`, as the original does. The original's order is a local
only partly set by its two `init`s: way points 2 to 15, their run flags (+0xd9..+0xe7) and `pack`'s words (+0x130,
+0x134) held the stack's old bytes and were copied into the pilot's alarm order. The pad (+0x12a, +0x12b) held old
bytes too, but the order's `operator=` (`0x006a6b50`) skips it, so they never reached the pilot. FIX (A): the port's are zeros (nothing reads them before the
order is set again; the test carries the original's over).

Each round (a unit's update, through its pilot's thinking) `checkAlarms` goes through the 17 alarms in order.
For each raised since the last round (its count over 0) it runs the pilot's own handler, then the brain's function
for it (not on a network game's client, and only with a brain and a function), then empties the count. While it
runs, with a brain, the ABL's globals are the pilot's (`IsUnitOrder` 0, `CurGroup`, `CurObject` its unit,
`CurObjectClass` the unit's class, `CurWarrior`, `CurContact` none, `CurAlarm` the alarm); after, they are cleared,
all but `CurAlarm`. FIX (A): with no unit, `CurObjectClass` is 0 (the original read the class through 0).

The handlers, by alarm (the first cause is the alarm's first trigger):

| Alarm | Handler | What it does |
|---|---|---|
| 0 | `handleTargetOfWeaponFire` | tells the interface its unit is under fire (`objectAttacked`) |
| 1 | `handleHitByWeaponFire` | radio message 0x17, sent on in a network game, when the first cause is set |
| 2, 4, 5, 13, 16 | (empty) | nothing |
| 3 | `handleUnitMateDeath` | nothing; answers 0 when the dead mate is its own unit or a unit of that part id exists, else -1 |
| 6, 7, 8 | the unit's fate | as `handleAlarm` (6 and 7 with cause 0) |
| 9 | `handleMoraleBreak` | the alarm order 0x13, withdraw (origin 2), at priority 10 |
| 10 | `handleCollision` | looks up what it hit, and does nothing with it |
| 11 | (none) | the collision alert: `checkAlarms` has no case for it, so `handleCollisionAlert` is never called |
| 12 | `handleKilledTarget` | the kill counted (below) |
| 14 | `handlePlayerOrder` | a shut-down unit (status 5) powers up (`orderPowerUp(0, 2)`), unless its order is already that (0xd) |
| 15 | `handleNoMovePath` | with no path for its order 0x17, the order is dropped (`clearCurTacOrder(1)`) and it radios 0x1a |

`handleKilledTarget` finds the target by its part id (alarm 12's first cause); none, nothing happens. By the
target's class (a jump table over classes 2 to 0x1e): a mech (2) counts in the pilot's kills by its weight class
(+0xb0 + 8 × `getMechClass`, 0 to 4) and earns `KillSkill[class]`, radio 0x13; a vehicle (3, and 0x1e: the table's
last entry) counts at +0xd8 and earns `KillSkill[4]`, radio 0x12; an elemental (4) counts at +0xe0 and earns
`KillSkill[5]`, radio 0x11; anything else counts nowhere and earns 10, radio 0x11. A target whose side
(`getAlignment`) is within 1 of the pilot's (+0x68) earns a tenth. The points go to the gunnery skill's points
(+0x110), added in the x87's double precision and stored as a float. A network game's server counts a kill of a
kind (`addPilotKillStat`). `KillSkill` (six floats, Mover.obj's) is `loadMoverGameSystem`'s `KillSkillValues`, ported
(MC1-114) but called by nothing yet (`Scenario::init` is not ported): the table stays 0 as the program leaves it, so a kill of a mech, vehicle or
elemental adds 0 skill (anything else still adds 10, or 1). FIX (A): with no `objectList`, nothing is found
(`handleCollision` and `handleKilledTarget`; the original called through 0), and with no unit `handleUnitMateDeath`
has none to match (it read the part id through 0).

## The brain's settings

`loadBrainParameters(file, index)` (`Scenario::init`, for each of the mission's pilots, from a brain parameter file)
reads block `Warrior<index>`: `NumCells` memory cells, each its own block `Warrior<index>Cell<i>` (`Cell`, `MemType`
0 a long or 1 a float, else it stops with 0x29a, and `Value`), stored at +0x2c0 + Cell × 4; then `NumStaticVars`
statics, each block `Warrior<index>Static<i>` (`type` 0 an integer, 1 a real, 2 an integer array, 3 a real array,
else 0x29b; `Name`; `Value`, or `NumValues` and `Values`), each set in the brain's module (a name it lacks or of
another type is skipped). A FIT error stops it with that error; what came before stays. With no brain it reports
`Fatal` (" Warrior.loadBrainParameters: NULL brain ").

The cells are the ABL's memory cells (`getintegermemory`/`setintegermemory` read the same words): the 50 at +0x2c0
are the brain's own, and a Cell past them lands on the pilot's other fields (50 is the brain itself, 51 to 67 the
alarms' functions). Kept while the word stays in the pilot's run of plain data, +0x068 to +0x46c, which the port
lays out byte for byte as the original (Cells -150 to 106). The address wraps in 32 bits as the original's
(`[pilot + 4*Cell + 0x2c0]`), so Cell 0x40000003 is cell 3. The brain is read again for each static, so a cell
written to 50 sends the statics after it to that module.

An array's `NumValues` goes to the `Values` reader unsigned, so a line longer than it fails (`FIT_TOO_MANY`), but a
negative count reads any line; the module's set then answers no for a name it lacks or one not static (and loading
goes on).

FIX (A): a Cell outside that run isn't stored (the original wrote over the pilot's pointers, and past the pilot);
with no brain (the `Fatal` returned) no static is set (the original called through 0); the reader takes at most
1024 values, the original's stack arrays (it read a longer line on past them); a static array the brain has is not
set from a negative count (the original copied with it as a huge count), and from one past 1024 gets 1024 values;
values the `Values` line doesn't give are 0 (the original's are its stack's old bytes, often an earlier array's). No file on the disc has brain parameters (none of
`MISSION.FST`'s 2,144 files has `NumCells` or `NumStaticVars`), so none of this comes up in the campaigns.

## The mission log

`missionLog(file, indent)` writes the pilot's name line (`"MechWarrior: %s"`, indented two spaces a level), then
loops forever: each time it writes the next line's indent and makes the line `"%s: %04d/04%d"` (the first skill's
name, +0x90 and +0x70: a typo for `%04d/%04d`) without writing it. Nothing calls it. FIX (A): the line is cut to its
80 bytes (a long name ran past the original's stack buffer).

## The target

`setLastTarget` counts the pilot's unit as one of its target's attackers (and one fewer of the old one's) when the
unit is the player's (`localMoverId` 0 or more), and notes whether the target was on the pilot's side.
`getLastTarget` lets the target go when it is destroyed, disabled (unless told to keep it) or on the pilot's side
(unless it was when set); letting go ends a fight's order (`clearCurTacOrder(1)`).

## Rank

`calcRank`: the four skills' weighted mean (`SkillWeightings`, all 1) against `WarriorRankScale` (60, 75, 85, 999):
the first step the mean is under. Quirk (kept): a mean at or over 999 leaves the rank as it was; a NaN one (weights
all 0) is rank 0.

## The radio

`radioMessage(message, send)` plays the pilot's message (`Radio::playMessage`) when the player commands its unit, the
pilot is well (+0x34 0), the game has started and there is a radio. On the other side's units, a network game's
server sends it on instead (`addRadioChunk`, with `send` set). 0x14 (a contact) is said at most every 15 seconds, 0x17
every 20, 0x22 and 0x23 once. Messages 11 to 13, 15, 17 to 25 and 28 to 37 (and the negative ones, past the table's
unsigned test) aren't said again within 10 seconds of the same one. The original also prints "Radio Message %d" into
a buffer nothing reads. A unit with no pilot whose sensors find something radios nothing (FIX (A): the original's
`updateScan` called through 0).

## The pilots' list

`MechWarriorManager` keeps the pilots by index. The original's list (in `systemHeap`, 4-byte entries) holds each
pilot's block. The port keeps that list for the heap's sake, and a second list of its own beside it with the pilots
themselves. FIX (A): with no room for the list the manager is left empty; an index outside it reads none and writes
nothing.

## Units and their pilots' paths

`Mover::updatePathLock` asks its pilot for its path (`getMovePath`) and throws the answer away. The call still
matters: when the path the unit is following is finished, `getMovePath` moves on to the next one. The port had
skipped the call (MC1-88, before the pilots were ported); MC1-96 restored it.

`MovePathManager` (`docs/pathfinding.md`) now reads its pilots' fields directly. A request record keeps its pilot's
block address (`_PathQueueRec.pilotBlock`) for the original's layout: a free record can outlive its pilot, and
storing the manager in the original's layout read the freed pilot through the old pointer.

## The weapon hit queue (`multplyr`, MC1-108)

A network game's `MultiPlayer` (`src/network/multplyr.h`) queues the hit messages a unit's refit sends. The rest of
`MultiPlayer` is the network story's.

| Field | Offset | Meaning |
|---|---|---|
| `weaponHitChunks` | +0x43c | each one's packed word |

## Fixes

Each is a row in `docs/fixes.md` and guarded in `tests/test_warrior_bounds.cpp` (under ASan too), except `heapCopy`
(a name or file copied with no room), which is reached only from `init(file)` and checked by reading the code.

## Tests

- `tests/differential/test_mover.py` and `test_mover_paths.py`: the units' pilots are real `MechWarrior`s, made and
  init'd on both sides and compared field by field. `test_mover_paths` steps through `calcMovePath` (every answer
  but -3 reached), every other ported pilot function and the manager, in worlds with a MoveMap and the long-range
  mission's own long-range map read from its `.gmm` on both sides, its areas closed and doors opened at random;
  a route's next steps are walked at once after a fresh one (`tests/differential/warrior.py`,
  `tests/probe_warrior.cpp`).
- `tests/differential/test_move.py` and `test_movemap.py`: the path manager with real pilots. `diff_move`'s units are
  stand-ins with no vehicle, so its pilots never reach `calcMovePath` (the original's is stubbed to fail if they do);
  `diff_mover_paths` covers it.
- Part 2a's functions in `test_mover_paths`: each of `TacticalOrder`'s ported functions on the pilot's five orders,
  with their fields at random (the codes `getParamData` and `pack` read more of weighted up), and the queue, alarm,
  target, rank and radio calls, compared field by field. `calcMovePath`'s -11 and -13 run the real `triggerAlarm`
  and `setAlarmTacOrder` on both sides. `handleAlarm` runs with no brain function set: its ABL call isn't covered
  until the brains are ported.
- `test_mover.py`'s units get the real `handleAlarm` and `getLastTarget`. Disabling a unit whose pilot has no
  vehicle is skipped there: the original's `handleAlarm` calls through address 0 (the bounds test covers it).
- `test_teams.py`'s units have real pilots, so a scan's report is the real `radioMessage`. Most pilots get a radio,
  a vehicle (its local id: under home command or not) and the times they last spoke (around 15 and 20 seconds ago),
  and what each last said (+0x40 to +0x58) is compared after every step. A unit with no pilot whose
  scan finds something radios through address 0 in the original; the harness stubs that one call (only with no
  pilot) and the port says nothing.
- Part 2b's orders in `test_mover_paths` (`orders_call`): each order, its setters and the three empty orbit
  functions on both sides, their arguments and flags at random, `TacticalOrder::status` running for real since part
  2c (before, it was stubbed and answered at random). The bytes the original's kept orders hold from its stack are copied
  to the port's after each call. Half the jumps aim at the unit's own place (a plain unit's jump range is 0), so
  they get past the range check. The test prints how often each order ran.
  Not seen there: `orderEject`'s `handleEjection` (a plain unit's does nothing; the mechs' and vehicles' come with
  them). `test_mover.py`'s `setAwake` runs the real `orderPowerUp` (an alarm's, kept as the alarm order), but not for
  a unit whose pilot has no vehicle: the original's reads through 0 (the bounds test covers it).
- `test_mover_paths` compares systemHeap byte for byte, the move map's start and goal points (+0x34, +0x48)
  included. A long route's step starts at a door's cell on the ground (`GlobalMap::getDoorWorldPos`,
  `getTerrainElevation`); one world's door height came out 154.00008 in the port against 154.00015 in the original,
  until the height lookups' plane stored its normal as a float where the original does (`docs/terrain.md`, "Heights,
  slopes and facing"; MC1-99's review).
- Part 3a in `test_mover_paths` (MC1-152): `setCurTacOrder` (a fight's code now and then, the combat count at
  random), `setPlayerTacOrder` (queued or not), the attack params' copy between any two of the five orders,
  `removeQueuedTacOrder` and `executeTacOrderQueue` on a queue filled on both sides (0 to 16 orders and the place
  after them, a negative count now and then, the last pilot's places now and then), `runBrain` with no brain and
  `updateActions` (the unit captured or not, the combat tree's time past, now, to come or NaN) with both decision trees
  stood in on both sides (logged 63 and 64). Every basic block of the seven is reached (the test fails otherwise)
  but `runBrain`'s with a brain, which `test_abl_run.py` runs: every other tick a brain runs through `runBrain` on a
  pilot of the test's, the selection globals compared at each built-in and after. The bytes `executeTacOrderQueue`'s
  order leaves are carried to the port's player order, and since then `clearCurTacOrder`'s too (the order it takes
  up can be the player's).
- Part 2c in `test_mover_paths` (`carry_call`): `execute` or `status` on one of the pilot's five orders, its code 1
  to 0x14 and every field the two read at random (delays past, now and to come, the way path's points and flags, the
  attack's kind, range and flags, a target or none), compared with `execute`'s message, the pilot, the log and
  systemHeap. `execute` sometimes runs with a refit partner. The original's read past a plain unit's 0x8a0 bytes
  (the jump flag at +0x8b4) is handed to the port's hook as the test reads it. The test's units are classes 4, 8 and
  9 on Mover's vtable, so the refit's end for classes 3 and 0x1b and `execute` 0x10's carrier branch aren't driven
  there: `test_refit.py` drives them (below).
  The real `calcOptimalRange` runs on both sides. `Mover::playMessage` is called on a unit with a pilot
  or none. The test prints each code's answers. `execute` and `status` also run for real inside every other step
  (`clearCurTacOrder`, the orders), so each test pilot drives a unit as in play, and the original's stack bytes in
  its kept orders are copied to the port's after every step.
- Part 2d in `test_mover_paths` (`alarms_round`): alarms raised at random (their counts, and first causes that are
  the units' part ids, the pilot's own unit, none or unknown ids), then `checkAlarms` or one alarm's handler on both
  sides, in a network game (server or client) now and then. The pilot's side and gunnery points, `KillSkill`, the
  unit's status and its order's code (0x17, 0xd...) at random; the killed target a unit made a mech (its tonnage
  across the weight classes), vehicle, elemental, class 0x1e or another class for the call. The brain is set or
  not, its functions none: the ABL's selection (`IsUnitOrder`, `CurGroup`, `CurObject`, `CurObjectClass`,
  `CurWarrior`, `CurContact`, `CurAlarm`) is set at random before and compared after. The original's world has an
  `objectList` (a list with no objects), so the port's gets one for the call too. The test prints each handler's
  count and the kinds of kill. The brain's functions running is the next bullet's.
- `loadBrainParameters` in `tests/differential/test_abl_run_cases.py` (cases `brain_parameters` and
  `brain_parameters_no_brain`): a pilot whose brain is the case's compiled module reads hand-written files on both
  sides (cells inside and past the 50, statics of each kind, names the module lacks or of the wrong type, each way
  it stops: no block, a count missing, an unknown `MemType` or `type`, a value missing, an array longer than its
  `NumValues`, no brain; Cells that wrap in 32 bits, negative `NumValues`, cell 50 naming a second instance of the
  module before statics), then the module runs on what was set; the answer, the pilot's plain data and the ABL's
  heaps are compared. Case `check_alarms`: `checkAlarms` on a pilot whose brain is the module, with real alarm
  functions (each folds its number into a static, so the order shows), alarms set off with and without functions,
  out of a network game, on its server and on a client (no function runs); its unit a zeroed stand-in and alarms
  whose handlers need no world. The answer, `CurAlarm`, the counts after and the heaps are compared.
- Until MC1-104, `test_mover.py` and `test_mover_paths.py` compared the pilots only through `Teams.compare_pilots`
  (what each last said): it hid `warrior.py`'s compare of every pilot whole in the class order. `Movers` now runs
  both after every step.
- Part 2e (MC1-108), three tests against the original x86 (`tests/differential/`):
  - `test_refit.py` (`diff_refit`): the pilots' world with kinded movers (mechs, ground vehicles, elementals, each with
    the tail fields the orders read), buildings and repair bays on the object map, the Refit globals and the tactical
    map's salvage list at random. Each step runs `execute` or `status` for one of codes 0x15 to 0x19 and 0x10
    (an elemental in a carrier) on a unit and targets of the right classes, with the partners pointing at each other,
    at none or half; a capture is often stood beside its target. The real `calcOptimalRange`, `AddSalvage` and the
    leaf functions run on both sides; `ActivateMech` and `AddSalvageString` are stood in the same on both
    sides and counted. Compared after each step: the answer and message, every mover and building image and tail,
    bodies, armor and ammo, the salvage list and its hooks' calls, the logs and the heaps. It prints which of the
    functions it reached. States the original does not survive (a null target, a unit with no pilot, a target with no
    object record, a wrong class) are the bounds tests'.
  - `test_refit_direct.py` (`diff_refit_direct`): `DoRefit` called directly on a mover with its parts and the points,
    `used` and `ammoOnly` at random (so a mech's legs and torso mend: `calcLegStatus`, `calcTorsoStatus`), and
    `AddSalvage` with the list empty, short, holding the object, and full. Its mechs have 8 locations, as `Mech::init`
    makes them, and most get a sensor slot in their inventory; about a third of the mechs added are added without
    one, and those must print no sensor line (MC1-327, `probe_rf_tmap_lines`). Both are reached every run, and the
    run is clean under the address sanitizer.
  - `test_multiplayer_hits.py` (`diff_multiplayer_hits`): both `MultiPlayer::addWeaponHitChunk` forms on queues of
    0 to 0x3ff words (a full queue is the bounds test's: the original goes on writing past it).
- Part 2f (MC1-116): `test_refit.py` also gives each of the five orders on both sides (`orders_step`): a unit of any
  kind and a target of any kind (or none) with random sides, flags and origins, and the order's answer, the pilot's
  orders and everything else compared as after `execute`. The capture's blocker gate is reached there: both mech lists are filled with some of the units (their +0x119 at random, the capture range at random) for a capture. `warrior_get_fixed_by_a_repair_vehicle` checks the
  bay gates for a repair vehicle, which the original's world cannot give an ECM tracker.
- `tests/test_warrior_bounds.cpp` and `tests/test_teams_bounds.cpp`: the FIX (A) cases.
