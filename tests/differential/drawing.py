"""The camera and the terrain's drawing on both sides (docs/camera.md, docs/terrain.md "Drawing"), for test_camera.py
and test_terrain_draw.py: terrain.py's maps, with a camera, the map's first window, a 640 by 480 screen, the draw
list, and the game world's parts the drawing reads stood in for on both sides the same (the scenario's
AlwaysRevealed and GodMode, the home team, the doors of GlobalMoveMap, the palette's fade tables).

The original's draw list is stood in for: its groups opened and its elements added are recorded (the elements' bytes
as made), and compared with the port's list, which runs. Camera::render's terrain part is done as it does it
(TerrainWindow::render through Terrain::render, then drawLines with drawTerrainGrid); the objects over the terrain
are MC1-44's.
"""
import ctypes
import math
import struct

from original import STACK_TOP  # noqa: E402
from terrain import F, I32, P, U32, VISUAL_RANGE, Fail, Terrains, bits, f32, s32

# Camera.cpp and Terrain.cpp.
CAM_INIT0, CAM_SET_POSITION, CAM_SCROLL, CAM_UPDATE = 0x006b0840, 0x006afd90, 0x006afd10, 0x006aeb80
CAM_VERTEX_PROJECT, CAM_INVERSE, CAM_SCALE_TABLE = 0x006afc80, 0x006ae7d0, 0x006adef0
TER_NEW_WINDOW, TER_PROJECT, TER_RENDER, TER_DRAW_LINES = 0x0073bfa0, 0x0073c0c0, 0x0073c230, 0x0073c310
TW_UPDATE, TW_SCREEN_POS, TW_SHOWS = 0x0073c940, 0x0073c820, 0x0073c8c0
# The draw list's, stood in for.
ELEMENT_NEW, LIST_ADD, OPEN_GROUP_AT = 0x006b1930, 0x006b15b0, 0x006b1850
# Globals.
EYE, CAMERA_LIST, SCALE_TABLE = 0x007f0918, 0x007f0948, 0x007f091c
GLOBAL_PANE, ELEMENT_LIST, APPLICATION, GAME_PALETTE = 0x007f09c8, 0x007f094c, 0x007aae80, 0x007f09a8
HOME_TEAM, IS_TEAM, SCENARIO, GLOBAL_MOVE_MAP = 0x007e4944, 0x007e4940, 0x00809404, 0x00807fdc
DRAW_GRID, FORCE_ALWAYS, FORCE_REDRAW, NUM_FACES = 0x00809f68, 0x00809f6c, 0x007a33f8, 0x0080a40c
TURN, GAME_PAUSED, USED_BLOCKS = 0x007f09c0, 0x007ab160, 0x00809498
FRAME_LENGTH = 0x00794730

WIDTH, HEIGHT = 640, 480
WINDOW_AT, BEFORE = 0x80101000, 0x100000
HAZE_LEVELS = 8
POOL_SIZE, MAX_ELEMENTS = 0x800000, 120000
CAMERA_POINTERS = (0x5c, 0x68, 0xb8, 0xdc)

