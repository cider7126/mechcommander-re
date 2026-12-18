# Tests

Two test programs:

- `build/mcgtests`: the game library (plain C++, no SDL).
- `build/mcgsdltests`: the SDL3 front end, on SDL's dummy video and audio drivers (no window on screen, no sound).
  Its tests start the program on the game's copy (`MCG_GAME_DIR`, `docs/shell.md`).

`ctest --test-dir build` runs both, plus the program itself as a player would start it (`mcg --game <the game's
copy> --write-dir <scratch> --frames 3`, which opens its window, draws three frames and quits, and `mcg --version`).
`MCG_TEST=a,b` runs only the tests of those names, each matched whole (a name that begins another's runs only itself); `MCG_SKIP=c` leaves some out. The test programs
take no arguments: a name given as one is refused (exit 2), never silently ignored with the whole program run. Tests write only under `build/test-tmp/<process id>/`
(`MCG_TEST_TMP`), removed at exit, never in the player's folders.

Each test prints `ok   <name>` or `FAIL <name>`, then a count. A test is a `TEST(name) { ... EXPECT(...); }` in a
`tests/test_*.cpp` file (`tests/check.h`), added to its program's list in `CMakeLists.txt`.

**Under the address sanitizer:** a second build folder, configured with `-DCMAKE_BUILD_TYPE=Debug
-DCMAKE_CXX_FLAGS="-fsanitize=address -fno-omit-frame-pointer" -DCMAKE_C_FLAGS=-fsanitize=address
-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address`, building `mcgtests`
only (`tests/main.cpp` leaves the crash handler to the sanitizer). Run it through the ledger like the other.
Its `mcgdifftests` runs the differential scripts on its own probe, built with ASan: on macOS each script goes through
`tests/differential/asan_python.py`, which starts the interpreter itself (the virtual environment's launcher drops
it) with ASan's runtime put in first, so a port's read or write past its memory fails the script.

## Every new test gets a break

A new test is shown to catch its bug before it is trusted: break the code it checks on purpose, see the test fail,
then restore the code from a copy saved before the break (never `git checkout` on uncommitted work), touch what was
restored, rebuild, and see it pass. The ledger's fingerprint coming back to its value from before the break shows the
restore was exact.

## The test ledger

A test that passed is not run again on the same code. Every run goes through the ledger:

```
python3 -I tools/test_ledger.py run build/mcgtests --tests a,b
SDL_VIDEO_DRIVER=dummy python3 -I tools/test_ledger.py run build/mcgsdltests --tests c --programs mcg
python3 -I tools/test_ledger.py status build/mcgtests
python3 -I tools/test_ledger.py selftest
```

It builds nothing. It fingerprints the code the test program (and each program it starts, `--programs`) is made
from: every source, header and library Ninja lists for it, the files CMake writes while configuring, the build
commands without the version and build-number defines (the build number is the commit count, so every commit would
change it), and the compiler's version. The data the tests read is in it too (every file
under `assets/` once there is one, and each `--data` path), and so is every script under `tools/` and the setup kit's
`tools/` (the ledger itself left out). A binary with `diff` in its name (`mcgdifftests`) also fingerprints the scripts
under `tests/differential/`, which it runs; any other (`mcgtests`) leaves them out, so editing a differential script
marks only the differential tests not run (MC1-167).

The test program sets its write folder to `<build>/.../reports` before each test, so a Fatal's report (`default.1st`,
`default.err`) goes there, not to the working folder; after a run `git status` shows nothing new (MC1-167). The player's copy (`game/`) is not.

The same code fingerprints the same in every checkout and worktree, wherever it sits: paths are hashed relative to
the source or build folder, in the order of those names (a library's headers outside the checkout, under `/opt/`,
used to sort after a checkout under `/Volumes/` but before one under `/private/tmp/`, so the two hashed the same
lines in a different order), and the commands have both folders taken out as CMake spelled them as well as resolved
(a checkout reached through a link). The self-test builds one small project in two folders on either side of an
outside header and checks they match (MC1-105). Rows recorded before this change don't match the new fingerprints
once: a test passed before it runs again one time.

