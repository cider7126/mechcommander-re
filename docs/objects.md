# Object types

Every unit, building, tree, effect and shot in a mission is an object, and every object has a type: what it is
made of, how it looks, how it explodes. The types are read from one file, `data\objects\object2.pak` (its name
comes from the mission), one packet per type. This is `src/Object/objtype.*` and one file per class beside it
(the original's `L:\mcx\Object\*.cpp`). Where a type reaches an object of a class not ported yet (its
`createInstance`, `handleCollision` and `handleDestruction`), it goes through `objectTypeHooks` (`objtype.h`), unset
until those stories fill them. The base `handleDestruction` (0x0068f6b0) makes the type's explosion where the
object is (`createExplosion`, no damage).

## The manager

`objectTypeManager` (0x007e373c) is a linked list of `ObjectTypeNode`s (a link, then the type at +8), its links
made with the C runtime's `new`, outside the game's heaps.

- `init(name, typeHeapSize, objectHeapSize)` opens `objectPath + name + ".pak"` as a packet file (the `File`
  object in `systemHeap`, 0x6c bytes), then makes the types' heap (`objectTypeCache`, 0x007e3734, named
  "ObjectTypeHeap") and the objects' heap (`objectCache`, 0x007e3738).
- `load(id, keep)` reads packet `id` (below). `get(id)` makes an object of the type, loading it first, and adds a
  user. `remove` takes a user away; a type with none left and not kept is deleted and its link taken out.
- `destroy` deletes every type, then closes the file and frees both heaps.

### Reading a type

`load` returns nothing for an id of 0 or below, for a packet that isn't there, and, oddly, for a type already
read: asking again for a type in the list gives null, not the type. Otherwise it reads the packet's
`[ObjectClass] ObjectTypeNum`, makes that class's type in the types' heap and calls its reader. A reader that
fails stops the game (Fatal 0xbeef0006). Kept types (`keep` 1) also read their appearance and their explosion
type, recursively.

| Kind | Class | Size | Kind | Class | Size |
|---|---|---|---|---|---|
| 0 | TreeType | 0x44 | 12 | ArtilleryType | 0x94 |
| 1 | BuildingType | 0x7c | 13 | (none: see below) | |
| 2 | BattleMechType | 0xac | 14 | ElementalType | 0x50 |
| 3 | GroundVehicleType | 0x98 | 15 | MiscTerrainObjectType | 0x60 |
| 4 | ExplosionType | 0x44 | 16 | JetType | 0x3c |
| 5 | FireType | 0x6c | 17 | ProjectileLaserType | 0x60 |
| 6 | LaserType | 0x74 | 18 | TreeBuildingType | 0x7c |
| 7 | SmokeType | 0x6c | 19 | CameraDroneType | 0x3c |
| 8 | BulletType | 0x4c | 20 | TrainCarType | 0x50 |
| 9 | DebrisType | 0x44 | 21 | TurretType | 0x80 |
| 10 | (none: Fatal 0xbeef0003) | | 22 | GateType | 100 |
| 11 | TerrainObjectType | 0x58 | 23 | LightType | 0x38 |

The disc's OBJECT2.PAK has 1,190 packets: 67 empty, 3 of kind 10 (map icons), 7 of kind 13, the rest of the cases
above. Three packets of a real kind fail their reader: the Puma (packet 55; its hot spot files `pu.*` are on no
disc file), "dsmoke" (66; no `SmokeShape`) and a kind 14 packet with only its `[ObjectClass]` (399). The game never
loads them. A jet packet with no `JetData` block still reads its type; its sound and smoke ids stay -1.

### Kind 13

Kind 13 has no case of its own: the compiler's switch takes the id itself as the type's address and writes through
it (+0x24 when kept, then +0x4), which crashes. The port makes nothing (FIX (A), `docs/fixes.md`). Kind -1 and kinds
without a class call Fatal and then go on the same way in the original; the port returns nothing after the Fatal.

## The types' memory

The original's types live in `objectTypeCache`. The port's objects are ordinary C++ objects, each beside its own
block of the original's size taken from that heap (`ObjectType::operator new`), so the heap holds the same blocks at
the same addresses; `ObjectType::blockOf` gives a type's. `operator delete` gives the block back only when the
type's `numUsers` is below 1; otherwise the block stays taken. The units' dynamics (`DynamicsType`, 0x28, 0x1c or
0x10 bytes) work the same way.

Whatever a type keeps in memory of its own is where the original puts it, at the same addresses:

- in `objectTypeCache`: a laser's stage tables (2 × stages floats, then 2 × stages bytes twice), a tree's and a
  tree building's shadow shapes, a mech's hot spot tables (below);
- in `systemHeap`: a unit's name (strlen + 1 bytes, written inline by the three readers), a fire's and an artillery strike's offset tables;
- in the sprite manager's shape memory: an artillery type's shape (`mallocShapeRAM`, dropping the least recently
  used shapes once if it is full);
- in the smoke manager's heap (its +0x1c, `objectTypeHooks.smokeHeap`): a smoke type's shape.

Pointers kept in the original's heaps are 4 bytes there, so the port keeps those as heap addresses: a mech's
`hotSpots` and `outlines` lists (one per gesture) hold `objectTypeCache` addresses.

### A mech's hot spots

