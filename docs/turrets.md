# Turrets

A turret stands on a terrain vertex, is drawn by a ground vehicle's or a pop-up's appearance (`docs/appearance.md`),
and turns toward a target it holds, firing when its weapon is ready. The original's `turret.cpp` (`L:\mcx\Object\`,
`TurretType` ported earlier, `docs/objects.md`). MC1-184 ported the turret's setting up, being seen, drawn, burned and
hit (part 1); aiming and firing are part 2 (MC1-185).

## The object

`Turret` (`src/Object/turret.h`): 0x168 bytes, vtable `0x0077ffe8`, class 0x1e, a `BigGameObject`. `createInstance`
(`0x0069d960`) sets the first update to run (+0x84), no appearance (+0x88), place 0 (+0x94, +0x98), no fire (+0xcc),
damage state (+0xd4, +0xd0), name (+0xf4), what it has seen for each side (+0xf8, +0xfc), its target (+0x104), its
smoke and time (+0x114, +0x10c), facing (+0xd8), awake and bar flags (+0xe0, +0xe4 both 1), roster index -1 (+0x11c)
and fire chunks 0 (+0x124, +0x120). The rest (+0x8c, +0x90, +0xa4 to +0xc4, +0xf0, +0x110, +0x128 to +0x167) is
whatever `objectCache`'s block held.

+0xf0 decides whether a turret can fire: `isWeaponReady` needs it non-zero, and no write to it was found (the turret functions' asm, every decompiled write to a +0xf0). A turret
made at a mission's start sits in fresh heap memory, which `UserHeap::init` (`0x00647d40`) filled with `0xff`, so it
reads -1 and the turret fires. The port's objects are their own zeroed memory, so `createInstance` copies +0xf0 from
the object's block in `objectCache` (MC1-426: until then it was 0 and no turret fired). A block reused from an object
freed earlier in the mission held that object's word in the original; the port's blocks hold only the fill and the
heap's headers, so a reused one can differ. The other words left as the block held them start at 0.

`init(type)` (`0x006a1300`) makes the appearance by the type's appearance id: `0x05xxxxxx` a `GVAppearance` (bar
flag +0xe4 = 1, ground flag +0xe8 = 1), `0x09xxxxxx` a `PUAppearance` (both 0), anything else fails with
`0xfffd000a`; no list of appearance types answers `0xdcdc0007`. It gives the turret the Clans' side (-1), makes the
type's AttackRadius its extent when given, sets potential contact 2, copies tonnage and the explosion's damage and
radius from the type, and copies its name from the text table.

## Update, seen, drawn

