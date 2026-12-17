# The tactical map (MC1-182 part 1, MC1-205 part 2)

`TacticalMap` (`src/Terrain/terrmap.h`, `0x784280` vtable) derives from `aObject` and keeps the original's layout
(0x918 bytes in the original; the port's is larger, pointers being 64-bit, so tests reach fields through probes, never
raw offsets). Every field has its original offset in a comment.

Ported in part 1: the constructor `0x7404d0`, the deleting destructor `0x7405c0`, `resize` `0x740590`, `destroy`
`0x742120`, `HideMe` `0x745d50`, `worldToTacMap` `0x7436d0`, `tacMapToWorld` `0x7437d0`, `positionOnMap` `0x747600`,
`scrollMap` `0x745500`, `setScrollMapPosition` `0x745600`, `centerOnObject` `0x7454c0`, `toggleZoom` `0x7475e0`,
`GetVideoRect` `0x745770`, `handleChatMessage` `0x7476e0`, `activateArtillery` `0x747790`, and the scroll and zoom
callbacks `TMCUp` `0x73edf0`, `TMCLeft` `0x73eed0`, `TMCDown` `0x73efb0`, `TMCRight` `0x73f090`, `TMCZoomIn`
`0x73f170`, `TMCZoomOut` `0x73f340`. The retired hooks: `removeTacticalMapChild`, `refreshTacticalMap` (`commanderHooks`)
and `scrollTacticalMap`; callers use the map's own calls.

The palette, the artillery buttons and the tab strip (MC1-206): `TogglePalette` `0x73ec90`, `BlinkerHandleEvent`
`0x73eda0`, `ArmorFrontButton`, `PayloadButton`, `RearButton` (`0x73f520`..`0x73f540`), `ToolPalButton` and
`ArtilleryButton` (`init`, `draw`, `handleEvent`, `enter`, `leave`: `0x73f550`..`0x73fbf0`), the four switches
(`MapSwitch` `0x73fc20`, `SalvageSwitch` `0x73fc50`, `InfoSwitch` `0x73fd00`, `MissionSwitch` `0x73fdb0`),
`ToolPaletteButtonEvent` `0x73fe60`, `TabStripEvent` `0x73ff50`, `TabTopEvent` `0x7400a0`, `TabBottomEvent` `0x7400f0`.
An artillery button's kind is its +0x4c8 (the word a palette button keeps its pushed state in); its help text is the
0x34 bytes from +0x4cc.

Still stood in for: `draw` (`0x7438d0`,
`tacticalMapHooks.draw`, MC1-210). `display` (`0x742ca0`, vtable +0xc8) and `drawObjects` (`0x744010`) are ported (MC1-209). `init` is ported (MC1-207); `terrainHooks.tacticalMapInit` is a test seam for the
callers' tests (docs/fixes.md). `handleEvent` (`0x742600`) and `SetDisplayType` (`0x744e10`) are ported (MC1-208);
`tacticalMapHooks.setDisplayType` is a test seam for the callers' tests that drive hand-built maps (docs/fixes.md).

