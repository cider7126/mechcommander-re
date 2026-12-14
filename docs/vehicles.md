# Ground vehicles

`GroundVehicle` (`src/Object/gvehicl.h`, the original's `gvehicl.cpp`) is the vehicles' own class, class 3, a `Mover`
(`docs/movers.md`) with the tail below. Ported so far: making one, its profile, its control, its combat value, its
crew and the refit calls (MC1-108, MC1-118), its movement (MC1-119), its collisions, mines, crash avoidance and
network paths (MC1-120), its turn, drawing and status window (MC1-121); firing is a later story. The type
(`GroundVehicleType`) is in `docs/objects.md`.

## The object

| Class | Size | Heap | What |
|---|--:|---|---|
| `GroundVehicle` | 0x948 | `objectCache` | class 3 (+0x4), vtable `0x0077e208`, a `Mover` and from +0x8a0: +0x8a0, +0x8a4 (1), +0x8a8 (1), the turret's rotation (+0x8ac), +0x8b0, +0x8b4 and +0x8b8 (written with the appearance's class), the status window (+0x8bc), its smoke (+0x8c0), +0x8c4 (set for a captured vehicle), whether it refits (+0x8c8), 1 while it refits a unit (+0x8cc), its type's MineSweeper (+0x8d0), +0x8d4 (-1), laying mines (+0x8d8), its type's MinesToLay (+0x8dc), +0x8e0 and +0x8e4 (-1), whether it can carry elementals (+0x8e8), the ten it carries (+0x8ec), four seated pilots (+0x914), how many seats (+0x924), the crew's name (+0x928, `systemHeap`), NotMineYet (+0x92c), the marine `createVehiclePilot` made (+0x930), +0x934, the profile's BattleRating (+0x938, -1 none), DescIndex (+0x93c), NameIndex (+0x940), +0x944 |

`GroundVehicleType::createInstance` (`0x0066a220`) runs the chain the original's constructors inline, as the
elementals' (`docs/elementals.md`):

1. `BaseObject::init`, `GameObject`'s constructor, `BigGameObject::init`.
2. The frame reset to the world's, the status and move chunks' `init`, `Mover::init` and `GroundVehicle::init`
   (`0x0066a5b0`: the body locations (five, from `objectCache`), the armor block (0x28 bytes) and the tail's defaults).
3. `init(type)`. When it fails, there is no object and the block stays in the heap, as the original.
4. Its id, the next one.

What no init writes is what `objectCache`'s block held, on the original: +0x8a0, +0x8b8 (so a vehicle of a
`PUAppearance` keeps 0), BattleRating and DescIndex until a profile is read.

`init(type)` (`0x0066a6b0`) copies the type's side, chassis, tonnage class, crash and yield settings, mine sweeper and
mines, refit points (a refit vehicle when there are any), whether it carries elementals and its seats; then:

- makes its dynamics from the type's: `-0x5fff8` with none;
- makes an appearance by the type's class: a `GVAppearance` (`0x05xxxxxx`) or a `PUAppearance` (`0x09xxxxxx`).
  `-0x2fff7` when the list has no such appearance, `-0x2ffff` with no room, `-0x2fff6` when the appearance isn't of the
  class. The disc's vehicle types all take the first.

`setControl` (`0x0066a970`) takes a control kind and an orders kind, as the elementals': 1 the player's, 2 the
AI's, 3 keeps the one it has. The failures answer `-0x5fff9` (orders), `-0x5fffa` and `-0x5fffb`, as the original.

