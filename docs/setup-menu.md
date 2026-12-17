# The setup menu in the game (MC1-322)

The shared setup kit's menu (`extern/re-setup-kit`, its `rekit::sdl::GameMenu`, the kit's docs/plan-in-game-menu.md)
opens over the running game with Shift+Alt+F1 (Cmd+Shift+F1 on the Mac), as in the other BattleTech rebuilds. Its
pages: GAME FILES (the copy in use, CHANGE restarts into the setup), DISPLAY, UPDATES, REPORT A PROBLEM, CHECK MY
FILES, RESET SETTINGS and the player's folder. Esc goes back to the game. The hint naming the keys shows in a corner
at each start. `RE_KIT_TEST=1` (every test run, through the test ledger) turns the keys, the splash and the hint off,
so the screenshot tests are as they were.

## The start splash (MC1-325)

Each start opens on the kit's splash (the kit's DESIGN.md, the in-game menu): black, the keys as a button with a
light crossing it, and MechCommander's line under it, "For the screen shape, window or fullscreen, updates and your
game files." (`kit_menu.cpp`, `MenuHooks::splash_line`). The game is held while it shows, as for the menu
(`kitmenu::holds` asks the kit's `holds_game`), so the logos start under its fade; the hold works before the game's
first frame too (`showFrame` clears to black when no frame has been uploaded). Any key, click or pad button skips it
and never reaches the game. `splash_seconds` in the kit's settings file scales it, 0 turning it off; the corner hint
starts after it.

Everything the kit draws stays on top: `showFrame` is the only present, and every picture goes through it (the game's
frames, the 20 Hz `MouseTimer` primary through `display.present`, a movie's frames, the widescreen bars around the
picture), with the kit's layer drawn after the picture and the bars, then the menu's pointer. The output screenshot
(`requestOutputShot`) is read after the kit's layer, so it shows what the player sees.

This is an addition, not the original's: the original has no in-game settings screen beyond its own options screen.

## Where it lives

- `src/frontend/sdl/kit_menu.{h,cpp}`: the hooks (`MenuHooks`) MechCommander fills in, the overlay texture, the
  DISPLAY settings.
- `run_app` (`app.cpp`) hands it the write folder and the game folder (`kitmenu::prepare`) before `WinMain`; the
  display makes the menu when its window opens (`display_sdl.cpp` `open`) and drops it at `close`. A run with nothing
  prepared (every unit test that starts the game without `run_app`) has no menu.
- Every SDL event goes through the menu first (`pump`, called by `peekMessage` and `pumpedKeyState`); the game's are
  handed on to `translate` and `winput::post` as before.
- `showFrame` (after the game's frame is uploaded) draws the menu's picture over the whole window, one to one, with the
  renderer's logical presentation turned off for that draw, then presents.

## The game held

While the menu is open in a game that isn't a network game, `holdForMenu` keeps the game from running: the pump that
found the menu open loops there (events to the menu, the last frame shown again with the menu over it, about 100 times
a second) until the menu closes. So no game frame runs, and the sound stream is paused (`holdAudio`).

Every clock the game reads stands still for the hold and then goes on from where it stopped, so the game's next frame
sees about one frame's time pass: no catch-up after closing, and no clock going backward on another thread. One
held time (`display_sdl.cpp`: `frozen`, `heldNs`, `heldCounter`) serves them all:

| Clock | Original | How it is held |
|---|---|---|
| `display.counter`, `display.tickCount` | QueryPerformanceCounter, GetTickCount | the SDL display's own |
| the mission clock (`Scenario::update`'s `gameClock`: the mission timer, timed objectives) | timeGetTime 0x0077a304 | `scenarioHooks.timeGetTime`, when no script has set it |
| the movies' clock (Smacker's `now`) | timeGetTime | `smk::clock`, when no test has set it |
| the sound channels' clock (`soundTime`) | timeGetTime | `soundTime` |
| the logistics screens' counter (`logScreenHooks.counter`, `.frequency`) | QueryPerformanceCounter 0x0077a0ac | nanoseconds, frequency 1000000000 as before |

They are set when the window opens and put back when it closes, so a run without the SDL display (the unit and
differential tests) keeps its own clocks. Left on the real clock: the crash report's time since boot
(`crashHooks.bootMilliseconds`, timeGetSystemTime: the machine's, not the game's), the wall-clock date
(`getSystemTime`) and LinkUp's clocks (network games, which the menu doesn't hold).

The held time starts at zero each time the display opens (MC1-423). SDL's tick count starts again from zero after `SDL_Quit`, so a
held time left from an earlier run in the same process made the game's clock wrap at the start of the next, and the next
movie's first frame came due about eight hours ahead and never played. A player's program opens the display once; the
tests, which open it again and again in one process, met it.

A network game can't stop for one player: the menu opens over it, the game runs on, and the menu's header says THE
GAME IS NOT PAUSED (`runs_on`: `events.MPlayer` set).

The pointer shows while the menu is open (the game hides the system pointer over its window; the hardware cursor
upgrade is set aside meanwhile) and goes back to the game's when it closes.

The menu's own click and hover sounds take their own hold on SDL's audio (the kit, `game_menu.cpp`), since the game
closes its audio (`SDL_QuitSubSystem`) before its window and the menu go; without it SDL destroyed the kit's streams
and the menu freed them again.

## DISPLAY

Two settings, each saved as it is picked:

- **SCREEN SHAPE**: FIT MY SCREEN (no `resolution` line in `mcg.cfg`: the display's shape, MC1-321) or ORIGINAL 4:3
  (`resolution = off`). The frame's size is fixed when the game starts (docs/widescreen.md), so a change takes effect
  at the next start, and the menu says so. A size given as `resolution = WxH` shows as FIT MY SCREEN; picking either
  replaces the line. `upgrades::widescreen::save(path, settings)` writes it,
  keeping the file's other lines and leaving the running settings alone.
- **WINDOW**: WINDOW or FULLSCREEN, the original's own switch (Alt+Enter: `InitWindowMode` 0x006125d0,
  `InitFullScreen` 0x00612710), done as the menu closes and only when Alt+Enter would be allowed (no movie playing,
  the output ready, `allowMagicWindowSwitching`); otherwise at the first frame it is. It is saved as the original
  saves it: `b DirectDraw=` in the write folder's `prefs.cfg` (the line `WritePrefs` 0x007026f0 writes), the rest of
  the file kept; with no `prefs.cfg` yet, `WritePrefs` writes the whole file from the running game.

## RESET SETTINGS

Removes `mcg.cfg` (copied to the kit's Backups first) and puts the rebuild's options back to their defaults in memory
(the bug-fix switch, the hardware cursor; the screen shape at the next start). The original's `prefs.cfg` is the
original's own settings, changed on its options screen, and is left as it is.

## Tests

`mcg_setup_menu_holds_the_game_and_sets_the_display` (mcgsdltests, `tests/test_window.cpp`): `run_app` straight into
mis0101 (`--mission`) with the real SDL display (dummy video), `RE_KIT_TEST` unset for it, through `AppOptions::eachFrame`
(a test seam). Once the mission clock runs it pushes the keys; while held it pushes the menu's keys (to DISPLAY, FIT
MY SCREEN, ORIGINAL 4:3, FULLSCREEN, Esc). It checks no game frame ran while held; over about half a second held, the
display's clock moved under 100 ms and the mission's `runningTime` under 0.1 s, and the sound, logistics and movie
clocks stood still; `mcg.cfg` is `resolution = off`, `prefs.cfg` has `b DirectDraw=TRUE`, and the game is full screen
after the menu closed (`shell.gFullScreen`, the SDL window). Breaks shown: no hold (5 checks fail); the mission clock
left on the steady clock (`runningTime` moved 0.55 s); sound and logistics clocks unheld; the movie clock unheld; the
display clock unheld; the shape not saved; the switch not made (each its own check). The kit's
`game_menu_sounds_outlive_the_games_audio` checks its audio hold (break: no hold). The menu test runs with
`REKIT_SPLASH_SECONDS=0` (no splash).

`mcg_kit_hint_draws_over_a_movie`: the debug start plays a movie on the whole screen with the kit made
(`kitmenu::prepare`, `RE_KIT_TEST` unset, no splash); at its 20th frame the window's output is read, and the hint's
corner differs from the movie's frame there (about 8000 pixels) while the top right matches it. Break: the kit's
layer drawn before the picture (the corner 0 pixels). The splash itself is checked in the kit
(`game_menu_splash_*`).
