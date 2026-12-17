# What in the exe has no port

The inventory for MC1-354's full check (MC1-355): every function MCX.EXE 2.99.7.2601 has, from three lists, against
the port's address lines; and every vtable, slot by slot. `tools/port_inventory.py` makes it, on any commit:

```
python3 -I tools/port_inventory.py [REV]           # the totals
python3 -I tools/port_inventory.py [REV] --write   # this page's tables and docs/port-inventory.tsv
python3 -I tools/port_inventory.py --reach [QUERY ...] [--rev REV]   # every test that reaches a function, in full
```

It needs `analysis-output/` (`tools/analysis/README.md`) and `game/disc/MCX.EXE`.

## How it counts

- **The functions** are the union of `docs/symbols.csv` (the debug information's functions, those found by
  Ghidra's analysis and the statics), `analysis-output/debug-symbols.tsv` (the exe's CodeView records, `F` and `S`)
  and Ghidra's function list (`analysis-output/functions.tsv`, which holds functions no symbol names). Together
  they know 5,935: 5,790 in all three, and 145 only in Ghidra's list and `symbols.csv` (functions Ghidra found with no
  name, which `symbols.csv` copies as `function-found`). None is known to one list alone.
- **Ported** means an address line `MCX.EXE 2.99.7.2601 @ 0x...` for it under `src/` at the commit, nothing else.
- **Set apart**, each with its reason in the TSV:
  - the C and C++ runtime (`libc.lib`, `libcimt.lib`) and the import stubs of the Windows, DirectX and Smacker DLLs:
    the port's compiler runtime and SDL stand in;
  - what the compiler writes (deleting destructors, the vector constructor and destructor iterators);
  - the globals' initializers and exit destructors, run by the C runtime's table at `0x00789000` (`___xc_a` to
    `___xc_z`), with the functions those call, jump to or register for exit;
  - thunks (a lone `jmp`), with whether their target is ported;
  - inline functions from headers, which the port folds into their callers (the rules in `CLAUDE.md`);
  - empty functions (a lone `ret`);
  - pieces of a function Ghidra split off: a nameless function that starts where a named one ends, or that the
    disassembly labels as a place inside one (`AssertTest+0x11f`), counted with that function.
- **Callers** come from `analysis-output/mcx.asm`'s calls and jumps, each marked ported or not (the lesson of
  MC1-351: an unported function can hide behind a hook that defaults to nothing, so who calls it matters, not where the
  hook sits).
