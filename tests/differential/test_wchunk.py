"""The weapon chunks (docs/objects.md, "Weapon chunks"), against the original x86: _WeaponShotInfo's init,
setDamage and setEntryAngle; WeaponFireChunk's and WeaponHitChunk's builds, pack, unpack and equalTo; the two debug
dumps; the chunks' new and delete.

    .venv/bin/python tests/differential/test_wchunk.py [rounds]

On a mission's map (Achilles, loaded on both sides as test_terrain.py loads it), with objects of every class the
chunks know (movers on a network game's roster, terrain objects, train cars, camera drones, turrets, others) made on
both sides. Each round runs a function on random images and arguments (in and out of range, angles on the
quarters' edges, NaN) on both sides and compares the image after, the answer, the asserts and Fatals (code and
text), the missile questions asked of the attacker, and each dump's file name and text. What the chunks reach of the
world is stood in for the same on both sides: the network game (MPlayer: its roster, size and server flag), the
difficulty (applyDifficultyWeapon itself on both sides at GameDifficulty 0: the damage times 0.75 for the player's
side, 1.5 for the enemy's), the component list, the object list, Mover's and Turret's isWeaponMissile, the dump's
File.

Not run: DebugWeaponFireChunk with a second chunk and no first (the original reads the first's through null:
docs/fixes.md), and the functions that read MPlayer with none (the same).
"""
import ctypes
import math
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import s32  # noqa: E402
from original import difficulty, finish  # noqa: E402
from terrain import Fail, Terrains  # noqa: E402

MPLAYER, HOME_TEAM, COMPONENTS, OBJECT_LIST = 0x007a9e2c, 0x007e4944, 0x007dd054, 0x007e3718
CHUNK_MSG, EXCEPTION_MSG = 0x007dd100, 0x0080bb04
FATAL, ASSERT = 0x00644180, 0x00644250
TURRET_MISSILE, FIND_PART, MOVER_MISSILE = 0x0069e6b0, 0x0068e720, 0x0068c1a0
CFLTCVT_INIT = 0x0075f92b  # the runtime's float conversions (sprintf's %f), which its startup (_fpmath) sets up
FILE_NEW, FILE_CTOR, FILE_WRITE_STRING, FILE_DTOR, FILE_DELETE = 0x006453a0, 0x00645400, 0x006466b0, 0x00645450, \
    0x006453d0
SHOT_INIT, SHOT_DAMAGE, SHOT_ANGLE = 0x00661be0, 0x00661d80, 0x00661dd0
FIRE_NEW, FIRE_DELETE, FIRE_DEBUG, FIRE_INIT = 0x00661e80, 0x00661eb0, 0x00661ee0, 0x00671960
FIRE_OPS = {1: (0x00662ca0, 7), 2: (0x00662e60, 3), 3: (0x00662f00, 4), 4: (0x00663000, 4), 5: (0x006630e0, 6),
            6: (0x00663140, 0), 7: (0x00663230, 0), 8: (0x00663400, 0)}
HIT_NEW, HIT_DELETE, HIT_DEBUG = 0x00663d50, 0x00663d80, 0x00663550
STATUS_DEBUG = 0x006848a0  # DebugStatusChunk(mover, chunk1, chunk2)
HIT_OPS = {1: (0x00663db0, 5), 2: (0x00663e80, 1), 3: (0x00663ef0, 2), 4: (0x00663fd0, 2), 5: (0x00664090, 0),
           6: (0x006641e0, 0), 7: (0x006642a0, 0), 8: (0x00664490, 0)}

