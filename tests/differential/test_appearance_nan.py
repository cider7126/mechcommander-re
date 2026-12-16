"""NaN answers drawn against the original (test_appearance_render.py's way, docs/appearance.md, "Drawing"): every
kind of appearance, a few ids each, with one of its object's answers sometimes NaN (where it is on screen, its
facing, its damage, a pop-up's bar values, a mech's torso and arm turns and its place). The original's compares take
a NaN as below or equal (C0 and C3 set) at each site: the bounds' edges, the facing's -1 and 1 clamps and its sign,
the rotations' -180 and 0 wraps, the health bars, a building's tile and shape edges, the jump's direction.

    .venv/bin/python tests/differential/test_appearance_nan.py
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from test_appearance_render import run  # noqa: E402

# One kind to a run (the render test's draw list and objects are one kind's).
KINDS = (2, 7, 1, 8, 9, 6, 5)

if __name__ == '__main__':
    if len(sys.argv) > 1:
        k = int(sys.argv[1])
        # Every mech (few jump in a frame), every seventh of the others.
        step = 1 if k == 1 else 7
        run(lambda ids: ids[::step], per_type=3, count=12, heaps_every=6, seed=4803 + k, kinds=(k,), nan=0.2)
    failed = 0
    for k in KINDS:
        out = subprocess.run([sys.executable, __file__, str(k)], capture_output=True, text=True)
        print(out.stdout.strip().splitlines()[-1] if out.stdout.strip() else out.stderr[-2000:])
        failed |= out.returncode != 0
    sys.exit(1 if failed else 0)