`run` skips each requested test whose last result on this fingerprint is a pass, runs the rest in one process
(through `MCG_TEST`, under `tests/differential/run_capped.py`'s memory and time caps), and adds a line for each
`ok` or `FAIL`. Without `--tests` it covers the whole program, which needs `--reason "why all of it"`; so does a run
it estimates at 30 minutes or more. `--force` runs passed tests again and needs a `--reason`; its lines are marked
forced.

The ledger is the file `$MCG_TEST_LEDGER` names, else `test-ledger.jsonl` in the build folder. Point
`MCG_TEST_LEDGER` at one file shared by every checkout and worktree on the machine, so a test passed in one is not
run again in another. It reads Ninja builds only (`cmake -S . -B build -G Ninja`).

After a run that ran something, the ledger hands the run to the command `$MCG_TEST_LEDGER_HOOK` names, if one is
set, as one JSON object on its stdin: `id`, `started_at` and `ended_at` (UTC, ending in `Z`), `seconds`, `passed`,
`command` and `whole` (true for a run without `--tests`). A machine uses it to tell its project tracker about each
run, so a story counts its test time and its waiting on tests; the repo names no hook. A hook that fails, takes more
than a minute or isn't there changes nothing: the ledger says so in a line and the run's result stands. The
self-test checks the JSON and those failures, with the machine's own hook left out.

`tools/ported_size.py <base> <head>` gives the KB of the original's code ported between two commits: the byte sizes
(`docs/symbols.csv`) of the functions whose address lines are in `src/` at `<head>` and not at `<base>`.

The ledger is the MechWarrior 3 rebuild's, with this project's names.

## Before a check-in: `tools/precheck.py`

`python3 -I tools/precheck.py [base] [--head REV]` (base defaults to `origin/main`) lists, from the lines the branch
adds, the things reviews keep sending back. Run it on the branch before the check-in and answer each item in the
check-in note. It warns and never blocks.

1. Comments in `src/` that are no trace. A trace is an address (`0x` and 3 or more hex digits), a `+0xN` or `+N`
   offset (no space after the `+`: `strlen + 1` is prose), a range of hex numbers (`0x04-0x0f`, `0x04..0x0f`,
   `0x04 to 0x0f`), a comment that is only a hex number (a table's index), a `FIX (` marker, or a size (`0xN bytes`
   or `N bytes`) with at most four other words in the comment: `// SoundBite (0x18 bytes).` and `// ---- BaseObject:
   0x14 bytes.` are traces, `// A watched variable (0x14 bytes, in its WatchManager's list).` is not. A comment
   block is judged whole, so a wrapped line after a trace line is fine. Explanations go in `docs/`. (Not counted
   yet, and still listed: `}  // namespace`, `// ---- Name` banners and the pointer lines to the original's
   source file and to `docs/`.)
2. Absence claims (never, can't, cannot, unreachable, nothing reads/sets/checks/calls, elsewhere, no mission, not in
   play) in `src/`, `docs/` and `tests/`, `NOT_REACHED` reasons included: cite the asm address behind each, or drop it.
3. Hooks (`xxxHooks.name`) the added `src/` lines use: what the declaring comment says it stands for, whether that is
   ported on the head (then the hook should go) and whether anything in `src/` sets it. A hook's declaration carries its
   target as a trailing comment, in one of four forms:
   - `// stands for Name 0xADDR`: a function; ported when a function at that address is (`@ 0xADDR` in `src/`). A
     virtual call with no one target is `stands for Class vtable +0xN`.
   - `// reads Global 0xADDR +0xN` or `// reads Class +0xN`: data; ported when the global is declared with a trailing
     `// 0xADDR` or the class declares the field with `// +0xN`.
   - `// inline in 0xADDR`: a piece of a function (an address or a range inside it); never counted as ported.
   - `// FIX (A): ...`: something outside the game (Windows, the write folder); no target.
   A comment with none of these words has every address in it read as a function. The list ends with each hook's
   state: a hook the head sets only in `tests/` reads "nothing sets it" (the units act as in a game without it).

`tests/differential/test_precheck.py` (`diff_precheck`) runs it on a small repository holding one of each.

## Differential tests

A ported function is checked against the original: the same function of the player's `MCX.EXE` runs in the Unicorn
x86 emulator, the port runs through a C library over it (`mcgprobe`, `tests/probe.cpp`), on the same inputs, and the
results are compared. They need the player's copy (`game/install/MCX.EXE` or `game/disc/MCX.EXE`, checked by its
SHA-256; `MCG_EXE` names another) and Python with Unicorn:

```
python3 -m venv .venv && .venv/bin/pip install unicorn capstone
cmake --build build
python3 -I tools/test_ledger.py run build/mcgdifftests --tests diff_cvmath_dot
.venv/bin/python -I tests/differential/test_cvmath_dot.py 500     # one script by hand, 500 cases
```

- `tests/differential/original.py` loads the exe into the emulator at its own base (`0x00600000`, no relocations),
  with a stack, a heap, a thread block for `fs:[0]` and the x87 at the game's precision (below). `call()` runs a
  function to its return; `st0()` reads a float or double result exactly; `stub_function()` and `stub_import()`
  stand in for what a function calls that can't run here. The C runtime is linked into the exe, so its helpers
  (`_ftol`, the math functions) run as they are. Adapted from the MechWarrior 3 rebuild's harness.
- Each `tests/differential/test_<name>.py` prints `ok: ...` and exits 0 when every case matched, or prints the first
  case that didn't and exits 1.
- `mcgdifftests` has one `TEST(diff_<name>)` per script, which runs it on `.venv`'s Python (`-DMCG_PYTHON=...` for
  another) with the build's probe. So the differential tests go through the test ledger like the rest: the binary
  links the probe, so the port's code is in its fingerprint, and the ledger counts every script under
  `tests/differential/` too. Neither CTest nor CI runs it (no game files there).
- A new differential test: a probe function in `tests/probe.cpp`, a script, and its `TEST` line in
  `tests/test_differential.cpp`. And its break, as for every test.
- **The status windows are compared in part** (MC1-145). `GroundVehicle::openStatusWindow` and
  `MechWarrior::openStatusWindow` build an `aTitleWindow` that needs the interface running (art.pak's pictures, the
  heaps, a screen), which `test_widgets.py` sets up for the widgets and `test_gvupdate.py` does not. So that script
  compares what the windows' own code decides, the title `draw` and `display` set, with the interface's calls stood in;
  the placement, the added window and the pilot's window are port-only, in `tests/test_gvupdate_bounds.cpp` on the real
  art.pak.
- **Long sweeps are split in two.** The default test is a sample that runs in a few minutes; the full sweep is a test
  of its own named `_all`, run once per change to the code it reaches:
  - `diff_fastfile` and `diff_fastfile_all`;
  - `diff_sprites` (every 16th shape table, with every tile) and `diff_sprites_all` (every table, about 30 minutes).
    The full sweep needs `--secs` above the ledger's default 1800, and a reason.

### On Windows (MC1-323)

The difftests run on Windows too (MSVC, the venv's `python.exe`). What a test or the probe must not assume there:

- **No `os.fork`.** A child that may loop (`test_logistics_lab.py`'s `survives`) is the script started again with
  `child()` and its job on stdin.
- **7-Zip is `7z.exe`**, in `%ProgramFiles%\7-Zip` (a recent one: an old 7z names the resources otherwise).
  `test_cloadstring.py`'s `seven_zip()` finds it; every test reading the string table goes through `table()`.
- **An open file can't be removed.** Where the original leaves a file open (iface's `FitIniFile` when `seekBlock`
  fails), each round writes its file in a folder of its own.
- **No copy elision to lean on.** A struct holding a pointer to its own member is built in place and can't be copied
  (`ProbePane` in `probe.cpp`).
- **Identical functions are folded.** MSVC's Release link puts functions of identical code at one address
  (`/OPT:ICF`); the probe tells its empty stand-ins apart by address, so it links with `/OPT:NOICF`.
- **File names Windows refuses** (`<empty>`, the game's own name for a blank save slot): a test's stand-in writer
  makes no file for them (`probe_ls_write_save`), on both sides alike.
- **The movies** come from `game/disc/DATA/MOVIES` (`diff_smacker`), so `game/disc` has to be there.
- **A seeded input stays inside what the game makes**: past it the original writes into its own 800x600 and the port
  past the test's frame (`test_input.py`'s mouse box, clipped to the frame as `SaveMouseBackBuffer` clips it).

The `_all` sweeps aren't run on Windows: their quick twins run the same code.

On every platform, a probe's string hash multiplies in 64 bits: `h * 31` overflows `int32_t`, which is undefined, and clang dropped the `& 0x7fffffff` after it (`probe_menu.cpp`'s `sum`, a negative hash against the test's; MC1-323).

### Whole-number overflow (MC1-410)

The original wraps a signed overflow (`price * count` in the purchase callbacks); a C++ compiler may assume it never
happens. The build passes `-fwrapv` to GCC and Clang (`CMakeLists.txt`, FIX (A) in `docs/fixes.md`).

- **Clang, Release (`-O2`), without `-fwrapv`:** `diff_logistics_unitcb` passes unchanged, so no optimizer difference
  shows on the ported products; the test's calls with `price` 0x7fffffff, -0x80000000, 0x40000001 and 0x10000 (the
  products wrap) stay as the guard, and no break could be shown on this compiler.
