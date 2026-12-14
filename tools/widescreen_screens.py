#!/usr/bin/env python3
"""MC1-334: mock-ups of the non-mission screens widened from 640x480 to 854x480 (docs/widescreen-screens.md).

Reads the player's own unpacked art (`mcgpak unpack ART.FST DIR`), builds each screen as the original draws it from its
FIT file, then makes two pictures: "now" (the 640x480 frame centered with black bars, as MC1-314 shows it) and "wide"
(the same frame with 107 pixels added on each side, made from the screen's own pieces by the recipe named for its
background). Writes PNGs to an output folder. It holds no game pixels; the art it reads and the pictures it writes stay
on the machine, never in the repo.

    python3 tools/widescreen_screens.py ART_FOLDER OUT_FOLDER [--shots FOLDER_OF_SCRN_TGAS]
"""
import argparse
import os
import re
import sys

import numpy as np
from PIL import Image, ImageFilter

W0, W1, H = 640, 854, 480
SIDE = (W1 - W0) // 2  # 107


def index(art):
    names = {}
    for dp, _, fs in os.walk(art):
        for f in fs:
            names[f.lower()] = os.path.join(dp, f)
    return names


def load(names, name):
    """An RGBA picture; magenta (255,0,255) is the original's "see through"."""
    im = Image.open(names[name.lower()]).convert("RGBA")
    a = np.array(im)
    key = (a[..., 0] == 255) & (a[..., 1] == 0) & (a[..., 2] == 255)
    a[key, 3] = 0
    return Image.fromarray(a)


def parse_fit(path):
    """A FIT file's [ElementN] blocks as dicts (lower-cased keys, values as text)."""
    els, cur = [], None
    for line in open(path, encoding="latin-1"):
        line = line.split("//")[0].strip()
        m = re.match(r"\[Element(\d+)\]", line)
        if m:
            cur = {"n": int(m.group(1))}
            els.append(cur)
        elif cur is not None and "=" in line:
            k, v = line.split("=", 1)
            cur[k.split()[-1].lower()] = v.strip().strip('"')
    return els


def compose_fit(names, fit, extra=()):
    """The screen as its FIT file lays it out (backgrounds, buttons and pictures only): a 640x480 RGB picture."""
    els = parse_fit(names[fit.lower()])
    frame = Image.new("RGBA", (W0, H), (0, 0, 0, 255))
    for e in els:
        t = int(e.get("elementtype", -1))
        art = e.get("normalart", "NONE")
        if t not in (0, 1, 6) or art.upper() == "NONE" or art.lower() not in names:
            continue
        frame.alpha_composite(load(names, art), (int(e.get("left", 0)), int(e.get("top", 0))))
    for art, x, y in extra:
        frame.alpha_composite(load(names, art), (x, y))
    return frame.convert("RGB")


def now(frame):
    """What MC1-314 shows on a 16:9 frame: the 640x480 centered, black either side."""
    out = Image.new("RGB", (W1, H), (0, 0, 0))
    out.paste(frame, (SIDE, 0))
    return out


# ---- the recipes: each builds 107 columns for each side from the background's own pixels --------------------------

def vignette(a, left):
    """Darken the mirrored side clearly (45% brightness at the seam, 30% at the window's edge), so the original 640 stands
    apart (MC1-334)."""
    w = a.shape[1]
    ramp = np.linspace(0.30, 0.45, w) if left else np.linspace(0.45, 0.30, w)
    return (a * ramp[None, :, None]).astype(np.uint8)


def recipe_mirror(bg, title_rows=96, copyright_row=444):
    """The menu's painting. Both sides come from the left 107 columns (the right ones are under the menu's panel, which
    the art holds as see-through magenta): mirrored beside the left edge, and mirrored again beside the right edge,
    darkened toward the window's edge. The title's rows (the logo runs edge to edge) take the edge column's color
    stretched, the copyright lines black."""
    a = np.array(bg.convert("RGB"))
    side = a[:, 0:SIDE][:, ::-1].copy()  # its last column is the frame's first
    side[:title_rows] = a[:title_rows, 0:1]
    side[:title_rows] = (side[:title_rows].astype(np.float32) * np.linspace(0.30, 0.45, SIDE)[None, :, None]).astype(np.uint8)
    blurred = np.array(Image.fromarray(side[title_rows:]).filter(ImageFilter.GaussianBlur(5)))
    side[title_rows:] = vignette(blurred, True)
    side[copyright_row:] = 0
    left = side
    right = side[:, ::-1].copy()
    return left, right