`destroy` (`0x0066b8b0`, run by the destructor) lets the crew's name go and, when it has a status window, closes it
through the virtual at +0xf4 (`closeStatusWindow`, `0x006724b0`, not ported: the base class's answers 0).

## The profile

`init(FitIniFile*)` (`0x0066ab80`) reads a vehicle's profile (`PV*.FIT`, 63 on the disc) in the elementals' order
(`docs/elementals.md`, "The profile"). A missing entry's error is the answer, and what was read before it stays.

- **Header:** FileType must be "GroundVehicleProfile", else -1.
- **General:** Crew (the crew's name, from `systemHeap`), NotMineYet, DescIndex (the interface name is string
  `700 + DescIndex`, from `systemHeap`), NameIndex, CurTonnage, Status, icon (into the mover's name field),
  BattleRating (-1 when missing).
- **Engine:** Tonnage, Rating, MaxMoveSpeed (a byte). An optional **MovementSystem** block gives the crash settings
  (CrashAvoidSelf, CrashAvoidPath, CrashBlockSelf, CrashBlockPath, CrashYieldTime), each kept when missing.
- **Armor:** Type, Tonnage.
- **InventoryInfo and the items:** as the elementals' (`docs/elementals.md`): NumOther, NumWeapons, NumAmmo, then
  each "Item:<n>" block: the sensor, the anti-missile systems, each weapon's effectiveness, its 31 range ratings and
  effect, the ammo. -2 when there is no room for the inventory.
- **The five locations** (Front, Left, Right, Rear, Turret): CurInternalStructure, MaxArmorPoints, CurArmorPoints.
  A location's state follows from its structure left over its most (the type's): none is destroyed (2), over a half
  whole (0), else damaged (1).

Then the ammo totals, each weapon's and each anti-missile system's ammo type, the longest-range weapon, the weapons'
effectiveness (most, then now) and the combat values (whole, now). A refit vehicle's fifth plate takes its type's
RefitPoints, whole and now.

## Combat value

`calcCV(maximum)` (`0x0066b710`) answers the profile's BattleRating when it has one (not -1). Otherwise it adds:

- the weapons' CVs (all with maximum, else the working ones), times `(speed - 18) / 18 + 1`;
- the five locations' structure and the five plates' armor points (whole with maximum, else now);
- the float in bytes 0x1c to 0x1f of the mover's name field (+0xe4), as the elementals' (a kept quirk);
- ten times the target-movement modifier for its speed (`TargetMoveModifierTable`, as the elementals'; a speed past
  the last row reads `MechClassWeights[1]`'s bits, FIX (A));
- the other items' CVs.

The sum goes through `_ftol`.

## Crew, disable, effectiveness

- `createVehiclePilot` (`0x0066dc40`) makes the vehicle's marine: the elemental type `DefaultPilotId` (653), its profile
  `marineProfileName` ("PEM00001") from `profilePath`, the vehicle's pilot taking it as its unit (and its orders
  cleared, then sent to the point (0, 0, 0)), the vehicle's side, position and frame. Its part id is `0xfff` less
  the marines made so far, its list the side's mech list, its palette the side's (`0x1d` Clan, else `0x20`). With no
  marine made, a Fatal, and the vehicle has none (FIX (A)).
- `disable(cause)` (`0x0066d830`): `Mover::disable`, +0x794 cleared and a smoke (object type `0x1c2`) made, owned by
  the vehicle and put at its position.
- `getTotalEffectiveness` (`0x00672520`): 0 when destroyed or disabled; otherwise the pilot's wounds (a table of seven
  steps: 1, 0.95, 0.85, 0.75, 0.5, 0.3, 0) times the four sides' plates (`current / most * 0.6 + 0.4` each), the
  turret's (1 when it has no plate) and the weapons' share (1 when none can fire).
- `getPositionFromHS` answers its position; `getIfaceName` its interface name.

## Movement

Every frame `updateMovement` (`0x0066cf10`, slot 0x234) turns what the pilot wants into the control's orders:

- A disable, shutdown or start-up asked for this frame sets the status (1, 5, 0) and the throttle (0, 0, 100) and ends it.
  A captured or disabled vehicle's throttle is 0. While `field170` is above -1 nothing else is done.
- `pivotTo` (`0x0066bd90`) turns the vehicle in place by the pilot's move mode (+0x1db8) and the goal (+0x1dbc): mode 3
  toward the next path point, 4 away from it, 5 toward the target (or the attack point, order `0x11`), each while the
  point is more than 45 degrees (3), within 135 (4) or outside the fire arc (5). It sets the steering (+0xa) and the
  turret's turn (at most the type's pivot rate for a frame, as a steering byte and the turret's share), and answers 1 while it does. Aimed at a target, the way round is the way the target lay when the turn
  began, kept in the byte at +0x7bc (-1 when not chosen). With nothing to turn for, the mode follows the goal.
