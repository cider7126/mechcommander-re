# The pixel filter (an upgrade, MC1-414)

On by default, as `scale4x` (MC1-420). `--pixel-filter NAME` (saved) or `pixel_filter = NAME` in `mcg.cfg` (in the player's folder) picks one:

| NAME | What it does |
|---|---|
| `none` | The original look: each game pixel a sharp block (the sharp scaling of `docs/widescreen.md`). |
| `scale2x` | Edges redrawn at twice the size, corners rounded where two touching pixels agree; then scaled to the window. |
| `scale3x` | The same at three times. |
| `scale4x` | Scale2x twice (four times). The default. |

`pixel_filter = none` in `mcg.cfg` (what `--pixel-filter none` saves) gives the original's frame. `scale4x`, the default, leaves no
line; a file with no `pixel_filter` line, or one from before the default, reads as `scale4x`. RESET SETTINGS in the setup menu
(`docs/setup-menu.md`) puts back `scale4x`.

With sharp ground on (`docs/sharp-terrain.md`), a frame it draws is shown as sharp ground's 2x picture, without the
filter; the filter's work is skipped for it. A frame sharp ground doesn't draw (a menu, a briefing) still gets the filter.

## Where it runs

`sdlfe::present` (`src/frontend/sdl/display_sdl.cpp`) turns the game's 8-bit frame into RGB through the palette that
frame is shown with, as before. The filter works on that RGB frame, so fades, flashes and every palette trick come out
as the game made them. A second streaming texture at N times the frame's size holds the filtered picture, and the window
shows it with SDL's linear scaling in place of the frame's own texture (`filterFrame`, `showFrame`, `presentWide`). The
hardware cursor, the setup menu and the menu painting beside the 640 screen are drawn as before, over it. With `none`
no filtered texture is made and no code of the filter runs: the frame is byte for byte the one without the upgrade
(checked below).

The filter is on the CPU: `upgrades::filter::apply` in `src/upgrades/filter/filter.cpp`, about 0.5 ms (scale2x), 1.8 ms
(scale3x) and 2.4 ms (scale4x) for the 854x480 widescreen frame on the Mac Studio (`-O2`, one core, 50 frames averaged;
`none` 0.04 ms). The window's size changes only the GPU's part, the one textured quad.

## What the scalers are

Scale2x and Scale3x, as their author published the rules (Andrea Mazzoleni, <https://www.scale2x.it/algorithm.html>,
"AdvanceMAME"): for a pixel E with neighbors `A B C / D E F / G H I`, E becomes 2x2 (3x3) pixels, each taking a
neighbor's color only where two touching neighbors are equal and the two across from them are not. The code is our own,
written from that description; it takes no code from AdvanceMAME, whose code is GPL. Scale4x is Scale2x twice. The frame's
own edge pixels serve as the neighbors beyond it.

Not used, and why: xBRZ (GPL-3), hqx (LGPL) and ScaleFX (its license not checked) could not be taken as code under the
project's MIT, BSD and zlib rule, and no clean-room version has been written.

## Checks

`tests/test_window.cpp`:
- `pixel_filter_scales_as_the_published_rules`: a neighborhood worked by hand for Scale2x and Scale3x, flat areas left
  flat, a one-pixel frame, Scale4x equal to Scale2x twice, `none` a copy, and the setting's text (`parse`, `readLine`,
  `save` keeping the file's other lines).
- `sdl_pixel_filter_none_is_todays_frame_and_scale2x_changes_only_the_corners`: with `none`, each pixel of a 1280x960
  surface is its game pixel's palette color (the original frame); `scale2x` changes pixels only beside a slanted edge;
  `none` again is the first frame byte for byte.

Each has a break: Scale2x's first rule removed, the display showing the unfiltered texture, and the display filtering
when the setting is `none`; each fails its test.

## Making the shots

`mcg --output-size WxH` (debug) draws the picture on a surface of that size with SDL's software renderer, not in a
window (SDL's dummy video only offers 1024x768 in full screen), so a headless run gives the real display's picture at 1080p
or 4K: `SDL_VIDEODRIVER=dummy mcg --resolution 3840x2160 --output-size 3840x2160 --pixel-filter scale2x --script FILE`,
the script's `shot` line writing `out0001.bmp` in the write folder.