`SetDisplayType(type)` (0 the map, 1 the info view, 2 the mission view, 3 the salvage or chat view) hides the briefing and
salvage text, the chat window in a network game, the scroll buttons, the video window (letting go of its pilot and the
radio movie) and the three palette buttons, then shows what the type needs, copies the type's window picture
(`port564`, `port568`, `port56c`, `port570`) onto the map's own port, loads the tab pictures (`mfd?ts01..03.tga`, 02
only when the +0x590 word says the second tab is down) and moves the briefing view, the two scroll buttons
(`object7ac`, `object7b0`) and the three scroll rectangles at +0x4dc, +0x4ec and +0x4fc. Types 1 to 3 end with the
map's draw (vtable +0x40); other types only draw. `handleEvent` hands the zoom rectangles' events (display type 0) to
the zoom buttons; a left down in the scroll rectangles (types 1 to 3) grabs the mouse, shows the pressed button,
starts timer 4 (the interface's `scrollStart`) and clicks the text view; a left up on the map's rectangle in the map
view puts the main view's camera there (`changeTarget(null, 0)`, then `setPosition` of `tacMapToWorld`); the timers 1
(the blinkers), 4 and 5 (the repeat, `scrollStart / 5`) and zoom keys 0x1a and 0x1b; every other event goes on to
`aObject::handleEvent`. The interface object's step
(`tacScrollSpeed`) and edge wait (`scrollStart`) are its fields since MC1-190 (`docs/iface.md`).

`tests/differential/test_tacinit.py` (the real `init` on both sides over six worlds: the map's fields, ports and their pixels, children,
callbacks and routines, strings and heaps; the art is `tacmapart.py`'s generated TGAs).

Tests: `tests/differential/test_tacmap.py` (the original against the port over two maps: results, fields, button words,
the virtual calls each child sees, timers and samples), `tests/test_tacmap_bounds.cpp` (the guards in `docs/fixes.md`).
Part 3 (the palette, artillery buttons and tab strip): `tests/differential/test_tacbuttons.py` (the same maps, with
the application's grab, release and cursor, `cLoadString`, `SetDisplayType`, `CallStrike` (through
`interfaceHooks.strikeCalled`) and `ToggleZoom` stood in for on the original's side; compared: the map's words, the
buttons' words, the application's words, the help line, the virtual calls, the samples, and the canvas an artillery
button draws on with three dot fonts). Not reached: a click on a pane of the main view (the pane's camera is none, so
`Camera::inverseProject` is never called) and `ToggleZoom`'s own work.
x87 arithmetic is ported in double with float stores where the original stores (`fstp`).

## Part 2 (MC1-205): the salvage list and the video window

Ported: `AddSalvageString` `0x745830`, `UpdateSalvage` `0x745c60`, `RefreshSalvage` `0x745cd0`, `SetID` `0x7465e0`,
`updateOrderPalette` `0x747410`, `SetDataDisplayMode` `0x747570`, and `VideoWindow` (`0x7844f4` vtable): `init`
`0x740140`, `draw` `0x740170`, `display` `0x740390`, `SetStar` `0x7403f0`. `AddSalvage` and `RemoveSalvage` call
`AddSalvageString` and `RefreshSalvage` themselves. The retired hooks: `addSalvageString`, `refreshSalvage`,
`refreshWindow`.

The salvage list is the map's scroll text window (`text`, +0x740): a header line per item (class 2: the mech's
abbreviation, class 3: its master component's, buildings 0x10 and 0x1b: the name), the item lines under it. A refresh
clears the window, prints every salvage again and puts the scroll tab back.

A mech's lines are its weapons in full health and its sensor in full health. The sensor is the inventory item at
`+0x137`, 0xff when the mech has none. Every mech on the disc has one placed (the 89 `MechProfile`s in
`data\missions\profiles`), but the mech lab lets a player take it out (dragged off, or a damaged one refitted
away), so a network game can salvage a mech without one. The original then reads `inventory[0xff]` (`0x00745909`),
about 7 KB past the inventory, still inside its object heap; the port's inventory is an allocation of its own, so it
skips the line instead (FIX (A), MC1-327), as the mover list's reader at `0x007470f0` skips 0xff itself.

`VideoWindow` shows the pilot (`star`, +0x4ac, was `movie` in part 1): its callsign, a line from the pilot's mech on
the map, the pilot's icon blinking on the interface every half second of scenario time.

Nothing writes the pilot's point and the window's middle (+0x4b0..+0x4bc) before the first `draw` (MC1-427):
`TacticalMap::init` builds the window with `aObject`'s constructor alone (`0x741a79`) and `VideoWindow::init`
(`0x740140`) writes only the star. When the first pilot shown is off the map's area, `draw` takes the middle as the
pilot's point before writing it (`0x74030f`), so in the original `display` draws its line that frame to what the heap
block held: on a fresh heap the `0xff` fill, a NaN that `_ftol` makes `0x80000000`. The port's window is zeroed memory
of its own, so `init` copies the 16 bytes from its block. A reused block held the earlier object's bytes in the
original, which the port's blocks don't keep (docs/uninitialized-reads.md).

Still stood in for, by hooks on the unported `InterfaceObject`: `TacticalMapHooks::setPilotIcon`
pilot-icon slot), `isSelected` (`0x6d0790`), `anySelected` (`0x6d2f70`), `jumperSelected`
(`0x6d2c00`). Unset: nothing is written, nothing is selected.