- Otherwise `calcThrottleLimits` (`0x0066c3f0`) scales the limits (-100, 100) by the tile and the overlay the vehicle
  stands on (`TileThrottleMultiplier` ([3][59]) and `OverlayThrottleMultiplier` ([3][75]) by chassis; every entry the executable holds is
  1.0, and their loader isn't ported), each result cut to 16 bits. `updateMoveStateGoal` (`0x0066c500`) asks, once, for
  the other way round (goal 2 or 1) when the next point lies more than the turret's yaw limit (the type's, +0x18)
  off the bearing and nearer the opposite one. `updateMovePath` (`0x0066c6f0`; the original repeats its throttle, steering, move mode and finished-path answer in `netUpdateMovePath`) holds or releases the pilot's path
  when this vehicle yields to the vehicle it escorts (the group's point, in a group move order, when this one is nearer
  its goal and not hustling), takes the step reached (within `MoveMarginOfError`: 5, or 10 on the last), sets
  `MaxVelocityMag` (100 meters, or what is left on the last step), and asks for the throttle and steering the move
  mode and goal give (forward 100, reverse -100 or -50 when the turn is cut, the steering a share of the type's yaw
  rate); the mine sweeper's and layer's throttle limits (`gvSweepTime`, `MineSweepThrottle`, `MineLayThrottle`, all 0
  until their loader is ported) cap the upper one. A finished path (not the long route's last) is cleared.
  `setNextMovePath` (`0x0066cca0`) clears the move orders when the order isn't a move (or the pilot has no +0xd74).
  `setControlSettings` (`0x0066ccf0`) cuts the throttle to the limits and gives the control the throttle, the steering
  and the run flag (`MoveChunk::run` on a network client, else the pilot's).
- `updateTurret(yawDelta)` (`0x0066cdb0`) turns the turret toward the target or the attack point, the vehicle's own
  turn taken off (within 2 degrees nothing); the order is a share of the type's turret rate.
- `getSpeedState` (`0x0066c4e0`) is 2 while the appearance's +0x74 is 1 (a GVAppearance's state); `canMove`
  (`0x0066a320`) is the vehicle's +0x8a4; `getThrottle` (`0x0066a330`, a slot of its own at +0x378) the control's
  throttle.

The original's own `relFacingTo` for a vehicle (`0x0066f730`, slot 0xe8) isn't ported: the vehicle takes Mover's, and
the differential test's original vtable does the same.

## Collisions, mines and crash avoidance

- `handleStaticCollision` (`0x0066a460`, slot 0x40) runs for a moving vehicle (`field24` set, speed above 0): it walks
  the objects of its terrain block's list (`TBlk<n>`) and hands each one it touches to
  `CollisionSystem::detectStaticCollision`. Classes 0x10, 0x15, 0x16 and 0x1b count when they stand in the vehicle's
  block and vertex and have `field24` set; class 0x18 counts when the vehicle is in its block and vertex and the
  object's kind is 7 or more. FIX (bug): an object with no type stops the original's loop for good (it never steps on),
  so the game hangs; the port steps on while `zfix::options().bugs` is on.
- `crashAvoidanceSystem` (`0x0066d890`, slot 0x228, 0 on a network client) looks one frame behind the vehicle
  (turned 45 degrees, at its speed) and, when the path's next cells in `crashAvoidPath` (+0x7d4) are locked or blocked
  or a closed gate lies on them or a diagonal step has both side cells locked, pauses the path and asks the control
  to brake. It answers 1 while it holds the vehicle. When nothing is in the way it resumes a path it paused
  (`yieldUntil`), and a pilot waiting out the mission (`waitUntil` above 999990) is left alone. A block that reaches
  the path's end is rethought rather than waited out.
- `mineCheck` (`0x0066b8f0`, slot 0x230, nothing on a client) first sets the mine on the tile the vehicle stands on
  when `field934` is set and the tile has none of its side's (telling a network game), then, standing in an enemy
  mine's cell, raises the mine level of the 3 by 3 tiles about it. A mine sweeper (+0x8d0) then spends one armor point
  and the cell is marked gone off; a vehicle that is not laying mines takes the mine's damage, the pilot is told
  (radio 0x16) and the path pauses. The marking and the network's mine chunk follow.

- `GroundVehicleType::handleCollision` (`0x00669860`, MC1-352) runs for each pair `CollisionSystem::checkExtents`
  finds touching (nothing on a network client; always answers 0). By the other object's class:
  - **2, 3, 4 (mech, vehicle, elemental):** nothing for an elemental that can't jump (+0x8cc 0, a building's marine),
    nothing between pilots of one side (+0x68), nothing unless one pilot's order rams the other
    (`TacticalOrder::getRamTarget`). Then, unless collision-free from it, free from it for 2 s; a vehicle whose
    dynamics' top speed (+0x5c +0x14) is not 0 (or NaN) turns 90 degrees in its i,j plane and bounces to the next
    cell; it takes a 1-point hit from the other (`calcHitLocation(other, -1, 1, 0)`, `relFacingTo` its position).
  - **0x10, 0x1b (buildings):** unless collision-free, free for 2 s, turned 45 degrees (135 when the building's
    extent radius is past `gvObjectCollisionThreshold`), bounced, and hit by the building's tonnage / 100 + 0.5.
  - **0x15 (tree):** unless collision-free, free for 2 s; a vehicle lighter than `gvTonnageCollisionThreshold`
    (its type's +0x3c, NaN counted lighter) turns by threshold / tonnage x `gvTreeDeflection` degrees (none when that
    is 0 or NaN). No damage, no bounce.
  - **0x1d:** unless collision-free, free for 2 s; a vehicle that can move turns 90 degrees; it bounces either way.
  - Each of these plays sound 4 (FIX (A): not with no sound system); any other class, nothing. Collision-free holds
    while the time (+0x50) is at least the clock: x87's unordered sense, NaN not free. FIX (A): a mover with no
    pilot on either side, nothing (docs/fixes.md).