- **Vtables:** the 228 the debug information names (the constructors store exactly these, 228 stores of an `.rdata`
  address into an object's first word), read from the exe until a value that is no function's start or the next
  symbol. Every slot's function is checked for an address line, then for whether the port's C++ dispatch reaches it:
  its declaration says `virtual` or `override`, or its method's name is declared virtual somewhere in `src/`.

## What it found

- **Not ported: none.** At f8eae6e one showed, `orderUseOrbitRange` (`0x006a9a00`, 6 bytes, `return 1`, never
  called: `mcx.asm` names its address only in its own header, and it appears nowhere in the exe as a pointer). It was
  ported, but its address sat in a comment shared with `orderOrbitObject`; it has its own address line since MC1-365.
- **Every vtable slot's function is ported.** 18 slots are not seen as virtual in the port; each was looked at:
  - `MoverGroup`'s 13 and `StatusChunk`'s 3: classes no other class derives from, so nothing overrides their slots;
    the port's plain functions behave the same;
  - `Mover::getWeaponAmmoLevel` (slot 170 in the four movers' vtables): the same function in all four, never overridden;
  - `ScrollingTextWindow::print` (slot 78): the class's own new virtual (`aObject` has 77 slots); `aButton`'s slot 78
    is another class's own, so it isn't an override (the debug window, never opened);
  - the tool's "overridden elsewhere" flag on these is a sibling's new virtual at the same index, not an override.
- **No hook default is a gap:** `tests/differential/hook_seams.txt` marks none `GAP`.
- **55 address lines name a place inside a function** (call-site traces, e.g. `viewWindow::display`'s `0x006ad646`),
  and 33 name data (a global's or a table's address). One sits in `.text` outside any function: `0x007704cf`, the VFX
  library's cosine table, which is data inside the code.
- **The globals' initializers** (MC1-364): 44 functions, from 26 entries in the C runtime's table at `0x00789000`
  with what they call, jump to or register for exit. Each was read (`analysis-output/decomp`, `mcx.asm`):

  | Original | What it does | The port |
  |---|---|---|
  | `0x00644a30`, `0x00644a60`, `0x00644a90` (cvmath) | `UnitX`, `UnitY`, `UnitZ` to the unit vectors | the same values, `src/Lib/cvmath.h` |
  | `0x00644ac0` (cvmath) | `NULL_vector_3d` (`0x007d8f88`) to 0,0,0 | added, `src/Lib/cvmath.h`; nothing in the exe reads it |
  | `0x00644af0` (cvmath) | `NULL_frame_of_ref` (`0x007d8f60`) to `UnitX`, `UnitY`, `UnitZ` | added, `src/Object/gameobj.h`; nothing reads it |
  | `0x0067afa0`, `0x0067afc0` (Mech) | `startCk`, `endCk` (`0x007de540`, `0x007de538`, 64-bit counters) to 0 | added, `src/Object/mech.cpp`; nothing reads them |
  | `0x00683d80` (Mover) | `CurMoverWeaponFireChunk` through `WeaponFireChunk::init`: `hitLocation` (+0x20) -1, the rest 0 | the port's had `hitLocation` 0; now `init`'s values, `src/Object/mover.cpp` |
  | `0x0075e130`, `0x0075e170` (main) | `GameDetailsText`: a 0x400-byte buffer, empty; freed at exit | a static 0x400-byte buffer, `src/main.cpp` |
  | `0x0060da70` to `0x0060db10` (Asystem), `0x00758140`, `0x00758160` (Sound Renderer) | | ported before this check |
  | `0x006a17c0` (Warrior), `0x0073b160` to `0x0073b1e0` (Terrain), `0x0073ec80` (terrmap), `0x00683df0` (Mover's exit destructor) | a lone `ret` | nothing to port |
  | the rest | the 5-byte jumps into these, and the compiler's glue (`0x00683d70`, `0x00683de0`, `0x00758130`, `0x00758150`, `0x0075e120`, `0x0075e160`: call the initializer, register the exit destructor with `atexit`) | set apart |

  "Nothing reads it" rests on `mcx.asm` (each global's address appears only in its initializer's stores) and on the
  exe holding no other copy of the address. `CurMoverWeaponFireChunk` is read only where a network miss unpacks it
  (`0x0068215d`, `0x00671fae`) and written where a shot is copied into it (`0x006877e3`).
- **The C runtime the game calls** is listed below with its callers, and where the port has its own matching
  function in `src/crt` (`crt_ftol`, `crt_rand`, `crt_strcmpi` and six more). The rest (`sprintf` with 321 callers,
  `floor`, the string functions) run on the port's compiler's runtime; where their results could differ (float
  formatting, `floor` of a NaN) is for the re-check.

## Re-check (MC1-366)

The second step of the full check: every ported function's logic re-read against the original, so nothing was
ported wrong. The inventory shows, for each function (columns in `docs/port-inventory.tsv`):

- `diff_tests`: the differential tests that call the original at its address and compare the port's answer;
- `reached_by`: for one no differential test calls, the tests that call a function that calls it, directly or
  further down (`mcx.asm`'s calls, stopping at the functions that test stubs), so it runs on both sides. A virtual
  call (`call [reg + offset]`) counts as reaching every vtable's function at that slot when at most 8 vtables have
  the slot (one family's, like the movers' slot 160; not every object's slot 1);
- `port_tests`: the port's own tests (`tests/test_*.cpp`) that name it (bounds, screens, play through the game):
  checks of the port alone, not against the original;
- `recheck_story`: the story it is re-checked in, and `rechecked`: the commit and story that did, from
  `docs/recheck.tsv`.

These come from the sources, not from running the tests: a test that names an address mostly calls it (spot-checked
on eight), but one that only lists it in a table counts too. Of 1,372 KB ported, 937 KB is called by a
differential test, 213 KB reached through one, 138 KB named only by the port's own tests, and 84 KB by none.

### The method, per function

1. Read the port beside Ghidra's decompile (`analysis-output/decomp`) and, where the decompile is unclear (x87, the
   flags, a switch), the disassembly (`analysis-output/mcx.asm`).
2. Check, in this order:
   - every branch and its comparison: the sense of x87 compares (`fcomp`/`fnstsw`/`test ah`, and a NaN's way
     through), signed or unsigned (`jl` or `jb`), `>=` or `>`;
   - every constant, offset and field size, against the original's stores and reads;
   - the casts: float to int through `crt_ftol`, the widening and narrowing of bytes and words, sign or zero;
   - the calls: each one there, in the original's order, with its arguments in order, and its result used as the
     original uses it (a value ignored, `al` only, `st0`);
   - float math done in the original's precision and order (doubles where it keeps `st0`, floats where it stores);
   - the quirks kept (`docs/discoveries.md`) and each `FIX` justified in `docs/fixes.md`.
3. Where a differential test calls it, check that its cases take every branch; add the case that's missing.
   `tools/branch_coverage.py` measures it on the original: `run` records the jumps the emulator takes in an
   address range during one test (about five times the test's time, so only on a run that has to happen anyway),
   and `report` lists each function's conditional jumps taken both ways, one way or never.
4. Where none does, and the function is self-contained, add one when it's cheap (the rules in `CLAUDE.md`).
5. Record it in `docs/recheck.tsv`: the address, the commit read, the story, and `ok`, `fixed` (with the test and
   its break) or the story filed for what's too big to fix on the spot.

### The order

Play first, then by how little is tested: MC1-367 to MC1-378 (the units, the pilots and AI, weapons, the map's
objects, the missions and ABL, the terrain), MC1-390 (the runtime), MC1-379 to MC1-383 (the campaign and
logistics), MC1-384 to MC1-388 (the frame, drawing, the screens) and MC1-389 (multiplayer) last. Each story is about a dev's day (40 to 90 KB, more where it is well
tested); the table below has each one's size and tests.

### The C runtime

The game calls 86 runtime functions (below). The port uses its compiler's runtime except where `src/crt` matches
VC6's (`crt_ftol`, `crt_rand`, `crt_qsort`, `crt_strcmpi`, `crt_strnicmp`, `crt_splitpath`, `crt_clock`,
`crt_acos`, `crt_assert`, `crtAtol`, `crtAtof`, `crtFixed`, `crtG`, `crtFixedZeroPad`, `crtPow10`). MC1-390 checked
where the others could answer differently (`diff_crt_text` checks the new ones against the original):

- `sprintf`, `printf`, `ostream<<` float formats: every `%f`, `%.Nf`, `%06.2f` and `%g` the game writes goes through
  `crtFixed`, `crtFixedZeroPad` or `crtG` (VC6's `_cftof` and `_cftog`), to the character below 1e12; above that
  VC6's 17th digit comes from 80 bits, and no game value gets there.
- `atol`, `atoi`, `atof`: `crtAtol` (wraps as VC6's) and `crtAtof` (a zero is never negative) for every caller.
  `atof` differs from 1e16 up (80-bit rounding); no game file has such a number. `sscanf`'s `%d` reads the
  component table's four small ids; its `%f` is `diff_alpha_palette`'s. `_itoa` is `%d`, the same text.
- The ctype functions, `_strlwr`, `_strupr`: VC6's tables answer false above 127 and leave those bytes as they are;
  the camera list and `__strnicmp` now do the same by hand (the platform's answer depends on its locale). A negative
  argument reads garbage before VC6's table, but none arises: the FIT reader's high bytes (12 of 860 files) are
  all after the end marker, and typed text keeps to 0x20 to 0x7e.
- `_findfirst`/`_findnext`: NTFS's order (by name, lower case made capitals) for the FastFiles, where it decides
  which file wins a name; the save lists are sorted again with `strcmp`.
- `_CIpow`: VC6's 10 to the n is a few units in the last place off the platform's; the ABL scanner's 61 values are
  the original's (`crtPow10`). `pow(2, 32)` is exact on both. `_CIfmod` (`fprem`) and `floor` are exact on both.
- `fsin`, `fcos`, `fpatan`: Unicorn computes them with the host's libm, so the differential tests can't see the
  x87's own (sin(pi) is 1.2246063538223773e-16 on an x87, 1.2246467991473532e-16 from libm). Measuring them on a
  real x87 is MC1-399. `fsqrt` is correctly rounded on both.
- `time`, `localtime`, `asctime`, `_strtime`: the same text (the clock, the ABL date); `strtok`: the same rules, one
  thread; `rename`, `remove`, `_mkdir` go through the write folder (docs/fixes.md).

<!-- port_inventory -->

At e9526af: 5935 functions known (symbols.csv, the debug information and Ghidra together).
- ported: 5031 (1371.9 KB)
- set apart (runtime, import stubs, compiler-made, thunks): 904 (72.1 KB)
- not ported: 0 (0.0 KB)
- address lines in src/ at a place inside a function (call-site traces): 55
- address lines in src/ naming data (a global, a table): 33
- address lines in src/ in the code but inside no known function: 1 (0x7704cf)
- vtables: 228, 10318 slots; slots whose function is not ported: 0; ported but not seen as virtual in the port: 18 (1 of them overridden elsewhere)
- ported code by its tests: differential 936.8 KB, reached through one 213.0 KB, the port's own only 143.7 KB, none 78.5 KB; re-checked: 4555 of 5031 functions

### Re-check stories

KB of the original's code. Differential: a differential test calls it; reached: called by one that is; port only: only the port's own tests name it; none: no test names it or reaches it.

| Story | What | Functions | KB | Differential | Reached | Port only | None | Re-checked |
|---|---|--:|--:|--:|--:|--:|--:|--:|
| MC1-367 | Movers: the shared core | 573 | 57.3 | 27.4 | 15.9 | 8.7 | 5.2 | 573 |
| MC1-368 | Mechs | 99 | 59.1 | 52.9 | 0.9 | 2.1 | 3.1 | 99 |
| MC1-369 | Pilots and their orders | 172 | 50.5 | 36.5 | 10.7 | 1.1 | 2.1 | 172 |
| MC1-370 | Movement and paths | 156 | 48.0 | 45.4 | 0.7 | 1.4 | 0.6 | 156 |
| MC1-371 | Vehicles and Elementals | 103 | 54.9 | 50.6 | 0.6 | 2.5 | 1.2 | 103 |
| MC1-372 | Weapons, shots and effects | 158 | 42.7 | 27.4 | 0.6 | 11.1 | 3.5 | 158 |
| MC1-373 | The map's objects | 191 | 65.4 | 52.0 | 3.1 | 8.3 | 2.0 | 191 |
| MC1-374 | The object system | 298 | 37.9 | 31.2 | 1.9 | 0.7 | 4.2 | 298 |
| MC1-375 | Missions and scenarios | 57 | 56.8 | 53.8 | 1.5 | 1.2 | 0.3 | 57 |
| MC1-376 | ABL's library | 352 | 51.6 | 25.0 | 25.8 | 0.0 | 0.8 | 352 |
| MC1-377 | ABL: the language | 226 | 39.4 | 8.0 | 26.2 | 0.8 | 4.5 | 226 |
| MC1-378 | Terrain | 151 | 57.9 | 35.2 | 11.1 | 0.2 | 11.4 | 151 |
| MC1-379 | The campaign (logistics.cpp) | 189 | 98.0 | 79.2 | 14.8 | 3.0 | 1.0 | 189 |
| MC1-380 | Purchasing and the mech bay | 112 | 72.4 | 67.9 | 3.9 | 0.5 | 0.1 | 112 |
| MC1-381 | Inventory and the logistics frame | 122 | 51.0 | 40.1 | 0.9 | 8.8 | 1.2 | 121 |
| MC1-382 | Logistics: sessions and mission logs | 159 | 60.8 | 51.3 | 2.9 | 5.5 | 1.0 | 159 |
| MC1-383 | Logistics: briefing and screens | 109 | 46.4 | 34.2 | 3.0 | 8.9 | 0.3 | 109 |
| MC1-384 | The game's frame and libraries | 433 | 71.4 | 39.5 | 20.0 | 6.1 | 5.8 | 433 |
| MC1-385 | Camera, sprites and appearances | 254 | 69.0 | 49.3 | 5.8 | 5.8 | 8.0 | 254 |
| MC1-386 | Drawing (VFX) and color | 135 | 51.0 | 45.4 | 5.2 | 0.3 | 0.1 | 135 |
| MC1-387 | The GUI | 505 | 88.3 | 33.5 | 5.5 | 40.4 | 9.0 | 505 |
| MC1-388 | The interface and sound | 161 | 59.7 | 43.9 | 6.5 | 7.4 | 2.0 | 161 |
| MC1-389 | Multiplayer | 314 | 82.3 | 6.8 | 45.4 | 19.0 | 11.2 | 314 |
| MC1-390 | The C runtime | 2 | 0.4 | 0.4 | 0.0 | 0.0 | 0.0 | 2 |

### Not ported, by area

| Area | Functions | KB |
|---|--:|--:|

### Not ported, each

| Area | Function | Address | Bytes | Callers (ported of all) | In vtables |
|---|---|---|--:|---|---|

### Vtable slots whose function is not ported

| Vtable | Slot | Function | Address |
|---|--:|---|---|

### C runtime functions the original game code calls

Set apart above (the port uses its own compiler's runtime, or `src/crt` where the result must match), listed for the logic re-check: where the port calls its own runtime instead, the results can differ.

| Function | Address | Ported callers | The port's own (src/crt) |
|---|---|--:|---|
| `_sprintf` | `0x0075f973` | 321 |  |
| `__ftol` | `0x00760258` | 260 | `crt_ftol` |
| `operator_new` | `0x007602a4` | 103 |  |
| `operator_delete` | `0x007602b2` | 99 |  |
| `_floor` | `0x00760187` | 85 |  |
| `_strncpy` | `0x0075f9d0` | 74 |  |
| `_free` | `0x0075f8e4` | 45 |  |
| `_malloc` | `0x0075f870` | 43 |  |
| `_strstr` | `0x00761570` | 35 |  |
| `_atol` | `0x007602bd` | 19 |  |
| `_strlen` | `0x0075fe10` | 17 |  |
| `_strcpy` | `0x0075ff20` | 16 |  |
| `_strchr` | `0x007600a0` | 15 |  |
| `_exit` | `0x00760c4e` | 14 |  |
| `__strnicmp` | `0x00778650` | 12 | `crt_strnicmp` |
| `_isspace` | `0x007606b7` | 11 |  |
| `_toupper` | `0x007614a3` | 8 |  |
| `__chkstk` | `0x00761a10` | 8 |  |
| `__splitpath` | `0x00761c49` | 8 | `crt_splitpath` |
| `__strcmpi` | `0x00778520` | 8 | `crt_strcmpi` |
| `_memcpy` | `0x0075fad0` | 7 |  |
| `_strcat` | `0x0075ff30` | 7 |  |
| `_memset` | `0x007612b0` | 7 |  |
| `_isalpha` | `0x007605e4` | 6 |  |
| `_isalnum` | `0x00760707` | 6 |  |
| `_atoi` | `0x00760348` | 5 |  |
| `_memmove` | `0x00760850` | 5 |  |
| `_rand` | `0x00760417` | 4 | `crt_rand` |
| `_strtok` | `0x00760b85` | 4 |  |
| `_printf` | `0x00760d41` | 4 |  |
| `_atexit` | `0x007619c8` | 4 |  |
| `__CIfmod` | `0x00761a4a` | 4 |  |
| `__findfirst` | `0x00761d90` | 4 |  |
| `__findclose` | `0x00761f1f` | 4 |  |
| `_memcmp` | `0x007625d0` | 4 |  |
| `_strlwr` | `0x007785ac` | 4 |  |
| `_strrchr` | `0x00760160` | 3 |  |
| `__findnext` | `0x00761e5a` | 3 |  |
| `_clock` | `0x00760010` | 2 | `crt_clock` |
| `_time` | `0x00760435` | 2 |  |
| `_tolower` | `0x00760519` | 2 | `crt_tolower` |
| `__CIpow` | `0x00760d80` | 2 |  |
| `_fclose` | `0x00761308` | 2 |  |
| `_fwrite` | `0x0076135e` | 2 |  |
| `_fopen` | `0x00761488` | 2 |  |
| `_atof` | `0x007615f0` | 2 |  |
| `_sscanf` | `0x0076163d` | 2 |  |
| `__assert` | `0x00761671` | 2 | `crt_assert` |
| `_strncmp` | `0x00761fb0` | 2 |  |
| `ios::~ios` | `0x00775d69` | 2 |  |
| `ofstream::ofstream` | `0x00775e74` | 2 |  |
| `ofstream::~ofstream` | `0x007760f4` | 2 |  |
| `ofstream::open` | `0x007761ae` | 2 |  |
| `ostream::operator<<` | `0x00776223` | 2 |  |
| `ostream::operator<<` | `0x007762c7` | 2 |  |
| `ostream::operator<<` | `0x00776365` | 2 |  |
| `ostream::operator<<` | `0x0077653a` | 2 |  |
| `_strcmp` | `0x0075fe90` | 1 |  |
| `_div` | `0x0076027f` | 1 |  |
| `_srand` | `0x0076040d` | 1 | `crt_srand` |
| `_isprint` | `0x00760735` | 1 |  |
| `_asctime` | `0x00760f9d` | 1 |  |
| `_localtime` | `0x00761073` | 1 |  |
| `FUN_007611fd` | `0x007611fd` | 1 |  |
| `FUN_00761bcf` | `0x00761bcf` | 1 |  |
| `FUN_00761c1d` | `0x00761c1d` | 1 |  |
| `__strtime` | `0x00761fe8` | 1 |  |
| `_rename` | `0x00762061` | 1 |  |
| `_remove` | `0x0076208f` | 1 |  |
| `__close` | `0x007620c4` | 1 |  |
| `__lseek` | `0x00762177` | 1 |  |
| `__open` | `0x00762211` | 1 |  |
| `_fread` | `0x007624e1` | 1 |  |
| `__alldiv` | `0x00762680` | 1 |  |
| `__allmul` | `0x00762730` | 1 |  |
| `__mkdir` | `0x00762764` | 1 |  |
| `_strncat` | `0x00762790` | 1 |  |
| `__itoa` | `0x007628b3` | 1 |  |
| `__checkTOS_withFB` | `0x00765fc8` | 1 |  |
| `ifstream::ifstream` | `0x00776e02` | 1 |  |
| `ifstream::~ifstream` | `0x00777082` | 1 |  |
| `ostream::operator<<` | `0x00777183` | 1 |  |
| `ostream::operator<<` | `0x007772a5` | 1 |  |
| `_getcwd` | `0x007783ff` | 1 |  |
| `_strupr` | `0x007786fd` | 1 |  |
| `_strrev` | `0x007787a0` | 1 |  |

### Vtable slots ported but not seen as virtual in the port

A slot's function has its address line, but the line after it neither declares it `virtual` or `override` nor defines a method of a name some class declares virtual. Each needs a look: a free function or a hook stands in, or the tool misread the line. "Overridden in" names the related vtables that hold another function at that slot: only those can call the wrong one.

| Vtable | Slot | Function | Address | Port | Overridden in |
|---|--:|---|---|---|---|
| ScrollingTextWindow::vftable | 78 | `ScrollingTextWindow::print` | `0x00621100` | src/abl/abldbug.cpp: `void ScrollingTextWindow::print(char* s) {` | aSpinnerButton, aToolButton, aButton, aTitleButton |
| MoverGroup::vftable | 4 | `MoverGroup::add` | `0x00667720` | src/Object/group.cpp: `int32_t moverGroupAdd(MoverGroup* group, GameObject* mover) {` | none |
| MoverGroup::vftable | 5 | `MoverGroup::remove` | `0x00667770` | src/Object/group.cpp: `int32_t moverGroupRemove(MoverGroup* group, GameObject* mover) {` | none |
| MoverGroup::vftable | 6 | `MoverGroup::isMember` | `0x006677f0` | src/Object/group.cpp: `int32_t MoverGroup::isMember(GameObject* mover) {` | none |
| MoverGroup::vftable | 7 | `MoverGroup::disband` | `0x00667820` | src/Object/group.cpp: `void moverGroupDisband(MoverGroup* group) {` | none |
| MoverGroup::vftable | 8 | `MoverGroup::setPoint` | `0x00667870` | src/Object/group.cpp: `void moverGroupSetPoint(MoverGroup* group, GameObject* mover) {` | none |
| MoverGroup::vftable | 9 | `MoverGroup::getPoint` | `0x00658400` | src/Object/group.h: `GameObject* getPoint() { return point; }` | none |
| MoverGroup::vftable | 10 | `MoverGroup::setDisbandOnNoPoint` | `0x00658410` | src/Object/group.h: `void setDisbandOnNoPoint(int32_t disband) { disbandOnNoPoint = disband` | none |
| MoverGroup::vftable | 11 | `MoverGroup::getDisbandOnNoPoint` | `0x00658420` | src/Object/group.h: `int32_t getDisbandOnNoPoint() { return disbandOnNoPoint; }` | none |
| MoverGroup::vftable | 12 | `MoverGroup::getMovers` | `0x00667940` | src/Object/group.h: `int32_t getMovers(GameObject** list) {` | none |
| Elemental::vftable | 170 | `Mover::getWeaponAmmoLevel` | `0x0068b7d0` | src/Object/mover.cpp: `double Mover::getWeaponAmmoLevel(int32_t weaponIndex) {` | none |
| Mover::vftable | 170 | `Mover::getWeaponAmmoLevel` | `0x0068b7d0` | src/Object/mover.cpp: `double Mover::getWeaponAmmoLevel(int32_t weaponIndex) {` | none |
| StatusChunk::vftable | 0 | `StatusChunk::build` | `0x006854c0` | src/Object/mover.cpp: `void StatusChunk::build(Mover*) {` | none |
| StatusChunk::vftable | 1 | `StatusChunk::pack` | `0x006854d0` | src/Object/mover.cpp: `void StatusChunk::pack(Mover*) {` | none |
| StatusChunk::vftable | 2 | `StatusChunk::unpack` | `0x00685630` | src/Object/mover.cpp: `void StatusChunk::unpack(Mover*) {` | none |
| GroundVehicle::vftable | 170 | `Mover::getWeaponAmmoLevel` | `0x0068b7d0` | src/Object/mover.cpp: `double Mover::getWeaponAmmoLevel(int32_t weaponIndex) {` | none |
| BattleMech::vftable | 170 | `Mover::getWeaponAmmoLevel` | `0x0068b7d0` | src/Object/mover.cpp: `double Mover::getWeaponAmmoLevel(int32_t weaponIndex) {` | none |
| SessionManager::vftable | 0 | `SessionManager::`vector_deleting_destructor'` | `0x0074e3c0` | src/LinkUp/sessionmanager.cpp: `int32_t EnumPlayersCallback(uint32_t id, uint32_t playerType, const DP` | none |

<!-- /port_inventory -->
