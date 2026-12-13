# The memory pools, the lists and the sorting

The game keeps most of its objects in memory pools of its own, `UserHeap`s, rather than the C library's heap: the
system heap, the interface's, the object types', the objects', logistics', multiplayer's and ABL's three, among
others (26 places make one). Its lists are `LinkedList`s, its priority queue (path finding) is `PriorityQueue`, and its sorted lists
(`SortList`) go through the C library's `qsort`. This is how the original does them (`MCX.EXE` 2.99.7.2601, the
original's `L:\mcx\Lib\Heap.cpp`, `Routines.cpp`, `LList.cpp`, `Pqueue.cpp` and `Object\Sortlist.cpp`) and how the
port does (`src/Lib/Heap.cpp`, `Routines.cpp`, `LList.cpp`, `Pqueue.cpp`, `src/Object/Sortlist.cpp`,
`src/crt/qsort.cpp`, MC1-26).

## HeapManager: the reservation

`createHeap(size)` (`0x006470b0`) reserves the memory (`VirtualAlloc`, `MEM_RESERVE`); `commitHeap(size)`
(`0x00647130`) commits it from the start, and adds `(size / page + 1)` pages to its count, a page more than asked
whenever the size is a whole number of pages, so the count can pass the reservation's size. `decommitHeap`
(`0x00647290`) takes whole pages off the count, and hands `VirtualFree` the count itself as the address, so it
always fails and frees nothing (nothing calls it). `destroy` (`0x00646f50`) releases the memory; `getHeapPtr`
(`0x00647070`) is null until something is committed.

The fields: `+0x04` the memory, `+0x08` reserved (0 or 1), `+0x0c` the reservation's size, `+0x10` the committed
count (`tSize`), `+0x14` the caller's address (`owner`), `+0x18` a next heap. The page size comes from
`GetSystemInfo` (0x1000).

The port (FIX (A)): `createHeap` takes the whole reservation as zeroed memory, as committed pages are; committing only
counts. `MemoryDump` (`0x00647b50`), which the original calls when an ABL heap can't be made, writes the process's
whole Windows memory map (`VirtualQuery`) to `memdump.txt`; the port has no such map, and does nothing.

## UserHeap: blocks and a free list

`init(size, name)` (`0x00647d40`) makes the heap one free block, from its start to 16 bytes short of its end
(rounded down to 4), its body filled with `0xff`, and an end marker there: an in-use block of size 0, with `0x1572`
at `+8`.

Each block starts with a header:

| Offset | Field |
|---|---|
| `+0x0` | its size, header included; bit 0 set while it is in use |
| `+0x4` | the block just below it in memory (0 for the first) |
| `+0x8`, `+0xc` | a free block's links in the free list: previous, next |

`malloc` hands out the memory 8 bytes past the header. The free blocks are a ring kept in order of size, and
`firstNearBlock` (`+0x24`) is meant to point at the smallest.

- **`malloc(size)`** (`0x00648020`): the size plus 8 for the header, rounded up to 4, at least 16. The first free
  block round the ring from the head that is big enough: with less than 16 bytes over, the whole block is handed
  out and leaves the ring; otherwise the block keeps the lower part, stays free, and moves to its new place in the
  ring, and the **top** part is handed out. 0 bytes, a size that wraps, an empty ring or no block big enough: null.
- **`free(p)`** (`0x00648230`): null or a pointer outside the heap: 0. The block first takes in the free block just
  above it (`mergeWithLower` `0x00648830`, which also refuses a block not in use, or whose neighbours' links don't
  point at it, a double free, with a heap check). Then, if the block below it is free, that block grows over it and
  moves up the ring; otherwise the block goes into the ring before the first block at least as big as it
  (`relink` `0x00648690`), so before its equals.
- **`totalCoreLeft`** (`0x00647f70`): every free block's size less 8, round the ring from the block after the head, 0
  after 10,000 blocks. **`coreLeft`** (`0x00647fd0`): the largest free block's, the one before the head.
