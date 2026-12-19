# Widescreen: the menu, briefing and logistics screens at 16:9 (MC1-334, groundwork)

A survey and a plan; no game code changes with it. `docs/widescreen.md` says what MC1-311 to 321 do: the frame is 854x480 at
16:9, the missions fill it, and every screen outside a mission is the original's 640x480 drawn at the frame's top left,
shown centered with black bars (MC1-314). This note plans the next step (MC1-333): those screens widened to 854x480, the
original picture in the middle and 107 pixels a side made from the screen's own artwork.

`tools/widescreen_screens.py` makes the mock-ups (below) from the player's own unpacked art; it holds no game pixels.

## Two ways to widen the screens that hold lists and a map

The briefing, purchasing, mech bay and lobby screens (10 to 13) are the ones that have a main pane of lists, cards and a
map. The menu family (1 to 9) is one painting with a small panel on it, so it has one answer (the painting recipe, below).
For the four, there are two variants, both shown on the page for a choice:

- **A, filler beside the screen.** Every screen outside a mission is a 640x480 object at the frame's top left, its art and
  its controls placed inside it in screen coordinates (`docs/widescreen.md`, "The logistics screens"). Nothing moves: the
  shown part grows from 640 to up to 854 columns, the screen sits in its middle, and 107 columns a side hold filler, which
  the game never draws or reads. The mouse already maps through the shown part (`toFrame`, MC1-314). The filler is made at
  run time from the player's own files by recipes (below). It leaves these four screens as a 640 screen with a wider
  top bar and black sides.