## In a network game

A vehicle the host moves is told its place by chunks, not by `updateMovement`:

- `netUpdateMovement` (`0x0066d470`, slot 0x370, a slot of its own) is `updateMovement` for it: the same
  disable, shutdown and start-up handling, `pivotTo`, `calcThrottleLimits`, `updateMoveStateGoal` and
  `setControlSettings`, with `netUpdateMovePath` (`0x0066d080`) for the path (it takes the step reached and gives the
  throttle and steering as `updateMovePath` does, with no pause for an escort and no new path) and a stop on the last
  step: close enough to it with `getBodyState` 0, the move orders are cleared and the throttle is 0.
- `getBodyState` (`0x0066a310`, slot 0x270) is the appearance's +0x74.
- `buildStatusChunk` (`0x0066fb60`, slot 0x254) fills the vehicle's `StatusChunk` (`docs/movers.md`): the body state
  (0 to 3), the last target as a roster index (movers), a part id split into a block and an offset (parts) or a
  point, the flag +0x790, and checks that the packed word unpacks to the same chunk (`DebugStatusChunk`, `0x006848a0`,
  logs it when it does not; only a hook is ported). `handleStatusChunk` (`0x0066fd90`, slot 0x258) is the other way:
  it unpacks a word, finds the target (the roster slot, or the part in `objectList`) and gives the pilot it.
- `buildMoveChunk` (`0x0066fea0`, slot 0x260) builds the unit's `MoveChunk` from the pilot's paths and checks it the
  same way (a mismatch is the Fatal "Bad gvehicl movechunk"); `handleMoveChunk` (`0x0066ff80`, slot 0x264) unpacks
  one, sets the pilot's path from it and walks the current step back from the last to the first point farther than
  `MapCellDiagonal` from the vehicle.

## Each turn, drawing and the status window

- `onScreen` (`0x0066d670`, slot 0x4c) puts the vehicle's place through camera 1 into `screenPos` (the terrain's
  projection, or the old one when `useOldProject` is set), and answers whether its appearance's bounds touch the
  camera's window; `windowsVisible` is set to the turn when they do.
- `update` (`0x0066df10`, slot 0x18) is one turn: the appearance's place and facing, the terrain's normal under it
  (its angle feeds only the hill's pull on the speed, `gvHillSpeedFactor`: exactly 90 degrees skips it, past 90 the
  cosine turns its sign), the pilot's contact bookkeeping with the team, the smoke while it burns, a destroyed vehicle's timer, the warp past `WarpFactor`, the
  mines it lays (waiting `MineWaitTime`, `0x008093e0`), and the status and move chunks in a network game.
- `render` (`0x0066ea70`, slot 0x1c) draws it by who sees it: its own side's appearance and smoke while seen; another
  side's by what the home team knows of it (the appearance, shot up when destroyed or disabled, or its blip on the
  sensor); then, when set, the debug extents, the path's lines and a selected vehicle's way point markers.
