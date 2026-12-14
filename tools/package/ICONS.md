# The program's icon

`tools/package/icon/source.png` (1024x1024, transparent surround) is the one picture behind every icon: a light BattleMech
with a gold command chevron beneath it, raised in brushed steel on a flat slate-gray enamel field, inside the family's
riveted steel ring. It is this project's own art and contains nothing from the game.

- The emblem was made with Qwen-Image 2.1 (`qwen-image-2.1`), 768x768, 40 steps, seed 75, 2026-12-14.
- Prompt: "A round military medallion badge: a heavy BattleMech in front view with a command chevron beneath it,
  embossed brushed steel with deep teal enamel inlays, inside a thick circular brushed steel rim with small rivets
  around it, symmetrical, front view, centred on a pure black background, no text, no letters."
- `icon/recolor.py RAW.png source.png` (RAW is that 768 picture): the flat field is recolored to slate gray, its shading
  kept, and the picture's inside, scaled up 1.76x, is set under `icon/ring.png`, the rim and rivets of the family's own
  badge (Pirate's Moon's, which exists only at 320 px: scaled up 3.2x, sharpened, its blue edge turned gray). The emblem
  is untouched. So the 1024 is sharp in the emblem and field (768 source) and a little soft in the ring's grain.
- `tools/package/make_icons.py icon/source.png OUT` draws every size down from the 1024: `mcg.ico` (16, 24, 32, 48, 64,
  256), `mcg-NN.png` (16 to 512, the Linux theme sizes), `mcg.png` (1024, the Mac's 512@2x), `badge.png` and the SDL window
  icon (`src/frontend/sdl/window_icon.h`, generated, not edited).
- `tools/build_package.py` makes `mcg.icns` (sips and iconutil: 16 to 512 and their @2x, 1024 the largest), `.DirIcon` and
  the `.desktop` entry from them.

## The setup screens' badge

`data/setup/badge.png` (320x320, with alpha) is the same medallion, the file `make_icons.py` writes as `badge.png`.
A package carries it in `data/setup` beside the program, and the setup screen shows it beside the title
(`theme()` in `src/frontend/sdl/setup.cpp`).