- **`walkHeap(print, skipAllocated)`** (`0x006483c0`): each block's links, start to end; on damage it sets
  `heapState` (`+0x30`) to `0xbadd0005` and calls `ErrorHandler` (`0x0078def4`, which is `Fatal`) with
  `Heap check failed.` and the heap's name. With `print`, a line for each block (`Free block at DS:%08X, size = %u`),
  to the debugger.

The other fields: `+0x1c` the first block, `+0x20` the end marker, `+0x28` the size asked for, `+0x2c`
`mallocFatals`, `+0x34` the name.

### Quirks (kept)

- **After a split, the head is put back.** `malloc` resorts the block it split, then writes back the head it read
  when it started, so the ring is in order but its head isn't always the smallest block. Allocations search from
  that head, so which block a request is cut from follows this.
- **A failed allocation says nothing.** The code to report it (the heap's totals, a heap walk, `ErrorHandler` with
  "Allocation Error") is jumped over unconditionally, so `mallocFatals` does nothing: `malloc` returns null.
- **`free`'s result** is what its last step left in a register: the merged block's size, or the ring's head.
- **`calloc`** (`0x006483b0`) was never written: it returns null.
- **`walkHeap`'s text argument** isn't used.
- `sort` (`0x00648760`), `unlink` (`0x00648700`), `HeapList::addHeap` and `removeHeap` are never called; `sort`
  reads its block from a register its callers never set. Their steps are written out inline in `malloc`, `free` and
  `mergeWithLower`, which the port shares as `resort` and `unlinkFrom`.

### The port