- `openStatusWindow` (`0x006723d0`, slot 0xf0), `closeStatusWindow` (`0x006724b0`, slot 0xf4) and `getVitalInfo`
  (`0x006724e0`, slot 0x1cc: `Mover`'s record and one byte, whether it can move).
- Also ported for them: `MechWarrior::getTacOrderQueue` (`0x006a2940`) and `Mover::getProbeEffect` (`0x00687ff0`).
- The vehicle's window is a `GroundVehicleStatusWindow` (`0x0077e5f0`): an `aTitleWindow` 0x4c4 bytes long with the
  vehicle at +0x4c0. `openStatusWindow` makes it, sets its back color to 0, draws it, adds it to the screen window and
  opens the pilot's window (`WarriorStatusWindow`, docs/pilots.md) 0x1e further in. Its `init` (`0x006726a0`) shows the
  title bar's close button; a close message (0xd) in `handleEvent` (`0x006726f0`) closes the window through the vehicle's
  `closeStatusWindow`. `draw` (`0x006727e0`) and `display` (`0x00672740`) set the title, "side interface-name
  (callsign)": the side is -1 Clan, 0 Neutral, 1 Inner Sphere. `getAlignment` takes no arguments; the two words
  pushed for it (the callsign and the interface name) stay on the stack, and they are sprintf's second and third
  strings. `display` first wipes the port to the back color. `resize`
  (`0x00672720`) is the title window's, `getVehicle` (`0x00672470`, a new slot at +0x134) and the deleting destructor
  (`0x00672480`) as written.
- The original's `render` keeps the queued orders in a stack buffer of 16 entries and unpacks the player's order into
  the 17th, which lies on the same stack as the order object; with 17 orders waiting, the unpack overwrites that entry.
  The port lays its buffer out the same way, so the draw list matches.

## Hits and damage

- `handleWeaponHit` (`0x006700d0`, slot 0x5c) takes a shot (`_WeaponShotInfo`: attacker, part, damage, location, entry
  angle) in the order below, and answers 0.
  - Out of a network game, with `CantTouchThis` set and a pilot on the home team, the shot is ignored. A network
    game's `addMultiplayChunk` sends the shot first (`MultiPlayer::addWeaponHitChunk`, `0x00606040`, on MPlayer, `sendWeaponHitChunk`:
    with none, nothing is sent, FIX (A)). No damage, or a destroyed vehicle, ends it.
  - The hit location is 0 to 4 (front, left, right, back, the turret). Anywhere else is the Fatal
    "GVehicle.handleWeaponHit: [attacker]part for damage at location": the attacker is its interface name when it is a
    mover (classes 2, 3, 4, 8), "ID:" and its part id when it is another thing, or "attacker?".
  - The location's armor takes the damage first, the shot's damage left is what the armor did not hold (`setDamage`);
    a hit on location 0 with armor left clears `mineSweeper`.
  - Damage left goes to the body location of the same number (`injureBodyLocation`): when it is destroyed the pilot
    is told its vehicle is out (`handleOwnVehicleIncapacitation`) and the type's `handleDestruction` runs. `curCV`
    is worked out again.
  - A vehicle that was whole and is now disabled raises alarm 0xc (with the vehicle's part id) for the attacker's
    pilot, when the attacker is a mover; otherwise the pilot's alarm is 1 (10 for a shot with a negative part other
    than -4), and its cause the attacker's part id, or the part when there is no attacker.
  - The shot is given back as it came (its `init` run again on the saved words, so a network server's quarter
    points and snapped angle apply to it).
- `calcHitLocation` (`0x0066f7e0`, slot 0x50): an attack from source 2 hits 0; otherwise two rolls of 100 whose mean is
  70 or more hit the turret (4); otherwise the attacker's side by its angle to the vehicle (`relFacingTo`): within 45
  degrees of the front 0, left 1, right 2, behind 3. No attacker is the front. `relFacingTo`'s second word is not an argument the original pushes: it reads the stack slot
  above the vector (`0x0066f74d`). The `-1` pushed at `0x0066f83c` for `getPosition` (slot +0x6c, `GameObject::getPosition`
  `0x0064e480`) stays there, because that function ends `ret 0x4` and pops only the buffer, so the word is -1 and the
  turret's rotation is never added here. Not the caller's EDI: the test draws EDI and the original ignores it. The
  port passes -1.
- `relFacingTo` (`0x0066f730`, slot 0xe8): `Mover::relFacingTo` against the vehicle, plus the turret's rotation when its
  second word is 4, wrapped to -180 to 180. `relViewFacingTo` (`0x0066a2e0`) and `weaponLocked` (`0x006700a0`) are
  `relFacingTo` with 4: the way the turret has to turn.
- `calcAttackChance` (`0x0066f790`): `Mover::calcAttackChance` (`0x0068c770`, `docs/movers.md`) for a weapon
  of the inventory, -1000 for anything else.
- `calcCriticalHitV` (`0x0066f910`, slot 0x374): a network client rolls nothing. Otherwise a roll of 100 against
  `GroundVehicleCriticalHitTable` (`0x0078fd60`: 63, 1, 1, 1, 1, 1, 1, 6, 8, 11, 6) picks the critical, and a network
  game adds a critical hit chunk. 0 is none; 1 and 2 answer 1 and do nothing else; 3 injures the crew by 6 (`injure`,
  a hook); 4 breaks the engine item in `field134[1]` (health 0, broken); 5 sets the weapon at `numOther` recycling
  and adds 10 to its ready time; 7 clears `field8a4` (it can move); 8 and 9 slow the vehicle by 10 (for 9, only a vehicle whose name
  byte is 2: another has no critical), and at 0 it cannot move; 10 clears `field8a8`.