- **B, the panels widened** (what MW3's rebuild does: the images expanded and some of the controls repositioned). Each
  screen is cut at a column inside its main pane; a band of its own art beside the cut (an empty stretch of a card, the
  map's black field, the stone between the lobby's teams) is tiled across the 214 new columns; the parts right of the cut
  move right by 214. The map, a bitmap the game draws, is centered in its wider field. The screen object itself becomes
  854 wide, the frame's real pixels are the picture, and the presentation shows the whole frame.

| Screen | The cut (screen columns, rows) | What B moves | What B stretches |
|---|---|---|---|
| Briefing (`LSBBK00`) | map field: x 506 for rows 16 to 312; stone strip x 506 for rows 312 to 365; bottom unit panel x 450; title bar x 420 | the map 107 right (centered); the begin button, the weight readout's right half, the RP and clock boxes, the payload list and refit buttons 214 right | the map's black field and its frame, the stone strip, the unit panel's black field |
| Purchasing (`LSPBK00`) | x 480 for all rows below the bar; bar x 420 | each card's component list and its scroll bar 214 right | each card's black field (card edges are horizontal lines, so they extend) |
| Mech bay (`LSRBK00`) | x 438 below the bar; bar x 420 | the refit and repair buttons, armor, internal and engine bars, the payload list 214 right | each card's black picture field |
| Lobby (`Ses_bk00`) | x 500 for rows 16 to 250 (the description's field); x 424 below (the gap between the teams); bar x 440 | team 2's box, the ready button, the mission-time-limit box 214 right | the description box and the two boxes' stone below |

### What variant B moves in code and the FIT files

All four screens place their children in code (the FIT files hold the menu family only, which B leaves alone), as literal
numbers. A script (`src/logistics`, every `(x, y)` argument pair written as literals) finds where the cut falls; the
counts are estimates, upper bounds on what moves, and the first step of story B1 confirms them with a dump of every
object's rectangle:

| Where | Fixed positions moved (+214 or +107) | Also |
|---|---|---|
| `BriefingScreen::init` 0x006da4b0 and `BriefingScreen` (`logbri.cpp`) | about 8 (the map pane at 0xb9,0xdb, the mission port, the drop weight text and bar, the begin button) | `handleEvent`'s one absolute rectangle (211,367 to 639,479, 0x006dc727) becomes 211,367 to 853,479; the 12 deployment slots (x 0xdf to 0x149) stay |
| `PurchaseScreen::init` 0x007064c0, `RepairScreen::init` 0x00707410 (`logpur.cpp`, `logrep.cpp`) | about 3 and 6 (the inventory and mech panes' places and widths, the chat pane) | the two screens' `lObject::init(0, 0, 640, 480)` and the port's art become 854 wide |
| the cards: `purchase.cpp`, `mrblock.cpp`, `invblock.cpp` | about 20 block-local positions right of the cut (the component list, the scroll bar, the buttons and bars of the repair card, 14 in `mrblock.cpp` alone) | the cards' backgrounds (`INVBLOCK.tga` and the like) are widened by the same band recipe, at run time |
| `SessionScreen` (`logsession.cpp`) | about 10 (team 2's box, the ready button, the time-limit box) | the screen's 640 x 480 init |
| the FIT files | none | the menu family stays on the original's art (painting recipe) |
| the shared 640-wide places | 3 (`lObject::init(0, 0, 0x280, 0x1e0)` in each of the three screens' inits) | `Logistics::transition`'s 427x462 pane (copied to 211,16) is cut and repasted at the wide pane's size |

Variant B's changes touch ported original code (positions that are the original's), so each is a `FIX (A)`-style departure
behind the widescreen switch and a row in `docs/fixes.md`; variant A touches none of it.

The briefing (MC1-346), at `640 + panelExtra()` wide (E = 214 at 16:9): the map's quad and its drop markers move right by E/2
(the map sits in the middle of its wider field, black either side); the begin button's art and its two hit rectangles, the
clock and RP boxes in `RepairScreen::display` (0x209, 0x244 right edge, 0x24c, 0x254) and the unit panel (`BriefingBox`,
427 wide at 0xd3,0x16f) move or grow by E. Both 427x111 unit backgrounds insert columns at x = 239. The mech panel
(`lsbbkm00.tga`) repeats columns 194–208. Those columns cross the VEHICLE PAYLOAD lettering on the vehicle panel
(`lsbbkv00.tga`), so it repeats the blank strip at 230–244 instead. The payload list (scroll pane x 0x143), its scroll bar,
the weight bar (x 0x16c to 0x1a2) and the vehicle's damage diagram all move E right, and the transition's two ports are
E wider (the slide runs the port's whole width, not 427 columns). The hit rectangle at 0x006dc727 (the unit panel's) runs to 0x27f + E.

The purchasing and mech bay cards (MC1-347): `MechPurchaseBlock`, `PilotPurchaseBlock`, `CompPurchaseBlock`,
`VehiclePurchaseBlock`, `MechRepairBlock` and `VehicleRepairBlock` are E wider (410 + E), their art (`lspbim00`, `lspbip00`,
`lspbic00`, `lspbiv00`, `lsrupm00`, `lsrupv00`, 413x112) widened by bands: the head rows cut at 151 and the stone below at 130
(148 for the pilot card). In the purchase cards everything right of the cut moves E right: the armor, structure and jump
column, the component list (x 0x14a), the damage figure, the BR bar, the variant buttons and their hit rectangles; the
descriptions' ports are E wider, so the text wraps wider. The mech bay card follows the approved mock-up: the mech's
picture area keeps its width, REFIT ALL, REPAIR ALL and the ARMOR, INTERNAL and ENGINES bars start where they did and are E/2
longer (`stretchColumns` repeats the button's column 61, the art is cut there; `lsrupm00` has its second cut at 292, E/2 at
each of the two), the sliders' positions scale over the longer bar (hit tests and drag convert back to the original
61 columns), and the payload list starts E/2 on and runs to the new right end with its scroll bar. On the card,
the weapons' tonnage bar (`MechRepairBlock::setInventory`) is E/2 longer too, 53 + E/2, and its fill is the tonnage ratio
times that length where the original multiplies by 53.0 (0x0071d243), so a full bar reaches the longer outline's end; with
the upgrade off the length is 53, the original's. The pane
(`lsrbk01.tga`, 412x462) is E wider with half the extra at each end (black columns), so its emblem stays in the middle; its
width, scroll bar and the screens' two hit rectangles at x 0x270 follow. Checked headless at 1920x1080: the pilots tab
is empty at the start of a campaign (nothing for sale), and the bay holds no vehicles then, so neither shows a card.

The round crest in that pane (390 by 390 columns and rows at 11,34 of `lsrbk01.tga`; both the purchasing and mech bay screens
draw this one picture) stays round and centered: its two cuts are at columns 5 and 405, in the plain black either side of it,
half the extra at each (107 and 107 at 16:9, 64 and 64 at 16:10), so no row of it is repeated. `tools/widescreen_screens.py`'s
purchasing and mech bay recipes do the same for the rows below the cards (cuts at 216 and 616 around the crest's 222 to 611).
`widescreen_crest_stays_round_in_the_widened_pane` and `mcg_widescreen_crest_is_round_on_the_logistics_screens` measure the
crest's width and height at 4:3, 16:9 and 16:10 against the original's (MC1-356).

The lobby (MC1-348): `SessionScreen` is 640 + E wide and its art is widened at the cuts of the table above (the description's
field at x 500, the gap between the teams at x 424, the bar at 440). Team 1 and the left pane (the chat, the player list) stay.
What is right of the cuts moves E right: team 2's points box (0x1d1) and its spinners (0x1c4), the two tech-base buttons of
team 2 (0x215, 0x23b), the begin button (0x1de), the time-limit text (0x20e) and team 2's RP text (0x219), the team 2 drop targets
(0x1b9 to 0x25b) and the place a name dropped in team 2 snaps to (0x1ba). The description box is E wider (0xdc + E), so its text
wraps wider. The map thumbnail (0xf4 to 0x177) and the mission and map names (0x180) stay. `logsession_widescreen_places`
checks every place at E 214, 128 and 0.

The menu painting (MC1-339): the nine menu screens (the main menu, preferences, load, save, the multiplayer access, network, modem
and serial menus and the ready room: `logFields.mainScreen`, `splashA`, `splashB`, `fileScreenA` to `C`, `screen4bc`, `screen4c4`,
`screen4d0`, with no movie over them) stay the original's 640x480 in the middle of the shown 854 columns, and the display paints
the 107 columns either side (64 at 16:10, none at 4:3) from the background's own left 107 columns (`upgrades::widescreen::menuSide`,
`tools/widescreen_screens.py` recipe_mirror): mirrored with the last column beside the frame's first, the title rows (0 to 95,
where the logo runs edge to edge) the edge column's color, the rows below blurred (sigma 5), everything darkened from 30%
at the window's edge to 45% at the seam so the original stands apart, the copyright rows (444 on) black. The right side is the
left one flipped (the painting's right half is under the menu's panel). It is made once, when `lPort::init` loads
`mm_bkgd.tga` (from the file's pixels and its colormap, `menuPaintingFrom`), not from the frame, which also holds the pointer,
so nothing is generated and no art is added.

The payload list's clip (checked for MC1-345): `MechRepairBlock::setInventory` 0x0071c8b0 makes the list's port
`scroll->width() - 0xd` wide (`list->init(scroll->width() - 0xd, ...)`) and draws each line into it with `VFX_string_draw`, so
a line longer than the port is cut at the port's right edge, as a long weapon name is at 640 ("ST SR Missile Pac" at the
card's edge). The port follows the scroll pane's own width, so a pane widened by B3 clips at its new edge and shows the whole line.

## The screens

13 screens in the original's own front end and logistics code, on six backgrounds. Backgrounds are 8-bit TGAs in `ART.FST`
(`data\art\`); the FIT files lay each screen's art out, the code places the rest.

| # | Screen | Background (file, size) | How the screen is built | Wide recipe | Generated art? |
|---|---|---|---|---|---|
| 1 | Main menu | `mm_bkgd.tga` 640x480 | `mainscreen.fit`: 12 elements; buttons at x 371 to 587, y 119 to 405; the panel picture `mm_wn00.tga` at 335,93 (290x339), see-through magenta behind it | painting | **yes** (the painting) |
| 2 | Preferences | `mm_bkgd.tga` | `prefscreen.fit`: 11 elements, sliders and checks; panel `prefs_00.tga` | painting | the same painting |
| 3 | Load mission | `mm_bkgd.tga` | `loadscreen.fit`: 6 elements; scroll pane 359,172 240x144; panel `mm_wn01.tga` | painting | the same |
| 4 | Save mission | `mm_bkgd.tga` | `savescreen.fit`: 6 elements; panel `mm_wn02.tga` | painting | the same |
| 5 | Multiplayer access | `mm_bkgd.tga` | `mpscreen.fit`: 7 elements, four connection buttons; `access00.tga` | painting | the same |
| 6 | Network (LAN) | `mm_bkgd.tga` | `lanscreen.fit`: 12 elements; `lan00.tga`, `lan01.tga` | painting | the same |
| 7 | Modem | `mm_bkgd.tga` | `modem.fit`: 11 elements; `modem00/00a/01.tga` | painting | the same |
| 8 | Serial | `mm_bkgd.tga` | `serial.fit`: 7 elements; `serial00.tga` | painting | the same |
| 9 | Ready room | `mm_bkgd.tga` | `readyroom.fit`: 5 elements; `rroom00.tga` | painting | the same |
| 10 | Multiplayer session (lobby) | `Ses_bk00.tga` 640x480 | `SessionScreen::init` (code, about 50 positions) with the chat window (25) | texture | no |
| 11 | Briefing and deployment | `LSBBK00.tga` 640x480 (art in `logart\`) | `BriefingScreen::init` 0x006da4b0, about 95 positions; pieces `LSBBK01` 173x221, `LSBBKM00`/`LSBBKV00` 427x111, `LSB_OP0..6` 176x132 (the operation's picture) | panel | no |
| 12 | Purchasing | `LSPBK00.tga` 640x480, `LSPBK01.tga` 412x462 | `PurchaseScreen::init` 0x007064c0, about 133 positions, with the inventory blocks (78) | panel | no |
| 13 | Mech bay (repair, outfit) | `LSRBK00.tga` 640x480, `LSRBK01.tga` 412x462 | `RepairScreen::init` 0x00707410, about 168 positions | panel | no |

Shared with these, inside the 640x480 and unchanged: the pilot and inventory panes and the lab's information panels
(`LSCIIM/P/C/V.tga`, 207x84), the purchase and repair dialogs (the purchase dialog at 229,162, `ReusableDialog` centered
on 320,240, `Logistics::init` 0x006eef3b, 0x006e0b20), the slide between screens (a 427x462 pane copied to 211,16,
`Logistics::transition` 0x006fce70) and the splash scroll. All of them are placed from the 640x480's own coordinates, so
they ride along.

Not widened by a filler:

| What | Why |
|---|---|
| Mission results | `mrm_bkgd.tga` / `X_MRMBKGD.tga` 560x444 (the 40,15 panel), shown over the finished mission, whose frame is already the whole wide one; it stays centered (MC1-314). |
| The opening (640x348), closing (640x172) and logos (640x480) movies | Video, played alone on the screen. They keep their own shape, centered in the wide frame with black either side, as a film does. Movies of the briefing (176x128, 640x352) and the pilots' faces (48x36) sit inside screens 11 and in the mission. |
| The startup window | `aStartupWindow` 0x0061b940 is never created: nothing in MCX.EXE calls or jumps to its constructor or `setup` 0x0061d4a0 (no `e8`/`e9` into either, no 4-byte reference to either address; only the vtable's `display` 0x0061bc10 appears as data). Drawn at 640 around 320,240, it would sit in the middle with A1. |

## The recipes

`tools/widescreen_screens.py` holds each as a function of the background's own pixels; the table below says what the
mock-ups show. Each builds 107 columns for a side; a narrower view crops from the screen's side (16:10 shows 64) and a
frame wider than 854 shows no more than the 16:9 part (black beyond).

| Recipe | Used by | What it does | Verdict |
|---|---|---|---|
| **painting** | 1 to 9 | The left 107 columns of the painting mirrored on each side (the right ones are under the menu's panel, magenta in the art), darkened clearly (45% brightness at the seam, 30% at the window's edge) so the original 640 stands apart from the mirrored sides; the logo rows (0 to 95: the title runs edge to edge) take the edge column's color stretched; the copyright rows black. | Reads well; the mirrored mech and the repeat on the right side are visible. Wants a painted extension (below). |
| **panel** | 11 to 13 | The title bar's metal texture (a clean 140-pixel stretch of the bar, mirrored and tiled, 15 rows) and the bottom edge, with a black body between: the same black field the screens already have. | Good; nothing to draw. The left and right edges of the original's frame show as a thin line inside the wide frame. |
| **texture** | 10 | The stone texture of the lobby (a clean 218x36 patch, mirrored both ways, tiled), the same bar on top. | Good. |

## Generated art

Only the painting (1 to 9, one file) needs more than its own pieces. The ask: 107 columns a side that continue the main
menu's picture, a dusty orange battlefield at dusk under a smoky sky with BattleMechs in haze.

Two ways, both queued on Crucible's image model on the Mac (qwen-image-2.1; the jobs go into its queue and never run in
the streaming hours):

1. **Outpainting the original** (`image` job with `mask`): the 640x480 painting, with the menu's panel laid over the
   magenta, on an 864x480 canvas with 112 columns a side masked (mirrored columns as a start, `image_strength` 0.15,
   `mask_blur` 24); prompt: "A wide painted battlefield scene in the style of 1990s hand-painted game box art: a dusty orange
   wasteland at dusk under a smoky, amber sky, scorched earth and wreckage in the foreground, the silhouettes of distant
   BattleMechs walking through haze, glowing dust. Continue the picture naturally to the left and right. No text, no letters,
   no logo." Three seeds. The output keeps original pixels in the middle, so it is a mock-up and **cannot** be kept in the
   repo or shipped.
2. **Side strips from nothing** (the shippable way): the same prompt without an input picture, two 1024x1024 pictures (left
   and right) cropped to 107x480 and crossfaded over 16 pixels into the player's own edge columns at run time. They contain no
   original pixel, so they could be kept as pieces beside the recipe. If the first way's results are good, the second is
   what the implementation story does with a prompt tuned from them.

The mock-ups' results are on the page (below). The pick decides story C.

## The cut

Points are the size of the work as I see it now, not the time. Both cuts share the painting for the menu family (C), the
movies and startup window (D) and the per-screen checks (E, sized per variant).

| Story | A: filler beside | B: panels widened |
|---|---|---|
| Plumbing | **A1, 5:** `wholeFrameView` shows, off the mission view, the frame's `min(frame width, 854)` columns with the 640 screen in the middle (offset `(shown - 640) / 2`), black beyond; the mouse maps through it; clicks on the margin do nothing; the cursor may cross it. Tests at 1920x1080, 1280x800 (16:10), 2560x1080 (21:9), 1280x960 (4:3 unchanged). | **B1, 8:** the four screens become 854 wide (`lObject::init`, the art ports), the whole frame is shown for them, the dump of every object's rectangle that confirms the table above, the band recipe in C++ (run-time backgrounds from the player's art), the `FIX (A)` rows. |
| The filler / the widened art | **A2, 5:** the three recipes in C++ (`src/upgrades/widescreen/`), chosen by the screen that is up; the script's output is the reference. | in B1 (the recipe) and below |
| Briefing | none | **B2, 5:** the map centered, the begin button, weight text, unit panel and payload list moved, the 0x006dc727 rectangle, the slide transition. |
| Purchasing and mech bay | none | **B3, 8:** the cards' art widened, their block-local positions (about 20), the scroll panes' widths and scroll bars, the lists' hit tests. |
| Lobby | none | **B4, 3:** team 2, the ready button and the description widened; the chat window's places. |
| The menu painting (1 to 9) | **C, 5** | **C, 5** (the same) |
| Movies, startup window | **D, 2** | **D, 2** |
| Checks of each screen at 16:9 | **E, 3** | **E, 5** (every moved control clicked) |
| **Total** | **20** | **36** |

Order for A: A1, A2 and D, then C, then E. For B: B1, then B2 to B4 together, C and D, then E. A can be done first and B
laid over it screen by screen (a screen that gets B drops its filler).

## What the mock-ups show

A page of pictures outside the repo (`index.html` beside the mock-ups; not published: it holds the game's artwork). For each of the 13 screens, now and widened; the main menu at 16:10 and at 21:9; the outpainted
candidates when Crucible has made them. The four screens with a main pane show both variants. How they were made: the screens' pictures are the game's own shots at 640x480
(`mcg --resolution off --script`, the main menu, preferences, multiplayer access, briefing, purchasing and mech bay), or
composed from the screens' FIT files for the screens the headless game can't reach (load, save, LAN, modem, serial, ready
room: the network ones stop at the TCP/IP notice), or the background alone (session).

## Open points

- The mock-ups use the 640x480's background art; where the game draws more over it (a list's rows, a button's hover), the
  filler is beside it, not under it, so those don't change the recipe.
- Story A assumes the presentation can show a part of the frame that is wider than 640 without the game drawing it. It can:
  the frame is already 854 wide and `wholeFrameView` shows parts of it (MC1-314); what's new is that the 640 screen is drawn
  into the frame's *middle* for the present step. Whether to move the 640 screen's drawing into the middle of the frame
  (offset 107) or to copy it there at present time is story A's first decision; copying leaves the game's coordinates
  untouched.
- The 21:9 frame is 1138 wide; the menus show 854 of it. The rest could one day carry more filler; it does not here.

## Checked at four window shapes (MC1-341)

`mcg_widescreen_screens_at_each_shape` runs the game headless at 1920x1080 (16:9), 1920x1200 (16:10), 2560x1080 (21:9)
and 1280x960 (4:3) and clicks through the real flow: the main menu, preferences, the multiplayer access, the network
connection, hosting a session and the ready room, then the briefing, purchasing (mechs, then the components tab) and the mech
bay. Each screen is the one expected (its class and its controls found by `rects`), every object is inside it (the purchasing
list rows that the original leaves past the edge count the same as at 4:3), the menu screens are 640 wide with the painted
margin dim and present wherever the shape shows one, the logistics screens fill the shown width, nothing is drawn beyond what is
shown, and the run has no assertion. The lobby is checked in `logsession_widescreen_places` and live in MC1-348. Load, save,
modem and serial are greyed at the start of a campaign, so they are not reachable by clicks.