CAM_SIGNATURES = {
    'probe_cam_setup': ([P, I32, I32, I32, I32, I32, I32], None),
    'probe_cam_world': ([I32, I32, I32, P, I32, I32, I32, I32], None),
    'probe_cam_init': ([], None), 'probe_cam_fields': ([ctypes.POINTER(U32)], None),
    'probe_cam_set': ([ctypes.POINTER(U32)], None), 'probe_cam_set_z': ([F], None), 'probe_cam_set_position': ([F, F, F], None),
    'probe_cam_scroll': ([I32, I32], None), 'probe_cam_update': ([], I32),
    'probe_cam_target': ([ctypes.POINTER(F), I32, F], None), 'probe_cam_follow': ([ctypes.POINTER(U32)], None),
    'probe_cam_change_target': ([I32], I32),
    'probe_cam_project': ([F, F, F, ctypes.POINTER(F)], None),
    'probe_cam_vertex_project': ([I32, I32, ctypes.POINTER(F)], I32),
    'probe_cam_inverse': ([F, F, ctypes.POINTER(F)], U32),
    'probe_cam_screen_pos': ([I32, I32, ctypes.POINTER(F)], I32), 'probe_cam_shows': ([F, F, F], I32), 'probe_cam_set_top_left': ([F, F], None),
    'probe_cam_scale_table': ([P, P], I32), 'probe_cam_new_window': ([], I32),
    'probe_cam_window_update': ([I32], I32), 'probe_cam_render': ([I32, I32, I32], None),
    'probe_cam_window': ([ctypes.POINTER(U32)], None), 'probe_cam_list': ([ctypes.POINTER(U32), I32], I32),
    'probe_vfx_window': ([I32, P, I32, I32], None), 'probe_vfx_pane': ([I32, I32, I32, I32, I32, I32], None),
}


def u32s(data):
    return list(struct.unpack(f'<{len(data) // 4}I', data))