- `injureBodyLocation` (`0x0066fad0`): the damage against the location's structure: all of it gone is the answer 1
  (destroyed); otherwise the structure left over its most is 0 sound (over a half), 1 damaged, 2 destroyed (none left).
- `hitInventoryItem` (`0x0066f8e0`) is the Fatal " Vehicles should never suffer inventory item hit "; `destroyBodyLocation`
  (`0x0066f900`) and `pilotingCheck` (`0x0066b8a0`) do nothing.
- Also ported for them: `Mover::startWeaponRecycle` (`0x0068c270`, slot 0x2d8: the weapon's ready time is its recycle time
  after now) and `Mover::addCriticalHitChunk` (`0x00687a50`: part and critical in one byte, up to 0x80 a list).
- `MechWarrior::injure` (`0x006a2c10`) is real since MC1-133 (docs/mechs.md, "Damage, criticals and ejection").

## Firing

`GroundVehicle::fireWeapon` (`0x006703a0`, slot +0x328) and `handleWeaponFire` (`0x006719a0`, slot +0x32c); each line of the code carries its address.

`fireWeapon` answers 1 (status +0x30 set), 2 (not a weapon index), 3 (not ready), 4 (no sight, range, line of fire or shots) or 5 (the crew word +0x8b4 is 0), else 0.
- **Hit roll:** `calcAttackChance` (the exact x87 value, `ftol` of it) against `RandomNumber(100)`. An aimed shot at a moving target has chance 0. The tally at +0x88 (pilot) counts shots at an enemy (`getAlignment() == -1`, `0x670674`); +0xa8 counts rolls under the chance (`0x6706e4`); the roll itself is `0x670721`.
- **Hit, missiles (form 9):** no clusters (unlike the elemental). Count = numMissiles for a streak, else `clamp(ftol(n*0.5+0.5), 1, n)` (`0x670796`); the target's anti-missile systems shoot some down (`fireAntiMissileSystem`, `reduceAntiMissileAmmo`); damage = master damage x count (`0x6708d2`).
- **Hit, one shot:** `calcHitLocation` (`0x670cf4`), then `shot.init` with the master damage, the server chunk, `createObject`. A hit with no target connects at the point (`0x670caa`) and clears the pilot's tactical order (`0x670ca5`).
- **Miss** (never for a streak): the shot is deducted; the miss point is up to 25 from a target, 5 from a point, in x and y (`0x6712c6` to `0x67135e` for missiles, `0x6715c9` to `0x67166d` for one shot, which adds the radius back).
- **Server chunk:** pack, copy, unpack, `equalTo` (Fatal on a mismatch), `addWeaponFireChunk(0)` (`0x006875c0`), `LogWeaponFireChunk`.
- **Tail:** the target's pilot gets `triggerAlarm(0, partId)`; the clan and inner sphere mech lists get `markRadiusSeen`; the group's `handleMateFiredWeapon`.

`handleWeaponFire` (a client): a hit deducts a shot, a missile hit takes `numMissilesHit` and `numAntiMissiles` from the chunk, a miss asserts no target and a point, and a streak miss is an Assert. The tail is `updateAttackerStatus` and `triggerAlarm`.

## Guards (FIX (A))

Each is listed in `docs/fixes.md` and tested in `tests/test_gvehicles_bounds.cpp`, plain and under the address
sanitizer:

- **Type:** a type with no dynamics, or no appearance list, answers the errors above; the original calls through 0.
- **Crew and name:** no Crew in the profile gives an empty name; no room for the crew's or the interface name leaves
  none.
- **Profile:** no sensor left sets none; no room for the ratings clears none; an effect number past the table loads
  none; no ammo totals matches no ammo type.
- **`calcCV`:** a speed past the table's last row.
- **`getTotalEffectiveness`:** no pilot is no wounds; wounds outside 0 to 6 (or NaN) take the table's ends.
- **`createVehiclePilot`:** no marine made leaves it at the Fatal; no pilot leaves the pilot's calls out.
- **Movement** (`tests/test_gvmove_bounds.cpp`): no appearance, control or orders is state 0, throttle 0 and no
  orders written; no pilot is no pivot, goal or path, and a throttle of 0; no type or dynamics has the rates at 0; no
  position, no map or a cell off it leaves the limits; a table entry past the tables is 1.0; a step past the path's
  list is no step; a group's point with no pilot is nobody to yield to.
- **Collisions, mines, network** (`tests/test_gvnet_bounds.cpp`): no dynamics, pilot, control, position or map leaves
  each of the nine functions with nothing to do; no list for the block is no object; a mine check on a tile off the
  map or at its edge reads no tile; a roster index outside the 24 places, or a network game with no roster, names
  no mover.