`[HotSpots] HotSpotFileName` names four files in `shapesPath` (in SHAPES.FST on the disc): `.hsp` (one packet per
gesture, then a table), `.out` (outlines), `.inf` (each gesture's frame count, the weapons) and `.jmp` (the jump
data). Each is read whole into the types' heap.

## The units' readers

Mechs, vehicles and elementals share a layout: an id, the name (in `systemHeap`), the alignment byte (0 Inner
Sphere gives 1, 1 Clan gives 0xff), then their own fields and a dynamics type (`[Dynamics] Type`: 1 mech, 2 vehicle,
3 elemental). A dynamics' yaw rate is at least 720 degrees a second; its pivot rate defaults to a quarter of the yaw
rate. A vehicle's acceleration is always five times its top speed, whatever the file says.

The crash values (`CrashAvoidSelf` and the rest) start from the defaults (1, and 2.0 seconds to yield) and are
optional. A mech's `CrashYieldTime` is the last whole number read, not the file's float (see
`docs/discoveries.md`).

## Tests

`tests/differential/objtypes.py`: the sprite manager, the appearance list and a smoke heap made on both sides
(SHAPES.FST registered as a FastFile), then `ObjectTypeManager::init` and `load` for each packet against the
original x86, every fourth kept, every third of the others let go. After each load its result, Fatal reports and
every field of the type (in the original's layout, pointers as heap addresses) and its dynamics; every 8 loads (50
for the whole test) the list, every type and the heaps byte for byte (systemHeap, the shape, data, appearance,
types', smoke and objects' heaps, less the original's objects). Then destroy, the Fatal packets one each in a
manager of their own (the original's call ends at the Fatal, as the game would), and kind 13, which crashes the
original. `test_objtypes.py` loads four packets of each kind; `test_objtypes_all.py` every packet.

When the original lets a type go, its block keeps the type's fields; the port's block keeps what was there. The
test gives the original's block the port's bytes at that point (nothing reads them again), so a block given again
to a table compares.

# The objects

`src/Object/gameobj.*` (the original's `L:\mcx\Object\Baseobj.cpp` and `Gameobj.cpp`): the three base classes every
object in a mission is built on. `BaseObject` (vtable `0x0077c8b4`) holds the class number (+0x04), the part id
(+0x0c, the object's id in the world) and the object list's link. `GameObject` (`0x0077c6f0`, class 9) adds the
type, the position and the side; `BigGameObject` (`0x0077c520`, class 10) the team, damage, the contact the sensors
keep, the line-of-fire bookkeeping and the salvage, and is the base of every unit, building and tree. Most of their
virtual functions are the defaults the classes above them override: constants (`update` 0, `calcHitLocation` -1,
`getTeam` none) checked one by one against the original.

What the objects reach of the world that later stories port goes through `gameObjectHooks` (the contacts,
the object map and list, the scenario map's lines of sight and fire); unset, each does nothing. The units the
appearances draw (Mover, BattleMech, GroundVehicle) aren't ported yet (a turret is: `docs/turrets.md`): `src/Object/objstandin.h` is one
`BigGameObject` with their fields at the original's offsets, in ordinary memory and not `objectCache` (docs/appearance.md, "The objects drawn").

`kill` makes the type's explosion, then the wreck the object becomes (`createObject`), where it is and as it moved,
and puts each on the end of `objectList`'s first list (written out inline, as `ObjectType::createExplosion` does); `destroy` lets go of the watches on the object (BaseObject), its type's user (GameObject), its
contact and its place on the object map (BigGameObject).

## getBlockAndVertexNumber

The terrain block and the vertex in it under an object, by arithmetic that assumes 128 meters a vertex (an
Assert says "Optimizations now broken" otherwise). Each floor goes through a 16-bit number, and the vertex number
subtracts the block's column, not the column of the block's first vertex: `(row - verticesBlockSide * blockRow -
blockCol) * verticesBlockSide + col`, with `col` the map's vertex column. Kept as written.

## relFacingTo

The angle in degrees from the screen's up to a point, seen from the object: the screen's up is the world's -y turned
45 degrees (the camera's), not the object's own facing; negative is clockwise. The second argument goes unused.

## Watchers

`src/Object/objwtch.*`: a watcher is a pointer to an object that the world clears when the object is destroyed, so
nothing goes on holding a destroyed object. `ObjectWatcherList` (`objectWatchers`, `0x007e3740`) keeps the addresses
of up to 200 such pointers (whatever count `init` is asked for); `BaseObject::destroy` clears every one that points
at the object, each taken off by putting the last in its place. A 201st watch is a Fatal ("Out of Object
Watchers"); removing a watcher not on the list does nothing.

## Events

`src/Object/objevnt.*`: `ObjectEvent` (0x58 bytes from systemHeap) is an event handed to an object: the interface's
event it carries (`init`), or a combat event naming the attacker's and target's part ids (`initCombat`, type 2). `init` sets only what it is given; the rest of the event stays as it was.

# The object queue

`src/Object/objque.*` (the original's `L:\mcx\Object\ObjQue.cpp`): the lists the world keeps its objects in.
`objectList` (`0x007e3718`) is an `ObjectQueue`, a chain of named lists (`ObjectQueueNode`, 0x18 bytes: an 8-byte
`IDString` name, the next list, the first and last object, a block number); an object's link to the next is its
`BaseObject` +0x10, so an object is on one list at a time. `startObjects` (Object.cpp, a later story's) makes the
first lists (DEFAULT, CLANMECH, ISMECH, ICON, WEAPON); the block manager adds two for each terrain block.
`clanMechList` and `innerSphereMechList` (`0x007e371c`, `0x007e3720`) are the two sides' mechs.

- `update` walks every list each frame (`objectsInList` counts the objects): an object whose `update` answers 0 and
  that has a type is taken off and deleted. A block's lists ("TBlk"/"RBlk" in the name) update only while
  `updateTerrainObjects` is on (it is off: buildings and trees don't update) and only for blocks on screen
  (`blockInList`, `usedBlockList`); others while `updateObjects` is on.
- `render` draws the lists the same way (`renderTerrainObjects`, `renderObjects`), stopping when the frames were let
  go mid-frame (`gRestartRender`) or `MaxObjectsDrawn` is set.
- `findObjectFromEvent` is the click: the player's side's mechs first, then the first list, both passing over
  disabled and destroyed units, then every list with them. On a block on screen, an object drawn (its appearance's
  `field08` set, seen within the last 3 turns) is hit by its type's bounds round its screen position (halved when
  zoomed out, `eye`'s scale 1), or without them by its appearance's bounds; a class 0x14 object by its four floats
  at +0x94; a class 0x18 object (a bridge's) by a box round its vertex's screen position, 70 pixels down, 50 wide
  each way for kind 5 and 30 otherwise (halved zoomed out). `handleEvent` hands the event to the object found. The type is asked for twice to test it, as the original does.
- `findObject` is the nearest object within its type's extent radius (not one in a transport); `findObjectId` the
  first of a type; `findObjectFromPart` a mover by `MoverRoster` (part ids 0x200 to 0xfff), any other in its
  block's TBlk list, then its RBlk list, then the first list; `findObjectInGroup` the next mech of a group (500 the
  player's, 501 the Clan's, 502 the Inner Sphere's not the player's, then the groups by number). The group numbers are 1 to 32 (the Inner Sphere's), 0xa5 to 0xc4 (the Clan's) and 0x149 to 0x168 (the Inner Sphere's again).
- `makeObjDataBlock` writes a list's terrain objects (11 bytes each: type, four shorts from +0x8c, damage), for
  the saved game.
- `findObjectFromPos` is an empty stub, never called; preserved.

The fields of classes not ported yet (a terrain object's shorts) are read through `objectQueueHooks.classField`
(a building's and a wall's directly, `buildingField`), and the event window's camera through
`objectQueueHooks.eventCamera`.

`ObjectQueue::traverse(at)` (0x00737b90) answers the object after `at` across every list: the first of the next list
with any, after `at`'s list's last; from the start when `at` is none.

## The object blocks

`src/Object/objblck.*` (`G:\mcx\Object\ObjBlck.cpp`): `ObjectBlockManager` (Terrain's `terrainObjectManager`,
0x18 bytes) reads the map's `<map>.obj`, a packet a terrain block, each of 11-byte records (type, position, vertex,
block, state). `init` makes a heap of 0x18 bytes a packet and 0x5600, the two list pointers a block, the 22,000-byte
packet buffer, then reads every block (`update(1)`): for each, lists "TBlk<n>" and "RBlk<n>" put on `objectList`
and each record's object made (`createObject`), given its part id and terrain position, and set to its state.
Types 0x3c, 0xfb, 0x209, 0x20a and 0x262 to 0x264 are left out. A record's low four state bits mean it starts
damaged: its type's damage level (+0x30, whatever the class) given as damage, and a class 0x1b object made dead
(+0x24 0, status 2, its sensor disabled, its appearance set to state 5), a gate (0x1f) destroyed. A class 0x10
object keeps the high four bits at +0xd4. Class 0x15 objects go on the block's TBlk list, turrets and gates (0x1e,
0x1f) on `objectList`'s first list (a turret also on the network game's roster), the rest on RBlk.

Then the bridges of `<map>.bdg` (a count, then 16 bytes each: block, vertex, kind, starts damaged), each an object
of type 0x1c0 (class 0x18) with its vertex, block and kind at +0x3c/+0x40/+0x4c, on the TBlk list (kind 9) or RBlk.
A damaged one of kind 5 to 9 gets its type's bridge, forest, wall, medium wall or light wall damage level plus one.

A part id is `0x1000 + (block * 400 + vertex) * 8` plus how many objects stood at that vertex before it, counted in
`vertexList` (`0x007e3708`) up to 7. `vertexList` is freed after the bridges, and only when the map has a .bdg. The bridges' no-memory answer is -0x4555ffe8 (`vertexList` kept); a block whose lists are made already answers -0x4555ffe3.
`updateAllObjects` updates every block object (finding each again by counting from its list's start);
`destroyAllObjects` takes the block lists off `objectList` and deletes them with their objects. `readAll` (every packet of the object file) makes the packet buffer again if it is gone and clears it to 0xff.

A wall's fields (`docs/bridges.md`) and a building's are set directly; a test's stand-ins are set through
`objectBlockHooks` (`setClassField`, and `classSetup` for a class's own setup of a damaged object), and so is the
gate's setup until gates are ported. The turret roster is `MultiPlayer::addToTurretRoster` (`docs/turrets.md`); `objectBlockHooks.addToTurretRoster` is a test's stand-in.

## Starting and ending the objects

`src/Object/object.*` (`L:\mcx\Object\Object.cpp`). `startObjects(file, typeHeap, objectHeap, maxWatchers)`
(0x0068df00) makes, each only when it isn't there yet: `objectTypeManager` (`ObjectTypeManager::init` with the
file and the two heap sizes; its error is returned), `objectList` with its first five lists in this order, DEFAULT
(its head and tail), CLANMEC (`clanMechList`), ISMECH (`innerSphereMechList`), ICONS (`iconList`, 0x007e3724) and
WEAPON (`weaponList`, 0x007e3728), and `objectWatchers` (`init`, which always takes 200). A type heap under 0x180000
is raised, but to 0x17ffff, one byte short of the floor it tests. The original answers 0xbeef0007 (0x68dfb6) when objectList's
queue is not made; the port's `new` does not fail.

`endObjects` (0x0068e320) destroys (deleting their objects) and deletes every list on `objectList`, twice over (the
second pass finds none), deletes the queue, frees and deletes the watchers, and clears `clanMechList`,
`innerSphereMechList` and `iconList`. `weaponList` is left pointing at its deleted list; a second `startObjects`
sets it again before anything reads it.

`destroyObject` (0x0068dec0) kills the object (GameObject +0x14) and, when kill answers 0xbeaddead, takes it off
the first list on `objectList` that holds it, which deletes it. `createObject(n)` (0x0068dea0) is
`objectTypeManager->get(n)`, none for a negative n.

## Tests

`diff_objque` (`tests/differential/test_objque.py`, probe `tests/probe_objque.cpp`): stand-in objects whose
virtual functions log each call, on random lists, with random calls of every queue function compared after each
(answer, calls in order, every list and object link); then `ObjectBlockManager` on every map on the disc, with
`createObject` stood in for, compared on its calls, lists, objects' fields, `vertexList` and heap. Last
`startObjects` (with `objectTypeManager` already made: its `init` is `diff_objtypes`'), objects added to its lists,
`destroyObject` on some and `endObjects`, compared on the answers, the calls, the lists, the named lists, the
watchers and `systemHeap`. About 3 minutes. The block manager's `createObject` is the real one on the port's side:
while the manager makes objects, `objectTypeManager` is the probe's, a base type of every number, whose
`createInstance` (the hook) makes the stand-in object; the original's `createObject` is stood in for. `createObject`
and a `startObjects` with no manager made before it are run against the original in `diff_artlry` (below,
"Artillery and the camera drone"), on the artillery and drone types; the other classes come with their stories.

# Weapon chunks

`src/Object/wchunk.*` (`Gameobj.cpp`, lines 123-1601). A shot's details (`_WeaponShotInfo`: attacker, weapon,
damage, hit location, entry angle in degrees) are made as it lands. Out of a network game the damage goes through
the difficulty (`applyDifficultyWeapon`: the player's side's percentage, or the enemy's for a mech, vehicle,
Elemental or turret, classes 2, 3, 4 and 0x1e; anything else unchanged). In one, the server rounds the damage down
to a quarter point and the angle to the middle of its quarter (0, -90 left, 90 right, else 180), and the shot
travels as a chunk: one 32-bit word.

A fire chunk (`WeaponFireChunk`, 0x28 bytes) is a shot fired: at a mover (target type 0, by its roster index), a
terrain object (1: its part id less 0x1000 as a block of 3,200 parts, a vertex of 8 and an item), a train car (2:
its part id less 0x7d000 as a train of 100 and a car) or a camera drone (2, train 0x80), or a point on the map (3,
its movement cell). `pack` puts, from the low bits: the target type (2 bits), the weapon (5), hit (1), then the
target (a mover's index (5), hit location + 2 (4) and entry quarter (2); a terrain object's block, vertex and item;
a train's car, train and quarter; a point's row and column (10 each)), and, when there are missiles, their counts
(4 bits each: a mover's three, the others' one). `unpack` reads them back; whether the missile counts are there is
the attacker's: `Mover::isWeaponMissile` of its weapon (its first weapon plus the index) for a mech, vehicle or
Elemental (classes 2, 3, 4, 8), `Turret::isWeaponMissile` for a turret (still a hook, `weaponChunkHooks.turretIsWeaponMissile`), none for anything else.
A mover's weapon is a missile when its part's form in the master list is 9 (`0x0068c1a0`; the mover's slot +0x2d4).

A hit chunk (`WeaponHitChunk`, 0x24 bytes) is a hit landed: its target as a fire chunk's (no points), the damage in
quarter points (10 bits, so at most 255.75), and for a mover the cause (`build` turns the shot's weapon into -4 for a
missile, form 10 in the component list, else 0), hit location, entry quarter and whether it is a refit.

`equalTo` compares two (the network's copy and the one made here) on what the word carries (a hit chunk's damages
compare as the x87 does: a NaN on either side counts as equal; found by MC1-108's queue test, which sends a NaN
damage), and on a mismatch
writes both to a debug file (`wfchunk.dbg`, `whchunk.dbg`, `stchunk.dbg`, through a hook into the write folder: docs/fixes.md)
and hands the text to the crash handler (`ExceptionGameMsg`). The dumps print each field and the target by name; a
terrain target not found lists the objects in its tile. Their quirks: the second fire chunk's cell is printed with
the first chunk's column, and its tile listing starts at its own target, not the tile's first item; the second hit
chunk's "target point" has no line end. Numbers print as VC6's `%f` does (`crtFixed`: 17 significant digits). The
shipped game's fire log (`OpenWeaponFireLog`, `LogWeaponFireChunk`) is compiled out: both are empty.

## Tests

`tests/differential/test_gameobj.py`: objects of both classes with random fields (the original's image beside the
port's object), then random calls of their virtual functions by slot with random arguments, every answer and field
compared; then the functions that reach the world (contacts, the object map, lines of sight and fire, kill,
destroy, write), on a mission's map (Achilles), the watchers and the events. `kill` runs the real `createObject` on
the port's side (a type manager of the probe's, for the types' wreck and explosion numbers, its `createInstance`
the hook) against the original's stood in for, and both first lists are compared. `tests/differential/test_wchunk.py`:
on Achilles, objects of every class the chunks know made on both sides; then 2,000 random calls of each of the shot,
fire chunk and hit chunk functions (in and out of range, NaN, angles on the quarters' edges) and 200 dumps,
comparing the images, the answers, the asserts and Fatals, the missile questions and each dump's file and text.
A target point's height is compared within a tolerance: the original prints the ground's height unrounded from the
x87, the port's is a float.

# How units are driven

A mover (a mech, ground vehicle or elemental) has a `Control` (+0x1c8) that writes its orders each frame
(`ControlData`, the control's +8), and a `Dynamics` that turns the orders into turning and speed. They reach the
mover's `control`, `appearance` and fields, its virtual functions and its pilot directly; what is not ported yet
goes through `moverHooks` (`src/Object/control.h`), listed under "Control".

## Control

`src/Object/control.*`, `aictrl.*`, `netctrl.*`, `plyrctrl.*`, `mechctrl.*`, `gvehctrl.*`, `elemctrl.*`.

- **The orders.** `MechControlData` (0x28 bytes), `GroundVehicleControlData` (0x18) and `ElementalControlData`
  (0x14), each with `init`, `destroy`, `reset` (all orders cleared), `brake` and its class number (1, 2, 3). Their
  orders (throttle, turns, fire) are set by the mover's control and read by its dynamics; they are signed bytes: a turn of 64 is the full rate. The base class's own `init`, `destroy` and `reset`
  (0x00659a40, 0x00659a30, 0x00659a50) are in no vtable: never called; preserved. An elemental's orders are set by the constructor inlined in `Elemental::setControl`; its `brake` is the base's (nothing).
- **A control's** vtable is `init`, `destroy`, `update`, `getControlClass`; the AI's and the network's add `init(GameObject*)`, and share a base the original repeats in each (the orders from `setControl`, the pilot and the type's `DynamicsType`), which the port has once.
- **The AI's controls** (`MechAIControl`, `GroundVehicleAIControl`, `ElementalAIControl`): the orders cleared; for
  a mech that's awake, a pending flag at +0x8d0 or +0x8d4 becomes order +0x14 or +0x18. Then the mover's update
  (+0x1f8), and when it isn't disabled and its pilot's +0x2c is not 6 or more (a NaN counts as fit, from the
  x87 compare), and for a mech the pilot's state isn't 3, 5 or 6: `mainDecisionTree`, then the mover's +0x234.
  An unfit one still calls +0x234 when its +0x17c or +0x184 is set.
- **The network's** (`MechNetControl`, `GroundVehicleNetControl`): the same with +0x244, +0x248 and +0x24c (each
  given 1) in place of +0x1f8, `checkAlarms` in place of `mainDecisionTree` and +0x370 in place of +0x234.
- **The player's** (`PlayerControl`, 0x00690dd0): a debugging control that reads the last key down
  (`events.keySetting`) as an order, nothing in the first two turns, the key used up either way. The keys are in
  docs/discoveries.md. Its jump goal is 150 ahead (the frame's second row) of where the unit stands, and a throttle of -100 wraps to 56 in the signed byte. Each unit's `setControl` (0x0065bf00, 0x0066a970, 0x00676eb0) can make one for its kind of
  control; which units are given it is for the units' stories to read.

- **Still hooks** (`moverHooks`, set only by the tests; a call with none set crashes, as a call through a missing
  function would). Each waits for the function or class it stands for:
  - a mech's +0x8d0 and +0x8d4 (the AI's pending flags) and +0x8e0, +0x8e4 and +0x8e8 (floats `MechDynamics::update`
    reads and writes): a `BattleMech`'s own fields since MC1-130 (`moverField` and `moverFieldFloat`); the hooks
    serve only the tests' stand-ins.
  - a mech's +0x374 `netUpdateMovement` (0x0067a990): `BattleMech`'s. The control calls `Mover::updateMovement`
    (+0x234) and `GroundVehicle::netUpdateMovement` (+0x370) directly; a mech's and an elemental's `updateMovement`
    (0x0067a190, 0x0065d7f0) and a mech's own `updateCriticalHitChunks` (0x0067f0d0) override them when their
    classes are ported.

## Dynamics

`src/Object/dyn.*`, `mechdyn.*`, `gvehdyn.*`, `elemdyn.*`. Each type reads its block of the unit's file and makes
its dynamics (`createInstance`, from `objectCache`). `update` runs each frame:

- **A mech** (0x00683980): the torso and both arms turn by order x the type's rate x the frame, kept within the
  type's yaw, then the body turns (the frame's rotation). Nothing turns while the actor's +0x178 is set, the body
  not while +0x174 is. The orders' gesture goal goes to the actor.
- **A ground vehicle** (0x00668de0): the turret turns within the type's yaw, the body turns, and the speed steps
  toward the throttle's share of the top speed (or `gvWalkSpeed`, 0x007de51c), one frame of acceleration at a time.
- **An elemental** (0x0065a610): the body turns; the throttle is only 0 or 100 (anything else is put back to 0);
  the actor runs or stands; the speed steps as a vehicle's.

The mech's and ground vehicle's updates write the body turn out inline (the same x87 code in both): the mover's frame turned by `yawDegrees` about its k axis, then set; the elemental's rounds every product to a float (it goes through `vector_3d`'s operators). The vehicle's and elemental's speed step is inline too: wanted (at the FPU's precision) less the velocity is the gap, the acceleration's sign is flipped to point at it, and the velocity moves by a frame of it, or by the whole gap when that is smaller (or a NaN). A type's vtable is `init(FitIniFile*)`, `destroy`, `createInstance`, `getDynamicsTypeClass`; the original has no virtual destructor, so its owners set the base's vtable, call `DynamicsType::destroy` and delete (every destroy is empty). A dynamics' vtable is `init`, `destroy`, `update`, `brake`, `getDynamicsClass`, `getVelocity`.

The x87 code keeps its intermediates at the FPU's precision (53 bits in play), so the port computes in double and
stores a float only where the original does. Its compare flags are followed: a turn rate counts only when it is
ordered and not 0 (a NaN skips the turn); a turn is clamped down only when ordered and over, up when under or
unordered.

## Tests

`diff_control` (`tests/differential/test_control.py`, probe `tests/probe_control.cpp`): 4,000 units (mech,
vehicle or elemental) made on both sides, a stand-in mover, pilot, type and actor (a mech's `MechActor` runs its
own `setCombatMode`, `setJumpParameters` and `hitMech`), with its orders, a control of each kind and its dynamics
from `objectCache` (every block's address compared). Then random calls of every virtual function with random
fields, keys, turns and frame lengths; after each the answer, the calls in order (the frame within a tolerance),
every field, the mover's fields and frame, the actor's fields and the key left are compared; last each is deleted
and `objectCache` compared. About 4 seconds.

# The parts table

`src/Object/cmponent.*` (`Cmponent.cpp`). Every part a mech or vehicle can carry (engines, armor slots, sensors,
weapons, ammo, jump jets) is one `MasterComponent` (0x84 bytes) in `MasterComponentList`, an array in systemHeap
read by index (the part's id; the field names follow the file's columns, and MC2's where they match). `initMasterComponentListEXCEL` builds it from `data\objects\compbas.csv` (in
MISC.FST): 255 parts, the game's count. The list's parts start with no id (-1) and empty names; the four special
ids (`MasterArmActuatorID` 4, `MasterLegActuatorID` 5, `MasterClanAntiMissileSystemID` 115,
`MasterInnerSphereAntiMissileSystemID` 106 on the disc) are read from the file's second to fifth lines with
`sscanf`, then a line is skipped and one more read (the column titles), then one part a line. A first line, an id
line or the titles missing is a Fatal ("Bad MasterComponent File"); a part line missing returns -1 with the file
left open, but `readLine` never gives 0 for a fast file (an empty line at the end), so in practice a count past the
table's end parses an empty line (below).

`initEXCEL` reads one line with `strtok(",")`, so empty columns are skipped and the next one takes their place (the
table's blank columns at the end of a line don't matter). In order: the id; the name ("undefined": no part, id -1,
done); the name copied into 30 bytes with no room for its end (a 30-letter name runs into the abbreviation's
field) and the abbreviation into 15; the form, by its name in `ComponentFormString` (one not there returns -1);
crits (+0x40), health (+0x41), tons (+0x3c), resource points (+4); the eight locations (head, CT, LT, RT, LA, RA,
LL, RL: "No" -1, "Yes" 0, else the number); "Vehicle?" Yes sets `uses` 2, "Fit both?" Yes adds 1; the side ("Both"
3, "Clan" 1, "IS" 2 into `techBase`; anything else leaves the byte as it was, uninitialized in the list); "Fit IS?"
Yes adds 0x30 to `uses`, else 0x10 for a Clan part, 0x20 for the rest; art (+0x80), disable level (+0x4a), BR
(+0x50). Then the form's own columns:

| Form | Columns |
|---|---|
| Sensors | range times the sensor factor (+0x54) |
| Engine, HeatSink | a 16-bit number (+0x54) |
| Weapon | none: returns -2 |
| EnergyWeapon, BallisticWeapon, MissileWeapon | damage (+0x58), recycle (+0x5c), heat rounded toward 0 and read back unsigned (the original's `fild` of a zero-extended quadword) (+0x54), missiles (+0x60), missile type (+0x64: SRM 1, LRM 2, ST 3, a ballistic weapon's "1" 4, else 0), min, short, medium and long range times the range factor (+0x68), weapon type (+0x7a), field (+0x7c), ammo's master id (+0x65), flags (+0x78: 1 streak, 2 inferno) |
| Ammo | count (+0x54), value (+0x58) |
| JumpJet | count (+0x54) |
| ECM | effect (+0x58), range (+0x54) |
| Probe, Jammer | range (+0x54) |
| the rest | nothing more |

`multiplyMasterWeaponRanges` multiplies every weapon's (forms 6 to 9) four ranges, through `multiplyWeaponRanges`,
which rounds each toward 0 and keeps 16 bits (a range over 32,767 wraps). `isOffensiveWeapon` is any part but the
two anti-missile systems; `isDefensiveWeapon` is those two.

A line with fewer columns than its form reads makes the original pass a null pointer to `strcmp` or `atoi` (a
crash); the port reads a missing column as empty (FIX (A), docs/fixes.md). No line on the disc is short.

## Tests

`diff_cmponent` (`tests/differential/test_cmponent.py`, probe `tests/probe_cmponent.cpp`): the table loaded on both
sides from MISC.FST (the game's 255, a short read of 10, a file that isn't there), with random range and sensor
factors, then the ranges multiplied three times; after each the answer, the globals, the list (floats within a
tolerance) and systemHeap byte for byte; `isOffensiveWeapon` and `isDefensiveWeapon` of every part; operator new
and delete. Then 5,000 random lines (each column a word the table uses, a number or another word; empty columns;
names of 29 to 31 letters) through `initEXCEL` on a part of random bytes, and `multiplyWeaponRanges`: the answer,
the part's bytes and the line after `strtok`'s cuts compared. About 6 seconds.

# Artillery and the camera drone

`src/Object/artlry.*` (`artlry.cpp`). An artillery strike is an object of class 7 (`Artillery`, 0xd8 bytes in
`objectCache`) made from one of eight types: `CallArtillery(commander, strikeType, position, time, last)`
(0x0064dda0) takes its type from `ArtilleryTypes` (big 0xf9, small 0xf8, sensor 0xfa, and 0x204, 0x1fc, 0x1fb, 0x1fd,
0x204; in a network game 4 to 6 are turned into 0 to 2), uses up one of the commander's strikes of that kind (none
left: nothing), gives the strike its commander's side, puts it on `objectList`'s first list and places it. Its home commander's strike buttons are refreshed. A time
under 3 seconds (or -1) is the type's own. In a network game the server sends it on as an `ArtilleryChunk` (one
word: commander 3 bits, type 3, column 10, row 10, seconds + 1 the rest).

`Artillery::update` (0x0064ff90), each frame:

- The first update (or render) runs `setJustCreated` (0x0064fec0): the type's times, frame and range, and for a
  type with a sensor range a sensor (`SensorSystemManager::newSensor`) given the strike's side. A sensor strike's sensor is for the Clans (alignment -1) or the Inner Sphere (1) by its side; a range of -1 keeps the one it has, and the range is passed on as given. `init` sets its start time to the mission's clock.
- The shape's frames run on; `timeToImpact` and `timeToLaunch` count down. In the last seconds the incoming sound
  plays once (bite 0x3f under 4 seconds for 0x1fb to 0x1fd, else 0x3e under 2).
- At impact a damaging strike fires its explosions (each after its delay, scattered by the type's random offsets,
  `ExplosionsPerExplosion` times) and sets `field24`, so the collision system checks it against what is near
  (`handleStaticCollision`, below; `ArtilleryType::handleCollision` for each object touched). Its destroy lets its sensor go and frees its explosion flags, leaving the pointer as it was; destroy runs once more from the destructor, freeing them again, which systemHeap's free shrugs off. It is done (0) when
  the last explosion has gone off.
- A sensor strike (no damage) at impact either watches for its type's sensor time, its sensor's range shrinking with
  the time left, or, with no sensor time, launches a camera drone (type 0x205, part id 0x802c8 + the count, at most
  1,000 in a mission) at its own position and side, placed on the object map and the first list.

`handleStaticCollision` (0x0064f900): at impact, the mines on the 3x3 map cells round the strike's are set off (a
cell holds a mine in bits 11-12 or 13-14 of its flags at value 2; each set off is marked spent, 3, and explodes
with `MineExplosion`'s splash, sent on in a network game). The cells are the right ones: one cell per vertex,
`map[width * row + col]`. Then every object on the `TBlk`/`RBlk` lists of the 3x3 terrain blocks round the strike's
goes to the collision system. An object on those lists with no type makes the original loop forever (it never steps
to the next). Play can't reach it: every block-list object is made by `createObject`, which always gives a type,
and nothing clears one. Kept as written, with the step behind the bug-fix switch (`docs/fixes.md`).

`ArtilleryType::handleCollision` (0x0064f5b0, not on a network client): within the type's major range an object
takes its major hits, beyond it its minor hits, each the type's damage (`_WeaponShotInfo`, weapon -3). A mech,
vehicle or elemental (classes 2, 3, 4, 8) gets a hit location (from the head range: 4 beyond
`minArtilleryHeadRange`, else 2) and an entry angle from the strike. A turret or gate (0x1e, 0x1f) is measured from
its edge (its type's little extent) and is out of reach when its edge is past the major range.

`render` (0x00650830) draws the marker and its "m:ss" countdown, yellow before impact and blue after; the other
side's strikes only in their last 4 seconds. A sensor strike's marker is drawn after its landing too. `onScreen` is the box its shape's frame covers on screen, 1 when any of it is in the camera's view.

**The camera drone** (`CameraDrone`, class 0x1c, 0xc4 bytes): a `GVAppearance` of a ground-vehicle appearance, its
type's speed, health and combat value, its frame turned 45 degrees. Its extent radius is always -1, whatever the FIT says. `createInstance` sets its fields itself; its constructor is not the one used. `update` (0x006513a0) flies it toward its target
tile and reveals the land round it for its side (360 degrees, half the mission's sight range, `markRadiusSeen`);
within a tile of the target, `findNextTargetTile` (0x00651790) turns it a right angle onto the next leg of a square
spiral out from where it was launched (north, east, south, west, each second leg a tile longer). At the map's edge it
stops for good (update answers 0). A hit (`handleWeaponHit`, 0x006516f0) makes its attacker `BadGuy` and takes the damage off
its health (rounded as `_ftol`); at 0 it is destroyed, explodes and shows its wreck.

## Tests

`diff_artlry` (`tests/differential/test_artlry.py`, probe `tests/probe_artlry.cpp`): `startObjects` from nothing
(no manager made before it), then `createObject` of every artillery and drone type on the disc, twice each, and -1,
each compared byte for byte (the fields `createInstance` leaves as the block had them aside: each is written before
it is read). On a 120x120-vertex map with mines, 6 block lists and 3 cameras, 3,000 rounds of `CallArtillery`,
`ArtilleryChunk` (build, pack, unpack, equalTo), `createObject`, deletes and every virtual function on a random
object with random fields (as play leaves them), including `handleCollision` against movers, turrets and gates and
the drones the strikes launch. The explosions (`CreateExplosion` for the mines, `ObjectType::createExplosion` for a
strike's blasts and a drone's end) and the collision system's `detectStaticCollision` are the real ones on both
sides; each type's explosion and `MineExplosion` are drawn from none and the strike and drone types, so what they
make is an object the test compares (the explosions themselves are `diff_effects`'), and half the time a landing
strike is brought to a block's list with its objects near it. After each: the answer, the calls out (sensors,
chunks, the object map, contacts, `markRadiusSeen`) in order, every field (and every block-list object's after a
landing), `NextIdNumber`, the random seed, the strikes left, `BadGuy`, the map cells, the sensors, everything new on
the first list (with its type's extent radius) and the list itself. The base `ObjectType::handleDestruction` is
called on either kind's type too (its explosion where the object is). Every 500 rounds and at the end, the heaps byte
for byte. Last the hang above, port only: with the bug-fix switch on, the strike steps past a typeless object on
its block's list to the one after. About 17 seconds.

The test keeps to what play can reach: a sensor strike's sensor made at its first update (the original's update,
`setSensorData` and `handleWeaponHit` read through a missing sensor or appearance; guarded here, `docs/fixes.md`).

A strike or drone is never given a turret's or gate's type and class (MC1-392): `TurretType::handleCollision` (`0x0069de70`)
reads the Turret's target at +0x104 and its flag at +0x118, past the strike's 0xd8 bytes and the drone's 0xc4. The original
reads whatever its heap holds there (0 in the test's run); the port reads its own next block, took it for a pointer and
crashed in `getPosition` (found once, when the NaN drone draws came from the rounds' sequence, which made a strike its own
collider with a turret's type). The game dispatches `handleCollision` on the collidee's own type, so no turret-typed
strike exists. The test swaps a collider to a turret or gate only when it is another object. `diff_artlry_shifted` runs
the sequence that crashed (the NaN draws from the rounds' random sequence, argument `shifted`).

A dump's tile listing (a target not found) starts, in the fire dump, at the first chunk's id less its own item number and, for
the second chunk, at its own id less the *first* chunk's item number (0x66276d). The status dump's second listing starts at the
first chunk's id less the second's item number (0x685070). With no first chunk the port uses the second's own (docs/fixes.md).

## The jump jets (MC1-293)

`Jet` (class 0x19, 0xa8 bytes) is the flame and smoke behind a jumping mech; a `BattleMech` makes two (`createJumpFX`, packet 0x1c6)
and gives each its index and itself (`Jet::setOwner`, `0x00672f60`). `JetType::createInstance` (`0x00672860`) makes the object;
`init` (`0x00672900`) loads the appearance (error codes 0xdcdc005e none, 0xdcdc0050 not an appearance of class 6, 0xdcdc005f no
memory), the smoke from `smokeObjectId` and the light from the type's +0x38.

Each `update` (`0x00672b20`): the first moves it to the mech's jump point for its index and plays the type's sound; then it follows
that point, sets `falling` once the mech's actor is airborne and the jet is lower than last turn, and stops the smoke while it
falls. `depth` is 150 (the jet is drawn over the mech) or -150 (under it): the angle between the mech's facing (its frame's i
vector) and UnitX, signed by the sign of i.y, past 90 degrees is behind. `render` (`0x00672d80`) draws the appearance unless it is
falling, then the smoke and the light. `kill` and `getAppearancePtr` answer 0.

`GeneralOrder` and `InfoWindow` (docs/abl.md "General orders", docs/mechs.md "Drawn") are never made by the game.

Guards (`docs/fixes.md`, Jet): no owner after the first update, no sound system, no terrain.