class Drawing(Terrains):
    def __init__(self, rng):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in CAM_SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        # The screen: a window at the address the VFX tests use (room before it for the tiles' clipping).
        o.uc.mem_map(WINDOW_AT - 0x1000 - BEFORE, BEFORE + ((WIDTH * (HEIGHT + 2) + 0x2000 + 0xfff) & ~0xfff))
        self.pbuf = ctypes.create_string_buffer(WIDTH * HEIGHT)
        owindow, self.opane = o.alloc(20), o.alloc(20)
        o.write(owindow, struct.pack('<IiiII', WINDOW_AT, WIDTH - 1, HEIGHT - 1, 0, 0))
        o.write(self.opane, struct.pack('<Iiiii', owindow, 0, 0, WIDTH - 1, HEIGHT - 1))
        p.probe_vfx_window(0, self.pbuf, WIDTH - 1, HEIGHT - 1)
        p.probe_vfx_pane(0, 0, 0, 0, WIDTH - 1, HEIGHT - 1)
        o.u32(GLOBAL_PANE, self.opane)
        # The application's size (its vtable's +0xc and +0x10).
        app, vt = o.alloc(0x20), o.alloc(0x40)
        o.u32(app, vt)
        for slot in range(0, 0x40, 4):
            o.stub_import(vt + slot, lambda o: 0, 0)
        o.stub_import(vt + 0xc, lambda o: WIDTH, 0)
        o.stub_import(vt + 0x10, lambda o: HEIGHT, 0)
        o.u32(APPLICATION, app)
        # The palette's fade tables (getHazePalette's: +0x3c the second half's offset, +0x7c the levels, +0x94).
        fades = bytes(rng.randrange(256) for _ in range(HAZE_LEVELS * 2 * 256))
        ofades, pal = o.alloc(len(fades)), o.alloc(0x100)
        o.write(ofades, fades)
        o.u32(pal + 0x3c, HAZE_LEVELS * 256)
        o.u32(pal + 0x7c, HAZE_LEVELS)
        o.u32(pal + 0x94, ofades)
        o.u32(GAME_PALETTE, pal)
        self.pfades = ctypes.create_string_buffer(fades, len(fades))
        # The game world.
        self.oscenario, self.oteams = o.alloc(0x300), [o.alloc(0x20), o.alloc(0x20)]
        o.u32(SCENARIO, self.oscenario)
        self.ogmm = o.alloc(0x40)
        o.u32(GLOBAL_MOVE_MAP, self.ogmm)
        # The draw list: groups and elements recorded.
        self.groups = []
        o.stub_function(ELEMENT_NEW, lambda o: o.alloc(max(o.arg(0), 1)))

        def add(o):
            e = o.arg(0)
            if e:
                self.groups[-1][2].append(o.read(e, 0x28))
            return 0

        def open_group(o):
            self.groups.append((o.arg(0), o.arg(1), []))
            return 0
        o.stub_function(LIST_ADD, add, 4)
        o.stub_function(OPEN_GROUP_AT, open_group, 8)
        o.u32(ELEMENT_LIST, o.alloc(0x40))
        # The port's: the pool and the list (its heap's address not the original's: the terrain's heaps follow on
        # from the original's next).
        p.probe_cam_setup(self.pfades, HAZE_LEVELS, HAZE_LEVELS * 256, WIDTH, HEIGHT, POOL_SIZE, MAX_ELEMENTS)
        self.camera = o.alloc(0x100)
        o.u32(EYE, self.camera)
        self.window = 0
        self.height_aligned = self.lines_within = 0
        self.scale_table()
        p.probe_heap_next_address(self.next_reserve)
        self.after_setup = (self.next_reserve,)

    # The world and the camera.
    def world(self, revealed=0, god=0, clan=0, doors=b'', grid=0, always=0, turn=2):
        o, p = self.o, self.probe
        o.write(self.oscenario + 0x288, bytes((revealed, god)))
        o.u32(self.oteams[0] + 8, 0xffffffff if clan else 0)
        o.u32(self.oteams[1] + 8, 0)
        o.u32(HOME_TEAM, self.oteams[0] if clan else self.oteams[1])
        o.u32(IS_TEAM, self.oteams[1])
        count = len(doors) // 0x3b
        odoors = o.alloc(max(len(doors), 1))
        o.write(odoors, doors)
        o.u32(self.ogmm + 0x20, count)
        o.u32(self.ogmm + 0x38, odoors)
        o.u32(DRAW_GRID, grid)
        o.write(FORCE_ALWAYS, bytes((always,)))
        o.u32(TURN, turn)
        p.probe_cam_world(revealed, god, clan, doors, count, grid, always, turn)
        p.probe_ter_turn(turn)

    def camera_words(self):
        words = u32s(self.o.read(self.camera, 0x100))
        for off in CAMERA_POINTERS:
            words[off // 4] = int(words[off // 4] != 0)
        words[0] = 0  # the vtable
        out = (U32 * 64)()
        self.probe.probe_cam_fields(out)
        return words, list(out)

    def compare_camera(self, what, height=False):
        a, c = self.camera_words()
        if height and a[0xc4 // 4] != c[0xc4 // 4]:
            # The height is the ground's (Terrain::getTerrainElevation, matched within 1e-5 in test_terrain.py, not
            # bit for bit): compared so, then the port given the original's, so the frames go on from the same.
            za, zc = (struct.unpack('<f', struct.pack('<I', v))[0] for v in (a[0xc4 // 4], c[0xc4 // 4]))
            self.close(f'{what}: the camera\'s height (the ground\'s)', za, zc)
            self.probe.probe_cam_set_z(za)
            self.height_aligned += 1
            a, c = self.camera_words()
        if a != c:
            k = next(i for i in range(64) if a[i] != c[i])
            raise Fail(f'{what}: the camera differs at +{4 * k:#x}: original {a[k]:#x}, port {c[k]:#x}')

    def set_camera(self, **fields):
        """The camera's fields set on both sides (floats by name: the position, the angle, the view's size)."""
        o = self.o
        words = u32s(o.read(self.camera, 0x100))
        floats = {'angle': 0x08, 'sin': 0x0c, 'cos': 0x10, 'width': 0x14, 'height': 0x18, 'half_w': 0x1c,
                  'half_h': 0x20, 'x': 0xbc, 'y': 0xc0, 'z': 0xc4}
        ints = {'mode': 0x44, 'haze': 0x4c, 'haze_inc': 0x50, 'changed': 0xac, 'active': 0xd8, 'scale': 0xe0}
        for k, v in fields.items():
            if k in floats:
                words[floats[k] // 4] = bits(v)
            else:
                words[ints[k] // 4] = v & 0xffffffff
        o.write(self.camera, struct.pack('<64I', *words))
        self.probe.probe_cam_set((U32 * 64)(*words))

    def new_camera(self, scale=100, haze=4, haze_inc=-2):
        o, p = self.o, self.probe
        o.write(self.camera, bytes(0x100))
        self.call(CAM_INIT0, ecx=self.camera)
        p.probe_cam_init()
        self.compare_camera('Camera::init')
        angle = 30.0
        self.set_camera(angle=angle, sin=f32(math.sin(math.radians(angle))), cos=f32(math.cos(math.radians(angle))),
                        width=WIDTH, height=HEIGHT, half_w=WIDTH / 2, half_h=HEIGHT / 2, mode=0, haze=haze,
                        haze_inc=haze_inc, active=1, scale=scale)

    def new_window(self, name):
        o, p = self.o, self.probe
        self.window = self.call(TER_NEW_WINDOW, ecx=self.land, args=(self.camera,))
        made = p.probe_cam_new_window()
        self.check(f'{name}: newWindow made', int(self.window != 0), made)
        o.u32(self.camera + 0xb8, self.window)
        self.compare_window(f'{name}: newWindow')

    def compare_window(self, what):
        o, r32 = self.o, self.o.r32
        w, mbm = self.window, r32(0x00809ee0)
        orig = [int(r32(w + 4) != 0), r32(w + 8)] + self.words(w + 0xc, 3) + self.words(w + 0x20, 3) + \
            self.words(w + 0x2c, 2) + [r32(mbm + 0x28), r32(mbm + 0x2c), r32(NUM_FACES), r32(FORCE_REDRAW)] + \
            self.words(0x0080a3fc, 3)
        out = (U32 * 17)()
        self.probe.probe_cam_window(out)
        self.check(f'{what}: the window, the blocks\' column and row, the faces, forceRedraw, the tile counts',
                   orig, list(out))
        self.check(f'{what}: the drawing\'s block list', o.read(USED_BLOCKS, 0x510),
                   ctypes.string_at(self.probe.probe_ter_lists(0), 0x510))
        self.compare_heaps(what)

    # The camera's own calls.
    def set_position(self, what, x, y, z):
        self.call(CAM_SET_POSITION, ecx=self.camera, args=(bits(x), bits(y), bits(z)))
        self.probe.probe_cam_set_position(x, y, z)
        self.compare_camera(f'{what}: setPosition({x!r}, {y!r}, {z!r})', True)

    def scroll(self, what, dx, dy):
        self.call(CAM_SCROLL, ecx=self.camera, args=(dx & 0xffffffff, dy & 0xffffffff))
        self.probe.probe_cam_scroll(dx, dy)
        self.compare_camera(f'{what}: scrollCamera({dx}, {dy})', True)

    def update(self, what):
        a = s32(self.call(CAM_UPDATE, ecx=self.camera))
        c = self.probe.probe_cam_update()
        self.check(f'{what}: update', a, c)
        self.compare_camera(f'{what}: after update', True)

    # The camera following a target (Camera::update 0x006aebc3 to 0x006af339, changeTarget's jump 0x006afb30): the
    # target a stand-in object with its position (+0x6c), velocity (+0xa0), frame (+0xac) and revealed flag (+0x190).
    def target(self, pos, frame, vel, revealed, frame_length):
        o = self.o
        if not hasattr(self, 'otarget'):
            self.otarget, vt = o.alloc(0x40), o.alloc(0x400)
            o.u32(self.otarget, vt)
            self.tvalues = {}

            def vector(key):
                def fn(o):
                    out = o.arg(0)
                    o.write(out, struct.pack('<3f', *self.tvalues[key]))
                    return out
                return fn

            def frame_fn(o):
                out = o.arg(0)
                o.write(out, struct.pack('<9f', *self.tvalues['frame']))
                return out
            o.stub_import(vt + 0x6c, vector('pos'), 4)
            o.stub_import(vt + 0xa0, vector('vel'), 4)
            o.stub_import(vt + 0xac, frame_fn, 4)
            o.stub_import(vt + 0x190, lambda o: self.tvalues['revealed'], 0)
        self.tvalues.update(pos=pos, vel=vel, frame=frame, revealed=revealed)
        o.u32(FRAME_LENGTH, bits(frame_length))
        arr = (F * 15)(*pos, *frame, *vel)
        self.probe.probe_cam_target(arr, revealed, frame_length)

    def follow(self, what, fields, target=True, via=None):
        """Set the camera's follow fields (offset -> int or float) on both sides, then run Camera::update (or
        changeTarget(target, jump) with via=jump) and compare the result and the camera's 0x100 bytes."""
        o = self.o
        words = u32s(o.read(self.camera, 0x100))
        for off, v in fields.items():
            words[off // 4] = bits(v) if isinstance(v, float) else v & 0xffffffff
        words[0x5c // 4] = self.otarget if target else 0
        if not hasattr(self, 'ocamvt'):  # the camera's vtable: update (+0xc) and changeTarget(object, jump) (+0x20)
            self.ocamvt = o.alloc(0x40)
            o.u32(self.ocamvt + 0xc, CAM_UPDATE)
            o.u32(self.ocamvt + 0x20, 0x006afb30)
        words[0] = self.ocamvt
        o.write(self.camera, struct.pack('<64I', *words))
        self.probe.probe_cam_follow((U32 * 64)(*words))
        o.write(STACK_TOP - 0x1000 - 0x800, bytes(0x800))  # the unwritten stack 0x6af0f6 reads: zeros (the port's FIX (A))
        if via is None:
            a = s32(self.call(CAM_UPDATE, ecx=self.camera))
            c = self.probe.probe_cam_update()
        else:
            self.call(0x006afb30, ecx=self.camera, args=(self.otarget, via))
            a, c = 0, 0
            self.probe.probe_cam_change_target(via)
        self.check(f'{what}: result', a, c)
        self.compare_camera(f'{what}: after', True)
        return words

    def project(self, what, x, y, z):
        out = self.o.alloc(16)
        self.call(TER_PROJECT, ecx=self.land, args=(self.vec(x, y, z), out, out + 8))
        port = (F * 4)()
        self.probe.probe_cam_project(x, y, z, port)
        self.check(f'{what}: projectTerrain({x!r}, {y!r}, {z!r})', list(struct.unpack('<4f', self.o.read(out, 16))),
                   list(port))

    def render(self, what, haze, grid):
        o, p = self.o, self.probe
        self.groups[:] = [(0, 1, [])]  # reset's group (depth 0, sortable)
        self.call(TER_RENDER, ecx=self.land, args=(haze & 0xffffffff, 1, self.camera))
        if grid:
            self.call(TER_DRAW_LINES, ecx=self.land)
        p.probe_cam_render(haze, 1, grid)
        a, c = o.read(WINDOW_AT, WIDTH * HEIGHT), self.pbuf.raw
        if a != c:
            k = next(i for i in range(len(a)) if a[i] != c[i])
            diff = sum(1 for i in range(len(a)) if a[i] != c[i])
            raise Fail(f'{what}: the screen differs at ({k % WIDTH}, {k // WIDTH}): original {a[k]}, port {c[k]} '
                       f'({diff} pixels)')
        self.compare_list(what)
        self.compare_window(f'{what}: after render')
        return sum(len(g[2]) for g in self.groups)

    def compare_list(self, what):
        room = 4 + 3 * 16 + 8 * (MAX_ELEMENTS + 8)
        out = (U32 * room)()
        n = self.probe.probe_cam_list(out, room)
        port = list(out)[:n]
        groups, k = port[0], 1
        self.check(f'{what}: the draw list\'s groups', len(self.groups), groups)
        elements = []
        for depth, sortable, made in self.groups:
            port_depth = struct.unpack('<f', struct.pack('<I', port[k]))[0]
            self.check(f'{what}: a group (depth, sortable, count)', [s32(depth), sortable, len(made)],
                       [int(port_depth), port[k + 1], port[k + 2]])
            k += 3
            elements += made
        for i, e in enumerate(elements):
            w = u32s(e)
            # A LineElement: +4 depth, +0xc from, +0x14 to, +0x1c color, +0x20 drawn, +0x24 table.
            orig = [w[1], w[3], w[4], w[5], w[6], w[7], w[8], int(w[9] != 0)]
            got = port[k:k + 8]
            # The corners' heights are the ground's (getTerrainElevation, within 1e-5): the ends within that, the
            # rest exact. Each end within 1e-5 of the larger of the line's two on its axis: an end near 0 still
            # carries its heights' error.
            fa = [struct.unpack('<f', struct.pack('<I', v))[0] for v in orig[:5]]
            fc = [struct.unpack('<f', struct.pack('<I', v))[0] for v in got[:5]]
            if orig[0] != got[0] or orig[5:] != got[5:]:
                raise Fail(f'{what}: line {i}: original {fa} {orig[5:]}, port {fc} {got[5:]}')
            for j in range(1, 5):
                scale = max(1.0, abs(fa[j]), abs(fa[j + 2 if j < 3 else j - 2]))
                self.close(f'{what}: line {i} end [{j}] (original {fa}, port {fc})', fa[j], fc[j],
                           rel=1e-5 * scale / max(1.0, abs(fa[j])))  # |difference| <= 1e-5 * scale
            if orig != got:
                self.lines_within += 1
            k += 8

    def screen_lookups(self, what, rng, count):
        """vertexProject, getVertexScreenPos, inverseProject and cameraShowsPosition after a frame."""
        o, p = self.o, self.probe
        blocks, vertices = s32(o.r32(0x00809f18)), s32(o.r32(0x00809f1c))
        out, port = o.alloc(16), (F * 4)()
        for _ in range(count):
            b, v = rng.randrange(-2, blocks + 2), rng.randrange(-2, vertices + 2)
            a = s32(self.call(CAM_VERTEX_PROJECT, ecx=self.camera, args=(b & 0xffffffff, v & 0xffffffff, out)))
            c = p.probe_cam_vertex_project(b, v, port)
            self.check(f'{what}: vertexProject({b}, {v})', [a] + list(struct.unpack('<2f', o.read(out, 8))),
                       [c] + list(port)[:2])
            if 0 <= b < blocks and 0 <= v < vertices:
                a = s32(self.call(TW_SCREEN_POS, ecx=self.window, args=(b, v, out)))
                c = p.probe_cam_screen_pos(b, v, port)
                self.check(f'{what}: getVertexScreenPos({b}, {v})', [a] + list(struct.unpack('<2f', o.read(out, 8))),
                           [c] + list(port)[:2])
            sx, sy = f32(rng.uniform(-40, WIDTH + 40)), f32(rng.uniform(-40, HEIGHT + 40))
            if rng.random() < 0.2:
                sx, sy = float(round(sx)), float(round(sy))
            v2 = o.alloc(8)
            o.write(v2, struct.pack('<2f', sx, sy))
            a = self.call(CAM_INVERSE, ecx=self.camera, args=(v2, out))
            c = p.probe_cam_inverse(sx, sy, port)
            orig = list(struct.unpack('<3f', o.read(out, 12)))
            for k in range(3):
                self.close(f'{what}: inverseProject({sx!r}, {sy!r}) [{k}]', orig[k], port[k], rel=1e-4)
            self.check(f'{what}: inverseProject\'s result', a, c)
            x, y, z = orig
            a = s32(self.call(TW_SHOWS, ecx=self.window, args=(self.vec(x, y, z),)))
            self.check(f'{what}: cameraShowsPosition({x!r}, {y!r})', a, p.probe_cam_shows(x, y, z))
        # the view's edges (side as a float, 0x73c8d5; the sums unrounded) and NaNs (0x73c90a, 0x73c91a)
        saved = o.read(self.window + 0x2c, 8)
        left, top = struct.unpack('<2f', saved)
        side = f32(s32(o.r32(0x00809f20)) * struct.unpack('<f', o.read(0x00809f2c, 4))[0])
        for left, top in ((left, top), (f32(side * 0.3 + 0.1234567), f32(0.1234567)),
                          (f32(side * 0.3 + 0.7654321), f32(0.7654321)), (f32(side * 0.6 + 0.3), f32(0.3))):
            self.view_edges(what, left, top, side)
        o.write(self.window + 0x2c, saved)
        p.probe_cam_set_top_left(*struct.unpack('<2f', saved))

    def view_edges(self, what, left, top, side):
        o, p = self.o, self.probe
        o.write(self.window + 0x2c, struct.pack('<2f', left, top))
        p.probe_cam_set_top_left(left, top)
        nan = float('nan')
        xs = [left, left + side, f32(left + side), nan]
        ys = [top, top - side, f32(top - side), nan]
        for x0 in list(xs):
            xs += [f32_step(f32(x0), -1), f32_step(f32(x0), 1)]
        for y0 in list(ys):
            ys += [f32_step(f32(y0), -1), f32_step(f32(y0), 1)]
        for x in {f32(v) for v in xs if v == v} | {nan}:
            for y in [f32(v) for v in ys if v == v] + [nan]:
                a = s32(self.call(TW_SHOWS, ecx=self.window, args=(self.vec(x, y, 0.0),)))
                self.check(f'{what}: cameraShowsPosition at an edge ({x!r}, {y!r})', a, p.probe_cam_shows(x, y, 0.0))

    def scale_table(self):
        """buildScaleTable from a heap of its own on both sides (the camera list's), at the same address."""
        o, p = self.o, self.probe
        from heaps import CTOR as HEAP_CTOR, INIT as HEAP_INIT
        oheap = o.alloc(0x40)
        self.call(HEAP_CTOR, ecx=oheap)
        address = self.next_reserve
        a = s32(self.call(HEAP_INIT, ecx=oheap, args=(0x10000, 0)))
        pheap = p.probe_heap_new()
        c = p.probe_heap_init(pheap, address, 0x10000, None)
        self.check('the camera heap\'s init', a, c)
        holder = o.alloc(0x20)
        o.u32(holder + 0x1c, oheap)
        o.u32(CAMERA_LIST, holder)
        o.u32(SCALE_TABLE, 0)
        a = s32(self.call(CAM_SCALE_TABLE, ecx=self.camera))
        table = ctypes.create_string_buffer(0x700)
        c = p.probe_cam_scale_table(pheap, table)
        self.check('buildScaleTable', a, c)
        self.check('the scale table', o.read(o.r32(SCALE_TABLE), 0x700), table.raw)
        self.compare_user_heap('the camera heap after buildScaleTable', oheap, pheap)
        self.heap_memory('the camera heap after buildScaleTable', oheap, pheap)


def f32_step(v, way):
    """The float next to float v, up (way 1) or down (way -1)."""
    if v != v:
        return v
    if v == 0:
        return way * struct.unpack('<f', struct.pack('<I', 1))[0]
    b = struct.unpack('<I', struct.pack('<f', v))[0]
    return struct.unpack('<f', struct.pack('<I', b + 1 if (v > 0) == (way > 0) else b - 1))[0]


TER_MARK_SEEN = 0x0073c3d0


def visual_ranges(b, rng):
    """markSeen's circle sizes by the ground's height (visualRangeTable), on both sides: a few vertices each, so
    the edges of what is seen cross the view (squares with one to three corners seen, hazed)."""
    ranges = [rng.randrange(2, 12) for _ in range(256)]
    b.o.write(VISUAL_RANGE, struct.pack('<256i', *ranges))
    ctypes.memmove(b.probe.probe_ter_visual_range(), struct.pack('<256i', *ranges), 1024)


def mark(b, rng, count):
    """markSeen round points on both sides, half anywhere on the map and half near where the camera looks: what the
    home side sees, a mix."""
    h, m = b.half(), b.mpv()
    lo_x, hi_x, lo_y, hi_y = -h, h - m * 1.01, -h + m * 1.01, h * 0.9999  # off the last row and column
    cx, cy = struct.unpack('<2f', b.o.read(b.camera + 0xbc, 8))
    facing = b.vec(0, 0, 0)
    for k in range(count):
        if k % 2:
            x, y = cx + rng.uniform(-1200, 1200), cy + rng.uniform(-1200, 1200)
            x, y = min(max(x, lo_x), hi_x), min(max(y, lo_y), hi_y)
        else:
            x, y = rng.uniform(lo_x, hi_x), rng.uniform(lo_y, hi_y)
        x, y = f32(x), f32(y)
        rng_m, who = f32(rng.uniform(100, 900)), rng.choice((1, 2))
        b.call(TER_MARK_SEEN, ecx=b.land, args=(b.vec(x, y, 0.0), facing, bits(360.0), bits(rng_m), who))
        b.probe.probe_ter_mark(0, x, y, 0.0, 360.0, rng_m, who)


def doors(b, rng, count):
    """GlobalMoveMap's door records (0x3b bytes): random cells of the map, a kind (1 tall, 2 wide) and a size."""
    side = b.side()
    out = bytearray()
    for _ in range(count):
        rec = bytearray(0x3b)
        struct.pack_into('<hh', rec, 0, rng.randrange(side), rng.randrange(side))
        rec[4], rec[5], rec[6] = rng.randrange(3), rng.randrange(3), rng.choice((1, 2, 3, 0xfe))
        rec[0x13] = rng.choice((0, 1, 2))
        out += rec
    return bytes(out)


def frames(b, name, rng, count, lookups, grid_every=0):
    """Frames of the view moving round the map: put somewhere, scrolled a little or past a screen, zoomed, its haze
    and what is seen changed; each frame updated and drawn on both sides, the screen and the state compared."""
    h = b.half()
    scale = rng.choice((100, 1))
    haze = 4
    b.world(revealed=1, god=0, clan=0)
    b.new_camera(scale=scale, haze=haze)
    b.new_window(name)
    visual_ranges(b, rng)
    mark(b, rng, 12)
    lines = 0
    for k in range(count):
        what = f'{name} frame {k}'
        r = rng.random()
        if r < 0.25:
            b.set_position(what, f32(rng.uniform(-h, h)), f32(rng.uniform(-h, h)), 0.0)
        elif r < 0.6:
            b.scroll(what, rng.randrange(-40, 41), rng.randrange(-40, 41))
        elif r < 0.7:
            b.scroll(what, rng.choice((-1, 1)) * rng.randrange(300, 900), rng.choice((-1, 1)) * rng.randrange(300, 900))
        elif r < 0.8:
            scale = 1 if scale == 100 else 100
            b.set_camera(scale=scale, changed=1)
        elif r < 0.9:
            haze = rng.choice((4, 2, 0, -3, 0x7fff))
            b.set_camera(haze=haze, haze_inc=rng.choice((-2, -1, 1)))
        else:
            b.world(revealed=rng.choice((0, 1, 1)), god=int(rng.random() < 0.2), clan=int(rng.random() < 0.3),
                    always=int(rng.random() < 0.2), turn=rng.choice((2, 3)))
            mark(b, rng, 4)
        grid = int(grid_every and k % grid_every == grid_every - 1)
        if grid:
            b.world(revealed=1, grid=1, doors=doors(b, rng, 3000))
            if scale == 1:
                scale = 100
                b.set_camera(scale=scale, changed=1)
        b.update(what)
        lines += b.render(what, haze, grid)
        if grid:
            b.world(revealed=1, grid=0)
        if lookups:
            b.screen_lookups(what, rng, lookups)
    return lines
