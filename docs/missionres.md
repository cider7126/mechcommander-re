# The mission results screen

`MissionResultsScreen` (`src/mission/mission.cpp`, MC1-188; the original's `L:\mcx\mission\mission.cpp`, `mission.obj`
at `0x00729ae0`..): the 0x230 by 0x1bc window that follows a mission, with the resource points, the kills, the
objectives and the pilots, drawn a line at a time on a timer. It is an `aObject` of 0x55c bytes
(`operator new` takes that size from the GUI heap); the port's members are typed, not at the original's offsets
(the offsets are in the comments, next to each).

## Functions

| Address | Function |
|---|---|
| `0x0072c5b0` / `0x0072ca00` | `init` (its ports, buttons, text window and arrows from `art.pak`) / `destroy` |
| `0x0072cc10` | `handleEvent`: timers 4, 5 (scroll) and 10 (close), left down and up on the scroll rectangles, Esc skips |
| `0x0072cf00` | `display`: darkens the screen with the haze table (`getHazePalette(-7)`), then runs the stage (below) |
| `0x0072d140`, `0x0072d280` | `drawRPs` (counts up the resource points), `drawStats` (the five kill counts) |
| `0x0072d450`, `0x0072d900` | `drawObjectives`, `drawPilots` (solo) |
| `0x0072e190`, `0x0072f800` | `drawMPPilots`, `drawMPObjectives` (network games) |
| `0x0072e820` | `activate`: collects the stats and the pilot table, scores the pilots, picks the pictures |
| `0x0072c4c0`, `0x0072c500` | `ComparePilots` (by score), `CompareCommanders` (by commander) |
| `0x0072c540`, `0x0072c580` | the move-on button's and the pilot switch's handlers |

## Stages

`stage` runs 0 (resource points, a won solo mission only), 1 (kills), 2 and 3 (objectives: type 1, then the rest and
the bonus), 4 (pilots), then done. `index` is the line within the stage, `nextTick` when the next line is due
(`MouseTicks`; with `skip` set, at once). Each line plays a sample (`0x42`, `0x43`, `0x47`, `0x32`) unless skipped.
A network game draws everything in one pass.

## Scoring (`activate`)

The x87 arithmetic is kept as the original has it: armor `ftol(double(max) - float(cur) + score)`, body
`ftol((maxStructure - curStructure) * 2 + score)`, each kill takes 10000 times its value off the score and adds the
value to the rank. A solo screen raises each skill while `level < MaxPilotSkill` and the points are not below the
level, at most three times, and sets `skillPoints[2]` from the sensor's contacts and `SensorSkill`.

## What is hooked

`MissionResultsHooks` (mission.h): `GetMechIconFromID` (`0x006d34d0`) and
its icon's port (`InterfaceObject` isn't ported),
`MultiPlayer::leaveSession` (`0x00608fc0`), and `sound`, which only sees the two sound calls for the tests (FIX (A)). `InterfaceObject::HideTags`
(`0x006d2ba0`) is called through `interfaceHideTags` (MC1-215). The players' names are `SessionManager::GetPlayerNumber`'s (`0x00754f20`, MC1-273). The fields are real: `MultiPlayer::sessionManager` (+0x04) and `held`
(+0x3d0, set to 1 after leaving), `TacticalMap::text` (+0x73c) read from `Terrain::terrainTacticalMap`;
`interfaceUpdateCallback` (`0x00808788`) and `scenarioCallback` (`0x00808784`) are taken off the application and
deleted by the screen's own code.

## Tests

`tests/differential/test_missionres.py` runs the original's functions and the port's on the same state and compares
every field, the pilot table, the pane's pixels, the samples played, the arrows and text window, the application's
timers and the object tree.

- `diff_missionres`: the draws, `display` and the events, with the stage fields set directly.
- `diff_missionact`: `init` (solo and network) and `activate` on random worlds: warriors with movers (their vtables
  answer from the test), the two mech lists, skills and sensor contacts, armor and body, the scenario's objectives, the
  home team, the tactical map's text window and the hooks (`removeCallback`, `HideTags`, `leaveSession` log their
  calls). The pictures are TGAs the test writes under the names the screen reads. What it leaves behind is compared:
  the screen's fields, the pilot table's order (the C library's `qsort`, `crt_qsort`, so ties fall as in the original),
  each warrior's skills, points and rank, the buttons and arrows, the pixels, the samples and the hooks called.
  A world the original reads out of bounds is left to the bounds test: a home-team pilot the first pass did not count,
  an empty network pilot table.

`tests/test_missionres_bounds.cpp` runs those cases, plain and under ASan. The screen's end (the timer's 10, then
`destroy` and the real `Mission::EndScenario`) runs in `tests/differential/test_mission_flow.py` against the original (docs/mission.md):
it needs a whole mission loaded.

## Guards (FIX (A))

No scenario, objective table, home team, pilot table, interface, sound system or mission is read through address 0;
a pilot table is read for the pilots it holds, no more; an objective index past the table draws nothing and moves on.
Each is a row in `docs/fixes.md`.