- **MSVC 19.50 (Visual Studio 18) at `/O2`:** a small program (`x + 1 > x`, `a * b / b == a`, `(a * b) < a * b + 1` and
  `0x7fffffff * 3`, each in a function the optimizer can't inline) gave the wrapped answers: 0, 0, 1 and 2147483645.
  It doesn't fold on signed overflow, so no flag or `uint32_t` change is needed there. A new site that overflows
  and sits next to a compare may still be worth a second look on the PC's build.

### Hook defaults (MC1-332)

A hooks struct's member left empty where the original calls a ported function drops that call without a sound: MC1-326's
`LogMultiHooks::doExit` (an empty stand-in for `DoExit`) and MC1-332's `TerrainHooks::objectBlocksUpdateAll` (no
default, so no building, tree or bridge got its first update and every objective placed on one sat at 0,0).
`diff_hook_defaults` (`tests/differential/test_hook_defaults.py`, a source scan, no game) reads every `struct ...Hooks`
in `src/` and fails on a member that is set nowhere (no default, nothing in its instance's initializer, no assignment
in `src/`) unless `tests/differential/hook_seams.txt` lists it with why it may stay empty: the call site runs the
ported function when it is unset, a test-only seam, Windows only, a debug dump. A listed member that is now set, or no
longer exists, fails too. Lines whose reason starts `GAP` are empty hooks where the original does something; the test
prints them, and each waits on a story of its own. A new hook either defaults to its ported function or goes on the
list with its reason.

MC1-342 wired six of the first gaps to what the original does: the mover's overlay weight class
(`moverOverlayWeightClass`, 0x006bb1f8), a mine-sweeping vehicle skipping mine costs and a mine-laying one seeking
cell middles in `MoveMap::setUp` (`groundVehicleSkipsMines` 0x006c1738, `groundVehicleSeeksMiddles` 0x006c1b20), the
scenario's sight range (`scenarioDroneSightRange`, +0x278 at 0x0066e23f), the strike buttons redrawn after a call
(`interfaceRefreshStrikeButtons`, 0x0064df00) and the event window's camera (`eventWindowCamera`, 0x0068ed00).
`tests/test_hook_wiring.cpp` checks each default reads what the original reads.

## The FPU

**The game runs the x87 at 53-bit precision, rounding to nearest, all the time.** So the harness starts every run
there (control word `0x027f`), and the port computes what the original computes on the x87 in `double`.

- The exe sets it once, in its C runtime: `__fpmath` calls `__setdefaultprecision` (`0x00763da1`), which is
  `_controlfp(_PC_53, _MCW_PC)`. `__fpreset` (`0x0076a3f8`) does `fninit`, then the same. `test_fpu_default.py`
  runs both from the power-on word (`0x037f`) and reads back 53-bit, round to nearest.
- Nothing else changes it. `tools/analysis/fpu_sites.py` lists every `fldcw`, `fninit`, `frstor` and `fldenv` in
  every named function, and every call to `_controlfp`, `_control87` and `_fpreset`. The 41 in the runtime are that
  chain itself (`__fpmath` to `__control87`, and `__fpreset`) and the runtime's own save-and-restore (`_ftol`'s
  truncation, the math functions' error handling); no game function calls the chain. The 9 in game functions
  (`CallArtillery`, `Gate::openGate`, `ObjectBlockManager::setupObjectQueue`, `InterfaceObject::UpdateMouseState`)
  are switch jump tables read as instructions: the dwords around each are addresses inside `.text`.
- Direct3D, which would lower it to 24 bits (as it did in MechWarrior 3), isn't used (docs/exe.md).
- The emulator reads back `0x023f` after the runtime's `_controlfp`: bit 6 is reserved, `_control87` loads it
  clear, and a real x87 reads it back as 1 (`0x027f`). The tests compare the defined fields.
