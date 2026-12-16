"""The salvage window's text (TacticalMap::AddSalvageString 0x745830, UpdateSalvage 0x745c60 and RefreshSalvage 0x745cd0,
docs/tacmap.md "The salvage list", MC1-412) against the original x86 running in Unicorn: the real AddSalvageString on a
mech (its name, its weapons with whole health, its sensor), a vehicle and a building or tree (its name and salvage items) and
on a unit that is none of them; RefreshSalvage over a list; UpdateSalvage over a list whose destroyed units go out
(RemoveSalvage with its refresh). The refit world's units (test_refit.py); the map's text window is a block over a vtable
of stubs on the original's side that log Print, Clear and the redraw, and the port's is the counting window of the
tests. Compared after each call: the lines printed (color and text, in order), the clears, the window's first pixel, the
list and its count, realSalvageCount.

    .venv/bin/python tests/differential/test_salvage_text.py [worlds]
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from terrain import GAME_MAP, Fail  # noqa: E402
from fastfiles import s32  # noqa: E402
from test_refit import CLASS, BUILDING, ELEMENTAL, MECH, TREE, VEHICLE, ADD_SALVAGE_STRING, REAL_SALVAGE_COUNT  # noqa: E402
from test_refit_direct import RefitDirect  # noqa: E402
from test_mover import REMOVE_SALVAGE as REMOVE_SALVAGE_STUB  # noqa: E402

REFRESH, UPDATE, REMOVE_SALVAGE, RESET_PORT, POSITION_TAB = 0x00745cd0, 0x00745c60, 0x00745be0, 0x00617550, 0x006178d0
P = ctypes.c_void_p


class SalvageText(RefitDirect):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, args, res in (('probe_rf_tmap_string', [P], None), ('probe_rf_tmap_update', [], None),
                                ('probe_rf_tmap_refresh', [], None),
                                ('probe_rf_tmap_prints', [ctypes.c_char_p, ctypes.c_int32], ctypes.c_int32),
                                ('probe_rf_tmap_first', [ctypes.c_int32, ctypes.c_int32], ctypes.c_int32),
                                ('probe_rf_name', [ctypes.c_int32, P, ctypes.c_char_p], None),
                                ('probe_rf_health', [ctypes.c_int32, ctypes.c_int32], None),
                                ('probe_mo_buffer', [ctypes.c_int32], P)):
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        # The map's text window: a block big enough for its first pixel (+0x4ac), over a vtable whose Print (+0x134), Clear
        # (+0x13c) and redraw (+0x40) log.
        self.shown, self.clears = [], 0
        window, vt = o.alloc(0x600), o.alloc(0x400)
        o.write(window, bytes(0x600))

        def read_text(addr):
            out = bytearray()
            while len(out) < 512 and o.read(addr + len(out), 1)[0]:
                out += o.read(addr + len(out), 1)
            return out.decode('latin-1')

        def print_(o_):
            line = o_.arg(0)
            self.shown.append(f'{o_.arg(1) & 0xff},{read_text(line) if line else ""}')
            return 0

        def clear(o_):
            self.clears += 1
            return 0
        slots = {}
        for off, fn, pop in ((0x134, print_, 8), (0x13c, clear, 0), (0x40, lambda o_: 0, 0)):
            slots[off] = o.alloc(0x10)
            o.stub_function(slots[off], fn, pop)
        self.window, self.window_vt, self.window_slots = window, vt, slots
        self.tmap_link()
        self.tmap_links = (window, vt, self.tmap_links[2])
        o.u32(self.vtables[MECH] + 0x368, 0x00676960)  # (the real getIfaceName: the name the map prints)
        o.u32(self.vtables[VEHICLE] + 0x368, 0x0066a380)
        o.stub_function(RESET_PORT, lambda o_: 0, 0)
        o.stub_function(POSITION_TAB, lambda o_: 0, 0)

    def tmap_link(self):
        super().tmap_link()
        for off, addr in getattr(self, 'window_slots', {}).items():
            self.o.u32(self.window_vt + off, addr)

    def check(self, what, orig, port):
        # (a building's salvage list the string builds stays with it on both sides, as the original leaves it: the
        # heaps' fields after the map is gone are the sides' own, equal to each other rather than to the start)
        if 'systemHeap after destroy' in what:
            if port[0] != port[1]:
                raise Fail(f'{what}: original {port[0]}, port {port[1]}')
            return
        super().check(what, orig, port)

    def usable(self, a):
        """A unit the original's string can be made for: a mech with an inventory and a sensor slot in it, a building or
        tree of the classes whose names it prints; the unit's other kinds (the original reads whatever its buffer held)
        are out, as the port's FIX (A) says."""
        o = self.o
        kind, cls = self.kinds[a], o.r32(a + 4)
        if kind == MECH:
            n = sum(o.read(a + 0x118, 3))
            if not o.r32(a + 0x114) or not n:
                return False
            if o.read(a + 0x137, 1)[0] >= n:
                self.mover_set(a, fields=[(0x137, bytes([self.sensor_rng.randrange(n)]))])
            return True
        if kind == VEHICLE:
            return cls == 3
        if kind in (BUILDING, TREE):
            return cls in (0x10, 0x1b)
        return kind == ELEMENTAL

    def real(self, fn):
        """Run fn with the original's stand-ins for AddSalvageString, RefreshSalvage and RemoveSalvage taken off."""
        o = self.o
        saved = {a: o.stubs.pop(a) for a in (ADD_SALVAGE_STRING, REFRESH, REMOVE_SALVAGE_STUB) if a in o.stubs}
        try:
            return fn()
        finally:
            o.stubs.update(saved)

    def text_round(self, rng, what):
        o, p = self.o, self.probe
        pool = [a for a in list(self.mine) + list(self.buildings) if a in self.kinds and self.usable(a)]
        for a in pool:  # (each unit's name, as the class holds it)
            off = {MECH: 0x938, VEHICLE: 0xc4, BUILDING: 0xec, TREE: 0x118}.get(self.kinds[a])
            if off is None:
                continue
            name = rng.choice(('', 'Atlas', 'Madcat', 'Supply Depot %d' % rng.randrange(100), 'x' * 40))
            addr = o.alloc(64)
            o.write(addr, name.encode() + b'\0')
            o.u32(a + off, addr)
            p.probe_rf_name(self.kinds[a], self.ports[a], name.encode())
        healths = [rng.choice((0, 0, 1)) for _ in range(0x100)]  # (a part's health the master list's 0 matches or not)
        for i, h in enumerate(healths):
            p.probe_rf_health(i, h)
        for a in pool:
            if self.kinds[a] == MECH:
                base = o.r32(a + 0x114)
                for i in range(sum(o.read(a + 0x118, 3))):
                    o.write(base + 0x1c * i + 1, bytes([healths[i]]))
        chains = {}
        for a in pool:  # (what a unit leaves: a list of one to three items, its nexts at +4 and the port's at +8)
            if self.kinds[a] in (VEHICLE, BUILDING, TREE) and rng.random() < 0.7:
                items = []
                for _ in range(rng.choice((1, 1, 2, 3))):
                    ao = o.alloc(0x10)
                    o.write(ao, bytes([rng.randrange(8), rng.randrange(1, 40)]) + bytes(14))
                    c = p.probe_mo_buffer(16)
                    ctypes.memmove(c, bytes([o.read(ao, 1)[0], o.read(ao + 1, 1)[0]]), 2)
                    self.pair(ao, c)
                    items.append((ao, c))
                for (x, cx), (y, cy) in zip(items, items[1:]):
                    o.u32(x + 4, y)
                    ctypes.memmove(cx + 8, ctypes.byref(ctypes.c_void_p(cy)), 8)
                chains[a] = items
                if self.kinds[a] == VEHICLE:
                    self.mover_set(a, ptrs=[(0x6c, *items[0])])
                else:
                    self.go_set(a, [], {0x6c: items[0][0]})
        mode = rng.choice(('string', 'refresh', 'update'))
        if not pool:
            return
        if mode == 'string':
            a = rng.choice(pool)
            entries, count = [], 0
        else:
            count = rng.choice((0, 1, 2, 3, 6))
            entries = [rng.choice(pool) for _ in range(count)]
            if mode == 'update':
                for e in set(entries):
                    if self.kinds[e] < 3 or self.kinds[e] == BUILDING:
                        self.set_status(e, rng.choice((0, 1, 2, 2, 3)))
        self.salvage_set(count, entries)
        eights = []
        if mode == 'update':
            for e in set(entries):  # (a unit of class 8 in the list: UpdateSalvage tests it with the mechs', vehicles' and elementals')
                if self.kinds[e] < 3 and rng.random() < 0.3:
                    self.mover_set(e, fields=[(4, struct.pack('<i', 8))])
                    eights.append(e)
        self.shown.clear()
        self.clears = 0
        first = rng.choice((0, 3, 40))
        o.u32(self.window + 0x4ac, first)
        p.probe_rf_tmap_first(1, first)
        w = f'{what}: {mode} of {count}' + (f' for {a:#x} (kind {self.kinds[a]})' if mode == 'string' else '')
        if mode == 'string':
            self.real(lambda: self.call(ADD_SALVAGE_STRING, ecx=self.tmap, args=(a,)))
            p.probe_rf_tmap_string(self.ports[a])
            self.count(f'string kind {self.kinds[a]}')
        elif mode == 'refresh':
            self.real(lambda: self.call(REFRESH, ecx=self.tmap))
            p.probe_rf_tmap_refresh()
            self.count(f'refresh of {count}')
        else:
            self.real(lambda: self.call(UPDATE, ecx=self.tmap))
            p.probe_rf_tmap_update()
            self.count(f'update of {count}')
        buf = ctypes.create_string_buffer(1 << 16)
        p.probe_rf_tmap_prints(buf, len(buf))
        port = buf.value.decode('latin-1').split('\n')[:-1]
        if self.shown != port:
            raise Fail(f'{w}: lines: original {self.shown}, port {port}')
        if self.clears != p.probe_rf_tmap_refreshes():
            raise Fail(f'{w}: clears: original {self.clears}, port {p.probe_rf_tmap_refreshes()}')
        if s32(o.r32(self.window + 0x4ac)) != p.probe_rf_tmap_first(0, 0):
            raise Fail(f'{w}: first pixel: original {s32(o.r32(self.window + 0x4ac))}, port {p.probe_rf_tmap_first(0, 0)}')
        out, ports = (ctypes.c_int32 * 4)(), (P * 100)()
        p.probe_rf_tmap_get(out, ports)
        if (s32(o.r32(self.tmap + 0x5a8)), s32(o.r32(REAL_SALVAGE_COUNT))) != (out[0], out[1]):
            raise Fail(f'{w}: count and realSalvageCount: original '
                       f'{(s32(o.r32(self.tmap + 0x5a8)), s32(o.r32(REAL_SALVAGE_COUNT)))}, port {(out[0], out[1])}')
        for i in range(100):
            a2 = o.r32(self.tmap + 0x5ac + 4 * i)
            c = self.p2o.get(ports[i], ('?', hex(ports[i]))) if ports[i] else 0
            if a2 != c:
                raise Fail(f'{w}: salvage[{i}] original {a2:#x}, port names {c}')
        self.count(f'{mode} lines {min(len(self.shown), 4)}')
        for e in eights:
            self.mover_set(e, fields=[(4, struct.pack('<i', CLASS[self.kinds[e]]))])
        for a in chains:  # (the lists given back with the names: the units let their items go)
            if self.kinds[a] == VEHICLE:
                self.mover_set(a, ptrs=[(0x6c, 0, 0)])
            else:
                self.go_set(a, [], {0x6c: 0})
        for a in pool:  # (the names given back: the units are compared whole)
            off = {MECH: 0x938, VEHICLE: 0xc4, BUILDING: 0xec, TREE: 0x118}.get(self.kinds[a])
            if off is not None:
                o.u32(a + off, 0)
                p.probe_rf_name(self.kinds[a], self.ports[a], None)
        self.compare_everything(w)

    def step(self, rng, what):
        self.text_round(rng, what)


def main():
    worlds = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    rng = random.Random(41201)
    t = SalvageText()
    name = 'Achilles'
    try:
        if t.load(name) != 0:
            raise Fail(f'{name}: the map did not load')
        gm = t.o.r32(GAME_MAP)
        t.gm, t.height, t.width = gm, s32(t.o.r32(gm + 4)), s32(t.o.r32(gm + 8))
        t.anywhere, _ = t.points(rng, 40)
        t.map_name = name
        t.make_move_map(rng)
        for _ in range(worlds):
            t.world(rng, 40)
        t.salvage_set(0, [])  # (the window's lines let go before the heaps are compared)
        t.drop_move_map()
        t.o.u32(0x00809ef4, 0)
        t.unload(name)
        t.probe.probe_mo_unhook()
        t.probe.probe_tm_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(t.counts.items()))
    finish(True, f'ok: {worlds} worlds ({fns}): as the original')


if __name__ == '__main__':
    main()
