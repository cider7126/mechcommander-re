"""Camera::update following its target (docs/camera.md "Following the target", 0x006aebc3 to 0x006af339) and
changeTarget(object, jump) (0x006afb30), against the original x86: the target a stand-in object (position, velocity,
frame and revealed flag set; not a mech, so the torso's turn is 0), the camera's follow fields set at random across the
branches (changed, scrollyCam, scrolling, scrollDone, swoopy, settled, fieldB0, the jump and distance thresholds,
including 0 and NaN, the speeds), the result and the camera's 0x100 bytes compared after each call.

    .venv/bin/python tests/differential/test_camera_follow.py
"""
import math
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from drawing import Drawing  # noqa: E402
from original import finish  # noqa: E402
from terrain import Fail, f32  # noqa: E402

NAN = float('nan')


def unit(rng):
    v = [rng.uniform(-1, 1) for _ in range(3)]
    n = math.sqrt(sum(x * x for x in v)) or 1.0
    return [f32(x / n) for x in v]


def follow(b, rng, h, count, nan=False):
    for scale in (100, 1):
        b.new_camera(scale=scale)
        b.new_window(f'follow zoom {scale}')
        for k in range(count):
            what = f'zoom {scale} case {k}' + (' (a NaN target)' if nan else '')
            at = [f32(rng.uniform(-0.6 * h, 0.6 * h)), f32(rng.uniform(-0.6 * h, 0.6 * h)), f32(rng.uniform(0, 300))]
            if nan:
                # A NaN in the target's place: the scroll's length NaN, its direction left undivided (0x006aeda6,
                # 0x006aefdd: C3).
                at[rng.randrange(3)] = NAN
            cam = [f32(a + rng.choice((0, 0, rng.uniform(-3, 3), rng.uniform(-900, 900)))) for a in at]
            frame = unit(rng) + unit(rng) + unit(rng)
            vel = rng.choice(([0.0] * 3, [f32(rng.uniform(-9, 9)) for _ in range(3)]))
            b.target(at, frame, vel, rng.choice((1, 1, 1, 1, 0)), f32(rng.choice((0.05, 0.016, 0.1))))
            jump = rng.choice((0.0, f32(rng.uniform(1, 800)), f32(rng.uniform(0.01, 2)), NAN))
            fields = {
                0x44: 1, 0xac: rng.choice((0, 1)), 0xb0: rng.choice((0, 0, 0, 1)), 0xe4: rng.choice((0, 1)),
                0xe8: rng.choice((0, 1)), 0xec: rng.choice((0, 1, 1)), 0xf0: rng.choice((0, 1)),
                0x9c: rng.choice((0, 1)), 0xa0: jump, 0xa4: f32(rng.uniform(0.1, 400)),
                0xa8: f32(rng.uniform(0, 800)), 0xb4: f32(rng.uniform(0.5, 50)), 0xf4: f32(rng.uniform(0, 5)),
                0xf8: rng.choice((0.0, -1.0, f32(rng.uniform(0.1, 20)), NAN)),
                0x90: f32(cam[0] + rng.uniform(-500, 500)), 0x94: f32(cam[1] + rng.uniform(-500, 500)),
                0x98: f32(rng.uniform(0, 300)),
                0xbc: cam[0], 0xc0: cam[1], 0xc4: cam[2],
            }
            if rng.random() < 0.5:
                fields.update({0x78: frame[3], 0x7c: frame[4], 0x80: frame[5]})
            else:
                fields.update({0x78: f32(rng.uniform(-1, 1)), 0x7c: f32(rng.uniform(-1, 1)), 0x80: 0.0})
            if k % 5 == 0:
                # The swoopy camera's last step near 0.5 (0x006af2xx): the camera at want - d * u, where |step| =
                # d * d * speed * frame length / distanceFactor, d from a step of 0.3 to 0.8.
                fields.update({0xe4: 1, 0xe8: 0, 0xac: 0, 0xb0: 0, 0xf0: rng.choice((0, 0, 1)), 0xec: 0})
                fields[0xf0] = 0
                length = f32(rng.choice((0.05, 0.016, 0.1)))
                b.target(at, frame, [0.0] * 3, 1, length)
                d = math.sqrt(rng.uniform(0.3, 0.8) * fields[0xb4] / (fields[0xa4] * length))
                ci, sn = math.cos(math.radians(45)), math.sin(math.radians(45))
                j = [frame[3 + n] * ci - frame[n] * sn for n in range(3)]
                fields.update({0x78: j[0], 0x7c: j[1], 0x80: j[2]})
                u = unit(rng)
                want = [at[n] - fields[0xa8] * j[n] for n in range(3)]
                for n, off in enumerate((0xbc, 0xc0, 0xc4)):
                    fields[off] = f32(want[n] - d * u[n])
            if rng.random() < 0.15:
                b.follow(what + ' without a target', fields, target=False)
            elif rng.random() < 0.25:
                b.follow(what + ' changeTarget', fields, via=rng.choice((0, 1)))
            else:
                b.follow(what, fields)


def main():
    rng = random.Random(224)
    try:
        b = Drawing(rng)
        name = 'Achilles'
        if b.load(name) != 0:
            finish(False, f'FAIL: {name} did not load')
        b.world(revealed=1)
        follow(b, rng, b.half(), 600)
        follow(b, random.Random(225), b.half(), 150, nan=True)
        b.unload(name, True)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'{b.calls} calls into the original: the port matched the original')


if __name__ == '__main__':
    main()
