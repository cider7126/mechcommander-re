# The hardware cursor (an upgrade, MC1-319)

It is on by default (MC1-324, Owen's decision of 2026-12-14). `hardware_cursor = 0` in `mcg.cfg` (in the player's
folder) goes back to the original's cursor drawn into the picture; `1` turns it on.

## The default

`defaultFor` in `src/upgrades/cursor/cursor.h`, applied by `run_app` before `mcg.cfg` is read: on (`kDefaultHardware`),
except on SDL's `dummy` and `offscreen` video, which have no system pointer to show, so there the cursor stays drawn.
`run_app` asks the video driver hint (`SDL_VIDEO_DRIVER`), or `AppOptions::videoDriver` in a test. Every test runs on
the dummy video, so every frame a test compares keeps the original's drawn cursor, as before. A run that doesn't go
through `run_app` (the unit and differential tests, the debug starts) keeps the drawn cursor too (`hardware()` starts
off). RESET SETTINGS in the setup menu (docs/setup-menu.md) puts back the default for the running video.

## Why

The original draws its cursor into the picture. In a window it is drawn into each frame (`UpdateDisplay`
`0x0061e2e0`). Full screen, `MouseTimer` (`0x0061ee80`, 20 times a second) also draws it straight onto the front
surface between frames. Either way the cursor reaches the screen only when a picture is shown. On a modern system that
picture goes through the compositor's vsynced queue, so the drawn cursor trails the hand by a few refreshes. The
system's own pointer, which the system moves itself, trails by less than one.

Measured on the rebuild (MC1-319, headless, SDL's dummy video with its simulated vsync): a mouse move reaches the
next present 0.3 to 2 ms after its SDL event, at the menus and in a mission, and presents come once a refresh. The
lag is the queue after the present, not the game. MC1-319 also takes one frame out of the Mac's queue (2 Metal
drawables, not 3; `docs/fixes.md`, display: the pointer and the present queue). SDL's Direct3D renderers on Windows
already keep 2 buffers at a frame latency of 1.

## What it does

With it on, the game's cursor is the system's cursor:

- The game decides the cursor exactly as before (`aSystem::cursor`, the interface's cursor sets, the wait cursor
  `0x12`). Nothing about play changes.
- Nothing is drawn into the frame: `cursorIntoFrame` stops after reading the cursor's place, and `MouseTimer` draws
  nothing. Full screen it still steps the wait cursor's frames, 20 a second, as the original's `DrawMouse` did.
- At each present the display makes the current shape a color cursor (`SDL_CreateColorCursor`):
  - the shape's frame is drawn as the original draws it (`AG_shape_draw`);
  - its colors come from the palette being shown, so it fades with the picture;
  - its hot spot is the place the original draws it at (the shape's offsets from `VFX_shape_minxy`, padded so the
    hot spot lies in the image);
  - it is scaled nearest-pixel to the game's pixels on screen (the letterboxed 640x480, or widescreen's fit), with a
    sharp copy at the display's pixel density for Retina and high-DPI screens.

  It is made again only when the shape, the frame, the scale or the palette changes.
- During a movie (`smackerMovie`, `smackerWindow`), and while the game has no cursor (`-1`), the system's cursor is
  hidden, as the original drew none.

The original's cursor is the off path: every other test runs with the upgrade off.

## Checks

`sdl_hardware_cursor_is_the_games_cursor` (`tests/test_window.cpp`):
1. With the upgrade off, it takes the frame with the original's cursor drawn into it.
2. Turned on, the frame has no cursor and the system's cursor is the game's.
3. Every pixel the original drew is the hardware image's pixel at the same place from the hot spot, in the same color.
4. Off again, the original's cursor is back and the system's is hidden.

`mcg_plain_start_has_the_hardware_cursor` checks the default: a plain start acting as a real video driver
(`AppOptions::videoDriver`) has it, `hardware_cursor = 0` turns it off, and the dummy and offscreen video keep the
drawn cursor.

`sdl_cursor_shows_in_the_next_present` checks the original's cursor shows in the first present after an SDL motion
event (the game's own part of the lag: none).

Not checked headless: how a real system shows the cursor (Owen tries it).
