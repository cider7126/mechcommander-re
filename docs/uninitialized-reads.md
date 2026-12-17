# Reads of memory nothing wrote first (MC1-427)

The original's memory isn't always zero where the port's is. This re-check finds every place in the exe that reads
memory before anything writes it, and asks whether the value read can change play.

## Where the original's memory differs

- **UserHeap blocks** (`objectCache` and the other game heaps): `UserHeap::init` (0x00647d40) fills a fresh heap's
  body with 0xff, so a field no constructor, `createInstance` or `init` writes reads -1 (or a NaN as a float). A block
  used again holds what its last owner left. The port's objects are zeroed memory of their own (`heapObjectNew`,
  `src/Lib/Heap.cpp`), with C++ initializers on nearly every field, so they read 0.
- **The CRT heap** (plain `new` and `malloc`, 220 and 85 calls): fresh memory comes from the system zeroed, as the
  port's; only a reused block differs, and what it holds depends on everything allocated before it.
- **The stack**: a local read before it is written holds whatever an earlier call left there.

## How it was checked

### Objects in a UserHeap (every class, mechanically)

The list of classes comes from the exe, not from the tests: every `operator new` that calls `UserHeap::malloc`
(directly or through one call; 68 of them: the object, sprite, appearance, logistics, ABL, terrain, camera, GUI and
system heaps) and every class that inherits one, 212 classes, mechs, vehicles, Elementals, warriors and their
appearances among them. For each class a scan of the asm (`this` tracked through registers and calls, virtual calls
resolved through the class's own vtable) collects:

- the bytes its creation writes: its constructors and every `init` of it and its bases, its type's `createInstance`,
  every function that builds one inline (stores its vtable into a block it just allocated, with the stores around
  that store), and the decompile's writes and taken addresses for each, through every call they make on the object;
- the bytes any of its methods (and its bases') reads.

A byte read and not written at creation is a pair (class, offset): 431 pairs in 124 classes. Each has a verdict in
`uninitialized-reads.tsv`, whether or not a test's `UNSET` table names it:

| Verdict | Pairs | Meaning |
|---|---|---|
| written before read | 314 | a later step writes it before any read: the evidence names the step and its order (a screen's setup before it draws, a search's `setUp` before `calcPath`, an object's first update before render) |
| written at creation | 22 | creation does write it, in a way the scan misses (an indexed loop, an inline constructor holding the object in a stack slot, an `init` slot the port's headers name differently) |
| same play | 21 | read before written, but every value the block can hold plays the same (the fill freed through a range test that returns, a word only copied, a class made once with plain `new`) |
| exact | 15 | the port keeps that field in the heap block itself, so it reads what the original reads |
| never called / debug only | 20 / 4 | only functions nothing can call, or the debugger's, read it |
| network game only, not settled | 29 | the network code's chunks and session fields (see Limits) |
| changes play or display: fixed | 6 | below |

### Objects in the CRT heap (every site)

The exe has 220 `operator new` and 85 `malloc` calls. Each has a verdict in `uninitialized-crt-sites.tsv`:

- 124 build a class through its constructor, 58 through a constructor inlined, 10 are a class's own `operator new`.
  The same scan over those classes (35) leaves 37 pairs read and not written at creation, each with a verdict in
  `uninitialized-reads.tsv`: written before read 13, written at creation 6, same play 15 (classes made once at
  startup, where fresh CRT memory is zero as the port's), never called 3.
- 49 are buffers filled whole before use (a file read, LZ decompression, a string or memory copy, a memset) and 12
  more were read by hand (a GIF decoded into it, a window struct stored field by field, a vector's three words, a
  list filled by its loop before it is read).
- 31 are in functions nothing can call; 10 are the C library's own, which the port takes from the host.

Fresh CRT memory is zero in the original (it comes from the system that way), as the port's. A reused CRT block
holds what its last owner left; none of the verdicts depends on that, since each buffer and class is written before
it is read.

### The dynamic check

Each differential test that settles objects (shots, trains, terrain objects, buildings, bridges, gates, turrets) was
run once with each side keeping its own bytes at the fields the test leaves unset, the comparisons skipping them from
then on: a read before a write that changes play shows as a difference later. All passed; set up as before MC1-426,
the turret test fails at once. A second run marked every block the original's code allocates as unwritten and
logged each read of a byte nothing had written (30 harnesses); each such read was checked against the asm. Some are
the harness's own writes, which the marking can't see.

**The stack.** A scan of the decompile lists locals that are read but never assigned, never have their address
taken, and are not inside a struct whose address the asm takes (`lea [ebp - k]` up to 0x40 below). That leaves 217
reads in 26 functions, each read against the asm.

## What was found

| Where | Read | Verdict |
|---|---|---|
| Turret +0xf0 (`isWeaponReady` 0x0069e680) | never written | **Changes play**: the fill (-1) lets turrets fire. Fixed in MC1-426: `createInstance` takes it from the block. |
| Elemental +0xe4 (`calcCV`) | never written (`ElementalType::createInstance` 0x0065b4b0) | **Changes play**: a float read as the fill, a NaN, so `_ftol` makes a jumping elemental's combat value 0; the pilots' scripts sort the enemies they see by it. Fixed: `createInstance` takes it from the block (docs/elementals.md). |
| VideoWindow +0x4b0..+0x4bc (`draw` 0x0074030f, `display`) | before the first `draw` writes them | **Changes display for a frame**: a first pilot off the map's area draws the video window's line to the fill's NaN. Fixed: `init` takes them from the block (docs/tacmap.md). |
| Turrets, buildings, gates, trees, terrain objects +0x8c, +0x90, +0xb4, +0xb8 | in the first update | Written first: `setTerrainPosition` writes +0x8c and +0x90 when the object is placed; the first update (`if (+0x84)`) writes +0xb4 and +0xb8 before it reads them. Render's reads wait for `+0x60 == turn`. |
| Artillery +0x94 to +0xa0, +0xc0 | `recalcBounds`, `update` | Written first: `recalcBounds` writes before it reads; `update` runs `setJustCreated` (0x0064ffa5), which writes +0xc0, before its read. |
| Walls and bridges +0x44 (`MiscTerrainObject::setDamage` returns when set) | before the first update? | Written first: every block-list object gets its first update at load (`Terrain::updateAllObjects` in `Scenario::init`), which writes it (`docs/terrain.md`). |
| Bullets, lasers, bolts (their `UNSET`) | `update`, `render` | Written first in `update`. |
| Mech appearance +0x1a4 (the gun pose's reset) | every `update` | No effect: while `raisingGun` and `loweringGun` are 0 (as `init` leaves them) the reset does nothing, and `setCombatMode` sets either one only with +0x1a4 = 1. +0xd8 is read only once +0x138 is 1, and the line that sets +0x138 zeroes +0xd8. The rest are never read. |
| Inventory items (+0x08, +0x0a, +0x15, +0x16 by kind) | | Never read where unset: the effectiveness sum takes only the weapons; nothing reads +0x0a, +0x09 or +0x15. `BattleMech::write`, which writes the first items' bytes for every group, never runs (the only calls through slot 0xd4 are `aObject::draw` and `lObject::draw`). |
| `ObjectMap`'s position record +0x14, +0x18 | | Never read; only `updateObject` writes them. |
| The orders' `TacticalOrder` on the stack (way points 2 to 15, run flags after the first, pad, `pack`'s words) | | Never read: every reader asks for way point 0; the run flags after the first and the pad have no reader; `pack` writes its words before the network send reads them. |
| `GlobalMap::getDoorWorldPos` (0x006bf830) | `[ebp-0x4]` as a point's z | No effect: `getTerrainElevation` reads only x and y. |
| `SessionManager::SetupLobbyConnection` | `[ebp-0x8]` | A field of the protocol struct at `ebp-0x150` that `SetConnectionType` fills (the DirectPlay lobby path the port replaces). |
| `Scenario::objectInArea` | `[ebp-0x10]` | Never called (`docs/fixes.md`). |

The pairs that change nothing are in `uninitialized-reads.tsv` with their evidence.

## Limits

- **A reused UserHeap block.** The port's objects never keep what an earlier owner left in its block (the block only
  holds the heap's fill or what the port itself stores there), so wherever the original reads a field before writing
  it, a block used again can differ: the original reads the earlier owner's word, the port the fill. That covers every
  pair read before written: the turret's +0xf0, the Elemental's +0xe4 and the video window's four words (fixed for a
  fresh block only), the purchase block's three strings (a stale pointer into the logistics heap would be freed in
  the original; the fill and the port's null free nothing), and the "same play" rows whose argument rests on the fill
  (File, FitIniFile and PacketFile +0x2c). Missions make their turrets and Elementals at load and the tactical map
  once per mission, so the case needs a heap that has held such an object before.
- **The network game.** The 29 pairs in the network chunks, the session manager and the lobby screen are built before
  they are packed or compared, but weren't traced field by field: a network game is the one mode not settled.
- **What the scan can't see.** Functions without an ebp frame are read only through the asm's registers; `this` held
  in a stack slot (unoptimized code: `Scenario::init`'s inline constructors) or lost in a long function; a virtual
  call resolved through the class's own vtable only (a call through a base pointer to a derived class's method
  falls to the base's); an address taken of unknown extent counts as written; inline constructors found by the
  stores around a vtable store. Each verdict was read against the code where the scan left a pair, so the misses show
  as "written at creation" rows, not as gaps.
- **Never-called code and the debugger.** 979 functions nothing can call (no direct call, no address taken outside
  the vtables, no vtable slot ever called) and the ABL debugger's fields are listed but not traced.
- **The stack scan** reads frames built on ebp; the exe has only 12 `lea [esp + k]`. A stack struct bigger than 0x40
  bytes counts as written once its address is taken; the one that matters, the order, is covered above.
- **The dynamic check** sees only what the differential harnesses build; objects the harness makes itself, and its
  own writes, aren't the game's.
