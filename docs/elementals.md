# Elementals

Elementals are the Clans' armored infantry, and the marines a building sends out are elementals too (the scenario's
`DefaultPilotId` 653 is the `ElementalType` "Hicks", its profile `Pem00001.fit`; how a building makes them:
`docs/buildings.md`, "Marines"). The original's `elemntl.cpp` (`L:\mcx\Object\`, 33 functions, about 14.4 KB) is
ported in three parts:

- **Part 1 (MC1-109):** making one, its profile, its control, hits, its combat value and the small virtuals.
- **Part 2 (MC1-110):** movement.
- **Part 3 (MC1-111):** drawing and firing.

The type (`ElementalType`), the actor (`ElementalActor`, `docs/sprites.md`), the AI control and its orders
(`ElementalAIControl`, `ElementalControlData`, `docs/objects.md`) and the dynamics were ported before.

## The object

| Class | Size | Heap | What |
|---|--:|---|---|
| `Elemental` | 0x8d8 | `objectCache` | class 4 (+0x4), vtable `0x0077d424`, a `Mover` (`docs/movers.md`) and from +0x8a0: jump range (+0x8a0, the profile's), +0x8a4 (-100), jumping (+0x8a8), the jump's goal (+0x8ac), +0x8b8, +0x8bc, its health whole and now (+0x8c0, +0x8c4: `init()` sets both to 11, then the type gives the whole and the profile the now), +0x8c8, whether its type can jump (+0x8cc), +0x8d0, the unit carrying it (+0x8d4) |

`createInstance` (`0x0065b4b0`) runs the chain the original's constructors inline:

1. `BaseObject::init`, `GameObject`'s constructor, `BigGameObject::init`.
2. The frame reset to the world's (`frame_of_ref::reset_to_world_frame`, `0x0065b550`).
3. The status and move chunks' `init`, then `Mover::init` and `Elemental::init`.
4. `init(type)`. When it fails, there is no object and the block stays in the heap, as the original.
5. Its id, the next one.

`init(type)` (`0x0065bd10`) does the following:

- gives it its type's side and whole health;
- makes its dynamics from the type's (`-0x5fff8` with no room);
- makes an `ElementalActor` for the type's appearance: `-0x2fff7` with no such appearance, `-0x2ffff` with no room,
  `-0x5fff6` when the appearance isn't an elemental's (`0x08xxxxxx`), the actor already made;
- sets its class to 4 and +0x7c8 to 1000;
- copies whether the type can jump (+0x8cc).

What no init writes is what `objectCache`'s block held, on the original. Mover's fields like that are listed in
`mover.h` ("init leaves it").

`setControl` (`0x0065bf00`) takes a control kind and an orders kind:

- **Control 1** is the player's control (`PlayerControl`), **2** the AI's (`ElementalAIControl`), **3** keeps the one it has. Anything else answers `-0x5fffb`.
- 1 and 2 let the old control go, but not its orders: those stay in the heap, in both.
- **Orders 3** are `ElementalControlData`. Any other kind answers `-0x5fff9`, with the control already set.

## The profile

`init(FitIniFile*)` (`0x0065c0b0`) reads the profile in a fixed order. A missing entry's error is the answer, and
what was read before it stays.

1. **Header:** FileType must be "ElementalProfile", else -1. `PE000001.FIT` on the disc is a ground vehicle's profile, and answers -1.
2. **General:**
   - Name: the interface name, from `systemHeap`;
   - CurTonnage, CurHealth;
   - icon: 19 bytes, into the mover's name field.
3. **Engine:** MaxMoveSpeed (a byte), JumpRange (a float).
4. **InventoryInfo:** NumOther, NumWeapons, NumAmmo (bytes). The items come from `objectCache`: -2 when there is no room, which includes a profile with no items at all. The inventory pointer is then null: an inventory from an earlier profile is let go of, not freed.

Then the items, each from its own block "Item:<n>" (every kind has the same fields set by `init`: health from its part, working, an amount of 1 and no ammo type; the rest stay as the block has them):

- **The other items** (MasterID). A cockpit, engine, life support, ECM or probe has its index kept. A sensor gets a sensor from the manager, set to its part's range. An anti-missile system (by its master id, either side's) is added to the list at +0x150 (a count, then the indices). The 16th is a Fatal, "Too many Anti-Missile Systems", and the list goes on: past the 31st its indices are written over the fields after it (+0x170 on: the float at +0x170, the speed at +0x178, the frame flags, the group pointer, up to +0x1d0), and from the 128th, its count read as a signed byte, over the fields before it (+0xd1 to +0x150: the name's end, the inventory and ammo pointers and counts, the pilot and sensor pointers, the weapon ranges), the 255th over the count itself. Kept, as the original: it stays inside the object.
- **The weapons** (MasterID, FacesForward):
  - Effectiveness is damage × 10 / recycle time, then times the long range × (1/24 as a float), each step through `_ftol`.
  - Each weapon has 31 range ratings, 8 bytes each, cleared, from `objectCache`. With no room, it's a Fatal.
  - The weapon's effect type is loaded, its number from `weaponFXTable` (32 words at `0x00793dd0`).
  - An anti-missile system among the weapons goes on the list too.
- **The ammo:**
  - Amount is read as a long, else as a byte; -1 means the part's own count.
  - The type is -1 until matched.
  - Its health is the part's.

Then:

- the ammo totals (`Mover::calcAmmoTotals`, `docs/movers.md`);
- each weapon's and each anti-missile system's ammo type;
- the longest-range weapon;
- the weapons' effectiveness, the most it can be, then now;
- the combat values, whole and now. An elemental whose type can't jump (a marine) gets 50000 for both.

`loadElementalGameSystem` (`0x0065a8b0`) reads `gamesys.fit`:

- `[Elemental:Collision]`: DamageOnImpact (`0x007dd0c8`).
- `[Elemental:Combat]`: NoJumpRange (`0x0078f100`, 75 by default). Missing, it is an Assert, and the answer is still 0.

## Combat value

`calcCV(maximum)` (`0x0065c9c0`) adds up:

- the weapons' CVs (all of them with maximum, else the working ones), times `(speed - 18) / 18 + 1`;
- its health (whole with maximum, else now);
- **the float in bytes 0x1c to 0x1f of the mover's name field** (+0xe4). The icon name is read into the first 19 bytes of that field, so this is whatever the field's tail holds. A kept quirk. Nothing in an elemental's creation writes +0xe4 (mechs and vehicles write their tonnage class there), so it holds what the object's block in `objectCache` held: in a mission's fresh heap the `0xff` fill that `UserHeap::init` (`0x00647d40`) writes, a NaN. The sum is then NaN and `_ftol` answers 0 (the low word of the 64-bit indefinite), so a jumping elemental's combat values are 0 from the start, and stay 0 when `handleWeaponHit` works out the current one again. `createInstance` copies those four bytes from the block (MC1-427; until then the port read 0.0 and gave an elemental its health and its weapons' worth). A block reused from an object freed earlier in the mission held that object's bytes in the original; the port's blocks hold only the fill and the heap's headers, so a reused one can differ.
- ten times the target-movement modifier for its speed. `TargetMoveModifierTable` (`0x00790d58`) is five rows: up to 6, 12, 18, 27 and 999 m/s give 0 to 4. A speed past 999 reads the word after the table, which is `MechClassWeights[1]`'s bits read as an integer; the port reads that global by name (FIX (A)).
- the other items' CVs.

The sum goes through `_ftol`.

## Hits

`handleWeaponHit` (`0x0065e600`) ignores a hit in these cases: no shot, no damage, hit location -1, or the elemental is already destroyed. Otherwise:

- The attacker becomes `BadGuy`.
- The damage comes off its health through `_ftol`.
- **At under 1 health,** its pilot hears it is incapacitated.
  - A marine (its type can't jump) has its pilot's alarm 7 triggered. +0x794, +0x8b8 and +0x798 are cleared, its status is 2 (destroyed), and the interface's `RemoveMech` gets its part id.
  - A jumper is its type's to destroy (`ElementalType::handleDestruction`).
- **Either way:**
  - The damage is added to +0xf4 and the damage rate's tally.
  - The pilot's alarm is triggered: 1, or 10 for a shot with no weapon (master id below 0) from an attacker, the cause being the attacker's part id.
  - The combat value is worked out again.

## Fired (MC1-163)

`fireWeapon` (`0x0065e730`, slot 0x328; arguments: the target, the range, the weapon's item index, an attack type
(passed on to the target's `calcHitLocation`), the aimed location (-1: none) and a point) answers:

- **1** when its status is 1, 2, 4 or 5; **3** when the weapon isn't ready; **4** when no shot is made:
  - a camera drone (class 0x1c) less than 2 seconds old (+0xbc, the start time), a destroyed target, or no line of
    sight to the target (or to the point, with no target);
  - the weapon out of range (this machine not a client of a network game);
  - a weapon whose master's +0x64 isn't 1, 2 or 3 and which has no line of fire;
  - no shots left (`getWeaponShots` 0), or an aimed shot with a missile weapon (form 9).
- **0** when it shot. Hit or miss, its steps are:
  1. Its attack chance (`0x0065e590`: Mover's, for a weapon index, else -1000) is truncated by `_ftol` from the value
     the x87 holds (not the float it is returned as), a roll 0 to 99 is drawn, and its pilot's shots tally (+0x88) goes
     up, its hits tally (+0xa8) too when the roll is under the chance.
  2. A target of class 2, 3, 4 or 8 has its pilot hear of the attacker (`updateAttackerStatus`, with this part id and
     the time).
  3. An aimed shot while moving (speed over 0) has a chance of 0. The weapon starts recycling.
  4. **A hit** (roll under the chance) takes a shot unless the weapon has no ammo (9999), then makes the effect. A
     missile weapon (form 9) sends its master's missile count (+0x60), halved and rounded up unless the weapon is a
     streak (+0x78 bit 0), less what the target's anti-missile systems shoot down (their ammo reduced by that), in
     clusters (an SRM's or LRM's: `ClusterSizeSRM` and `ClusterSizeLRM` to a shot, one object for all; other types, one
     missile to a shot, one shot); each shot's damage is the master's +0x58 times its cluster. A shot at a class 2
     target takes its location's byte at +0x10 of its body as the effect's hot spot. The effect is the master's +0x7c
     number's type (`weaponFXTable`), made by `createObject` and put at the end of `weaponList`: a bullet takes the
     shots (up to 5) and joins its owner and target; a laser and a projectile laser join them and take the shot.
  5. **A miss** does nothing for a streak weapon, else takes a shot too and makes the same effect with a hit location of
     -1, aimed at a point about the target: a missile weapon at (random 0 to 49, 0 to 49, 0) less 25 in x and y; any
     other weapon at (random 0 to 49, 0 to 49, 0), not less 25 (as the original has it), both added to the target's
     position, three random numbers (the last of range 0) drawn in x, y, z order.
  6. The target's pilot's alarm 0 is triggered (cause: this part id). An elemental on side 1 (side -1) that isn't
     revealed reveals the map about it (`Terrain::markRadiusSeen`, 360 degrees, the scenario's +0x27c, as who 2 (1))
     when any mech of the Clan (Inner Sphere) list is within the scenario's sight range (+0x278). Its group is told
     (`handleMateFiredWeapon`).
- The shot's entry angle is `relFacingTo` the target from its own position.

Only the answer, the effect's fields and the random numbers are the elemental's own; the effect's own update and the hit
it deals are the shots' (`docs/shots.md`).

## The rest

- `isJumping` answers +0x8a8 and copies the jump's goal.
- `getJumpRange`, for one whose type can jump: 32 offsets at a cost of 20, and a range of a vertex's width in world units. For one that can't, 0, with the counts untouched.
- `getVitalInfo`: Mover's record, then the jump range, +0x8bc and the two healths, each word copied as it is.
- `calcAttackChance` is Mover's (`0x0068c770`) for a weapon index, and -1000 for anything else.
- `getThrottle` is the orders' throttle.
- `canJump`: the jump range is over 0.
- `getPositionFromHS` is its position.
- `getBodyState`, `calcHitLocation`, `hitInventoryItem`: 0.
- `inTransport`: it has a carrier. `isMarine`: it can't jump (no jump range; not the type's flag, which the hit reads). `canFireWeapons`: it isn't jumping.

## Movement (MC1-110)

`src/Object/elemntl.cpp`, vtable +0x36c to +0x380, plus `updateMovement` (+0x234) and `update` (+0x18). The
original's order, from the asm:

- **`updateMovement`** (`0x0065d7f0`), each frame. A disable, shut down or start up asked for stands it still (the
  actor's gesture goal 0; the asks cleared when the actor takes it) and stops the throttle. Captured, or status 1,
  4 or 5: nothing. Then a jump under way (`updateJump`) or a pivot (`pivotTo`) takes the frame. Else a marine
  (its type can't jump) whose path has no steps orders itself a move to a point up to 200 away on each axis
  (`RollDice` picks the side, `RandomNumber` the distance), the goal is reset (`updateMoveStateGoal`), the path is
  followed a step (`updateMovePath`), a finished path asks for the next way point (`setNextMovePath`), a new move
  mode is the pilot's, and the throttle and steering go to the orders (`setControlSettings`).
- **`updateJump`** (`0x0065cb70`): not jumping, 0. The actor not yet jumping: with the jump readied, the orders
  ask for it (+0x08 1, the distance to the jump goal in +0x0c, throttle 0); not readied, the jump is over (the path's
  steps put back, the next step, the last valid position here). In the air: steering toward the goal, the turn
  this frame cut to the type's yaw rate (at most 180), as a share of 64; within 5 degrees, none.
- **`pivotTo`** (`0x0065ccf0`): by the pilot's move mode and its goal. Mode 3 turns to face the path's next point
  (done within 15 degrees), mode 4 turns its back to it (done within 15 of behind, then mode 2, walking backward,
  when that's the goal), mode 5 turns to its target or its attack point (done inside its fire arc). Each stands still
  first. **Quirk, kept:** mode 4 clears the orders' byte +0x9 (`0x65cec3`), the second byte of +0x08, where modes 3
  and 5 clear the throttle (+0x10).
- **`updateMovePath`** (`0x0065d1d0`): the step reached (within `MoveMarginOfError`, the last step's own margin) is
  passed; a step whose direction is over 7 is a jump (jump 2). Mode 1 with goal 1 runs at the point (throttle 100,
  steering when more than 5 degrees off); mode 2 with goal 2 backs toward it (throttle -100). Any other goal pauses
  the path and answers the mode to change to. Answers 1 when the path is done (a long route with steps left isn't).
- **`setControlSettings`** (`0x0065d6a0`): a jump the actor has finished ends (the path's steps put back). A jump
  step, or a jump order (`TacticalOrder` codes 4 and 5) not yet under way, readies the actor's jump to the goal.
  Then jump 0 or 2 stops, 1 runs; the throttle is cut to low and high and goes to the orders, the steering too when
  not 0.
- **`update`** (`0x0065dbb0`): a passenger does nothing. A live one lets its selection lapse, marks what it sees
  every `metersPerVertex` walked (its sight the scenario's +0x278 plus its probe), updates its control and dynamics,
  and moves along its heading turned 45 degrees at its speed (its actor's, jumping). Off screen, one past the map's
  edge is destroyed, and a marine dies (alarm 7, removed from the interface). A dead one burns out: under 0.4 left,
  an explosion and crater 7, once. Every frame ends with it on its map block's mover list.
- `update` calls `onScreen` (+0x4c), Elemental's own (`0x0065da40`).

## Drawn (MC1-111)

- `onScreen` (`0x0065da40`) zeroes `screenPos`, asks camera 1 (answer 0 if there is none or it is not active), and
  projects the position: the terrain projection (`Terrain::projectTerrain`; `screen50` when the camera's scale is 1,
  else `screen100`; plus the half width and height), or with `useOldProject` the offset from the camera scaled by 0.5
  or 1 and turned. BigGameObject's answers differently in most rounds of `diff_elemscreen`. The appearance's
  `recalcBounds` decides the answer; a visible one sets `windowsVisible` to the turn.
- `render` (`0x0065e070`), unless destroyed: the home side's own is drawn when it was on screen this turn. Another
  side's is drawn when its contact is 1 (seen); a marine (CanJump 0 at +0x8cc) not on screen this turn is
  removed as `update` removes it. Contact 2 (on sensors) makes a blip, a shape element from the scenario's sensor
  shapes (+0x260 over 50 tons, +0x268 over 35, else +0x270), the frame counting up and the sound played at its end.
  `drawTerrainGrid` draws a line, color 0xfe, between each pair of the pilot's path points, heights from the terrain;
  its projection rounds the second and third coordinates to floats before the scale and keeps the height unrounded.
- `Mover::isRevealed` (`0x00687d40`), which `render` asks: any of the four cells at the map place seen by the home side
  (the Clans' bits when its alignment is -1, else the terrain's).

## Hooks

Each is unset until its code is ported:

- `elementalHooks.removeMech`: `InterfaceObject::RemoveMech` (`0x006d05f0`).

## Collisions and destruction (MC1-343)

`CollisionSystem::checkExtents` (`0x00657d50`) tells both objects' types of each meeting; a type that answers a hit
is then asked to destroy its object. Until MC1-343 the elemental's two answers were unported and did nothing.

`ElementalType::handleCollision` (`0x0065ac00`) switches on the other object's class. The building, tree and 0x1d
cases skip the object the elemental is already clear of (its collision-free object, until the collision-free time);
the mech and vehicle case checks that only for a ram. Each that goes on makes the other object the collision-free one
until the clock plus 2 seconds:

- A mech or vehicle (2, 3): an enemy's ram (either pilot's order a ram at the other) always counts; otherwise only an
  elemental whose type can't jump (+0x8cc 0, a building's marine) is struck. It turns 90 degrees in its frame and takes
  5 damage at hit location 0 from the other, at the other's facing angle. No sound.
- A building or tree building (0x10, 0x1b): it turns 45 degrees, or 135 when the building's extent radius is over
  `objectCollisionThreshold`, and takes the building's tonnage x 0.1 (rounded) at a hit location of its own choosing.
  Sample 4.
- A tree (0x15): an elemental lighter than `tonnageCollisionThreshold` turns by threshold / tonnage x
  `treeDeflection` degrees. Sample 4.
- Class 0x1d: it turns 90 degrees.

It always answers 0: an elemental is never destroyed by a collision itself (its damage goes through handleWeaponHit).

`ElementalType::handleDestruction` (`0x0065b3b0`) is the vehicle's (`0x0066a120`) with three differences: it sets
+0x794 to 0.8 (the vehicle 0) when it died on the map, it clears status, +0x8b8 and +0x798 also when it left by the
map's edge, and it counts a friendly or enemy loss by its type's side (+0x38) in both cases.

## Guards (FIX (A))

Each is listed in `docs/fixes.md` and tested in `tests/test_elementals_bounds.cpp`, plain and under the address
sanitizer:

- **No pilot:**
  - `handleWeaponHit` tells no one; the original calls the pilot's functions through 0.
  - `getThrottle` with no control or orders answers 0.
- **Controls:** `setControl(3)` with no control answers `-0x5fffa`; the original writes the orders through address 8.
- **Profile, `init(FitIniFile*)`:**
  - With no Name, the name is empty; the original copies its stack buffer's leftovers.
  - With no room for the name, there is none.
  - A sensor when the manager has none left is not set.
  - No room for the ratings: nothing cleared.
  - An effect number past the table loads nothing.
- **Fired:** a null target answers 4 (the original dereferences it at `0x0065e992`); a missing pilot, target pilot, weapon list, mech list, scenario, land or object to make is skipped, and a cluster size of 0 sends no missile; a class 2 target with no body or a hit location past its locations has hot spot 0 (`tests/test_elementals_bounds.cpp`).
- **Weapons and ammo:** `getWeaponShots`, `calcAmmoTotals` (`docs/movers.md`, "The weapons").
- **Movement** (`tests/test_elemmove_bounds.cpp`): no pilot, no path, no control or orders, no actor, no type's
  dynamics (a yaw rate of 0), no land, no scenario, no crater manager: each skips what it would read through 0.

## Tests

- `tests/differential/test_elementals.py` (`diff_elementals`, about 20 s) runs on `test_buildings.py`'s world. That world has OBJECT2.PAK's types, the sides and the sensor manager, plus real pilots and the game's parts table (`compbas.csv`, read from MISC.FST). The test:
  1. Reads `loadElementalGameSystem` on files with each block or entry missing.
  2. Makes elementals with `createObject` from both ElementalType packets, each with its own pilot and a control.
  3. Gives each the disc's three profiles (from MISSION.FST) and 60 profiles of the test's: random parts, amounts as a long, a byte or -1, an entry missing, a wrong FileType.
  4. Runs 1500 random calls on random fields, including `setControl` again.
  5. Compares after each step: the 0x8d8 bytes, the items, the control, the actor, the pilot, the logs, the Fatals, and the heaps every 100 rounds.
  6. Deletes every elemental.
- What it masks:
  - The fresh block, zeroed on the original as `operator new` hands it out, so fields no init writes match the port's.
  - Every block `UserHeap::malloc` hands out, zeroed on both sides (`heapZeroAllocations` in the port, the hook at `0x00648225` on the original): a freed C++ part leaves its words in the original's block (a control's pilot and dynamics type, `0x0064dcf0` and `0x0064dcf9`), where the port's objects keep their fields beside the block, so a smaller block made over it showed the difference (MC1-164: stream 4, `diff_elementals_seed4`).
  - A draw whose weapon takes ammo while the elemental has no ammo totals: the original reads them through address 0 (`0x0068b7bc`), so `calcWeaponEffectiveness`, `calcLongestRangeWeapon` and `getWeaponShots` are not asked then.
  - The actor's two unwritten words.
  - The C++ parts' blocks (actor, control, orders, dynamics, the inventory's 0x20-byte items), compared field by field.
  - The pilots' blocks.
  - The slack past what was asked in the name, totals and ratings blocks.
  - After a profile that fails, the items init never reached (and the unread bytes of the one it stopped in).
- Never asked, because the original crashes: a hit with no pilot, `getThrottle` with no control, `getVitalInfo` with no interface name, a profile with no Name. Those are the bounds tests'.
- `tests/differential/test_elemmove.py` (`diff_elemmove`, about a minute) runs on `test_marines.py`'s world (the
  real map and Terrain, the object map, the path manager), with the type-653 elementals given two paths each and the
  crater manager made from the game's file. 1500 rounds each draw one elemental's state (heading, status, asks,
  jumping, the jump goal, the map-edge flag, its side, its actor, its orders, its pilot's move mode, goal, route,
  tactical order, target and paths) and call one of the nine functions on both sides; it compares the answer, the
  out words, the whole elemental, its orders, its actor, its pilot, its paths, the craters, the logs and the seed.
  - Its control is one that does nothing, on both sides: the AI's runs the pilot's `mainDecisionTree` (MC1-148).
  - No camera on either side: onScreen answers 0 (`diff_elemscreen` drives it).
  - The actor's velocity and the orders' +0x0c (`distanceFrom`'s float) within a tolerance.
- `tests/differential/test_elemscreen.py` (`diff_elemscreen`) calls `onScreen` on both sides on a drawn camera 1
  (its scale, size, spot, active or not, none), both projections and a drawn turn, and compares the answer, the screen
  position's bits and `windowsVisible`; BigGameObject's `onScreen` runs on the port's side too and the rounds where it
  differs are counted. Break: the scale test inverted.
- `tests/differential/test_elemrender.py` (`diff_elemrender`) calls `render` with a home side, the contact it holds, a
  map place, the scenario's sensor shapes, the sound system, the grid on or off and a path. The actor's `render` and
  `recalcBounds` are logged stand-ins on both sides. It compares the draw list (shape elements' words, lines' bits),
  the logs, the elemental and its pilot. Break: the line's color 0xfd.
- `tests/differential/test_elemfire.py` (`diff_elemfire`) calls the shared fire rules (`docs/movers.md`, "The shared
  fire rules") on `test_elemmove.py`'s world, each round on one elemental's drawn items, ammo totals, pilot, clock and
  anti-missile figures, and compares the answer, the whole elemental, its pilot, the Fatals and the seed.
- `tests/differential/test_elemshoot.py` (`diff_elemshoot`) calls `fireWeapon` on the same world, after each of 1000
  rounds draws an elemental, its weapon (one of any weapon part, its ammo type, readiness and shots left), a target
  (another elemental, set near it, of class 8, 3, 4 or 2 with body locations of the test's, or none; its
  anti-missile systems), an aimed location or none, the difficulty, skills, ranges, fire modifiers, the clock, the
  scenario's two ranges, the Clan and Inner Sphere mech lists, a group, the shooter's map place, its velocity and
  status, the seed and the class of the effect `createObject` makes. `createObject` is the test's on both sides (the
  port's through the object type hook); the connects, `setTargetPosition` and the watchers are real. It compares the
  answer, the types asked for, the effect (class, owner, target, hot spots, target position, shots), the weapon list,
  both elementals, the pilots, the Fatals and the seed, and the map every 100 rounds.
  - Counted from the original's side: each way to answer 4, and hits and misses of missile and other weapons.
  - Not asked: a null target with a point, or an aimed shot at none (the original dereferences it), a target of
    class 0x1c (a camera drone: `test_artlry.py` makes them; the check is in the bounds test's reach only), a network
    game (the shot's init reads `MPlayer` in the original, its hook here), a weapon whose FX number is 6 or past 31.