I32, U32, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_char_p
PU32, PI32 = ctypes.POINTER(U32), ctypes.POINTER(I32)
SIGNATURES = {
    'probe_wc_hooks': ([S], None), 'probe_wc_world': ([I32, I32, I32, I32], None),
    'probe_wc_object': ([I32, I32, I32, I32, I32, S, I32], P), 'probe_wc_roster': ([ctypes.POINTER(P), I32], None),
    'probe_wc_clear': ([], None), 'probe_wc_list': ([ctypes.POINTER(P), I32], None),
    'probe_wc_mover_roster': ([I32, P], None), 'probe_wc_shot': ([I32, ctypes.c_char_p, P, PU32], None),
    'probe_wc_fire': ([I32, ctypes.c_char_p, P, PU32, ctypes.c_char_p], I32),
    'probe_wc_hit': ([I32, ctypes.c_char_p, P, PU32, ctypes.c_char_p], I32),
    'probe_wc_debug_fire': ([ctypes.c_char_p, ctypes.c_char_p, P], None),
    'probe_wc_debug_hit': ([ctypes.c_char_p, ctypes.c_char_p], None),
    'probe_wc_debug_status': ([ctypes.c_char_p, ctypes.c_char_p, P], None),
    'probe_wc_take': ([ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, PI32, PI32], I32),
    'probe_wc_new_delete': ([I32], U32),
}
MOVERS, TERRAIN, TRAIN, DRONE, TURRET = (2, 3, 4, 8), (0x10, 0x15, 0x18, 0x1b, 0x1f), 0x1d, 0x1c, 0x1e
# A shot's float fields in its image; a fire chunk's has none; a hit chunk's damage.
SHOT_FLOATS, HIT_FLOATS = (8, 0x10), (0x14,)


def fbits(f):
    return struct.unpack('<I', struct.pack('<f', f))[0]


def same(a, b, floats):
    """Two images alike: every byte, or a float field NaN on both sides."""
    if a == b:
        return True
    for k in range(len(a)):
        if a[k] != b[k] and not any(off <= k < off + 4 for off in floats):
            return False
    for off in floats:
        x, y = struct.unpack_from('<f', a, off)[0], struct.unpack_from('<f', b, off)[0]
        if a[off:off + 4] != b[off:off + 4] and not (math.isnan(x) and math.isnan(y)):
            return False
    return True


def texts_alike(a, b):
    """Two dumps alike: every line, a target point's numbers within a tolerance (the ground's height is the
    original's x87 result printed unrounded, the port's a float)."""
    if a == b:
        return True
    if a is None or b is None:
        return False
    la, lb = a.split('\n'), b.split('\n')
    if len(la) != len(lb):
        return False
    for x, y in zip(la, lb):
        if x == y:
            continue
        if not (x.startswith('target point = (') and y.startswith('target point = (')):
            return False
        nx = [float(v) for v in x[16:].rstrip(')').split(',')]
        ny = [float(v) for v in y[16:].rstrip(')').split(',')]
        if any(abs(p - q) > 1e-5 * max(1.0, abs(p)) for p, q in zip(nx, ny)):
            return False
    return True