- `MCG_X87=24` or `64` starts the emulator at single or extended precision instead, to see whether a result depends
  on it. `test_cvmath_dot.py` fails at either, on its first cases.
- The port is compiled without fused multiply-add (`-ffp-contract=off`): the x87 rounds the product and the sum
  apart, and clang on arm64 would otherwise fuse them.
- A function the original declares `float` returns its value in ST(0) unrounded, at 53 bits. Its port returns
  `double`, so a caller that stores the result rounds it where the original's `fstp` did, and one that computes on
  with it keeps the same 53 bits (`operator|`, `src/Lib/cvmath.h`).

## The free observer

`heapObjectFreed` (`src/Lib/Heap.h`) is a test observer: null in play, called with each object block `heapObjectDelete` or
`heapObjectAbandon` gives back, before the block goes. It is passive. The differential harness (`Objects.port_image`, MC1-181) reads
its log to tell a block the port freed and made again at an address from one it kept: only the first drops an old lazy pairing.

## Paths made relative to the working folder

The original's `spritePath` is 80 bytes, so a test hands it a path relative to the working folder. The ledger runs from the
source folder, and a build folder away from it (a worktree's scratchpad) makes that path long. `InTestTmp` (in the tests that
need it) makes the scratch root the working folder for its lifetime, so the path is short wherever the build is.

## Scripts that wait (ours, not the original's)

`mcg --script FILE` (`src/frontend/sdl/app.cpp`, `docs/fixes.md` `AppOptions::script`) runs lines at their step. The
commands are test tooling of the rebuild's own, with nothing like them in the original:

- `STEP wait WHAT N` holds the script's steps (the frames still run) until the state `WHAT` is `N`: `mission` (the
  mission's flow, `Mission` +0x00: 3 the front end, 7 in the mission, 6 the results), `screen` (logistics'
  `screenState`: 1 the main menu, 8 the lobby, 14 the ready room), `games` (the sessions found) or `players` (the
  players in the session or the sessions found). After 3600 frames the run prints "mcg script: wait timed out" and quits.
