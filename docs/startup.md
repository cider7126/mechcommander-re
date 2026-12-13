# Start and shutdown (HonorB.cpp)

`src/HonorB.cpp`, the original's `L:\mcx\HonorB.cpp` (MC1-191). `aSystem::start` calls `systemInit` before it makes the
heaps and `userInit` after the interface exists; `aSystem::stop` calls `userDestroy`. `mcg` with no debug option
(`--show-map`, `--play-sample` and the rest, `docs/shell.md`) starts through these; with one it starts through
`src/gui/debugstart.cpp`'s own, which is the port's, not the original's.

## systemInit 0x007590d0

Reads `system.cfg` (the original opens it twice: `fileOpenAlready`, then the file) and `prefs.cfg`, in this order:

| Block | What |
|---|---|
| `systemHeap` | `systemHeapSize`, `guiHeapSize`, `logisticsHeapSize` (a missing key: `Fatal`'s report, the default kept) |
| `UseSound`, `UseMusic` | the switches (`UseMusic` missing turns both off), then `DebugGameSystem` |
| `ABL` | the heap, stack and code sizes, `IncludeDebugInfo`, `DebuggerEnabled`, the watch and break point counts |
| `systemPaths` | 21 paths, each up to 79 bytes; `savePath` + `temp\` makes `saveTempPath` |
| the `.fst` files | every `*.fst` in the game's folder opened (`openFastFiles`) |
| `prefs.cfg` `MechCommander` | palette cycling, `Gamma`, the sprite sizes, 32 and 16 MB switches, `DirectDraw`, `Resolution`, `Language`, `Difficulty`, `Brightness`, the three volumes |

A key the file lacks takes the default `prefs.cfg`'s code gives (language 0, difficulty 1, volumes 0x40, 0x40, 0x60).
`Use90Pixel` and `Force45Pixel` both set: 45 wins; neither set: 45. `Force32Mb` and `Force16Mb` both set: 16 wins.
`Resolution` 1, 2, 3 is 800x600, 1024x768, 1280x1024. It ends with `checkForCDInDrive(1, false)`.

## checkForCDInDrive 0x00758da0

For `which` 0 it returns true. For 1 it looks for `\data\tiles\gtiles90.pak` (and `\hidden.txt`, a file only the disc
has) on each CD drive, and when found turns the drive letter of every path in `system.cfg`'s block (`D:\data\movies\`)
into the CD's. Not found, it asks Retry or Cancel; Cancel ends the game unless `allowExit` is false (then it returns
false). For any other `which` the first file is never named and the loop never ends (kept).

Here the player's game folder is the one disc: `gtiles90.pak` there is enough, the paths that name a drive lose it
(`D:\data\movies\` is `data\movies\`), and the dialog is `HonorBHooks::messageBox`.

`HonorBHooks::messageBox` takes the text, the caption and `MessageBoxA`'s flags and returns the button pressed (`MB_RETRYCANCEL`: 2 is Cancel). A path that names a drive loses "X:" and the backslash after it.

## userInit 0x0075a470, userDestroy 0x0075a880

`userInit` makes, in this order: the `Game System` text window when `DebugGameSystem` is set; the ABL debugger window
when `DebuggerEnabled` is (its place from `iface.fit`'s `ABL Window` block); the sound system; the palette color cycling
callback (`cycleColors` 0x006b3ee0, every `Scenario::cycleLength` seconds, eight colors from 0xd8); the mission
(`Mission::init` of `campaignFile` or, with `-mission`, `missionName`). `userDestroy` takes the debugger window, the mission
(`destroy` is called twice, as the original does), the callback, `MPlayer` and the fast files down.

Left out for now: the whole MultiPlayer block (MC1-171: `MPlayer` stays null, `launchedFromLobby` 0, the state the
original ends in when the game wasn't started from a lobby). The debugger window's input line gets
`ABLDebuggerEventRoutine` 0x00759b40 (docs/abl.md, "The window's commands").

## killTheGame 0x00758d50

The MultiPlayer taken down, `MouseTimerKill`, `SoundRendererUninstall`, `shutdownDirectDraw`, `FatalShutDown` and `_exit(1)`.
`_exit` is `assertHooks.exitGame`.

## Tests

`tests/test_honorb.cpp` (settings, defaults, the switches, missing keys, long and short paths under the address
sanitizer, the CD check, `killTheGame`) and `tests/test_window.cpp` (`mcg_starts_and_shuts_down_with_the_originals_own_functions`
and the two debug windows, in a game folder of links with a `system.cfg` of its own).