class Chunks(Terrains):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        p.probe_wc_hooks(str(self.folder).encode())
        self.objects = []  # (original address, port pointer, class, part, info)
        self.o2p = {0: None}
        self.orig_asserts, self.orig_calls = [], []
        self.orig_file = [None, None]
        # The world on the original's side.
        self.mplayer = o.alloc(0x400)
        o.write(self.mplayer, bytes(0x400))
        self.home = o.alloc(0x10)
        o.write(self.home, bytes(0x10))
        o.u32(HOME_TEAM, self.home)
        components = o.alloc(0x84 * 400)
        for i in range(400):
            o.u32(components + 0x84 * i + 8, 10 if i % 3 == 0 else 9 if i % 3 == 1 else 5)
        o.u32(COMPONENTS, components)
        self.objq = o.alloc(8)
        self.node = o.alloc(0x18)
        o.write(self.node, b'DEFAULT\0' + bytes(0x10))
        o.u32(self.objq, self.node)
        o.u32(self.objq + 4, self.node)
        o.u32(OBJECT_LIST, self.objq)
        # applyDifficultyWeapon(damage, isPlayer) on both sides: GameDifficulty 0, the damage times 0.75 for the
        # player's side, else 1.5 (then cut to quarters, 0 to 255).
        difficulty(o, self.probe, 0, (75, 75), (150, 150))
        o.stubs[ASSERT] = (self.orig_assert, 0)  # Terrains' stub replaced, not hooked twice
        o.stubs[FATAL] = (lambda o: self.orig_asserts.append(f'F {o.arg(0):08X} - {self.text(o.arg(1))}'), 0)
        o.stub_function(TURRET_MISSILE, self.turret_missile)
        self.vtable = o.alloc(0x400)
        o.stub_import(self.vtable + 0x174, lambda o: o.r32(o.ecx + 0x34))
        o.u32(self.vtable + 0x2d4, MOVER_MISSILE)
        self.info = {}  # original address -> (missile seed)
        self.seen = {}  # how often each dump line and the asserts came
        self.call(CFLTCVT_INIT)

    def orig_assert(self, o):
        if o.arg(0) == 0:
            self.orig_asserts.append(f'A {o.arg(1):08X} - {self.text(o.arg(2))}')
        return 0

    def turret_missile(self, o):
        self.orig_calls.append(-1)
        return self.info[o.ecx] & 1

    def find_part(self, o):
        part = s32(o.arg(0))
        for a, _, _, pid, _ in self.objects:
            if pid == part:
                return a
        return 0

    def file_stubs(self):
        """The dump's File, stood in for (after the map is loaded: the map's own files are real)."""
        o = self.o
        vt = o.alloc(0x40)
        o.stub_import(vt + 8, lambda o: self.orig_file.__setitem__(0, self.text(o.arg(0))), 4)
        o.stub_import(vt + 0xc, lambda o: 0)

        def ctor(o):
            o.u32(o.ecx, vt)
            return o.ecx
        o.stub_function(FILE_NEW, lambda o: o.alloc(0x4c))
        o.stub_function(FILE_CTOR, ctor)
        o.stub_function(FILE_WRITE_STRING, lambda o: self.orig_file.__setitem__(1, self.text(o.arg(0))), 4)
        o.stub_function(FILE_DTOR, lambda o: 0)
        o.stub_function(FILE_DELETE, lambda o: 0)

    # The world.
    def world(self, multi, server, movers, home):
        o = self.o
        o.u32(MPLAYER, self.mplayer if multi else 0)
        o.u32(self.mplayer + 0x2c, movers)
        o.u32(self.mplayer + 0x2e8, server)
        o.u32(self.home + 8, home & 0xffffffff)
        self.probe.probe_wc_world(multi, server, movers, home)

    def make_objects(self, rng):
        o, p = self.o, self.probe
        roster_o, roster_p = [], []
        specs = []
        for k in range(10):
            specs.append((rng.choice(MOVERS), 0x200 + k))
        for k in range(16):
            specs.append((rng.choice(TERRAIN + (TURRET,)), 0x1000 + rng.randrange(0, 0xc80 * 60)))
        for k in range(6):
            specs.append((TRAIN, 0x7d000 + rng.randrange(0, 0x7f) * 100 + rng.randrange(0, 100)))
        for k in range(3):
            specs.append((DRONE, 0x802c8 + rng.randrange(0, 0x100)))
        for k in range(3):
            specs.append((rng.choice((9, 10, 0x11)), rng.randrange(0, 0x90000)))
        names = [b'Atlas', b'Bushwacker', b'', b'Hollander II', b'Uller', b'Vulture']
        for cls, part in specs:
            rost = len(roster_o) if cls in MOVERS else rng.randrange(0, 32)
            first, seed, name, align = rng.randrange(0, 0x20), rng.randrange(0, 1000), rng.choice(names), \
                rng.randrange(-1, 3)
            a = o.alloc(0x200)
            o.write(a, bytes(0x200))
            o.u32(a, self.vtable)
            o.u32(a + 4, cls)
            o.u32(a + 0xc, part & 0xffffffff)
            o.u32(a + 0x34, align & 0xffffffff)
            o.u32(a + 0xc4, self.cstr(name.decode()))
            o.write(a + 0x118, bytes([first, 0x40 - first]))  # numOther, numWeapons: the 0x40 items
            inv = o.alloc(0x1c * 0x40)
            o.write(inv, b''.join(bytes([(i * 7 + seed) & 0xff]) + bytes(0x1b) for i in range(0x40)))
            o.u32(a + 0x114, inv)
            o.u32(a + 0x1dc, rost)
            c = p.probe_wc_object(cls, part, align, rost, first, name, seed)
            self.info[a] = seed
            self.objects.append((a, c, cls, part, rost))
            self.o2p[a] = c
            if cls in MOVERS:
                roster_o.append(a)
                roster_p.append(c)
        for i, a in enumerate(roster_o):
            o.u32(self.mplayer + 0x64 + 4 * i, a)
        others = [(a, c) for a, c, cls, _, _ in self.objects if cls not in MOVERS]
        for (a, _), (b, _) in zip(others, others[1:]):
            o.u32(a + 0x10, b)
        o.u32(self.node + 0xc, others[0][0] if others else 0)
        p.probe_wc_list((P * len(others))(*[c for _, c in others]), len(others))
        for a, c, cls, part, _ in self.objects:
            if cls in MOVERS:
                o.u32(0x007dfec0 + 4 * (part - 0x200), a)
                p.probe_wc_mover_roster(part - 0x200, c)
        arr = (P * len(roster_p))(*roster_p)
        p.probe_wc_roster(arr, len(roster_p))
        return len(roster_o)

    # What each side reported.
    def take(self, what):
        p = self.probe
        a, n, t = ctypes.create_string_buffer(0x4000), ctypes.create_string_buffer(64), \
            ctypes.create_string_buffer(0x2000)
        calls, num = (I32 * 64)(), I32()
        exc = p.probe_wc_take(a, n, t, calls, ctypes.byref(num))
        port_asserts = []
        for line in a.value.decode('latin1').splitlines():
            flags, _, text = line.partition(' ')
            port_asserts.append(f'{"A" if flags == "68" else "F"} {text}')
        self.check(f'{what}: asserts', self.orig_asserts, port_asserts)
        self.check(f'{what}: missile questions', self.orig_calls, list(calls[:num.value]))
        orig_name, orig_text = self.orig_file
        port_name, port_text = n.value.decode('latin1') or None, t.value.decode('latin1') if n.value else None
        self.check(f'{what}: the dump\'s file', orig_name, port_name)
        if not texts_alike(orig_text, port_text):
            raise Fail(f'{what}: the dump\'s text:\n--- original\n{orig_text}\n--- port\n{port_text}')
        if orig_name is not None:
            self.check(f'{what}: ExceptionGameMsg is the dump', CHUNK_MSG, self.o.r32(EXCEPTION_MSG))
            self.check(f'{what}: ExceptionGameMsg is the dump (port)', 1, exc)
            self.check(f'{what}: ChunkDebugMsg', orig_text, self.text(CHUNK_MSG))
        for key in ('There are', 'bodyState', 'target = NONE', 'mover = ???', 'target point = (', 'target point\n', 'target = ???', 'target = objClass',
                    'attacker = objClass', 'CHUNK2'):
            self.seen[key] = self.seen.get(key, 0) + (orig_text or '').count(key)
        self.seen['asserts'] = self.seen.get('asserts', 0) + len(self.orig_asserts)
        self.orig_asserts, self.orig_calls, self.orig_file = [], [], [None, None]
        return orig_name is not None

    # Random values.
    def angle(self, rng):
        r = rng.random()
        if r < 0.3:
            return rng.choice((-180.0, -135.0, -90.0, -45.0, 0.0, 45.0, 90.0, 135.0, 180.0,
                               math.nextafter(-135.0, 0), math.nextafter(-45.0, -90), math.nextafter(45.0, 90),
                               math.nextafter(135.0, 0), -0.0))
        if r < 0.33:
            return float('nan')
        return rng.uniform(-200, 200)

    def damage(self, rng, quarter=False):
        r = rng.random()
        if quarter or r < 0.3:
            return rng.randrange(0, 1024) / 4
        if r < 0.33:
            return float('nan')
        if r < 0.4:
            return rng.uniform(-20, 0)
        return rng.uniform(0, 300)

    def obj(self, rng, classes=None):
        pool = [x for x in self.objects if classes is None or x[2] in classes]
        return rng.choice(pool)

    def ocall(self, addr, ecx, args):
        try:
            return self.call(addr, ecx=ecx, args=tuple(a & 0xffffffff for a in args))
        except Exception as e:
            from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP
            eip, esp = self.o.uc.reg_read(UC_X86_REG_EIP), self.o.uc.reg_read(UC_X86_REG_ESP)
            raise Fail(f'the original at {addr:#x} (args {[hex(a) for a in args]}): {e} at eip {eip:#x}, '
                       f'[esp] {self.o.r32(esp):#x}')

    # The shot's details.
    def shots(self, rng, rounds):
        o, p = self.o, self.probe
        img_o = o.alloc(0x14)
        for r in range(rounds):
            multi = rng.random() < 0.4
            self.world(int(multi), int(multi and rng.random() < 0.7), 32, rng.randrange(-1, 3))
            img = bytes(rng.randrange(256) for _ in range(0x14))
            op = rng.choice((0, 0, 1, 2))
            att = self.obj(rng) if rng.random() < 0.85 else (0, None, 0, 0, 0)
            if op == 0:
                args = [rng.randrange(-5, 400), fbits(self.damage(rng)), rng.randrange(-2, 12), fbits(self.angle(rng))]
                o.write(img_o, img)
                self.ocall(SHOT_INIT, img_o, [att[0]] + args)
            else:
                args = [fbits(self.damage(rng) if op == 1 else self.angle(rng))]
                o.write(img_o, img)
                self.ocall(SHOT_DAMAGE if op == 1 else SHOT_ANGLE, img_o, args)
            port = bytearray(img)
            buf = ctypes.create_string_buffer(bytes(port), 0x14)
            p.probe_wc_shot(op, buf, att[1], (U32 * 4)(*args, *[0] * (4 - len(args))))
            a, c = o.read(img_o, 0x14), buf.raw[:0x14]
            # The attacker field holds each side's own pointer: the original's address, compared by object.
            if op == 0:
                self.check(f'shot {r}: attacker', att[0], o.r32(img_o))
                a, c = a[4:], c[4:]
                floats = tuple(f - 4 for f in SHOT_FLOATS)
            else:
                a, c = a[4:], c[4:]
                floats = tuple(f - 4 for f in SHOT_FLOATS)
            if not same(a, c, floats):
                raise Fail(f'shot {r} op {op} args {args}: original {a.hex()}, port {c.hex()}')
            self.take(f'shot {r} op {op}')
        return rounds

    # The fire chunks.
    def fire_image(self, rng, valid):
        b = bytearray(rng.randrange(256) for _ in range(0x28))
        if b[0] == 0:  # a mover's roster index (5 bits in play: the original reads its roster unguarded)
            struct.pack_into('<i', b, 4, rng.randrange(0, 32))
        if valid:
            b[0] = rng.randrange(0, 4)
            struct.pack_into('<i', b, 4, rng.randrange(0, 32))
            b[0x10] = rng.randrange(0, 8)
            struct.pack_into('<i', b, 0x18, rng.randrange(0, 2))
            for off in (0x1c, 0x1d, 0x1e, 0x1f):
                b[off] = rng.randrange(0, 4 if off == 0x1c else 16)
            b[0x20] = rng.randrange(-1, 12) & 0xff
            b[0x16] = rng.randrange(0, 32)
            # A terrain or train target's id as its fields say.
            if b[0] == 1:
                blk, vtx, item = rng.randrange(0, 60), rng.randrange(0, 400), rng.randrange(0, 8)
                struct.pack_into('<iii', b, 4, 0x1000 + (blk * 400 + vtx) * 8 + item, blk, vtx)
                b[0x10] = item
                if rng.random() < 0.5:  # a real object's, or (half the time) another item in its tile
                    x = self.obj(rng, TERRAIN + (TURRET,))
                    rest = x[3] - 0x1000
                    item = rest % 8 if rng.random() < 0.5 else rng.randrange(0, 8)
                    struct.pack_into('<iii', b, 4, x[3] - rest % 8 + item, rest // 0xc80, (rest % 0xc80) // 8)
                    b[0x10] = item
            if b[0] == 2:
                x = self.obj(rng, (TRAIN, DRONE))
                struct.pack_into('<i', b, 4, x[3])
            if b[0] == 3:
                struct.pack_into('<HH', b, 0x12, rng.randrange(0, 240), rng.randrange(0, 240))
        return bytes(b)

    def fire(self, rng, rounds):
        o, p = self.o, self.probe
        img_o, other_o = o.alloc(0x28), o.alloc(0x28)
        dumps = 0
        for r in range(rounds):
            self.world(1, int(rng.random() < 0.5), self.movers, rng.randrange(-1, 3))
            op = rng.choice((0, 1, 1, 2, 3, 4, 5, 6, 6, 7, 7, 8, 8))
            img = self.fire_image(rng, op in (6, 7, 8) and rng.random() < 0.8)
            other = img
            target = self.obj(rng)
            args = []
            if op == 1:
                target = self.obj(rng, MOVERS)
                args = [rng.randrange(0, 0x24), rng.randrange(0, 2), fbits(self.angle(rng)), rng.randrange(-1, 17),
                        rng.randrange(-1, 17), rng.randrange(-1, 17), rng.randrange(-2, 13)]
                if rng.random() < 0.6:
                    args[0], args[3], args[4], args[5] = args[0] % 32, args[3] % 16, args[4] % 16, args[5] % 16
                    args[6] = min(max(args[6], -1), 11)
            elif op == 2:
                target = self.obj(rng, TERRAIN + (TURRET,))
                args = [rng.randrange(0, 32), rng.randrange(0, 2), rng.randrange(0, 16)]
            elif op in (3, 4):
                target = self.obj(rng, (TRAIN,) if op == 3 else (DRONE,))
                args = [rng.randrange(0, 32), rng.randrange(0, 2), fbits(self.angle(rng)), rng.randrange(0, 16)]
            elif op == 5:
                h = 0.5 * self.meters_side
                args = [fbits(rng.uniform(-h, h)), fbits(rng.uniform(-h, h)), fbits(rng.uniform(-50, 300)),
                        rng.randrange(0, 32), rng.randrange(0, 2), rng.randrange(0, 16)]
            elif op in (6, 7):
                target = self.obj(rng, MOVERS + (TURRET,) if rng.random() < 0.8 else None)
            elif op == 8:
                other = bytearray(img)
                if rng.random() < 0.6:
                    k = rng.randrange(0, 0x28)
                    other[k] ^= 1 << rng.randrange(8)
                if other[0] == 0:
                    other[4:8] = bytes([other[4] & 0x1f, 0, 0, 0])
                other = bytes(other)
            o.write(img_o, img)
            o.write(other_o, other)
            if op == 0:
                ra = self.ocall(FIRE_INIT, img_o, [])
            else:
                addr, _ = FIRE_OPS[op]
                lead = [target[0]] if op in (1, 2, 3, 4, 6, 7) else []
                ra = self.ocall(addr, img_o, (lead + args) if op != 8 else [other_o])
            buf = ctypes.create_string_buffer(img, 0x28)
            rc = p.probe_wc_fire(op, buf, target[1], (U32 * 8)(*args, *[0] * (8 - len(args))), other)
            a, c = o.read(img_o, 0x28), buf.raw[:0x28]
            if not same(a, c, ()):
                raise Fail(f'fire {r} op {op} args {args}: original {a.hex()}, port {c.hex()}')
            if op == 8:
                self.check(f'fire {r}: equalTo', ra, rc)
            dumps += self.take(f'fire {r} op {op}')
        return rounds, dumps

    # The hit chunks.
    def hit_image(self, rng, valid):
        b = bytearray(rng.randrange(256) for _ in range(0x24))
        if b[0] == 0:  # a mover's roster index (5 bits in play: the original reads its roster unguarded)
            struct.pack_into('<i', b, 4, rng.randrange(0, 32))
        if valid:
            b[0] = rng.randrange(0, 3)
            struct.pack_into('<i', b, 4, rng.randrange(0, 32))
            b[0x11] = rng.randrange(-7, 1) & 0xff
            struct.pack_into('<f', b, 0x14, rng.randrange(0, 1024) / 4)
            b[0x18] = rng.randrange(-1, 12) & 0xff
            b[0x19] = rng.randrange(0, 4)
            struct.pack_into('<i', b, 0x1c, rng.randrange(0, 2))
            if b[0] == 1:
                blk, vtx, item = rng.randrange(0, 60), rng.randrange(0, 400), rng.randrange(0, 8)
                struct.pack_into('<iii', b, 4, 0x1000 + (blk * 400 + vtx) * 8 + item, blk, vtx)
                b[0x10] = item
            if b[0] == 2:
                x = self.obj(rng, (TRAIN, DRONE))
                struct.pack_into('<i', b, 4, x[3])
                rest = x[3] - 0x7d000
                struct.pack_into('<ii', b, 8, *((0x80, x[3] - 0x802c8) if x[2] == DRONE else (rest // 100, rest % 100)))
        return bytes(b)

    def hit(self, rng, rounds):
        o, p = self.o, self.probe
        img_o, other_o = o.alloc(0x24), o.alloc(0x24)
        dumps = 0
        for r in range(rounds):
            self.world(1, int(rng.random() < 0.5), self.movers, rng.randrange(-1, 3))
            op = rng.choice((1, 2, 3, 4, 5, 5, 5, 6, 6, 7, 7, 7, 8, 8))
            img = self.hit_image(rng, op in (6, 8) and rng.random() < 0.85)
            other = img
            target = self.obj(rng)
            args = []
            if op == 1:
                target = self.obj(rng, MOVERS)
                args = [rng.randrange(-7, 1), fbits(self.damage(rng, quarter=True)), rng.randrange(-1, 12),
                        fbits(self.angle(rng)), rng.randrange(0, 2)]
            elif op == 2:
                target = self.obj(rng, TERRAIN + (TURRET,))
                args = [fbits(self.damage(rng))]
            elif op in (3, 4):
                target = self.obj(rng, (TRAIN,) if op == 3 else (DRONE,))
                args = [fbits(self.damage(rng)), fbits(self.angle(rng))]
            elif op == 5:
                other = struct.pack('<iifif', 0, rng.choice((-3, 0, 1, 2, 3, 6, 7, 299)),
                                    self.damage(rng, quarter=rng.random() < 0.9), rng.randrange(-1, 12),
                                    self.angle(rng))
                args = [rng.randrange(0, 2)]
            elif op == 7:
                img = bytearray(img)
                d = rng.getrandbits(32)
                if rng.random() < 0.8:  # a word the original's pack makes
                    d = (d & ~3) | rng.randrange(0, 3)
                    if d & 3 == 0:
                        d = (d & ~(0x1f << 12)) | (rng.randrange(0, self.movers) << 12)
                        d = (d & ~(7 << 17)) | (rng.randrange(0, 8) << 17)
                        d = (d & ~(0xf << 20)) | (rng.randrange(1, 14) << 20)
                    if d & 3 == 1:
                        d &= 0x3fffffff
                struct.pack_into('<I', img, 0x20, d)
                img = bytes(img)
            elif op == 8:
                other = bytearray(img)
                if rng.random() < 0.6:
                    k = rng.randrange(0, 0x24)
                    other[k] ^= 1 << rng.randrange(8)
                if other[0] == 0:
                    other[4:8] = bytes([other[4] & 0x1f, 0, 0, 0])
                other = bytes(other)
            o.write(img_o, img)
            o.write(other_o, other)
            addr, _ = HIT_OPS[op]
            if op in (1, 2, 3, 4):
                ra = self.ocall(addr, img_o, [target[0]] + args)
            elif op == 5:
                ra = self.ocall(addr, img_o, [target[0], other_o] + args)
            elif op == 8:
                ra = self.ocall(addr, img_o, [other_o])
            else:
                ra = self.ocall(addr, img_o, [])
            buf, obuf = ctypes.create_string_buffer(img, 0x24), ctypes.create_string_buffer(other, 0x24)
            rc = p.probe_wc_hit(op, buf, target[1], (U32 * 8)(*args, *[0] * (8 - len(args))), obuf)
            a, c = o.read(img_o, 0x24), buf.raw[:0x24]
            if not same(a, c, HIT_FLOATS):
                raise Fail(f'hit {r} op {op} args {args}: original {a.hex()}, port {c.hex()}')
            if op == 5:
                self.check(f'hit {r}: the shot\'s masterId after build', o.read(other_o + 4, 4), obuf.raw[4:8])
            if op == 8:
                self.check(f'hit {r}: equalTo', ra, rc)
            dumps += self.take(f'hit {r} op {op}')
        return rounds, dumps

    def status_image(self, rng, id_kind=None):
        """A status chunk's 0x2c bytes as the original lays them out (+4 to +0x28), the target by its kind: 0 none, 1 a
        roster mover, 2 and 3 an object by part id, 4 a cell, and a kind past them."""
        b = bytearray(rng.randrange(256) for _ in range(0x2c))
        kind = rng.choice((0, 1, 1, 2, 2, 2, 3, 3, 4, 4, 5, rng.randrange(0, 256)))
        b[8] = kind
        id_kind = kind if id_kind is None else id_kind  # (the second chunk's target is found by the first's kind)
        struct.pack_into('<i', b, 4, rng.randrange(-3, 40))
        b[0x18] = rng.randrange(0, 8) if rng.random() < 0.8 else rng.randrange(0, 256)
        for off in (0x20, 0x24):
            struct.pack_into('<i', b, off, rng.choice((0, 0, 1, rng.randrange(-5, 5))))
        if id_kind == 1:
            struct.pack_into('<i', b, 0xc, rng.randrange(0, 32))
        elif id_kind in (2, 3):
            x = self.obj(rng, TERRAIN + (TURRET, TRAIN, DRONE) if rng.random() < 0.8 else MOVERS)
            part = x[3] if rng.random() < 0.75 else x[3] + rng.randrange(-9, 9)
            struct.pack_into('<i', b, 0xc, part)
            if rng.random() < 0.5:
                b[0x18] = (part - 0x1000) % 8  # (the item the tile listing counts back from)
        elif kind == 4:
            struct.pack_into('<hh', b, 0x1a, rng.randrange(-5, 240), rng.randrange(-5, 240))
        return bytes(b)

    # The dumps, called on their own (either chunk none, any attacker).
    def dumps(self, rng, rounds):
        o, p = self.o, self.probe
        f1, f2, h1, h2 = o.alloc(0x28), o.alloc(0x28), o.alloc(0x24), o.alloc(0x24)
        s1, s2 = o.alloc(0x2c), o.alloc(0x2c)
        for r in range(rounds):
            self.world(1, 0, self.movers, 0)
            if r % 3 == 2:
                one = self.status_image(rng) if rng.random() < 0.9 else None
                two = self.status_image(rng, one[8]) if one is not None and rng.random() < 0.8 else None
                mover = self.obj(rng, MOVERS) if rng.random() < 0.7 else (0, None)
                o.write(s1, one or bytes(0x2c))
                o.write(s2, two or bytes(0x2c))
                self.ocall(STATUS_DEBUG, 0, [mover[0], s1 if one else 0, s2 if two else 0])
                p.probe_wc_debug_status(one, two, mover[1])
            elif r % 3 == 0:
                one = self.fire_image(rng, rng.random() < 0.9) if rng.random() < 0.9 else None
                two = self.fire_image(rng, rng.random() < 0.9) if one is not None and rng.random() < 0.6 else None
                att = self.obj(rng) if rng.random() < 0.8 else (0, None)
                o.write(f1, one or bytes(0x28))
                o.write(f2, two or bytes(0x28))
                self.ocall(FIRE_DEBUG, 0, [f1 if one else 0, f2 if two else 0, att[0]])
                p.probe_wc_debug_fire(one, two, att[1])
            else:
                one = self.hit_image(rng, rng.random() < 0.9) if rng.random() < 0.8 else None
                two = self.hit_image(rng, rng.random() < 0.9) if rng.random() < 0.7 else None
                if one is not None and rng.random() < 0.2:
                    one = bytes([3]) + one[1:]  # a target point
                o.write(h1, one or bytes(0x24))
                o.write(h2, two or bytes(0x24))
                self.ocall(HIT_DEBUG, 0, [h1 if one else 0, h2 if two else 0])
                p.probe_wc_debug_hit(one, two)
            if not self.take(f'dump {r}'):
                raise Fail(f'dump {r}: no file written')
        return rounds

    def news(self):
        """Each chunk's new and delete: a block of the original's size from systemHeap and back."""
        o, p = self.o, self.probe
        for which, (new, delete, size) in enumerate(((FIRE_NEW, FIRE_DELETE, 0x28), (HIT_NEW, HIT_DELETE, 0x24))):
            before = self.system_heap_fields()
            a = self.call(new, args=(size,))
            if a == 0:
                raise Fail(f'chunk {which}: the original\'s new gave none')
            self.call(delete, args=(a,))
            self.check(f'chunk {which}: the original\'s systemHeap after new and delete', before,
                       self.system_heap_fields())
            if p.probe_wc_new_delete(which) == 0:
                raise Fail(f'chunk {which}: the port\'s new took no systemHeap block')
        return 2


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 2000
    rng = random.Random(5602)
    b = Chunks()
    try:
        name = 'Achilles'
        if b.load(name) != 0:
            raise Fail(f'{name}: the map did not load')
        b.meters_side = struct.unpack('<f', b.o.read(0x00809f40, 4))[0]
        b.file_stubs()
        b.movers = b.make_objects(rng)
        news = b.news()
        shots = b.shots(rng, rounds)
        fires, fdumps = b.fire(rng, rounds)
        hits, hdumps = b.hit(rng, rounds)
        dumps = b.dumps(rng, max(20, rounds // 10))
    except Fail as e:
        finish(False, f'FAIL: {e}')
    finish(True, f'ok: {news} chunk news and deletes, {shots} shots, {fires} fire chunk calls ({fdumps} dumped), '
                 f'{hits} hit chunk calls ({hdumps} dumped), {dumps} dumps on {name} '
                 f'({", ".join(f"{k.strip()!r} {v}" for k, v in b.seen.items())}): as the original')


if __name__ == '__main__':
    main()
