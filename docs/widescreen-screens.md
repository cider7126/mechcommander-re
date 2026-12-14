# Widescreen: the menu, briefing and logistics screens at 16:9 (MC1-334, groundwork)

A survey and a plan; no game code changes with it. `docs/widescreen.md` says what MC1-311 to 321 do: the frame is 854x480 at
16:9, the missions fill it, and every screen outside a mission is the original's 640x480 drawn at the frame's top left,
shown centered with black bars (MC1-314). This note plans the next step (MC1-333): those screens widened to 854x480, the
original picture in the middle and 107 pixels a side made from the screen's own artwork.

`tools/widescreen_screens.py` makes the mock-ups (below) from the player's own unpacked art; it holds no game pixels.

## The finding that sets the plan

Every screen outside a mission is a 640x480 object at the frame's top left, with its art and several hundred controls placed inside
it in screen coordinates (`docs/widescreen.md`, "The logistics screens"). Nothing needs to move to widen them:

- **The 640x480 screen stays where it is.** It is drawn into the frame's top left as now. Only the *presentation* changes:
  the shown part grows from 640 to up to 854 pixels wide, the screen sits in its middle, and the 107 pixels a side hold
  filler, which is not part of the game's picture and is never read by the game.
- **No button, panel or text moves.** Their positions are the screen's, unchanged. The mouse already maps through the
  shown part (`toFrame`, MC1-314); with the filler it takes the shown part's offset, 107 pixels, and a click on the filler
  lands outside the screen and does nothing (the cursor may travel over it).
- The filler is made at run time, once, from the player's own files by recipes (below), and chosen by which screen is up.
  No widened art is stored.

The alternative, growing the screens' main pane by 214 pixels (the briefing's black field, the purchase list), would move
every control right of a cut (about 130 to 170 positions a screen) and give the screens nothing to put there: the map
and the lists have fixed sizes. It is not recommended; it can come later screen by screen if a screen earns it.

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
| The startup window | Drawn about the center of the 640x480 (`aStartupWindow::display`, about 60 positions); it rides with the screen. |

## The recipes

`tools/widescreen_screens.py` holds each as a function of the background's own pixels; the table below says what the
mock-ups show. Each builds 107 columns for a side; a narrower view crops from the screen's side (16:10 shows 64) and a
frame wider than 854 shows no more than the 16:9 part (black beyond).

| Recipe | Used by | What it does | Verdict |
|---|---|---|---|
| **painting** | 1 to 9 | The left 107 columns of the painting mirrored on each side (the right ones are under the menu's panel, magenta in the art), darkened toward the window's edge; the logo rows (0 to 95: the title runs edge to edge) take the edge column's color stretched; the copyright rows black. | Reads well; the mirrored mech and the repeat on the right side are visible. Wants a painted extension (below). |
| **panel** | 11 to 13 | The title bar's metal texture (a clean 140-pixel stretch of the bar, mirrored and tiled, 15 rows) and the bottom edge, with a black body between: the same black field the screens already have. | Good; nothing to draw. The left and right edges of the original's frame show as a thin line inside the wide frame. |
| **texture** | 10 | The stone texture of the lobby (a clean 218x36 patch, mirrored both ways, tiled), the same bar on top. | Good. |

## Generated art

Only the painting (1 to 9, one file) needs more than its own pieces. The ask: 107 columns a side that continue the main
menu's picture, a dusty orange battlefield at dusk under a smoky sky with BattleMechs in haze.

Two ways, both queued on Crucible's image model on the Mac (qwen-image-2.1; the jobs go into its queue and never run in
the owner's stream hours):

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

The mock-ups' results are on the page for the owner (below). The pick decides story C.

## The cut

Points are the size of the work as I see it now, not the time.

| Story | Pts | What |
|---|---|---|
| A. The wide view for the menus and screens | 5 | `wholeFrameView` shows, off the mission view, the frame's `min(frame width, 854)` columns with the 640 screen in the middle (the offset is `(shown - 640) / 2`), black beyond; the mouse maps through it; clicks on the margin do nothing; the cursor may cross it. Filler is a slot filled black. Tests at 1920x1080 (16:9), 1280x800 (16:10), 2560x1080 (21:9) and 1280x960 (4:3 unchanged): the screen at the offset, the margin's pixels, a click on a button. |
| B. The filler from the screens' own art | 5 | The three recipes in C++ (`src/upgrades/widescreen/`), built once from the player's art (`data\art` through the game's file layer), chosen from the screen that is up (the flow state, `logScreenShowing`). The script's output is the reference: a test compares each recipe's picture with it. |
| C. The main menu's painting, extended | 5 | After the owner's pick: either the generated strips (their prompts and the cropping) or the mirror recipe kept. Run-time crossfade into the original's edge. |
| D. Movies and the startup window in the wide view | 2 | The opening, closing and logos play centered in the wide frame; the briefing movies and the startup window ride with their screen. A script plays each for a few frames at 1920x1080 and checks the picture's place. |
| E. A check of each screen at 16:9 | 3 | Every screen in the table (and the dialogs over them) at 1920x1080 through a script: shot, the filler's seam, a click on the screen's first control, a click on the margin. The network screens are seen with the checks' stand-in (they stop at the TCP/IP notice headless). |
| **Total** | **20** | A, then B and D, then C, then E. |

## What the mock-ups show

A page of pictures outside the repo (`index.html` beside the mock-ups; not published: it holds the game's artwork). For each of the 13 screens, now and widened; the main menu at 16:10 and at 21:9; the outpainted
candidates when Crucible has made them. How they were made: the screens' pictures are the game's own shots at 640x480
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