- `STEP key VK [SCAN]` presses the Windows virtual key `VK` (27 Escape, 13 Enter), with the scan code `SCAN` (0 when
  left out; the mission's keys are read by scan code: 109 74 zooms out, 107 78 in), and lets it go two frames later.
- `STEP chat TEXT` (MC1-350) types the rest of the line into the chat input and sends it: if no field has the keyboard it
  presses Return first (a mission opens its chat window that way; in logistics a click on the input gives it the
  keyboard first), then the text as typed characters, then Return. `STEP chatlog` prints `chatlog F: LINE`, the last line either chat
  window (logistics' or the mission's) drew, color codes out: `chatHooks.lineShown` and `logGenHooks.chatLineShown` are
  observers, null in play, called with each line `processChatString` draws (the chat windows keep only pixels).
  `STEP lobbygame` sets `isMPlayerGame` as a DirectPlay lobby's launch does, so a mission's end reaches `killTheGame`
  (it ends the process with status 1). `mcg_network_game_two_rebuilds` uses all three.
- `STEP move PART X Y` and `STEP attack PART TARGET` (MC1-299) give the unit PART the order a click sends: `move` the one a click
  on the ground sends (a way point at world X, Y, walking), `attack` the one a click on an enemy sends (target the part TARGET,
  with the unit selected and the order sent through the parser, so a client's goes to the server). They need no picture of
  where a unit stands, which differs by the run: the parts come from the `world` list (the host's mech is 512 and the joiner's
  896 in Arena). `STEP damage` prints `damage F: part P armor lost A structure lost S status T` for each mover, what the
  armor and the body locations have lost, which is what two processes compare for hits landing, and a last line
  `damage F: result R` with the scenario's result (0 while the mission runs).
- `--net-port N` (MC1-299, `AppOptions::netPort`) puts a network game on port N and its LAN search on N + 1, in place of
  27940 and 27941, for both a host and a joiner (`--join 127.0.0.1:N`): two test runs on different ports go at once (at
  least 2 apart: the search of one is the next number).
  `mcg_network_game_two_rebuilds` stays on the defaults and `mcg_network_battle_two_rebuilds` uses 28100.
- `STEP steady` (MC1-312) puts the clocks play reads on the frame count: the scenario's `timeGetTime` and the
  display's tick count, 100/3 ms a frame. `STEP seed N` sets the game's random seed. With the sound off as well (a
  write folder's `system.cfg` without `[UseSound]` and `[UseMusic]`: the music and the radio draw random numbers at
  sound's real-time moments), two runs of a script play the same. `0 seed N` (MC1-418, a seed at step 0) takes the
  place of the wall clock the game seeds its random numbers with at start (`RealWinMain` 0x00610be0: `_time` then
  `_srand`, through `gameHooks.startSeed`). The mission's load screen draws its noise (`UpdateDisplay`, 0x61e522 and
  0x61e567) into the screen buffer, and the battlefield leaves a few pixels of it that it never draws over (over water
  in mis0103: 2 pixels at 854x480; 6 in mis0101). The original does the same, so without a start seed those pixels
  follow the second the run started; runs started in the same second share them.
- `STEP state` prints the turn, the clocks, the pause, the mouse buttons and the cursor's place in the frame (`mouse X Y`,
  MC1-313), then the selection and the selected units' places.
- `STEP skipmovies` (MC1-303, at any step) presses Escape once at the start of each movie, as a player skipping it
  does (the movies stop the script's frames while they play: the opening runs 4 minutes 14 seconds). A copy set up
  from the disc has the opening, closing and logos movies; `game/install` lacks them, as the installer left them on
  the CD.
- `STEP world` prints every object that counts (not smoke, debris, lights or explosions), from the object list: its
  part, class, place, status and damage, and for a mover its pilot's order and its sensor's contacts; then camera 1's
  place, and `world F: turn T rand SEED objects N hash H`. `mcg_widescreen_battlefield_plays_the_same` compares them.
  Then `sharp F: hooks A B replays R squares S sprites P enlarged E ms M N`: the sharp ground's hooks (1 when set),
  what its replay drew, and its average milliseconds per replay and per shown picture (docs/sharp-terrain.md).
- `STEP lockstep` (MC1-415) gives the run loop one game step for each frame drawn: the display's performance counter
  advances 1/30 s a frame (and a count a read, so a loop waiting on it ends). Without it the loop's steps follow the
  real clock, and since the render pass changes the game, a slower frame alone changes play.
- `STEP states` (MC1-415) prints a line every frame from then on: `state F: turn T rand R objects N hash H sounds S
  heaps h0 h1 ...`, the objects' hash as `world`'s, the sounds asked for (`SoundSystem::samplesAsked`), and each heap's
  bytes hashed (each aligned 8-byte word that reads as a host address left out). `mcg_sharp_ground_plays_the_same` compares them.
- `STEP slow MS` (MC1-415) sleeps MS milliseconds every frame: a slower machine, for a control run.

Each change of the four states is printed to stderr (`mcg script: step S (frame F): mission M, screen S, games G,
players P`), which is what `mcg_network_game_two_rebuilds` (`docs/multiplayer-port.md`, N12) reads.

## Test state

A test sets up every global it reads and puts it back. The cell-to-world tables and constants (`tileRowToWorldCoord`,
`tileColToWorldCoord`, `cellToWorldCoord`, `HalfMapCell`, `src/ai/move.cpp`) are zero at process start and `ScenarioMap::init` fills
them, so `mapTileCellToWorldPos` answers (0, 0) in a world with no map and (21.3, -21.3) after a test that made one. The mech update's
move chunk step (`WarpFactor` 0) then warped the mech 30 m and `mechupdate_with_no_pilot_...` (MC1-179) failed after any other test.
`CellTablesGuard` (`tests/celltables.h`) saves the four, zeroes them for a test that claims no map, and puts them back; the bridges
tests, which fill them, restore them the same way.

The game starts once per process: the original loads some tables only while their pointer is null and leaves
pointers into heaps that `aSystem::stop` frees (`MasterComponentList` and the sound system's static noise packet
`noiseData`, both cleared at stop now, MC1-332 and MC1-349). A second mission in one process used to read the first one's
freed memory, which showed as "Heap check failed" in the objectives sweep (the address sanitizer named both). The sweep
(`mcg_campaign_objectives_at_their_targets`, `_all`) now runs every mission in the one process, clean under the address
sanitizer; `MCG_SWEEP_ONE` still names a single mission.