Tests: `test_tacmap.py` adds `setstar`, `datamode`, `orders`, `vdraw`, `vdisplay` and `setid` steps. The first three run the
original's code and compare the interface answers, the vehicle's calls and the pilot icon; `vdraw` and `vdisplay` run
`VideoWindow::draw` and `display` on both sides over a 32 by 32 canvas, the map's 64 by 64 frame and a font table in the
line font's format (the pixels, the font's fields, the window's state and the icon slot compared, with a star and
without); `setid` runs `SetID` with ART.FST in a second fast file slot on both sides (a mech with its pilot, or a ground
vehicle with its seats' pilots): the pilots' pictures, the first button's three pictures (size and a checksum of the
bits), the copied background, the damage shape's bytes, the virtual calls and the map's fields compared. SetID's classes
4 and 8 are not run: the original names a file from an unwritten buffer (FIX (A)). `diff_refit_direct` counts the headers
and refreshes through a counting text window (`tests/tacmap_text.h`); `test_tacmap_bounds.cpp` holds the guards, among
them SetID with no damage shape file (Fatal's text).

`tests/differential/test_tachandle.py` (the real `SetDisplayType` and `handleEvent` on both sides, on test_tacinit's maps:
every display type, then random events of every kind in each display type, the map's blink and timer words, the grabbed
object and the focused chat input; the map, its children's pixels, the application's timers and log, the interface's
order words and the camera's calls and position).

`display` (the parent's display loops call it for every child; `draw`'s cases 1 and 2 call it too) steps the slide
(`moveTo(x + slide)`; hidden, the slide ends when the map no longer meets the application's rectangle; shown, when the
saved place is reached it settles there), then draws by display type: type 0 the time limit's text (the string 0xbc
for no limit, else `%02i:%02i` once a second, `00:00` in the red font past the limit), the terrain polygon from the
scroll and zoom (and the fog polygon from the four corners' world places when `drawRevealedTacMap` is 0), each terrain
window's camera frame (color by the camera's id: 1 0xef, 2 0x0b, 3 0xf2, 4 0x0c, else 0x1f) and `drawObjects`; types 1
and 2 refresh the video and text views every 500 ms with `draw`, type 3 the salvage (`UpdateSalvage`). Then the help
text box (`FillBox(0x15,0xe2,0x87,0xe8)`, the string 0x97 when the map has none), the map port's copy to the frame, the
cursor reset when the pointer is inside, and the children's display (unless the state word is 2).

`drawObjects` blinks (`tacFrameLength` past 0.2 s flips `onNow`), then: the objectives' numbers and radius ellipses, the
home team's sensor and sight contacts as dots (rings from the sensor's range when the rings word is set), the home team's
sensors' rings (0x1f, or -0x14 when the multiplier is below 1), the enemy buildings' sensor rings, the mechs of the
home side (unselected dots 0xf, then the selected ones 0xb, so `IsSelected` is asked once a mech) and the artillery shots
on the default list (the home side's, or any under 4 s to impact; the radius from the type's minor range, the ring from
the sensor's skilled range).

`tests/differential/test_tacdisplay.py` runs both on test_tacinit's maps over 24 random worlds a map: scenario (limit,
eight objectives with status, radius and unset places), clocks, the map's words, movers of classes 2, 3, 4, 8 and other
classes with scripted answers, sensors, shots, both sides' contact lists and sensors, the mech lists, the default list and
the selected parts. Not reached: the terrain windows' cameras (the camera frame needs a drawn map; the bounds test runs
the loop with windows and no camera).

drawObjects' ring radii take the sensor's skilled range two ways: the contact loops multiply by `worldUnitsPerMeter` and
then divide by the scale; the home and enemy sensor loops divide by the scale first (the float rounding differs).

## Part 7 (MC1-210): the unit panel

`TacticalMap::draw` (0x7438d0, vtable +0x40) draws by the display type (`field7c4`): the mission view (2) prints the home
side's objectives (number and name, type, then the timer from `Scenario::checkObjectiveTimer` or the status); the info
view (1) draws the shown unit's panel when its class is 2, 3, 4 or 8, else a blank window; the others draw only the base
object. The panel is `GetColors` (the armor and body colors into `partColors`, +0x7d0 and +0x7db), `DrawParts` (the
damage pictures through `AG_shape_lookaside`/`AG_shape_translate_draw` with the palette's fade tables), `DrawBar` (the
effectiveness bar), `drawPilot` (picture, four skill bars, wound ticks, callsign, rank) and `drawWeapons` (the weapons
sorted by `CompareWeapons` through `crt_qsort`, in three columns by range, then the slots and the ammo).

`tests/differential/test_tacpanel.py` runs `draw` on test_tacinit's maps over 40 random worlds a map: the display type,
data mode and redraw flag, the objectives and timers, and a shown unit of class 2, 3, 4, 8 or another (body and armor at
every damage state, inventory, slots, ammo, pilots). The unit's virtuals are stubs on both sides, the shapes, ports,
fonts, qsort and strings are real. The camera-frame line color of MC1-209 is drawn by the terrain windows, which the
test world has no cameras for: the bounds test runs the loop with windows and no camera.

The camera-frame lines of `display` (MC1-209's survived break) are covered in test_tacdisplay.py: the four terrain
windows get cameras (some absent or inactive, ids 0 to 5) whose `inverseProject` answers through
`CameraHooks::inverseProject` on both sides, the map being each camera's window.