- **Hits and damage** (`tests/test_gvhits_bounds.cpp`): no armor, body, inventory, pilot or type leaves each out of a
  hit; a hit location outside 0 to 4 is the Fatal and nothing more (the original goes on through the armor table past
  its end); a critical hit with no pilot, no inventory or no engine item (0xff: the original writes 7 KB past the
  inventory) does nothing to them; the critical hit chunk list full is the Fatal and no write; `startWeaponRecycle`
  with no inventory, no master list or a part past it starts nothing; a mover with no crew that disables the vehicle
  raises no alarm; a vehicle with no pilot raises none.
- **Turn and drawing** (`tests/test_gvupdate_bounds.cpp`): no camera list, terrain, pilot, team, home team, appearance,
  control, dynamics, position record, map, element list, camera or sensor shapes leaves out what reads it; a contact
  with no team is skipped; a mine laid on a tile past the map, or with no map, marks none; a status chunk's cell off the map is the Fatal "newMoveChunk
  stepPos not on map" and the turn goes on; no screen window leaves the window unadded; the interface heap full
  makes no window; none open closes none; an alignment past -1 to 1 is Neutral in the title and no pilot or no name
  prints "(null)"; no
  queue block queues nothing; a part past the master list, or none, has no probe range.

## Destruction

`GroundVehicleType::handleDestruction` (`0x0066a120`, MC1-217) runs when a vehicle is destroyed (hits, the map's edge,
the scenario's cleanup). In order: no pilot is a Fatal (" No Pilot in this vehicle! "); a vehicle that is its group's
point has the group's point cleared (`MoverGroup::setPoint(0)`); its sensor is disabled; +0x794 is 0. Then, with the
map-edge word (+0x79c) clear: the pilot hears alarm 7 (the collider's part id, 0 with none), +0x798 is 0, the status 2,
and `friendlyDestroyed` (the vehicle's alignment is the home team's) or `enemyDestroyed` is set. With it set: the pilot
hears alarm 8 and nothing else changes. Either way `InterfaceObject::RemoveMech(partId)` takes it off the control bar
and the answer is 1.

FIX (A): no pilot, none is told; no home team, the vehicle counts as an enemy's (the original reads through address 0).
`tests/test_gvdestroy_bounds.cpp`; the rest is `tests/differential/test_gvdestroy.py` (`diff_gvdestroy`).

## Tests

- `tests/differential/test_gvehicles.py` (`diff_gvehicles`, about 80 s) builds vehicles from the disc's vehicle types
  on both sides and compares the 0x948 bytes, the body locations, the items, the armor, the control, the appearance
  and the heaps. It gives each the disc's `PV*.FIT` profiles and random ones (lines missing, a wrong FileType; the
  Crew line is always written: without it the original copies stack garbage), then runs 1200 random calls: `setControl`,
  `calcCV`, `getTotalEffectiveness`, `disable`, `destroy`, `createVehiclePilot` (the marines it makes are compared
  too), `getPositionFromHS`, `getIfaceName`.
- What it masks: the fresh block, zeroed on the original as it hands it out; the C++ parts' blocks (compared field by
  field); the slack past what was asked in the crew's name and the armor block; the marines' map records and the
  string cache's blocks.