`update` (`0x0069e080`): the first one places it (`placeOnVertex`, `mapVertex` with its own Assert text,
the appearance's first frame and bounds), a destroyed turret clears its extent flag and goes no further. Then:

1. As a server (or in no network game) a target out of reach (the turret's extent radius squared against the
   distance squared, an unordered compare lets go), disabled or destroyed is let go.
2. `awake` is `getAwake()`. On the turn after the first, awake and not yet seen for its side, it marks what it sees
   (`Terrain::markSeen`, 360 degrees, the scenario's sight range) and notes it done (+0xf8 Inner Sphere, +0xfc Clans).
3. Awake with a target: the facing takes the whole turn toward it when that is more than 2 degrees off (the clamp the
   original wrote picks the same value), and a pop-up's combat mode opens; without one it closes. Not awake: a
   pop-up closes. The bar flag (+0xe4) follows the appearance's state.
4. A destroyed-less turret with a target, a ready weapon (`isWeaponReady`), awake and the server fires (`fireWeapon`).
   Weapon fire chunks pending (+0x124 > 0) go through the virtual at +0x1d0 (`updateWeaponFireChunks(1)`).

`render` (`0x006a0cd0`): nothing before the first update; the appearance told whether it is visible and updated; a
blip for a contact seen as type 2 (shape by tonnage: over 50, over 35, else; named `tblip1` to `tblip3`; the frame
steps by one each draw, unlike a building's timed step). If seen this turn, its haze by corners seen
(`seenCorners`, from the vertex's own row and column) is put in the appearance (+0x84 of a ground vehicle's, +0x64 of a
pop-up's) and it is drawn when a ground vehicle's appearance sees a corner, a pop-up's sees all four, or the type is
number 0x2f2 and sees one; its fire is drawn after. With `drawExtents`, the extent's circle.

`isVisible` (`0x0069e010`), `isRevealed` (`0x006a0b10`), `enemyRevealed` (`0x006a0bf0`, the other side's maps)
and `getPositionFromHS` (`0x0069edc0`, the fire offset turned by the facing plus 45 degrees) are as the buildings'.

## Burning and hits

`lightOnFire` (`0x006a0a20`): no blown effect (-1) makes a 1-damage hit on itself (in a network game only the server);
otherwise it makes its fire (potential contact 3, tonnage 40, its owner) and adds the time to burn.

`handleWeaponHit` (`0x006a15c0`): sends the hit chunk when asked, adds the shot's damage, and at the type's DmgLevel
the turret is destroyed: its appearance goes to the destroyed state (a ground vehicle's state 2, a pop-up's
`setDestroyed`), its smoke is put on it and ended when its time (-30) is out, the extent flag clears, status 2, and
(if not already on fire) the blown effect is made (a fire becomes its own, anything else goes on `objectList`'s first
list) and the explosion. The damage is not clamped to DmgLevel, and an already destroyed turret takes the hit again.

## Targets: the type's handleCollision (MC1-353)

`TurretType::handleCollision` (`0x0069de70`) is how a turret picks its target. `init` makes the type's
AttackRadius the turret's extent, so `CollisionSystem::checkExtents` reports each object within that radius as a
collision with the turret. A network client answers 1 at once. Otherwise:

- The best distance starts at 10,000,000 (`0x4b189680`), or the current target's (+0x104) squared distance in x and y,
  rounded to a float.
- The sides: |collider's `getAlignment` - turret's|. Nothing unless that is more than 1, or more than 0 with +0x118
  set (in the turret's own code +0x118 is written only by `init`, 0 at `0x006a1595`; writers elsewhere not checked).
- Class 2 to 4 (mech, vehicle, elemental) not disabled and not destroyed, or class 0x1c not destroyed, becomes the
  target when its squared x, y distance is below the best (x87's sense: a NaN distance counts as nearer).
- Any other class: nothing. It always answers 1.

It is the only place a turret's target is set: the other writes to +0x104 in the exe clear it (`createInstance`
`0x0069da1a`, `update` `0x0069e3cc` with EBX 0 from `0x0069e08a`, `init` `0x006a159b`). Until the port, the hook
answered 0, so turrets never took a target and never fired.

## The network roster

A new turret in a network game is put on `MultiPlayer`'s roster (`addToTurretRoster`, `0x00605aa0`): 64 at most (a 65th
is a Fatal), its index in +0x11c. `objectBlockHooks.addToTurretRoster` stands in only for a test's stand-ins.

## The weapon (part 2, MC1-185)

The weapon is the master part `TurretType::weaponType` (+0x64) names in `MasterComponentList` (stride 0x84).
`isWeaponReady` (`0x0069e680`): not ready while `readyTime` (+0x108) is later than the clock (an unordered compare
goes on), else ready when +0xe4 and +0xf0 are both set. `isWeaponMissile` (`0x0069e6b0`) is form 9; `isWeaponStreak`
(`0x0069e6e0`) is flag bit 1. `recordWeaponFireTime` (`0x0069e990`) sets +0x110 to the clock; `startWeaponRecycle`
(`0x0069e9a0`) sets +0x108 to the recycle time plus the clock.

`calcAttackChance` (`0x0069e700`): the type's pilot skill (+0x68) plus a range bonus from `WeaponFireModifiers`
(index 14 inside the weapon's minimum range, 11 short, 12 medium, 13 long, -1 past it: no shot), plus 50 against a
target that is not moving; the range class (to `WeaponRange[0]`, to `WeaponRange[1]`, else 2) goes to the caller's long. `lineOfFire` (`0x0069e850`, virtual +0xe4): the target's
cell and its three neighbors counted in the side's visibility bits (`terrainVisibleBits` for side 1,
`ClanVisibleBits` for -1), the map's line of fire from the turret to the target, and the distance under
`MaxVisualRadius` (`0x008093fc`, the scenario's sight range times the square root of 2).

`fireWeapon` (`0x0069ee80`): no target, a camera drone made less than 2 seconds ago, or no line of fire (missile
types 1, 2 and 3 need none) end it. The chance is truncated (`crt_ftol`); -1 ends it. The roll is `RandomNumber(100)`; a
mover target's pilot is told of the attacker (`updateAttackerStatus`) before the recycle starts. A roll under the
chance hits: missiles are halved and rounded (streaks fire all), the target's anti-missile system shoots some down,
and the shot (`damage * missiles that got through`) goes to the target's hit location through `connectWeaponFx`. A miss
(never for a streak) lands at `missPoint` and, as a network server, sends a location chunk. The non-missile miss builds
its chunk with the vector (25, 25, 0) before the random offsets: the original's quirk, kept. At the end the pilot's
alarm goes, and a clan or Inner Sphere mech that can see the turret marks what it sees (`markRadiusSeen`, 360 degrees).
There is no ammunition, shot count or group alert, unlike a ground vehicle's.

`handleWeaponFire` (`0x0069ff30`): a shot another machine sent. The recycle starts; a hit makes its effect at the
target or the point; a miss (never a streak's) makes its effect at the miss point, with the missile damage taken from
`numMissiles` and the effect gated on `numMissilesHit` (the original's two fields). A mover target's pilot is told and
alarmed, and the mechs see it with `markSeen` (not `markRadiusSeen`).

The fire chunk lists are two lists of 8 words (+0x128 and +0x148) with counts at +0x120 and +0x124. The original's
limit of 0x80 overruns the object; the port stores only inside the 16 words. `updateWeaponFireChunks` (`0x0069eb50`)
replays each chunk through `handleWeaponFire` (a mover target by the roster, a terrain or special target from
`objectList`, a point at height 0) and empties the list. The shared helpers are the ground vehicles' (`recordFireChunk`,
`checkFireChunk`, `buildFireTarget`, `missPoint`, `makeFireFx`, `markShotSeen`).

## Where the appearances read it

Appearances read their object as an `ObjectStandIn` (`docs/appearance.md`). A real `Turret` is found by class and
`dynamic_cast` (`turretDrawOffset`, `turretFacingOf`, `turretFieldE4`, `popUpDrawOffsetOf`, `damageLevelOf`,
`src/Appear/appear.cpp`); a stand-in still works.

## Tested

`tests/differential/test_turrets.py` (`diff_turrets`): every turret packet made twice; random rounds of update (a target
drawn in and out of reach, the weapon not ready), render passes, visibility, hits, the type's fields; each compared with
the original. Not asked there: the markSeen branch (needs a terrain object; both sides start seen), a turret with
smoke, `awake == 0`, a weapon ready. `tests/differential/test_turretfire.py` (`diff_turretfire`): `test_gvfire.py`'s
world with a bare turret at a vehicle's place; fireWeapon, the chunks replayed, handleWeaponFire and the small
functions; every branch of the 14 functions reached in the original. `tests/test_turrets_bounds.cpp`: off the map, no
appearance, no list of appearance types, no target, a full roster, and part 2's guards (`turrets_fire_*`).