- **Addresses (FIX (A)).** The headers' links are 32 bits wide, and the code does arithmetic on them (a block's end
  is its address plus its size, a size's bit 0 is cleared from an address). On a 64-bit build a pointer doesn't fit,
  so the links stay 32-bit addresses: each heap is given an address range of its own (`HeapManager::heapAddress`,
  64 KB aligned, as `VirtualAlloc`'s were), and an address is turned into memory as an offset from it. The heap's
  memory is the same, byte for byte, as the original's at that address, which the tests check.
- **Alignment.** Blocks are 4-byte aligned, as in the original. The game's own objects will be bigger on a 64-bit
  build and hold 8-byte pointers: see "Objects in a heap".
- **Objects in a heap (FIX (A), MC1-43).** A heap that fills as the original's did fills at the same point, and so
  runs out at the same point (the terrain's tile cache lets tiles go when its heap is full). So what the port puts
  in a heap takes the original's room:
  - a table the original kept in a heap (of pointers into a heap) holds 32-bit heap addresses here, as there (the
    tile cache's table, the terrain's blocks' table, the windows' pools' tables), turned into memory with `at()`;
  - a C++ object the original made in a heap (a class `operator new` from it) is bigger here, so
    `heapObjectNew(heap, size, originalSize)` takes a block of the original's size in the heap and puts the object
    beside it, in ordinary memory (16 bytes before it hold the block's address); `heapObjectDelete` frees both. The
    class's `operator new` is `noexcept`, so a full heap gives nullptr as the original's did.
  `guiHeap` is filled so too (MC1-64): every `aObject` and widget, `aPort` and its VFX window and pane, `aCallback`,
  the timer manager and its timers (`gui.md`, "Ports").
  The heap's memory then matches the original's byte for byte, except inside those objects' blocks (the original's
  held its pointers; the port's stay as the heap left them). The terrain's tests compare it so. A `Shape` let go
  (MC1-44) writes the original's bytes into its block first, since later blocks keep what was there
  (`appearance.md`, "Memory").
- **The files' memory (MC1-47).** The files take their memory from `systemHeap`, as the original's do, so the heap
  fills as it did (`Heap.h`'s helpers, "running" being `systemHeap` made and its `heapSize` not 0):
  - `File`, `FitIniFile` and `PacketFile` objects (`File::operator new`, `0x006453a0`): a block of the original's size
    (0x4c, 0x60, 0x6c) while `systemHeap` is running, through `fileObjectNew`; otherwise the C library's, as the
    original's.
  - A file's name and its children's table: `systemHeap` while running, else the C library. The table holds each
    child's block address there (0 for none), 4 bytes each as in the original; the port's own list of pointers sits
    beside it (FIX (A)).
  - A file in memory's image (a FastFile entry, a child's bytes): `systemHeap` always.
  - A packet file's seek table and `writePacket`'s packing buffer, and a FIT file's table of blocks (0x38 bytes each,
    cleared a word at a time, so its last 0-3 bytes are what the block held): `systemHeap` whenever it exists.
  - FIX (A): with no `systemHeap` at all (a tool, the file tests), what the original takes from it unconditionally
    comes from the C library, where the original would crash. `crtFree` and `fileObjectDelete` leave `systemHeap`'s
    blocks alone (a block taken while running and let go after it stopped stays, as the original's would).
  The terrain's tests compare `systemHeap` byte for byte, but the file objects' blocks (they hold the original's
  pointers), the scenario map's and the free blocks' contents (what freed objects left).
- `ErrorHandler` is `Fatal`; `walkHeap`'s lines go to `heapDebugOutput`, nothing by default (FIX (A),
  `OutputDebugStringA`). `owner` is 0: the caller's address means nothing here.
- **FIX (bug):** `totalCoreLeft` with no free block (a full heap) reads address `0x0c` in the original and crashes
  (`RepairScreen::display` calls it); the port returns 0.
- **The heap dump** (never called; preserved, MC1-32): `HeapList::dumpLog` (`0x00648c80`) writes `heap.dump.log`:
  for each of the 256 slots, "is Freed" or the heap's number, type, maker's address and the function there (looked
  up in the linker map), its size and start, and for a `UserHeap` `coreLeft` and `totalCoreLeft`, a "frag level"
  (`coreLeft` over `totalCoreLeft`) and percent free (as fractions, `%f`, through a float); then the totals. Its lookup,
  `getStringFromMap` (`0x00648b00`), reads the map's lines to the `  Address` heading, then the `0001:` lines until
  one's address passes the one asked for, and gives the name before it. **dumpLog's map file is never opened**, so
  in the original the lookup reads an empty file forever, and the dump never finishes (kept as written; FIX (A):
  the lookup's line starts empty and the end of the map ends the search, with nothing found). The doubles print as
  Visual C++'s do (`1.#INF00`, `-1.#IND00`).
- Not ported, as nothing calls them and they are the Windows memory map: `VMQuery`, `GetMemStorageText`, `GetProtectText`, `ConstructRgnInfoLine`, `ConstructBlkInfoLine` (the
  memory map's text, for `MemoryDump`). `textToLong` and `longToText`, also unused, are ported.

## Routines

`memclear` (`0x0064d9e0`) and `memfill` (`0x0064da60`) write zeros and `0xff` bytes: a byte at a time to a 4-byte
boundary, then dwords, then bytes. Each has an MMX path beside it, taken when `Processor` (`0x007ab10c`) is 2, with
8-byte steps and the same result. The port takes the plain path (FIX (A), `docs/platform.md`). A negative length
writes on until it faults in the original; the port writes nothing (FIX (bug)). Nothing calls `memfill`.

## Sorting

### The C library's qsort

`qsort` (`0x00761a7b`), Visual C++ 6's, sorts `SortList`s and, directly, the movers by distance
(`SortMoverList`), the mission results, the mech bar's buttons, the tactical map's weapons and the multiplayer
session lists. Equal items are left in whatever order its steps put them in, so the port has it step for step
(`src/crt/qsort.cpp`) rather than today's library's; the other callers use it when they are ported.

- 8 items or fewer: the largest is swapped to the end, again and again (of equal largest, the first).
- More: the middle item is swapped to the front as the pivot. From the left, items `<=` it are passed over; from the
  right, items `>=` it; the two stopped items are swapped, until they cross; the pivot goes to where the right one
  stopped. The smaller side is sorted next, the larger kept on a stack of 30.

### SortList

A list of `(float value, long id)` pairs (`init` `0x006b4d90`, from `objectCache`). `clear` (`0x006b4dd0`) numbers
the ids from 0 and sets every value to about `3.4e38`, or about `-3.4e38`; `sort` (`0x006b4ea0`) sorts ascending or
descending through `qsort` with `ascendingCompare` (`0x006b4e60`) or `descendingCompare` (`0x006b4e20`).

- **NaNs.** The comparisons' second test is the x87's "less" flag, which an unordered compare also sets: against a
  NaN, `descendingCompare` gives 1 and `ascendingCompare` -1, never 0. The port does the same.
- **The list is never given back.** `destroy` (`0x006b4ee0`) frees it to `systemHeap`, though it came from
  `objectCache`; `systemHeap`'s `free` turns away a pointer outside it, so the memory stays taken until
  `objectCache` itself goes. Kept.

### PriorityQueue

A binary heap of 16-byte nodes (`key`, `id`, two more), smallest key on top, used by path finding. Node 0 is a
sentinel with `keyMinimum`'s key and id -1; the items are from 1.

- `insert` (`0x006c52a0`) puts the node last and moves it up past every parent whose key is the same or larger
  (`upHeap` `0x006c5200`), so a new node goes above its equals. `remove` (`0x006c53b0`) takes the top, puts the last
  there and moves it down while a child is smaller (`downHeap` `0x006c52f0`); of two equal children, the left.
  `remove` doesn't check for an empty queue. `change` (`0x006c5410`) moves a node up or down for its new key;
  `find` (`0x006c5450`) gives the first index with the id, from the sentinel, or 0.
- **One past its room.** `init` (`0x006c51b0`) takes room for `maxItems + 2` nodes and sets the limit to
  `maxItems + 2`, but node 0 is the sentinel, so a full queue writes its last node 16 bytes past its memory, over
  the next block's header. Kept: the port writes the same bytes into the heap. Those 16 bytes never leave the
  heap's memory (MC1-28): the blocks fill the heap from its start to the end marker, which `init` puts 16 to 19
  bytes short of the memory's end (`(start + size - 16)` rounded down to 4). So the queue's block, even when it is
  the last, ends at the marker at the latest, and the write lands on the marker, inside the memory; no slack is
  needed. `pqueue_full_last_block_stays_in_heap` (in `mcgtests`) fills queues of 1 to 40 items whose block is the
  last in heaps of 16 sizes (every remainder by 4), checks the write ends inside, and is run under the address
  sanitizer too (a sanitizer build of `mcgtests`, `testing.md`); with the memory 2 bytes short, the sanitizer stops
  it in `insert`.
- **A key at `keyMinimum`** or below moves up into the sentinel and loops there for ever. The port stops at the top
  (FIX (bug)).

## Lists

`LinkedList` (`0x0064c730`–`0x0064c900`) is a head and a tail of `Link`s, each with a `next` and a virtual
destructor: `AddToHead`, `AddToTail`, `InsertAfter`, `Remove` (with the link before it, or searched for from the
head), `Destroy` (remove, then delete), `Kill` (delete them all), `Traverse` and `Count`. A link removed, or added at
the tail, keeps its `next`, so adding a link that was in a list once can bring the rest of its old chain in after
the tail. Kept.

## The checks

Each against the original running in the emulator (`docs/testing.md`), its heaps given the port's addresses:

- `test_heap.py`: five heaps (a page, odd sizes, 64 KB, 1 MB), each through thousands of random `malloc` and `free`
  calls (sizes from 0 to past the heap, any order, double frees, null, outside pointers), filled until `malloc` fails
  and emptied; after each call the result, the fields and the heap's whole memory; `totalCoreLeft`, `coreLeft` and
  `walkHeap`'s listings; three kinds of damaged header found and reported; the commit counts; `destroy`; `calloc`;
  `textToLong`, `longToText`.
- `test_sort.py`: `qsort` on every length to 40 and longer, items of 4 to 16 bytes, keys with many ties, sorted,
  reversed and random, by an int comparison and by the exe's float comparisons (ties, both zeros, infinities,
  NaNs): the result and every comparison, in order (7 million). `SortList` on two heaps.
- `test_pqueue.py`: five queues through thousands of random inserts, removes, changes and finds, most keys tied: the
  results, the fields and the heap's memory after each; a queue filled one past its room; a key at `keyMinimum`
  (the original is shown not to return).
- `test_llist.py`: 6,000 random list steps: the head, the tail, every link's `next` and the deletions in order.
- `test_routines.py`: `memclear` and `memfill` from every alignment over many lengths, on both of the original's
  paths.
- `test_heap_dump.py` (`diff_heap_dump`): `getStringFromMap` on 30 made-up linker maps (40 lookups each, before, on,
  between and past the functions; maps with no code lines), then `dumpLog` on random lists of `UserHeap`s (part
  used) and plain `HeapManager`s, the two `heap.dump.log` files compared. The original's dump is given the lookup's
  answer for a map never opened (nothing), as it would otherwise never return.

## The heap and list functions' comments (`src/Lib/Heap*`, `LList`, `Pqueue`, `Routines`, MC1-141)

Struct fields (the offset and what the header says the field holds):

### HeapManager (`Heap.h`)

| Field | Offset | Meaning |
|---|---|---|
| `heap` | +0x04 | the reservation |
| `whoMadeMe` | +0x14 | the caller's address in the original; 0 here |

### HeapBlock (`Heap.h`)

| Field | Offset | Meaning |
|---|---|---|
| `blockSize` | +0x0 | bit 0 set: in use |
| `upperBlock` | +0x4 | the block just below it in memory, 0 for the first |
| `previous` | +0x8 | the free list, a ring in order of size |

### UserHeap (`Heap.h`)

| Field | Offset | Meaning |
|---|---|---|
| `heapStart` | +0x1c | the first block |
| `heapEnd` | +0x20 | the end marker |
| `firstNearBlock` | +0x24 | the free list's smallest block (as the code leaves it) |
| `heapState` | +0x30 | 0, or HEAP_CORRUPT once walkHeap finds damage |

### Link (`LList.h`)

| Field | Offset | Meaning |
|---|---|---|
| `next` | +0x4 | (a vtable at +0x0) |

### PriorityQueue (`Pqueue.h`)

| Field | Offset | Meaning |
|---|---|---|
| `pqList` | +0x0 | from systemHeap; [0] is a sentinel, the items from [1] |
| `keyMinimum` | +0xc | the sentinel's key |

Functions not named above:

- `HeapManager::decommitHeap` (0x00647290): Only the count: the original's VirtualFree is given the count as its address, and fails (docs/heaps.md).
- `UserHeap::init` (0x00647d40): One free block from the start to 16 bytes short of the end (rounded down to 4), filled with 0xff; an end marker there, "in use" with size 0 and 0x1572 at +8.
- `UserHeap::totalCoreLeft` (0x00647f70): The free blocks' room, less 8 each, round the list from the block after the first; 0 after 10,000 of them.
- `UserHeap::coreLeft` (0x00647fd0): The largest free block's room: the one before the first, in a list kept by size.
- `UserHeap::malloc` (0x00648020): The first block round the list from the head that is big enough. With 16 bytes or more over, the block keeps the lower part and the top is handed out; otherwise the whole block. Its quirks (docs/heaps.md): after a split the head is put back as it was before the call, and the error report for a failed allocation is jumped over, so it only returns null.
- `UserHeap::free` (0x00648230): 0 for null or a pointer outside the heap. The block takes in the free block above it (mergeWithLower), then is added to the free block below it, or put on the list. The result is what the original's last step left in eax: the merged size, or the list's head.
- `UserHeap::calloc` (0x006483b0): Never written: it returns null.
- `UserHeap::walkHeap` (0x006483c0): Checks each block's links from the start to the end marker; on damage, marks the heap and reports through ErrorHandler. With printIt, lists the blocks (the free ones only, with skipAllocated). errorText isn't used.
- `UserHeap::relink` (0x00648690): Into the ring before the first block at least as big (so before its equals); the new head if smallest.
- `UserHeap::mergeWithLower` (0x00648830): A block being freed takes in the free block just above it in memory. 0 (and a heap check) when the block isn't in use or its neighbours' links don't point at it: a double free, or a pointer that isn't the heap's.
- `LinkedList::AddToTail` (0x0064c760): The new link's next is left as it was.
- `LinkedList::Remove` (0x0064c800): With no prev given, the link is looked for from the head; a link not in the list is left alone. The removed link's next is left as it was.
- `PriorityQueue::init` (0x006c51b0): Room for maxItems + 2 nodes, and maxItems + 2 is the most insert takes, one past the room (docs/heaps.md).
- `PriorityQueue::upHeap` (0x006c5200): Up past every parent whose key is the same or larger, so a new item goes above its equals.
- `PriorityQueue::downHeap` (0x006c52f0): Down while a child's key is smaller; of two equal children, the left.
- `PriorityQueue::remove` (0x006c53b0): The top, with no check for an empty queue.
- `PriorityQueue::find` (0x006c5450): The index of the first node with the id, from the sentinel up; 0 when there's none.

## The library's last functions (MC1-294)

Groundwork, callers from `mcx.asm`:

- `NTBug_VirtualQuery` 0x00647330 (3 callers, all in `VMQuery`), `HeapManager::VMQuery` 0x006473d0 (2, both in `MemoryDump`), `GetMemStorageText`, `GetProtectText` (called only by the two line builders), `ConstructRgnInfoLine`, `ConstructBlkInfoLine` (1 each, `MemoryDump`): ported, never called; preserved (`MemoryDump` is a FIX (A) no-op). `VMQuery` walks an allocation's blocks keeping a four-entry protection history; a stack is guard blocks, or four or more blocks ending {0, 1, 4, 0}.
- `UserHeap::sort` 0x00648760: no callers; ported as its own function, never called; preserved. It takes a reference to a block pointer and never reads it: its first use of the block is `[ebx]`, and EBX is never loaded in the function, so it sorts whatever block a caller left in EBX (the register is the block). The port's `sort(unusedArgument, ebx)` takes that register's value. The sorted insert the callers use is the same code inlined, `unlinkFrom` and `resort`; `diff_heap_sort` runs the original with EBX set and compares the head and the whole heap.
- `_ScanLine` 0x0076f466: one caller, `_VFX_shape_scan` 0x0076f3a7, ported as `VFX_shape_scan_lib`; the row encoder in `src/Vfx/encode_vfx.cpp`, covered by `diff_shape_scan`. Already in.
- `CheckRegistryVersionNumber` 0x00700840 and `WriteRegistryVersionNumber` 0x00700950: 8 callers (NewCampaign, NewMCXCampaign, SaveScreen, ConnectScreen, LoadScreen, SoloLoadScreen, ShowPreferences, ReplayCinema). The check compares 13 characters of the version string (0x282) and then wants a '.'; a match returns without closing the key.
- `createTrafficLog` 0x006452f0: called only inside `File::open`'s four branches gated by `logFileTraffic` (0x007d8fa0), which nothing in the exe writes: never taken. The port has the four (0x0064558f the FNF line, 0x006455e8 FASTF, 0x0064568c CFHandle, 0x006457e0 CHILD, in `File::open` and the child's); `libtail_file_open_traffic_lines` sets the flag and reads each line back. The FNF line prints its `%s` from the register EBX, 0, so VC6's printf writes `(null)`.
- `SignedRandomNumber` 0x00644bb0: no callers. `FastFile::operator new`/`delete`: `FastFileInit` 0x00644bf2 and `FastFileFini` 0x00644c83.
- cvmath.h: `operator+=` (0x006af3f0) and `operator*=` (0x0063dee0) ported inline; the vector_3d copy constructor (0x006015e0), `vector_3d::operator=` (0x0063df10), `vector_2d::operator=` (0x006af3d0) and `frame_of_ref::operator=` (0x0067d670) are the structs' memberwise copies. `operator+`, `-`, `*`, `|`, `&` and `vector_2d` `-` were already in.

Tests: `diff_library_last` (the original in Unicorn), `libtail_*` (ASan guards).