- Never asked of the original, which crashes (the bounds tests' for the first three): a type with no dynamics, a status
  window on a vehicle (the interface it opens on is not set up there), a pilot-less vehicle's effectiveness. A
  pilot-less vehicle's `createVehiclePilot` is asked of the port alone, at the end.
- The refit calls (MC1-108): `tests/differential/test_refit.py` and `test_refit_direct.py`.
- `tests/differential/test_gvmove.py` (`diff_gvmove`, about 30 s) is `test_refit.py`'s world with each vehicle given a
  type with rates, a GVAppearance and orders in its control. Each of 5000 rounds draws the vehicle's place, flags and
  fields, its pilot's mode, goal, target, order and paths (the current step near the vehicle now and then), the rates
  and the globals, then calls `updateMovement` (a third of the rounds) or one of the other functions on both sides,
  in a network game now and then, and compares the answer, the out parameters, the control's orders,
  `MaxVelocityMag`, and the world (movers, pilots with their paths, heaps, logs). It also checks that the throttle
  tables the port starts with are the executable's, and that each branch it lists was run in the original.
- `tests/test_gvmove_bounds.cpp` (6 tests): the movement's guards.
- `tests/differential/test_gvnet.py` (`diff_gvnet`, about 2 minutes for 300 worlds of 50 rounds) is the same world with the
  nine functions and `getBodyState` called by number: a list of movers in the vehicle's block standing as the classes
  `handleStaticCollision` looks at (each struck pair is logged on both sides as `checkExtents`' call), tiles about it
  with random mines, a roster in a network game, a pilot's last target of each class `buildStatusChunk` knows, words
  from earlier chunks and random ones for the handlers. Chunks are built on both sides and compared, with the logs of
  the stand-ins (`addMineChunk`, `DebugStatusChunk`), the hit chunks sent (the real `MultiPlayer`'s list on both sides), the mover images and the heaps. It counts
  each basic block of the ten functions in the original and fails when one not listed in `NOT_REACHED` is not run.
  Its path steps and chunk words are kept on the map: past it the original reads memory the port guards.
- `tests/test_gvnet_bounds.cpp` (5 tests): the guards above, and the bug-fix switch's step past an object with no type.

- `tests/differential/test_gvupdate.py` (`diff_gvupdate`, about 2 minutes for 200 worlds of 30 rounds) calls `update`,
  `onScreen`, `render`, `closeStatusWindow`, `getVitalInfo` and `getTacOrderQueue` by number on both sides, and the
  window's `draw` and `display` (the title they set, with the pilot's callsign, the interface name and the side drawn
  at random; the original's sprintf, setTitle, aTitleWindow::draw, aObject::display, aPort::frame and VFX_pane_wipe
  stand in, logged), with the vehicle's fields, team,
  contacts, pilot's queue, smoke and mines drawn at random, and compares the movers, the pilot's, the logs of the
  stand-ins (appearance, control, smoke, windows) and the draw list. It counts each basic block of the functions in the
  original and fails when one not listed in `NOT_REACHED` (with its reason) is not run.
- What the calls reach is made on both sides: the destroyed vehicle's timer running out makes its explosion and smoke
  through `createObject` (the explosion's place, its type's radius and damage, and its place on the first list are
  compared); `createVehiclePilot` is stubbed in the original (logged as the marine's `createObject`, answered none, with
  its Fatal) and runs in the port with no marine type; a PUAppearance takes the vehicle's place when `field8b8` is clear
  (its combat mode against a type's frame counts); `isRevealed` answers what the round says; a sound system of zeros
  makes the blip's sample a call that plays nothing (its arguments are not compared).
- Not reached, each with its reason in the test: a slope of exactly 90 degrees, the draw list's pool full (the
  original's `Element::operator new` stops the game first), and a status chunk's cell off the map (the bounds test).
  The chunk cells are kept off the last row and column.
- `tests/test_gvupdate_bounds.cpp` (10 tests): the guards above, and three that open and run the windows with the
  real interface (`art.pak`, a screen window and port): `gvupdate_status_windows_open_and_close`,
  `gvupdate_status_window_calls`, `gvupdate_warrior_window_calls`. `openStatusWindow` is not in the differential: the
  original's window needs the interface running (`docs/testing.md`).

## Refit and capture

- `isCaptureable` (`0x0066a340`, slot 0x120): marked (+0x8c4) or with salvage, not yet captured and not destroyed.
- `getRefitPoints` (`0x0066a390`, slot 0x1b0): a refit vehicle's points, its fifth armor location's number; 0 for
  another. FIX (A): no armor block, none.
- `burnRefitPoints(points)` (`0x0066a3b0`, slot 0x1b4): spends the points when it has that many (a NaN counts as
  enough: the x87's flags): 1, else 0 and nothing spent. FIX (A): no armor block, none spent.

The orders that use them are in `docs/pilots.md` ("Capture, refit and carrying").
- `tests/differential/test_gvhits.py` (`diff_gvhits`) is `test_gvnet.py`'s world with the eleven functions of the hits
  called by number on a vehicle whose armor, body, inventory, words and crew are drawn: `handleWeaponHit` from every
  side and angle at each location with every kind of part and damage (an attacker standing as a mover or as another
  class, or none), in a network game or out of one as a server or client, with the difficulty's change and the
  invulnerability flag drawn; the random seed, the answers, the shot after, the vehicle and the pilots, and the stand-ins'
  logs (the hit chunk, the type's `handleDestruction`, which may disable or destroy the vehicle) are
  compared. `MechWarrior::injure` runs real on both sides (MC1-133), the difficulty's change is the identity; `Mover::calcAttackChance`
  runs for real on both, with the difficulty, skills, range classes, fire modifiers and frame length drawn. It counts each basic block of the functions in the original and fails when one not listed in
  `NOT_REACHED` is not run. Not drawn, each in the bounds test: a hit location outside the five, an engine item of 0xff,
  an attacker mover with no crew, a damage past 255 (the shot's `init` Assert).
- `tests/test_gvhits_bounds.cpp` (6 tests): the guards above.
