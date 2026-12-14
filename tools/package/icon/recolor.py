#!/usr/bin/env python3
"""Makes source.png (MC1-336): the candidate's flat enamel field recolored (its shading kept) and set inside the family's
own riveted ring.

    python3 -I tools/package/icon/recolor.py RAW.png OUT.png [color]

RAW.png is the generated 768x768 picture (seed 75, tools/package/ICONS.md): a medallion on a black surround. `ring.png` is
the 1024x1024 rim and rivets of the family's own badge (Pirate's Moon's 320 px, scaled up 3.2x and sharpened; inside radius 422, transparent within). The raw
picture's inside (field and emblem) is scaled up to that radius and set under the ring. The emblem is untouched; only
pixels of the field's own hue are recolored. Colors: gunmetal (the pick), navy, olive, oxblood, steelblue, blackgold.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
COLORS = {  # hue degrees, saturation, the field's median value
    "navy": (222, 0.88, 0.30), "gunmetal": (212, 0.14, 0.30), "olive": (72, 0.58, 0.34),
    "oxblood": (352, 0.86, 0.28), "steelblue": (205, 0.50, 0.42), "blackgold": (40, 0.0, 0.07),
}
RING_R_IN = 422


def hsv(rgb):
    x = rgb.astype(np.float32) / 255.0
    mx, mn = x.max(2), x.min(2)
    d = mx - mn
    h = np.zeros_like(mx)
    r, g, b = x[..., 0], x[..., 1], x[..., 2]
    m = d > 1e-6
    rm = m & (mx == r)
    gm = m & (mx == g) & ~rm
    bm = m & ~rm & ~gm
    h[rm] = ((g - b)[rm] / d[rm]) % 6
    h[gm] = (b - r)[gm] / d[gm] + 2
    h[bm] = (r - g)[bm] / d[bm] + 4
    return h * 60.0, np.where(mx > 0, d / np.maximum(mx, 1e-6), 0), mx


def to_rgb(h, s, v):
    h6 = (h % 360) / 60.0
    c = v * s
    xx = c * (1 - np.abs(h6 % 2 - 1))
    z = np.zeros_like(h)
    conds = [(h6 < 1, (c, xx, z)), ((h6 >= 1) & (h6 < 2), (xx, c, z)), ((h6 >= 2) & (h6 < 3), (z, c, xx)),
             ((h6 >= 3) & (h6 < 4), (z, xx, c)), ((h6 >= 4) & (h6 < 5), (xx, z, c)), (h6 >= 5, (c, z, xx))]
    out = np.zeros(h.shape + (3,), np.float32)
    for cond, (r, g, b) in conds:
        out[cond] = np.stack([r, g, b], -1)[cond]
    return np.clip((out + (v - c)[..., None]) * 255, 0, 255).astype(np.uint8)


def inner_radius(arr):
    """The radius where the thin rim ends and the field (saturation above 0.9) starts, along the middle row."""
    s = hsv(arr[..., :3])[1]
    n = arr.shape[0]
    row = s[n // 2, : n // 2]
    for x in range(2, n // 2):
        if row[x:x + 8].min() > 0.9:
            return n // 2 - x
    raise SystemExit("no field found")


def recolor(arr, name, rin):
    hue, sat, val = COLORS[name]
    n = arr.shape[0]
    h, s, v = hsv(arr[..., :3])
    yy, xx = np.mgrid[:n, :n]
    r = np.hypot(xx - n / 2 + 0.5, yy - n / 2 + 0.5)
    k = n / 320.0
    at = n // 2 - rin
    ref = (slice(n // 2 - int(6 * k), n // 2 + int(6 * k)), slice(at + int(8 * k), at + int(20 * k)))
    med = np.median(h[ref])
    dh = np.abs((h - med + 180) % 360 - 180)
    m = ((dh < 9) & (s > 0.55) | (h > 150) & (h < 270) & (s > 0.3)) & (r < rin - 1)  # and the field's darker edge
    out = arr.copy()
    base = np.median(v[m])
    nv = np.clip(v * ((0.09 if name == "blackgold" else val) / max(base, 1e-3)), 0, 1)
    out[..., :3][m] = to_rgb(np.full_like(h, hue), np.full_like(s, sat), nv)[m]
    if name == "blackgold":
        gold = (~m) & (np.abs(h - 42) < 16) & (s > 0.3)
        out[..., :3][gold] = to_rgb(h, np.clip(s * 1.35, 0, 1), np.clip(v * 1.15, 0, 1))[gold]
    return out


def main():
    raw, out = sys.argv[1], sys.argv[2]
    name = sys.argv[3] if len(sys.argv) > 3 else "gunmetal"
    arr = np.array(Image.open(raw).convert("RGB"))
    n = arr.shape[0]
    rin = inner_radius(arr)
    inside = Image.fromarray(recolor(arr, name, rin)).crop((n // 2 - rin, n // 2 - rin, n // 2 + rin, n // 2 + rin))
    inside = inside.resize((2 * RING_R_IN, 2 * RING_R_IN), Image.LANCZOS).convert("RGBA")
    ring = Image.open(os.path.join(HERE, "ring.png")).convert("RGBA")
    mask = Image.new("L", inside.size, 0)
    ImageDraw.Draw(mask).ellipse([0, 0, inside.size[0] - 1, inside.size[1] - 1], fill=255)
    base = Image.new("RGBA", ring.size, (0, 0, 0, 0))
    base.paste(inside, (512 - RING_R_IN, 512 - RING_R_IN), mask)
    Image.alpha_composite(base, ring).save(out)


if __name__ == "__main__":
    main()