def recipe_panel(bg, band_rows, tile_cols, body=(0, 0, 0), bottom_rows=2):
    """A metal-framed screen (briefing, purchase, mech bay): the top bar and the bottom edge tiled from a clean
    stretch of the bar, a black body between them."""
    a = np.array(bg.convert("RGB"))
    out = []
    for _ in range(2):
        s = np.zeros((H, SIDE, 3), np.uint8)
        s[:, :] = body
        x0, x1 = tile_cols
        tile = a[:band_rows, x0:x1]
        tile = np.concatenate([tile, tile[:, ::-1]], axis=1)
        reps = -(-SIDE // tile.shape[1])
        s[:band_rows] = np.tile(tile, (1, reps, 1))[:, :SIDE]
        edge = a[H - bottom_rows:, x0:x1]
        edge = np.concatenate([edge, edge[:, ::-1]], axis=1)
        s[H - bottom_rows:] = np.tile(edge, (1, reps, 1))[:, :SIDE]
        out.append(s)
    return out[0], out[1]


def recipe_texture(bg, patch, band_rows=16):
    """The session screen: its stone texture tiled (alternately mirrored so no seam shows) behind the same top bar."""
    a = np.array(bg.convert("RGB"))
    x0, y0, x1, y1 = patch
    tile = a[y0:y1, x0:x1]
    tile = np.concatenate([tile, tile[:, ::-1]], axis=1)
    tile = np.concatenate([tile, tile[::-1]], axis=0)
    ry, rx = -(-H // tile.shape[0]), -(-SIDE // tile.shape[1])
    body = np.tile(tile, (ry, rx, 1))[:H, :SIDE]
    top = a[:band_rows, 640 - 120:640 - 120 + 60]
    top = np.concatenate([top, top[:, ::-1]], axis=1)
    body[:band_rows] = np.tile(top, (1, 2, 1))[:, :SIDE]
    return body.copy(), body.copy()


# ---- variant B: the panels widened -------------------------------------------------------------------------------
# Each screen is cut at a column inside its main pane (an empty stretch of a list's card, the map's field, the gap between
# the lobby's teams), a band of the picture's own pixels either side of the cut is mirrored and tiled across the 214 new
# columns, and everything right of the cut moves right by 214. The map, a bitmap the game draws, is centered in its wider
# field. Row bands may cut at different columns. Source: the 640x480 picture of the screen.

EXTRA = W1 - W0


def band_insert(a, bands):
    """Each band is (y0, y1, cut, (b0, b1)) or, with a second cut, (y0, y1, cut, (b0, b1), cut2, (c0, c1)): EXTRA columns
    inserted at `cut` from the mirrored band b0..b1, or half of them at `cut` and the rest at `cut2` from c0..c1 (the
    crest's rows: the new columns go left and right of the round crest, never through it, MC1-356)."""
    out = np.zeros((H, W1, 3), np.uint8)

    def tile(rows, c0, c1, n):
        band = rows[:, c0:c1]
        t = np.concatenate([band, band[:, ::-1]], axis=1)
        return np.tile(t, (1, -(-n // t.shape[1]), 1))[:, :n]

    for band in bands:
        y0, y1, cut, (b0, b1) = band[:4]
        rows = a[y0:y1]
        if len(band) == 4:
            out[y0:y1, :cut] = rows[:, :cut]
            out[y0:y1, cut:cut + EXTRA] = tile(rows, b0, b1, EXTRA)
            out[y0:y1, cut + EXTRA:] = rows[:, cut:]
        else:
            cut2, (c0, c1) = band[4], band[5]
            first = EXTRA // 2
            out[y0:y1, :cut] = rows[:, :cut]
            out[y0:y1, cut:cut + first] = tile(rows, b0, b1, first)
            out[y0:y1, cut + first:cut2 + first] = rows[:, cut:cut2]
            out[y0:y1, cut2 + first:cut2 + EXTRA] = tile(rows, c0, c1, EXTRA - first)
            out[y0:y1, cut2 + EXTRA:] = rows[:, cut2:]
    return out


VARIANT_B = {
    # name: (bands, map rectangle to keep centered or None)
    "briefing": ([(0, 16, 420, (380, 410)), (16, 312, 506, (480, 500)), (312, 365, 506, (508, 524)), (365, 480, 450, (405, 420))],
                 (345, 24, 631, 312)),
    # Below the cards (rows 352 on) the pane shows the round crest (x 222 to 611): half the new columns go in the plain
    # columns left of it (216) and half right of it (616), so it stays round and centered (MC1-356).
    "purchase": ([(0, 16, 420, (380, 410)), (16, 352, 480, (466, 486)), (352, 480, 216, (212, 216), 616, (612, 616))], None),
    "mech_bay": ([(0, 16, 420, (380, 410)), (16, 352, 438, (398, 410)), (352, 480, 216, (212, 216), 616, (612, 616))], None),
    "session": ([(0, 16, 440, (445, 475)), (16, 250, 500, (490, 510)), (250, 480, 424, (421, 428))], None),
}


def variant_b(name, frame):
    bands, keep = VARIANT_B[name]
    a = np.array(frame.convert("RGB"))
    piece = None
    if keep:
        x0, y0, x1, y1 = keep
        piece = a[y0:y1, x0:x1].copy()
        a[y0:y1, x0:x1] = 0
    out = band_insert(a, bands)
    if keep:
        x0, y0, x1, y1 = keep
        out[y0:y1, x0 + EXTRA // 2:x1 + EXTRA // 2] = piece
    return Image.fromarray(out)


def widen(frame, left, right):
    out = np.zeros((H, W1, 3), np.uint8)
    out[:, :SIDE] = left
    out[:, SIDE:SIDE + W0] = np.array(frame.convert("RGB"))
    out[:, SIDE + W0:] = right
    return Image.fromarray(out)


TITLES = {
    "main_menu": "Main menu (mainscreen.fit, mm_bkgd.tga)", "preferences": "Preferences (prefscreen.fit)",
    "multiplayer": "Multiplayer access (mpscreen.fit)", "load": "Load mission (loadscreen.fit)",
    "save": "Save mission (savescreen.fit)", "lan": "Network connection (lanscreen.fit)", "modem": "Modem (modem.fit)",
    "serial": "Serial (serial.fit)", "ready_room": "Ready room (readyroom.fit)",
    "briefing": "Briefing and deployment (LSBBK00.tga)", "purchase": "Purchasing (LSPBK00.tga)",
    "mech_bay": "Mech bay (LSRBK00.tga)", "session": "Multiplayer session (Ses_bk00.tga)",
}


def shapes(out):
    """The other screen shapes, on the main menu: 16:10 shows 64 pixels a side, an ultrawide stays 16:9 with black."""
    src = os.path.join(out, "main_menu_wide.png")
    if not os.path.exists(src):
        return ""
    wide = Image.open(src).convert("RGB")
    crop = wide.crop((SIDE - 64, 0, SIDE - 64 + 768, H))
    crop.save(os.path.join(out, "shape_16x10.png"))
    big = Image.new("RGB", (2560, 1080), (0, 0, 0))
    big.paste(wide.resize((1920, 1080), Image.NEAREST), (320, 0))
    big.save(os.path.join(out, "shape_21x9.png"))
    return ('<section><h2>Other screen shapes (the main menu)</h2><p>A 16:10 screen shows 768 pixels across: 64 of the added '
            'pixels a side. An ultrawide screen keeps the 16:9 picture, black either side (shown at 2560x1080).</p>'
            '<div class="pair"><figure><img src="shape_16x10.png" style="width:768px"><figcaption>16:10 (768x480)</figcaption>'
            '</figure><figure><img src="shape_21x9.png" style="width:1280px"><figcaption>21:9, 2560x1080</figcaption>'
            '</figure></div></section>')


def page(out, names, extra=""):
    """One HTML page: each screen as it shows now (640x480 centered, black either side) and widened."""
    rows = []
    for n in names:
        if os.path.exists(os.path.join(out, n + "_wideB.png")):
            rows.append('<section><h2>%s</h2><div class="pair"><figure><img src="%s_now.png"><figcaption>now (MC1-314)</figcaption>'
                        '</figure><figure><img src="%s_wide.png"><figcaption>A: 107 px a side of filler, the screen untouched'
                        '</figcaption></figure><figure><img src="%s_wideB.png"><figcaption>B: the panels widened: lists, map and '
                        'cards stretched from the art\'s own edges, columns spread across 854</figcaption></figure></div></section>'
                        % (TITLES.get(n, n), n, n, n))
            continue
        rows.append('<section><h2>%s</h2><div class="pair"><figure><img src="%s_now.png"><figcaption>now (MC1-314)</figcaption>'
                    '</figure><figure><img src="%s_wide.png"><figcaption>widened: 107 px a side from the screen\'s own art'
                    '</figcaption></figure></div></section>' % (TITLES.get(n, n), n, n))
    extra_html = shapes(out) + (open(extra).read() if extra else "")
    html = ("<!doctype html><meta charset=utf-8><title>MC1-334 screens at 16:9</title><style>"
            "body{background:#16181a;color:#ddd;font:15px/1.4 sans-serif;margin:0 auto;max-width:1780px;padding:16px}"
            "h1{font-size:22px}h2{font-size:17px;margin:28px 0 6px}.pair{display:flex;gap:12px;flex-wrap:wrap}"
            "figure{margin:0}img{width:854px;max-width:100%;height:auto;border:1px solid #444;display:block}"
            "figcaption{color:#9a9;font-size:13px;margin-top:3px}p{max-width:900px}</style>"
            "<h1>Every menu, briefing and logistics screen at 854x480 (MC1-334)</h1>"
            "<p>Left: what the game shows now at 16:9 (the original 640x480 screen, black either side). Right, the "
            "same screen with 107 pixels added each side, made by a script from the screen's own artwork (mirrored, tiled, "
            "darkened); nothing is redrawn. These pictures hold the game's artwork: they stay on this machine.</p>"
            + "".join(rows) + extra_html)
    open(os.path.join(out, "index.html"), "w").write(html)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("art")
    ap.add_argument("out")
    ap.add_argument("--shots", default="")
    ap.add_argument("--extra-html", default="", help="a file whose HTML is added at the end of the page")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    names = index(args.art)
    shots = {}
    if args.shots:
        for f in sorted(os.listdir(args.shots)):
            if f.lower().endswith(".png"):
                shots[os.path.splitext(f)[0]] = Image.open(os.path.join(args.shots, f)).convert("RGB")

    menu_bg = load(names, "mm_bkgd.tga")
    menu_l, menu_r = recipe_mirror(menu_bg)
    log = {k: load(names, k) for k in ("lsbbk00.tga", "lspbk00.tga", "lsrbk00.tga")}
    log_lr = {k: recipe_panel(v, 15, (350, 490)) for k, v in log.items()}
    ses = load(names, "ses_bk00.tga")
    ses_lr = recipe_texture(ses, (222, 440, 440, 476))

    screens = {
        # name: (frame, (left, right))
        "main_menu": (shots.get("main_menu"), (menu_l, menu_r)),
        "preferences": (shots.get("preferences"), (menu_l, menu_r)),
        "multiplayer": (shots.get("multiplayer"), (menu_l, menu_r)),
        "load": (compose_fit(names, "loadscreen.fit"), (menu_l, menu_r)),
        "save": (compose_fit(names, "savescreen.fit"), (menu_l, menu_r)),
        "lan": (compose_fit(names, "lanscreen.fit"), (menu_l, menu_r)),
        "modem": (compose_fit(names, "modem.fit"), (menu_l, menu_r)),
        "serial": (compose_fit(names, "serial.fit"), (menu_l, menu_r)),
        "ready_room": (compose_fit(names, "readyroom.fit"), (menu_l, menu_r)),
        "briefing": (shots.get("briefing"), log_lr["lsbbk00.tga"]),
        "purchase": (shots.get("purchase"), log_lr["lspbk00.tga"]),
        "mech_bay": (shots.get("mech_bay"), log_lr["lsrbk00.tga"]),
        "session": (ses.convert("RGB"), ses_lr),
    }
    for name, (frame, (l, r)) in screens.items():
        if frame is None:
            print("no picture for", name, file=sys.stderr)
            continue
        frame.convert("RGB").save(os.path.join(args.out, name + "_0640.png"))
        now(frame).save(os.path.join(args.out, name + "_now.png"))
        widen(frame, l, r).save(os.path.join(args.out, name + "_wide.png"))
        if name in VARIANT_B:
            variant_b(name, frame).save(os.path.join(args.out, name + "_wideB.png"))
        print(name)
    page(args.out, [n for n in screens if screens[n][0] is not None], args.extra_html)


if __name__ == "__main__":
    main()
