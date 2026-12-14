# The hardware cursor (an upgrade, MC1-319)

`hardware_cursor = 1` in `mcg.cfg` (in the player's folder) turns it on; `0`, or no line, leaves the original's
cursor. The default is `kDefaultHardware` in `src/upgrades/cursor/cursor.h`.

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

`sdl_cursor_shows_in_the_next_present` checks the original's cursor shows in the first present after an SDL motion
event (the game's own part of the lag: none).

Not checked headless: how a real system shows the cursor (Owen tries it).
