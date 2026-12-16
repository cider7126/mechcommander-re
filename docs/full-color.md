# Full color blends (an upgrade, MC1-416)

On by default (MC1-419: the one upgrade that is). `--full-color off` (saved) or `full_color = off` in `mcg.cfg` (in the
player's folder) turns it off; a saved `full_color = on` still reads as on. RESET SETTINGS in the setup menu
(`docs/setup-menu.md`) turns it back on. With it off, every blend is the original's table lookup and the frame is
today's byte for byte.

## What it changes

The original blends explosions, smoke, laser glow, shadows and status bars through `AlphaTable` (`docs/sprites.md`, "The
blend table"): each result is snapped to the nearest of about 230 palette colors, so a soft gradient bands and shifts hue.
`AlphaPal.ini` gives every listed row a plain formula (a color, a source alpha and a destination alpha; a "light" row, both
alphas 0, uses `255 * screen / (255 - color)`). With the setting on, the blend is also done exactly, in 8 bits a channel, and
the display shows that color.

Every place the original blends this way goes through `Canvas::blend` (`src/Vfx/canvas.h`): `fastShapeDraw`,
`AG_shape_translate_draw` (alpha shapes), `CopySprite` (the transform draws), the status bar's frame and fill
(`AG_StatusBar`) and the ellipse draws of special colors. `Canvas::blend` returns the table's index as before and, with the
setting on, hands the exact color to `upgrades::fullcolor::record`.

Not touched, on purpose:
- Screen fades (`Palette::fadeTo*`) are palette changes, 64 levels a channel; a fade lasts fewer frames than that, so they
  show no banding.
- Haze and the recolor tables (`Fade.tbl`, the haze levels): hand-made palette-to-palette tables, not a formula. A fitted
  fog blend is 3 to 9 of 63 levels off them, so a full color haze would be a new look; not part of this setting.
- The logistics dialog dim (`AlphaTable` rows 256 to 268 used as recolor tables for shapes).

## The side record

`src/upgrades/fullcolor/fullcolor.cpp` keeps, for each pixel of each buffer bound with `bind` (the frame the display shows; another window's buffer, bound the same way, gets a plane of its own, and `Canvas::blend` finds it from the window being drawn into), the 8-bit index a blend wrote
and the exact color as three signed offsets from that index's palette color. In `sdlfe::present`, after the frame is made
RGB, a pixel takes the exact color only while the frame's pixel still holds that index: anything drawn over it afterwards
(sprites, text, the GUI, the cursor in the frame) wins. The offsets are scaled by how far the palette has moved since the
blend (current color over the color at blend time), so a palette fade over an explosion darkens the exact colors as it
darkens the 8-bit ones. The record is cleared after every frame. `apply(buffer, count, colors, argb)` does this for any bound buffer
and an RGB array made through `colors`; the display then calls `setPalette(colors)` once for the next frame's blends.

## Checks

`sdl_full_color_blend_is_exact_and_loses_to_what_is_drawn_after` (`tests/test_window.cpp`): a half-screen blend shows
(100, 50, 20) where the table's nearest color is (96, 56, 24); an opaque sprite over part of it wins there; the record
lasts one frame; a palette at half brightness shows the exact color at half; off shows the table's color and records
nothing. The differential tests of the blend routines (`diff_sprites`, `diff_shape_transform`, `diff_ellipses_scroll`,
`diff_alpha_palette`) run against the original with the setting off.

`mcg_full_color_is_on_by_default` (MC1-419): with no setting a blend shows (100, 50, 20), with `full_color = off` the
table's (96, 56, 24); a saved `full_color = on` reads on; `--full-color off` saves the off line and `--full-color on`
removes it. The window tests that compare the shown picture with the game's 8-bit frame and palette run with
`--full-color off` (`mcg_widescreen_shows_the_game_at_each_resolution`, `mcg_widescreen_screens_at_each_shape`,
`mcg_widescreen_campaign`, `mcg_widescreen_full_screen_movies_fill_the_screen`, and the two plain runs of
`mcg_sharp_ground_keeps_the_overlay_and_the_mouse`). The setting changes only the RGB the display makes: the 8-bit
frame, the screenshots the game writes and the game's state are the same either way, so the other tests are not
reached by it.
