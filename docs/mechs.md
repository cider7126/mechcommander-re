# Mechs

`BattleMech` (`src/Object/mech.h`) is the mechs' own class, class 2: 0x958 bytes, vtable `0x0077ecb0`. MC1-108 ported
what the pilots' orders reach; MC1-126 ported how a mech is made, set up from its profile and saved; MC1-127
how it moves.

- Tail fields past a mover's 0x8a0 bytes (every one in `mech.h` with its offset): +0x8a0 the weight class
  (`getMechClass`'s), +0x8a4 the chassis rating, +0x8a8 the legs' status (0 sound, 2 one leg gone, 3 both gone),
  +0x8a9 the torso's (1 when its location is hurt but not destroyed), +0x8aa..+0x8ad the arms' and legs' actuators'
  items, +0x8ae the gyro's, +0x8af the jump jets counted, +0x8e0..+0x8e8 the torso's and arms' rotations, +0x8f4 the
  status window, +0x934 the most damage it can do a volley, +0x938 its description (`systemHeap`), +0x93c the
  profile's pilot, +0x940 set when a mech was left whole for salvage, +0x944 the profile's NotMineYet,
  +0x94c..+0x954 its description, name and variant numbers.
- **`calcLegStatus`** (`0x006785b0`) works the legs' status out from body locations 6 and 7: both destroyed is 3 (the
  pilot's alarm 6 goes off, 0x42), one is 2 (the pilot radios 0x1e; with the right leg gone it is said once, not again while the status stays 2, but
  with only the left leg gone it is said on every call), neither 0. FIX (A): no pilot, no radio message (the
  alarm's pilot test is the original's).
- **`calcTorsoStatus`** (`0x00678630`): 1 when location 1's state is 1.
- **`isCaptureable`** (`0x00682a80`, slot 0x120): left whole for salvage (+0x940), on the home team's side and not
  destroyed. FIX (A): no home team, no capture.

Checked against the original in `tests/differential/test_refit_direct.py` (the two statuses, the slot) and
`test_refit.py` (the slot in the capture order).

## Made, set up and saved (MC1-126)

- **`BattleMechType::createInstance`** (`0x00676820`): the block (0x958), the base classes' inits in the
  original's order, `init()`, then `init(ObjectType*)`; a failure answers none (the block isn't let go, as the
  original's), success takes the next object id.
- **`init()`** (`0x00676b60`): eight body locations (0xa0 bytes in `objectCache`, each cleared but its last byte)
  and eleven armor plates (0x58 bytes, not cleared: the heap's until a profile reads them), and the tail's starting
  values (the weight class 1, +0x8b0 -100, +0x8c4 -1).
- **`init(ObjectType*)`** (`0x00676c70`): the type's structure per location, chassis, alignment and crash numbers;
  its dynamics (`-0x5fff8` when none is made); its MechActor (the appearance type must be a mech's, `0x01xxxxxx`,
  else `-0x5fff6`); +0x7c8 1000.
- **`setControl`** (`0x00676eb0`): kind 1 a player's control, 2 the AI's, 3 the network's, each dropping the old
  one; any other kind `-0x5fffb`. The orders' kind must be 1 or -1 (`-0x5fff9`).
- **`init(FitIniFile*)`** (`0x006770c0`) reads a `MechProfile`: General (Name, ChassisBR, CurTonnage, DescIndex
  and its string, +300, NameIndex, NameVariant, Pilot, icon, NotMineYet), Engine, MovementSystem (optional: the
  crash numbers, and the yield-time bug in `docs/discoveries.md`), Armor, MaxArmorPoints and CurArmorPoints (11
  plates), the items (other, weapons, ammo, as the elementals' and vehicles'), then the eight locations: each its
  CASE, structure, hot spot and critical spaces (`uc[2] Component:%d`: the item and a second number). A space's
  item is told its location and, by its form, becomes the mech's cockpit, engine, life support, sensor, gyro, ECM,
  probe, jammer or an arm's or leg's actuator; anti-missile systems are listed at +0x151 (the count read as a
  signed byte, as the elementals'; a Fatal at 16). Then the ammo types, the longest range, the legs' and torso's
  statuses, the combat values, the most damage and the weight class. A location's state is 2 when its structure is
  gone (or the fraction is NaN: a type with 0), 1 at half or less, else 0.
- **`write`** (`0x00678230`) saves the mech after BigGameObject's fields: its names, the type's numbers, each
  location (its CASE, its critical spaces' raw bytes with their padding, its structure), the armor's raw 0x58 bytes,
  the item counts and the items' records, and the tail's items and speed. Its three item loops each start at item 0
  (`0x00678363`, `0x006783c5`, `0x0067842b`; `docs/discoveries.md`). `init(File*)` (`0x00678220`), its reader,
  does nothing.
- **`calcCV`** (`0x00678530`), **`calcMaxTargetDamage`** (`0x00682ac0`: each weapon's damage a volley, missiles by
  whole clusters of `ClusterSizeSRM`/`ClusterSizeLRM`, times 10 over its recycle time, times 100),
  **`calcExpectedTargetDamage`** (`0x00682bd0`, slot +0x384, MC1-160: with no pilot, 0; with no target given, the
  pilot's last target and the time it was set (+0x1e2c), none 0; with one given, that time when it is the last target,
  else 0. Out of `getFireRange(-2)` of it, 0. Else each working weapon's damage, as `calcMaxTargetDamage` counts it
  but not times 100, times `calcAttackChance` (aimed at the order's location when the pilot's order is a combat one,
  the time as its third argument), the positive ones summed into the most target damage (+0x934), which it answers;
  the one call through the slot is `MechActor::drawTargetDamage`'s, `0x00640440`, and nothing calls that),
  **`damageLoadedComponents`** (`0x00683000`: every critical space with a nonzero second number hits its item once,
  through slot +0x308), **`destroy`** (`0x00678830`: the description let go; an open status window closed through
  slot +0xf4), **`getPositionFromHS`** (`0x0067ad50`: a hot spot's point for the appearance's gesture and frame,
  turned by the mech's facing (through `frame_of_ref::my_acos`, `0x0067af50`) and its torso's or arm's rotation,
  in steps of 11.25 degrees) and the small slots (`isCrippled`, `getWeaponHeat`, `canMove`, `canJump`,
  `canPowerUp`, `getIfaceName`).
- Not here: `hitInventoryItem` (`0x0067e800`, MC1-133; until then `battleMechHooks.hitInventoryItem`, else 0) and
  the status window (below, "Drawn").

Checked against the original in `tests/differential/test_mechs.py` (every BattleMechType packet, the disc's 89
profiles and the test's, write's file byte for byte) and `tests/test_mechs_bounds.cpp` (the guards).


## Movement (MC1-127)

Each frame `updateMovement` (`0x0067a190`, slot +0x234) runs a mech's legs and torso from its pilot's move orders and
writes the result into its orders (`MechControlData`: +0x08 the torso's steering, +0x09 the throttle, +0x0a the
legs' steering) and its MechActor's gesture. In order:

- **Asks first.** A disable (+0x184) or a pilot's +0x1a8 ask powers the mech down (gesture 7 or 8: at random, unless
  +0x8c8 forces 7 or +0x8cc forces 8); a shutdown (+0x17c) asks gesture 0 and plays sample 0x3c, a startup (+0x180)
  gesture 1 and sample 0x3d. Each is cleared once the actor takes the gesture or is already in it
  (`0xeade0001`, which also sets status 5 for a shutdown and 0 for a startup). The throttle goes to 100.
- Status 1, 4 or 5, captured, or +0x170 above -1: nothing more.
- **`updateJump`** (`0x00678c60`, below), then **`pivotTo`**
  (`0x00678e70`): the move modes that turn on the spot. Mode 3 turns toward the path's point until it is within 15
  degrees; aimed at a target (and not running), it keeps turning the way it chose first (+0x7bc: 0 left, 1 right),
  the long way round if need be. Mode 4 turns its back to the point (within 165 degrees of facing it), then walks
  backward (mode 2) or goes on (goal 1). Mode 5 turns toward its target until it is inside `FireArc[0]`. A turn is
  at most the type's `maxMechPivotRate` times the frame's length; the legs' steering is the share of that times 64.
  The mode's goal becomes the mode when it is 3, 4 or 5, and a paused path resumes when the pilot neither yields nor
  waits.
- **`updateMoveStateGoal`** (`0x006794f0`): with a target (or an attack point) the mech walks backward (goal 2) when
  the point it walks to and the target are more than `maxTorsoYaw` apart and the target lies within `maxTorsoYaw`
  of straight behind; forward again (goal 1) the other way round. Running, a client's run, a lost leg or no target:
  goal 1. Each change once (`+0x1dc0`).
- **`updateMovePath`** (`0x006796f0`): an escort in a group move that neither runs nor hustles waits for its group's
  point while it is nearer its goal (a running sprite sets a five-second wait; otherwise the path pauses until the
  wait is up, the wait then 999999), and lets go of the wait when it is not. A step within `MoveMarginOfError` (its
  second value for the last step) is reached; the path's end clears the first path (a route of kind 2 not yet at its
  last step is not done). A step whose direction is past 7 is a jump (gesture 6). Mode 1, goal 1 walks: limping
  (gesture 5) on one leg, running (3) or walking (2), turning when the point is more than 5 degrees off, at most
  `maxMechYawRate` a frame; a walk not cut short eases its throttle toward the pilot's sprite percent (`+0xda1`) by
  10 a frame (`docs/discoveries.md`). Mode 2, goal 2 walks backward (gesture 4); cut short, the throttle drops 10 from
  the ordered one. Any other mode and goal pauses the path and asks for the pivot that fits (new mode 1, 3 or 4).
- **`setNextMovePath`** (`0x00679e10`): when a path is done, a pilot with +0xd74 on a move order just clears it;
  otherwise its move orders are cleared and the mech stands (gesture 1).
- **`setControlSettings`** (`0x00679f90`): a finished jump resumes the path; a jump (gesture 6, a network client's
  jump cell more than 8 away, or a jump order) sets the actor's jump to `jumpGoal` (+0x8b8). The gesture is asked of
  the actor; taken, a jump sets `jumping` (+0x8b4) and anything but a walk sets the throttle to 100; refused while the
  actor walks (state 2), the throttle is kept between 0x23 and 100.
- **`updateTorso`** (`0x00679e60`) turns the torso toward its target (or attack point) less the legs' turn, wrapped to
  ±180 and left alone within 2 degrees, at most `maxTorsoYawRate` a frame.

The speeds: **`getSpeedState`** (`0x006794d0`) and **`getBodyState`** (`0x0067e360`, slot +0x270, ported here for the
throttle) read the actor's gesture through `mechSpeedStateArray` (`0x0078d760`) and `MechStateByGesture`
(`0x00790bc0`); **`calcMaxSpeed`** (`0x00682770`) is the run's, walk's or limp's start velocity by the legs' status;
**`calcSlowSpeed`** and **`calcModerateSpeed`** a quarter and 0.4 of the top speed (0.2 and 0.3 limping);
**`calcSpriteSpeed`** (`0x00682820`) picks the sprite (stand, walk, run) and its percent for a speed.

MechActor::setGestureGoal reads the facing's torso turn from the real BattleMech (+0x8e0) now that there is one; the
other classes still go through `ObjectStandIn`.

## Jumps, mines and collisions (MC1-128)

- **`updateJump`** (`0x00678c60`) runs while the mech is jumping (+0x8b4). When the actor has landed (its `jumping`
  and `jumpReady` both 0) the jump ends: `jumping` 0, +0x8b0 the clock, the pilot's path resumed and moved on a step,
  `lastValidPosition` the mech's place, and a piloting check (`pilotingCheck(1, 0)`, `0x00678660`, not ported: a hook).
  In the air (the actor's `airborne`, +0x120) it turns toward the jump goal (+0x8b8): the facing from
  `relFacingTo`, and within 2 degrees of it the turn is `mechPivotAngle` (`0x007de65c`, set by
  `loadMechGameSystem`, which isn't ported: 0 here) with the facing's sign. The turn is kept in +0x8f8; the legs'
  steering is the turn over the frame's length, at most the type's `maxMechYawRate`, as a share of it times 64. Not
  yet off the ground, the actor's jump is set to the goal and, unless it is between gestures, it is asked for gesture
  6 and the throttle goes to 100; a network client within 8 of the goal waits instead. It answers 1 while jumping.
- **`getJumpPosition`** (`0x0067b200`) is where a jump jet's flame is drawn: the type's `.jmp` data (+0x78) holds a
  point per frame of the jump gesture (0x14) for each jet, one jet's frames after the other's. The point is turned
  by the mech's facing in steps of 11.25 degrees (45 and -45 use 0.70710677 for both sine and cosine), scaled by 20,
  and raised by the actor's jump height for the frame (+0xe8) times 30 along the mech's up axis.
- **`startJump`** (`0x0067e5c0`) sets the goal and `jumping`; **`isJumping`** (`0x0067e5f0`, slot +0x344) answers
  `jumping` and the goal. **`getJumpRange`** (`0x0067e620`, slot +0x340) is the jets (+0x8af) times
  `metersPerVertex` times two thirds; its offsets come from `MechJumpOffsets` (`0x00790e58`: 8, 16, 40, 56, 72, 88,
  104, by jets up to 6) and its cost is `DefaultMechJumpCost` (`0x00790e54`, 5000), 0 with no jets.
- **`createJumpFX`** (`0x0067b140`), which the MechActor calls as the jump starts (`0x0063f249`), makes two Jet
  objects (type 0x1c6) at +0x92c and +0x930, gives them the mech as their owner (`Jet::setOwner`, `0x00672f60`: Jet
  isn't ported, a hook) and leaves a crater of kind 7 where it stands; nothing when it has jets already.
  **`endJumpFX`** (`0x0067b1b0`) deletes both.
- **`crashAvoidanceSystem`** (`0x0067b3e0`, slot +0x228) is the ground vehicles' (`docs/vehicles.md`, "Collisions,
  mines and crash avoidance") with four differences: the speed is the actor's (`getVelocityMagnitude`); the point it
  looks at has no height offset; a closed gate on the next two steps counts from the path's second step on
  (`crossesClosedGate` answers the gate's step index: the mech's test is above 0, the vehicles' above 1, so theirs also
  passes a gate on the second step); the yield time is the mover's `crashYieldTime` (+0x7e0).
- **`mineCheck`** (`0x00678870`, slot +0x230; nothing on a network client or while jumping) is the vehicles' without
  the sweeper and the mine layer: a mech that stepped off its own mark (+0x948) marks its tile again, and one that
  stands in a mine's cell (`getInnerSphereMine` for alignment -1, `getClanMine` otherwise) raises the mine level of the 3 by 3 tiles about it, marks the cell gone off (0x1800
  for the Inner Sphere's mines, 0x6000 for the Clan's), pauses its path, sets off `MineExplosion` with
  `MineSplashDamage` over `MineSplashRange`, takes `MineDamage` (a shot from nobody, cause -2, the location from
  `calcHitLocation(nullptr, -1, 3, 0)`) and radios 0x16. A network game is told of each mark by a mine chunk.
- **`handleStaticCollision`** (`0x006769e0`, slot +0x40) is the vehicles' too, with its own reason to look: the mech
  is moving (`field24` set and some speed), or it has jets (one of +0x92c, +0x930) and its actor's gesture isn't the
  jump (0x14).

`calcHitLocation` (`0x0067e450`, slot +0x50) and `handleWeaponHit` (`0x0067f940`, slot +0x5c) are in "Damage,
criticals and ejection"; `BattleMechType::handleCollision` and `handleDestruction` in "Collisions and destruction"
below.

Checked against the original in `tests/differential/test_mechmove.py` (`diff_mechmove`, about 100 s) on
`test_mechs.py`'s world: real mechs from OBJECT2.PAK with the disc's profiles and their MechActors, an AI control,
a place on the map's object map, a group and two paths each. 10000 rounds each draw one mech's state (heading,
status, the asks, legs, jumping, the jets, the jump goal, torso, turn side, hustle time, the network chunks, its
orders, its actor's gesture and jump fields, its pilot's move mode, goal, waits, target, tactical order and paths,
the group's point, the frame's length, the clock, the margins, `FireArc`, a network game now and then, the seed; the
mines and cells about it, closed gates on its path's next steps, and other mechs on its block's list) and call one of the 23 functions on both sides; the
answer, the out words, the mech, its actor, its pilot, its orders, its paths, the cells, the craters, the logs and
the seed are compared. It fails unless each of 252 branches of the original is reached; the eight it can't reach
(a mine count at the map's edge and its Assert's failing side, a class 0x18 object on the list) are listed in the
test, and the guards for them are in `tests/test_mechmove_bounds.cpp`.

## Network games (MC1-129)

A mech another machine moves runs `MechNetControl::update`, which calls slot +0x374, **`netUpdateMovement`**
(`0x0067a990`), in place of `updateMovement`; the port's `act` (`src/Object/control.cpp`) sends that slot to it for a
BattleMech. Its chunks are the vehicles' (`docs/vehicles.md`, "Network movement and chunks") with the mech's own
parts:

- **`netUpdateMovement`** first looks at the path's current step: with steps left (`numStepsWhenNotPaused`) and the
  body state 0 it sets the start-up ask (+0x180). On the path's last step and within `MoveMarginOfError[1]` of its
  point it clears that ask and takes the body state the status chunk sent (+0x1e4): 1, standing (gesture 1, sample
  0x3d when it was shut down, state 0); 2, shut down (gesture 0, sample 0x3c); 3 and 4, gestures 8 and 7. A change
  clears the pilot's orders, asks the actor for the gesture and sets the throttle to 100. Then the disable, shut-down
  and start-up asks as `updateMovement`'s (the shut down and start up without their samples here), the status,
  capture, +0x170, `updateJump` and `pivotTo` checks, and `netUpdateMovePath` with the controls and torso set from
  it. There is no +0x1a8 ask and no next path.
- **`netUpdateMovePath`** (`0x0067a440`, no slot) is `updateMovePath` without the escort's wait and without clearing
  a finished path (it answers 1 there and nothing follows). Running is the move chunk's run bit (+0x260) on sound
  legs. The turn is the facing over the frame's length (degrees a second), at most the type's `maxMechYawRate`
  either way; the steering is the turn as a share of that rate times 64, cut toward 0 (`updateMovePath`'s turn is the
  facing itself, against the rate times the frame). Walking forward the throttle
  is paced to the pilot's sprite percent within the rate; backing up past the rate takes 10 off the throttle.
- **`buildStatusChunk`** (`0x0067f150`, slot +0x254) sends the body state by a table (`0x0067f3d0`): states 0 to 8
  as 2, 1, 0, 0, 0, 0, 0, 4, 3, anything else 0, and a mech whose actor's gesture is 1 (the start-up's) as state 0. A
  jumping mech sends its landing cell (`worldCoordToMapCell` of +0x8b8) with the jump flag in place of a target;
  otherwise the pilot's last target, by the vehicles' classes. Fatal " BattleMech.buildStatusChunk: bad target type "
  for any other class, " BAD status chunk in mech: save stchunk.dbg file! " when the word doesn't unpack to the same.
- **`handleStatusChunk`** (`0x0067f430`, slot +0x258) is the vehicles' (the roster's mover from MPlayer's table at
  `0x0067f4ba`, `networkRosterMover`); its ejection is the mech's slot +0x360.
  `StatusChunk::unpack` has already turned down a roster place outside the roster or an empty one (its check sets
  `StatusChunkUnpackErr`), so the table is read only for a mover that is there.
- **`buildMoveChunk`** (`0x0067f540`, slot +0x260) and **`handleMoveChunk`** (`0x0067f6f0`, slot +0x264) are the
  vehicles', with Fatal " Bad mech movechunk: save mvchunk.dbg file! ". `MoveChunk::build`'s run bit for a mech is the
  pilot's running on sound legs (+0x8a8 0, `0x006bc5cf`); the port read it through a hook before, now from the mech.
- **`updateCriticalHitChunks`** (`0x0067f0d0`, slot +0x248) hands each critical-hit byte of list 0 or 1 (+0x678,
  0x80 bytes each; the count at +0x670) to `handleCriticalHit` (`0x0067f080`, slot +0x378: the location in the high
  four bits, the critical space in the low four) and empties the list.

`handleCriticalHit` and `handleEjection` (`0x0067e6a0`, slot +0x360) are MC1-133's: hooks until then.

Checked against the original in `tests/differential/test_mechnet.py` (`diff_mechnet`, about 100 s) on
`test_mechmove.py`'s world. 3000 rounds each draw one walker's state as that test does, then the network's: the
status chunk's body state and the ejected flag, every move mode and goal pair and the legs for `netUpdateMovePath`,
the asks for `netUpdateMovement`, the pilot's last target standing as each class of the switch (now and then on its
block's TBlk list, so a part a word names is found), path steps on the map's cells for the move chunks, a critical
list, and a network game with a drawn roster. The answer, the out words, the whole mech (its chunks byte for byte),
its actor, pilot, orders and paths, the logs and the Fatal reports are compared. Each word built is then handled by
another walker on both sides and compared again. It fails unless 196 of its 198 blocks are reached; the two it can't
reach (`MoveChunk::unpack` reporting an error: it has none to report for any word) are listed in the test. The
guards are in `tests/test_mechmove_bounds.cpp`'s `mechnet_` tests.

## Each turn (MC1-130)

**`BattleMech::update`** (`0x0067b780`, slot +0x1f8) is a mech's turn. It sets the terrain's normal under it, clears
its path lock, and clears +0x24 (the "act" flag the network reads) when it is destroyed or disabled. A mech whose
map-edge flag (+0x79c) is set and whose pilot has ejected (+0x34 of 2) stops there.

- **Destroyed** (status 2): the jets' effects end, the dynamics run, and it slides at its actor's speed along its
  frame turned 45 degrees (as every move, docs/vehicles.md). The actor is asked for gesture 8 and updated, told
  whether it's on screen. Once the actor holds its last frame (+0x8ec, taken from the actor's +0x160) the burn-out
  timer (+0x794) runs: under 0.4 seconds the type's explosion (once, +0x798), under 0 the actor marked destroyed,
  crater 6 where it stands, `InterfaceObject::RemoveMech` (`0x006d05f0`) for its part, and +0x8f0 so it happens once.
- **Live:** an awake, enabled mech that has walked a vertex since it last looked (+0x7c8) marks what it sees for its
  side (360 degrees, the scenario's sight range plus its probe's), unless god mode is on. The selection clears once
  its time (+0x88c) passes. The control runs, then a sleeping mech's actor is asked for gesture 0 (the shut-down
  ask cleared when it takes it), the dynamics run, `crashAvoidanceSystem` (when enabled) may hold it, and it moves at
  the actor's speed along its turned frame (in a jump, along the actor's jump direction at its air speed). A network
  status chunk (+0x20c, with +0x204 clear) carries a step: further from it than `WarpFactor` and the mech is put
  there; a step off the map is Fatal " mech.update: newMoveChunk stepPos not on map! ". Then the path lock, the mine
  check and the ground's height.
- **Arms:** the orders' arm-off flags (+0x18, +0x14) throw an arm as a Debris piece (the type's +0x84 or +0x88, by
  which side faces the turned torso), turned with the torso, flung sideways (45 degrees use their sine and cosine
  exactly), in the actor's paint; the actor is told the arm is gone (+0x12c, +0x130).
- **The rest:** a mech whose map-edge flag is set and that is off screen is destroyed through its type (unless its
  pilot ejected). The actor is told whether it's on screen, given the path and combat mode (a target, or the orders
  0x10 or 0x11), and updated; +0x24 is set unless it's jumping, destroyed or disabled. On screen, seen and not
  jumping, with `footPrints` on (`0x007a1c44`, 1), a walking or running gesture leaves a footprint crater (the
  type's footprint type) within two frames of each foot's frame in the type's hot spot table, turned to the facing
  in 40-degree steps (16 indexes), with the step sound 0xd; gestures 4, 7 and 0xb clear the marks between steps. The
  jets are updated.
- **Smoke:** each of the four smoke puffs (+0x8fc) loses the frame's time (+0x91c); one past 0 is deleted, the others
  follow the mech's hot spot (+0x90c) and speed and are updated. The mech is listed on its terrain block.

The pilot is read three times for nothing (its order's +0xa48, a ram, `0x0067b96d`..`0x0067b980`). The mech's
`handleFall` (`0x0067e690`, slot +0x37c) answers 0.

Gaps this turn reached and filled: `MechDynamics::update` and the AI's and network's controls read the mech's
+0x8d0..+0x8e8 through `moverHooks` (unset in the game); `MechActor::update` and `render` read the torso, arms, fall,
pilot and jump heights through a stand-in's layout. Each now reads the BattleMech's own fields (docs/objects.md, "Control"; docs/appearance.md). Still hooks:
`Jet::update` (`0x00672b20`), `RemoveMech`. (`onScreen` was one until MC1-131 ported it.)

Checked against the original in `tests/differential/test_mechupdate.py` (`diff_mechupdate`, about 3 minutes) on
`test_mechmove.py`'s world: 3000 rounds each draw a walker's state and what update reads (its docstring lists
them), run update 1 to 4 times on both sides and compare the mech, its actor, pilot and orders, the logs, the Fatal
reports, the craters, the block list, the pieces thrown, the smoke and what it saw. It fails unless 229 of 241 blocks
are reached; the 12 it can't reach are listed in the test (a footprint's angle is a multiple of 40, never 45; an
unflipped actor's facing is never below 0; a second look at the flip taken only when it is 0). The guards are in
`tests/test_mechmove_bounds.cpp`'s `mechupdate_` tests.

## Drawn (MC1-131)

**`onScreen`** (`0x0067afd0`, slot +0x4c) is the elementals' (docs/elementals.md): camera 1, the screen position
zeroed, then (camera there and on) the terrain's projection of the mech (or, with `useOldProject`, the camera's
own projection of its offset, half scale when the camera's scale is 1), and the appearance's `recalcBounds`: seen,
it keeps the turn (+0x60) and answers 1.

**`render`** (`0x0067d6b0`, slot +0x1c), each frame:

- Paused, it asks `onScreen` first. A mech on the map's edge whose pilot ejected draws nothing.
- **Its own side** (the home team's alignment), seen this turn: awake, the actor draws (at depth -150 while jumping,
  else 0); asleep, only when revealed, at depth 0. Asleep and not revealed, it skips its smoke and jets too.
- **Another side:** what the home team holds of it (its contact): 1, seen, the same as its own side's awake case;
  2, on sensors, a blip from the mission's sensor shapes by its tonnage (over 50, over 35, the rest: "mblip2",
  "mblip4", "mblip6", or "mblip1", "mblip3", "mblip5" when the camera's scale is 1), its frame +0x78 run on by the frame's time (+0x7c:
  past 0.067 seconds, frames at 14.93 a second, rounded); past the shape's last frame, back to 0 with sensor sound
  0x14. A NaN tonnage takes the light blip.
- Its smoke (the four puffs) and the two jets draw after the actor.
- **The terrain grid** (debug, `drawTerrainGrid`): the pilot's move path asked for (an Assert " NULL move path--bad
  thing " with none), a line (color 0xfc) between each step and the next at the ground's height.
- **Way points:** for the home commander's selected mechs, the pilot's queued orders as markers ("mwp", frame by
  the order's kind), joined by lines (0xeb) when the mech's +0x89c is set (as the vehicles', docs/vehicles.md).

**`openStatusWindow`** (`0x00682940`, slot +0xf0) opens a `MechStatusWindow` (0x4c4 bytes, vtable `0x0077f124`) at
the place and size asked, color 0, drawn, on the screen window, and the pilot's window 0x1e further in.
**`closeStatusWindow`** (`0x00682a20`, slot +0xf4) closes both. **`getVitalInfo`** (`0x00682a50`, slot +0x1cc)
answers the mover's size plus 6, but writes only the mover's record: the 6 bytes are never written.

**`MechStatusWindow`**: `init` (`0x00683070`, a close button on its title bar), `handleEvent` (`0x006830c0`: message
0xd closes it through the mech), `resize` (`0x006830f0`), `getMech` (`0x006829e0`), `draw` (`0x00683720`) and
`display` (`0x00683110`). Both set the title "side name (callsign)" as the vehicles' window does.

`display` is a debug window. It wipes the pane and writes, in the system font: "Status:" and the status's name,
"Combat Value:" and current/most, each of the eight locations' armor and structure, the three rear plates' armor,
"Inventory:", "Weapons:" and a line a weapon, "Misc:" and a line a part. Its `sprintf` calls don't match their
formats, so what it prints is the words its stack holds, read in turn (`mechStatusLines` builds them the same way):

- A location's line, "A(%d/%d), IS(%d/%d), %s%s", is given the armor left as a double (two words), the most armor,
  the structure left as a double and the most structure, then the damage's name and " [CASE]" or " ". So "A(lo/hi)"
  prints the armor double's two halves, "IS(most armor/structure's low half)", and the two %s take the structure's
  high half and the most structure as addresses. Unless both are 0 ("(null)(null)", no structure left and none to
  start with), the original reads memory at a number. FIX (A): nothing printed for such a word.
- A rear plate's, "A(%d/%d)", the armor double's two halves.
- A weapon's, "%s: [%s] ID(%d), H(%d/%d), AMMO(%d), RDY(%.2f)%s", is given the part's name, its location's short
  name (the item's +0x14; the frame's strings indexed past their 8 names read the damage strings, then the frame's
  other words: `init(FitIniFile)` leaves 0xff there, which reads the caller's stack), the part's number, health and
  size, the ammo totals' three words for the ammo type's next entry (one past the last type reads past the
  totals), readiness as a double, and " DISABLED" or " ". So "H(health/size)", "AMMO" is the next ammo type's first
  word, "RDY" prints its next two words as a double, and the last %s takes readiness' low half as an address.
- A part's, "%s: [%s] ID(%d), H(%d/%d)%s", takes its words as meant.
- The status's name comes from the same frame table (Normal, Disabled, Destroyed, Starting Up, Shutting Down,
  Shut Down, then the location labels): a status past 5 prints a label.

FIX (A) for each read past our memory (docs/fixes.md): a frame index past its 28 strings reads a null word
("(null)"); the totals' entry past the last type, a location past the mover's body or armor list and a part past
the master list read none.

Checked against the original in `tests/differential/test_mechrender.py` (`diff_mechrender`, about 2 minutes) on
`test_mechupdate.py`'s world with `test_gvupdate.py`'s screen: 1500 rounds each draw a walker's state and the world
render reads, run one function on both sides and compare the answer, the mech, its pilot, the logged calls and
(render) the draw list group by group and element by element; draw and display compare the title, the pane wiped,
and every line written, its place and text. It fails unless all 156 reachable blocks of `onScreen` and `render` are
reached (9 more are the draw list's pool full, where the game stops first). `openStatusWindow` and the guards are
in `tests/test_mechrender_bounds.cpp`.

## Weapon fire (MC1-132)

`BattleMech::fireWeapon` (`0x0067ff00`, slot +0x328) and `handleWeaponFire` (`0x00681970`, slot +0x32c), with the
four the mech has its own of: `relFacingTo` (`0x0067e2b0`, slot +0xe8), `isWeaponReady` (`0x0067e380`, slot
+0x2cc), `calcAttackChance` (`0x0067e3d0`, slot +0x300) and `calcHitLocation` (`0x0067e450`, slot +0x50). The
shared pieces are the vehicles' (docs/vehicles.md, "Firing"): the server's chunk, the miss point, the effect made and
connected, the tail. Neither function reads the weapon's heat (master +0x54): a mech's shots make no heat here.

**`relFacingTo`** is the mover's angle to the point, plus the torso's turn (+0x8e0) for hit locations 0 to 3 and 8 to
10, plus the left arm's (+0x8e8) and the torso's for 4, the right arm's (+0x8e4) and the torso's for 5, nothing for 6,
7 or any other (the byte table at `0x0067e350` into the jump table at `0x0067e33c`). Below -180 (or NaN) it adds 360,
above 180 it takes 360 off, once.

**`isWeaponReady`**: a broken item is not ready; else ready unless its ready time is after now (a NaN time is ready).
There is no check that the index is a weapon's (the vehicle's has one).

**`calcAttackChance`**: a weapon outside the weapons (`numOther` to `numOther + numWeapons`) is -1000. With a pilot,
`RankVersusChassisCombatModifier[rank][mech class]` (rank +0x20 of the pilot, class +0x8a0 of the mech, signed) is
added to the modifiers; then the mover's chance (docs/movers.md), its exact x87 value.

**`calcHitLocation(attacker, weapon, source, type)`**: the section is `MechHitSectionTable[source]` (`0x00790bfc`: 1,
1, 0, 2, 1); the side is from the mech's `relFacingTo` the attacker (or, with none, `RandomNumber(360) - 180`): 0
for -45 to 45, 2 for over -135 and under -45, 3 for over 45 and under 135, else 1 (NaN too). Source 3 on a mech
whose actor's state (+0xd4) is 7 is side 0, section 1; 8, side 1, section 1. Then `RandomNumber(100)` walks row
`side + 4 * section` of `MechHitLocationTable` (`0x00790d94`, 12 rows of 11 percentages, each row 100): the
location is where the roll falls, 0 to 10.

**`fireWeapon`** answers 1 (status 5, 4, 1 or 2, or `getBodyState` 0, 7 or 8), 3 (not ready), 4 (no shot), else 0.

- **No shot (4):** a camera drone target made less than 2 seconds ago; a destroyed target; no line of sight; out of
  range (a network client skips the range check); no line of fire (asked only of a weapon whose missile type isn't
  1, 2 or 3); no shots left.
- **The roll:** the target's `relFacingTo` the mech is the shot's entry angle. The chance is `ftol` of the x87 value
  of the virtual `calcAttackChance` (the range argument unused), the roll `RandomNumber(100)`.
- **Skill points:** each shot at a target whose alignment is -1 adds `SkillTry[3]` to the pilot's skill points and
  counts the shot (pilot +0x88); at any other target, a tenth of it, uncounted. A hit adds `SkillSuccess[3]` the
  same way (counted at +0xa8).
- An aimed shot (aim not -1) by a moving mech has chance 0. A hit with an aim keeps the aimed location; else the
  target's `calcHitLocation(this, weapon, 0, attack type)`.
- The target's pilot (classes 2, 3, 4, 8) gets `updateAttackerStatus`; the weapon's recycle starts.
- **Hit, missiles (form 9):** all of a streak's missiles, else `clamp(ftol((n + 1) * 0.5), 1, n)`; the target's
  anti-missile systems take some; the damage is the part's times what's left. None left: no effect, no chunk.
- **Hit, one shot:** the part's damage. With no target the location is -1 and the pilot's tactical order is cleared.
- **Miss** (a streak's miss skips all of this, `0x680fac`): a shot is used; missiles are `clamp(ftol(n * 0.5 + 0.5), 1, n)` (none: the tail only).
  The miss point is the vehicles'. The server's chunk is a location target.
- The effect is connected at the mech's hot spot: the body location the weapon is mounted in (item +0x14), its hot
  spot number (+0x10).
- **No effect made** (`createObject` answering none): the point the shot was at, if any, sets off the mine of its
  tile. A tile whose mine bits (word 1) are 0x1000 of 0x1800 or 0x4000 of 0x6000 makes `MineExplosion` there
  (`MineSplashDamage`, `MineSplashRange` meters) and is marked gone off (both bit pairs set). A hit on a mech target
  with no point sets off nothing.
- Asserts: " Mech.FireWeapon: Bad Hit Location " (a hit at -2), and " WeaponHitChunk.build: damage round error " when
  a missile shot's damage isn't a whole number of quarter points (a chunk holds quarters).

**`handleWeaponFire`** (a shot another machine sent): the recycle starts and a shot is used. A hit of missiles takes `numAntiMissiles` from the target's anti-missile ammunition and, with
missiles that hit, makes the effect with the sent location and entry angle. A miss asserts no target and a point; a
streak's miss is " Mech.handleWeaponFire: streaks shouldn't miss! " after `DebugWeaponFireChunk`. With 200 or more
objects on the weapon list no effect is made (the mine instead). The tail: the target's pilot's
`updateAttackerStatus` and `triggerAlarm`, then the vehicles' tail.

**Hit locations past the body:** a mech has 8 body locations (`init`), but `calcHitLocation` answers up to 10. The
effect's target hot spot is read from the body location the hit names (+0x10 of its 0x14 bytes), so a hit at 8 to
10 reads it past the mech's body block (0xa0 bytes in `objectCache`): the next block's bytes. FIX (A): 0
(`bodyPartOf`, docs/fixes.md).

`Mover::relFacingTo` (`0x00685e80`) takes an unordered length as 0 (no normalizing) and an unordered cross product
as below 0 (the angle as it is): a mech standing at a NaN position faces 180, not -180.

Checked against the original in `tests/differential/test_mechfire.py` (`diff_mechfire`, about 3 minutes) on
`test_mechmove.py`'s world: 10000 rounds each draw two walkers' state, the weapon, pilot, target, point, network
game, mines and lists, then run `fireWeapon`, `handleWeaponFire` or one of the four alone on both sides and compare
the answer, the effect made and connected, both walkers, their pilots, the chunks, the map's cells and the Fatal
reports. It fails unless every block of the six is reached but `handleWeaponFire`'s streak miss (an Assert). The
guards, and the shooter, target or point off the map the test keeps clear of, are in
`tests/test_mechfire_bounds.cpp`.

## Damage, criticals and ejection (MC1-133)

`BattleMech::handleWeaponHit` (`0x0067f940`, slot +0x5c), `injureBodyLocation` (`0x0067f810`, +0x320),
`destroyBodyLocation` (`0x0067ed10`, +0x318), `calcCriticalHit` (`0x0067ee80`, +0x31c), `hitInventoryItem`
(`0x0067e800`, +0x308), `handleCriticalHit` (`0x0067f080`, +0x378), `transferHitLocation` (`0x0067e580`),
`pilotingCheck` (`0x00678660`, +0x1ec), `handleEjection` (`0x0067e6a0`, +0x360), and the small ones:
`relViewFacingTo` (`0x00676910`, +0xec: `relFacingTo(goal, 1)`), `weaponLocked` (`0x0067f900`, +0x290:
`relFacingTo(goal, item +0x14)`), `isWeaponWorking` (`0x00682e10`, +0x2d0: not broken and `getWeaponShots` not 0)
and `getTotalEffectiveness` (`0x00682e50`, +0x274). With them, the pilot's `MechWarrior::injure` (`0x006a2c10`) and
`eject` (`0x006a2d50`), and the mover's `ammoExplosion` (`0x0068cab0`, +0x324), `getInventoryDamage` (`0x00687f40`),
`isWeaponWorking` (`0x0068c230`), `pilotingCheck` (`0x006873c0`: clears +0x1a8) and `weaponLocked` (`0x0068b360`:
`relFacingTo(goal, -1)`). Slot +0x324 has no override: the vtables of Mover (`0x0077d7ac`), BattleMech
(`0x0077ecb0`), GroundVehicle (`0x0077e208`) and Elemental (`0x0077d424`) all hold `0x0068cab0` there.

The tables are the exe's data (`loadMechGameSystem` `0x00674ac0` would read them from a file; unported):
`CriticalHitTable` (`0x00790d54`: 58, 83, 97, 100), `MechTransferHitTable` (`0x00790e18`: 1, -1, 1, 1, 2, 3, 2, 3),
`MechArmorToBodyLocation` (`0x00790e20`: 0 to 7, then 1, 2, 3 for the rear plates), `NumLocationCriticalSpaces`
(`0x00790bdc`: 6, 12, 12, 12, 12, 12, 6, 6).

**`handleWeaponHit(shot, addChunk)`** always answers 0.

- In single play, with `CantTouchThis` set, nothing happens to the player's mechs.
- The chunk is sent first when asked (`sendWeaponHitChunk`). `BadGuy` becomes the attacker even if nothing
  follows.
- Nothing more for these: no damage (not above 0, NaN too), location -1, or a destroyed mech.
- The shot's part decides whether the hit is internal: -4 is internal, a part above 0 is internal when it is
  ammunition (form 10), anything else is outside.
- The damage is added to the damage tallies (+0xec, +0xf4).
- The side the hit came from: the torso's turn plus the entry angle. From -90 to 90 sets the front-hit flag (+0x8cc).
  Outside -91 to 91 sets the rear-hit flag (+0x8c8). Between the two ranges, neither.
- Two damage or more on the head wounds the pilot by 1, and it may eject.
- **Plating left, outside hit:** the plate takes the damage.
  - What gets past the plate goes to the body location (`MechArmorToBodyLocation`).
  - When it is enough to destroy the location, the rest passes on to `transferHitLocation`'s location. The center
    torso and head pass nothing on.
  - An outside hit through the plate plays radio message 0x20.
- **No plating, or an internal hit:** the body location takes it.
  - Internal damage left over in a location with CASE (body word +0) goes to the rear plate (9 for the left side, 10
    for the right, 8 for the others). Nothing passes on.
- **Passing on:** a network server sends the rest on with a chunk, a client drops it, and single play passes it on
  without one.
- **The tail:**
  - The pilot is told: alarm 1 with the attacker's part id, or 10 for a hit from no part.
  - The combat value is worked out again (`calcCV`).
  - A mech disabled by this hit tells the attacker's pilot (alarm 0xc).
  - The shot is put back as it came.

**`injureBodyLocation(location, damage)`**:

- The first center torso hit starts the clock (+0x8c4 set to now while it is below 0).
- The damage comes off the structure. Damage at or past the structure leaves 0.
- With structure left, the location's state is 0 above half its most, else 1. Then the leg and torso statuses are
  worked out and `calcCriticalHit` runs, and the answer is 0.
- With none left (NaN too), `destroyBodyLocation`, and the answer is 1.

**`destroyBodyLocation(location)`**:

- Once only (state 2).
- The structure goes to 0. A leg makes a piloting check at 100 (a sure fall for a pilot).
- Every critical space that holds an item and isn't marked yet is marked and its item hit (with no sparks).
- The center torso:
  - Hit when the clock (+0x8c4) is not yet past: the pilot's alarm 6 and the type's `handleDestruction`.
  - Otherwise, when the engine has not been hit (+0x170 not above -1): disabled.
  - Otherwise, within 5 seconds of the engine hit: destroyed; after them, disabled.
- A side torso takes its arm with it.
- An arm sets its arm-gone flag (+0x8d0 left, +0x8d4 right).

**`calcCriticalHit(location)`**:

- A network client rolls none. Nor does a location with no parts in its spaces (+4).
- `RandomNumber(100)` against `CriticalHitTable`:
  - under 58, none;
  - under 83, one;
  - under 97, two;
  - else three for the torsos, and the location destroyed outright for the head, arms and legs (a network game sends
    critical 0xf).
- Each critical rolls `RandomNumber(parts in the location)` and walks the spaces by their parts' sizes (master +0x40).
  The space is marked, its item hit, and a network game sends a critical chunk.

**`handleCriticalHit(location, space)`** (a chunk's): 0xf destroys the location, else the space's item is hit.

**`hitInventoryItem(item, noEffects)`** answers 0.

- The item loses a point.
- With the Game System debug window open, and the plate over it (both plates for the torsos) holding points, it
  prints four lines: blank, stars, "INTERNAL COMPONENT HIT: mech (pilot)", "part in LOCATION by attacker".
- An actuator or gyroscope part makes a piloting check (at 0).
- When the item's damage reaches its part's disable level (master +0x4a), it breaks. What breaks:
  - a sensor stops;
  - the engine is disabled, and its hit time is now + 5 seconds;
  - a weapon's effectiveness, longest range and optimal range are worked out again;
  - CASE clears its location's CASE;
  - ECM and the jammer leave the team.
- A break, unless `noEffects` is set:
  - sound 0x13;
  - sparks (`createObject(0x3f)`) at a hot spot: the type's weapons + 2 for cockpit and simple parts, + 0 for
    actuators and weapons, + 1 for the rest;
  - smoke (`createObject(0x1c2)`) in the first free of the four smoke slots, at a random weapon hot spot, for 15
    seconds.
- Health 0 then:
  - a cockpit wounds the pilot by 6 (no ejection);
  - a leg actuator makes a piloting check at 100;
  - ammunition explodes.

**`pilotingCheck(flags)`** (+0x1a8 is the fall it sets):

- A network client makes none, nor a mech already falling.
- The roll is `RandomNumber(100)`, plus:
  - 20 for flag 2;
  - 100 for a leg gone (NaN too);
  - 100 for a broken gyroscope, 30 for a hit one;
  - 10 for each leg actuator broken.
- Flag 1 is a jump: the target is the pilot's jumping skill plus `PilotJumpMod`. Otherwise it is the piloting skill.
- A roll under the target is no fall.
- The skill's points gain `SkillTry`, and `SkillSuccess` on no fall.

**`getTotalEffectiveness`**: the working weapons' share times the armor's (head, center torso front or rear, whichever
is lower, arms and torsos weighted) times the pilot's wound factor (1, .95, .85, .75, .5, .3, 0 for 0 to 6 wounds).
A disabled or destroyed mech is 0.

**`handleEjection`** answers 1:

- Only a pilot of status 0 or 1 ejects.
- The pilot ejects. The mech marks it (+0x790), and its head is destroyed.
- A parachute (`createObject(0x1e4)`, a projectile laser) is placed at the hot spot after the weapons'. It flies at
  that point moved -1000, +1000, +300.
- The mech is disabled (3) and taken off the interface (`RemoveMech`). The side's "destroyed" cue is set.

**`MechWarrior::injure(damage, tryEject)`**:

- Only a pilot of status 0. It says radio message 0x21 for any damage, and the wounds add up.
- Under 6 it answers 0.
- At 6:
  - With `tryEject`, it counts a try (+0x70) and gains `SkillTry[0]`.
  - A pilot that ejects (+0x38) also counts an ejection (+0x90), gains `SkillSuccess[0]`, has its wounds set to 5
    and ejects its unit. A failed ejection puts the wounds back to 6, which never happens for a mech.
- Still at 6: radio message 0x1d, and the pilot is out (status 4).
- The unit is disabled (2) and its group told. The radio is switched off. The answer is 1.

**`eject`**:

- Only a pilot of status 0 or 1. It adds a wound when under 6.
- At 6, radio message 0x1d and status 4. Otherwise 0x1c and status 3 (ejected).
- The unit is disabled (3), the group told (`handleMateEjected`), and the radio switched off.

**`Mover::ammoExplosion(item)`**:

- The pilot is wounded by 2 and may eject.
- The blast is `ftol` of the ammunition's value (master +0x58) times the rounds left, at most 254.
- The rounds go to 0 and come off the type's total.
- A hit of that much at the item's location follows (internal: the part is ammunition), with no chunk.
- Asserts: the index in the ammunition range, the type in the totals. Fatal: type -1.

Checked against the original in `tests/differential/test_mechhits.py` (`diff_mechhits`, about 4 minutes) on
`test_mechfire.py`'s world.

- **Each round draws:** a walker's plates, body locations, critical spaces, items, ammunition, clocks and flags, its
  pilot, the cheats, a network game or none, and whether objects are made.
- **Then one of the 17 functions runs on both sides.** Most often it is `handleWeaponHit`, with shots from every side
  and angle at every plate.
- **Compared:** the answers, the shot, both walkers with their parts and pilots, the objects made, the calls out, the
  chunks, `BadGuy` and the "destroyed" cues.
- **Parts patched:** for a round, now and then, a part the mech holds is changed in the master list on both sides.
  - The disc's gyroscopes are whole at 1 point, so one is made whole at 3 to reach the "hit" case.
  - The master list has no jammer (form 18), and none of the test's eight mechs holds CASE or a part of form 15 or
    19, so another part is given one of those forms.
- **Blocks not reached, each named in the test:** the debug window's lines, the asserts and the Fatal the bounds test
  covers, and `injure`'s failed ejection.
- **The guards:** `tests/test_mechhits_bounds.cpp`.

## Collisions and destruction (MC1-351)

`CollisionSystem::checkExtents` (`docs/collisions.md`) calls each side's type's `handleCollision`, then its
`handleDestruction` on a hit. The mech's (`BattleMechType`, `0x00675380` and `0x00675f80`):

- **`handleCollision`** answers 0 always. A network client does nothing (only the server, or a game with no network).
  It switches on the other object's class:
  - **A mech (2) or a vehicle (3).** For a mech of another side, the other's attack order (code 0x10) counts one at
    its pilot's +0xe8; failing that, the other's jump order (4) with this mech's own jump order aimed at itself counts
    one at this pilot's +0xf0. Then "jumped" is worked out: this mech jumping (+0x8b4), or having landed (+0x8b0, the
    landing time, cleared to -1 when read) under half a second ago; for a mech, the other's jump or landing too. The
    same side bumps only when one has jumped; another side bumps when one has jumped or when either has the other as
    its ram target (attack order 0x10 with kind 2). Not again while this mech is collision-free from that object
    (+0x4c, until +0x50, set to now + 2 s on each bump). On a bump: the frame turns 90 degrees in its own plane. If
    this mech jumped, each takes a hit from the other (this mech at attack source 3, the other at 2) of the other
    mech's tonnage times 0.01 (same side) or 0.1, plus 0.5, both hits sized by the other (a quirk: the landed-on mech
    is hurt by its own tonnage), and an explosion 0x290 at the other; if only the other jumped, nothing more (its own
    call does the hits); with no jump (a ram), this mech takes that hit (source 1). Then it bounces to the next cell,
    and a sound (4) plays unless both are on the same side.
  - **An elemental (4)** of another side, rammed (either's ram target): unless collision-free or a building's marine,
    this mech takes `elmDamageOnImpact` (gamesys `[Elemental:Collision] DamageOnImpact`) and sound 0x1e plays.
  - **A building (0x10, 0x1b):** unless collision-free, a mech moving no faster than `mechCollisionThreshold`
    bounces; one shot of the building's tonnage times 0.1 plus 0.5 hits both the mech and the building. Sound 4.
  - **A tree (0x15):** unless collision-free, a mech lighter than `tonnageCollisionThreshold` (its type's +0x3c) turns
    by `threshold / tonnage * treeDeflection` degrees (the x87's own rounding: floats at some steps, the third row
    kept). Sound 4.
  - **0x1d:** unless collision-free, the frame turns 90 degrees and it bounces. Sound 4.
- **`handleDestruction`** answers 1. Its callers: `checkExtents` on a collision's hit, `destroyBodyLocation` when the
  center torso goes and the mech isn't shut down instead, `update` when a mech with `checkMapEdge` leaves the screen,
  `Scenario::destroyPartObject` (ABL) and the debug key Z. With no pilot, the original's Fatal. The group's point is cleared if this mech is
  it; its sensor is disabled; +0x794 = 0.8. A mech leaving by the map's edge (+0x79c) radios alarm 8 and is taken off
  the interface. Otherwise alarm 7 (with the collider's part id), status 2 (destroyed), +0x8ec and +0x798..+0x7a4
  cleared, every body location destroyed, and `friendlyDestroyed` or `enemyDestroyed` set by its side.

A set `objectTypeHooks` member still stands in for both (the earlier mech differentials log the calls through it).
Checked in `tests/differential/test_mechhits.py` (both real on both sides: every class the switch takes, both sides,
rams, jumps and landings, the collision-free object and time, the thresholds, a network client); the FIX (A) guards
in `tests/test_mechhits_bounds.cpp`.

## The rules file (MC1-186)

`loadMechGameSystem` (`0x00674ac0`), called by `Scenario::init` (docs/scenario.md, "Loading a mission"), reads
GameSys.fit's mech blocks, returning at the first failed read (the Movement block's crash and jump keys excepted: each
is kept only when read):
- `[Mech:Class]`: MaxLightMech into `MechClassWeights[1]`, then MaxHeavyMech into both `[2]` and `[3]` (`0x00674afc`
  and `0x00674b15` push the same string, `0x00790f60`; the exe never names MaxMediumMech). With the disc's file the
  weights become 35, 75, 75: `getMechClass` gives light under 35 tons, medium under 75, assault from 75, never heavy.
- `[Mech:Movement]`: JumpCost, CrashAvoidSelf, CrashAvoidPath, CrashBlockSelf, CrashBlockPath, CrashYieldTime (none in
  the disc's file), PilotCheckConditions[2], PilotCheckTerrainEffect[64].
- `[Mech:FireWeapon]`: AttackerMoveModifier[9], HitLocationTable (132 bytes into `MechHitLocationTable`),
  TargetMoveModifierTable[10].
- `[Mech:Damage]`: CriticalHitTable[4], MechTransferHitTable[8], MechSalvageChance.
- `[Mech:Collision]`: collisionThreshold, objectThreshold, tonnageThreshold, treeDeflection, pivotAngle, pivotThrottle.

## The info window (MC1-293)

`InfoWindow` (`0x00694d00`, `0x00694d80`; a title window of 0x4c8 bytes) and `DrawMechInfo` (`0x00694de0`) draw "Damaged bits of
<mech>" and a line, "<where> <component>", for each broken part of the mech whose part number the window holds. Nothing makes the
window or points its paint routine at `DrawMechInfo`: ported for preservation, never called. `display` redraws every 500 ms.
Guards: no title bar, an object that is not a mover, a part number past the 8 location names, a master id past the master list.

## The pilot's leftovers (MC1-293)

Never called, ported for preservation: `lockTacOrderQueue` and `unlockTacOrderQueue` (the flag at +0xd78), `checkSkill` (counts a try,
and on a pass a success, never for skill 2; answers skill times modifier less a roll of 100 less 1: not a yes or no),
`getAttackTargetPosition` (clears the attack orders when there is no target), `setDebugFlag` and `getDebugFlag`.
`getAttackTargetPoint` (`0x0066cee0`) has two callers, both ported and reading the point directly: folded. `orderUseOrbitRange`
(`0x006a9a00`) was ported inline in `warrior.h`. The allocators `ColorRange::operator new` and `delete` (`0x006b2220`, `0x006b2240`)
have no callers (arrays use `new[]`); `LogMechList`'s (`0x006eae40`, `0x006eae60`) were already ported.
