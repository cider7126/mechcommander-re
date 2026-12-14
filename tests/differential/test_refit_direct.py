"""DoRefit (0x006c7a40), called directly on random movers against the original running in Unicorn.

The refit world's movers (mechs, vehicles, elementals with a body, armor and ammo at random) and the Refit globals at
random; each round one mover, the points it is given, the used total it starts with and the ammo-only flag. Compared:
the answer, the used total, the mover's body, armor and ammo, the pilot's messages and Betty's samples (the pilots'
log), as in the other tests. Reaches what the world test seldom does: a mech's legs (BattleMech::calcLegStatus) and
torso mending. docs/pilots.md, "The refit".

    .venv/bin/python tests/differential/test_refit_direct.py [worlds]
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from terrain import GAME_MAP, Fail, f32  # noqa: E402
from fastfiles import s32  # noqa: E402
from test_refit import BUILDING, COVER, MECH, Refit, TREE  # noqa: E402
from test_mover import ADD_SALVAGE as ADD_SALVAGE_STUB, REMOVE_SALVAGE as REMOVE_SALVAGE_STUB  # noqa: E402
from test_mover_paths import PILOT_VEHICLE  # noqa: E402

DO_REFIT = 0x006c7a40
NEEDED = ('DoRefit', 'calcLegStatus', 'calcTorsoStatus', 'playMessage', 'calcOptimalRange', 'AddSalvage', 'RemoveSalvage', 'AddSalvageString')
ADD_SALVAGE, REMOVE_SALVAGE = 0x00745b00, 0x00745be0
CALC_LEG, CALC_TORSO = 0x006785b0, 0x00678630


class RefitDirect(Refit):
    def body_count(self, rng):
        # (Mech::init always makes 8 locations: a mech gets 8, the draw kept)
        n = super().body_count(rng)
        return 8 if getattr(self, 'giving', None) == MECH else n

    def give_parts(self, rng, m, what):
        self.giving = self.kinds[m]
        super().give_parts(rng, m, what)
        self.giving = None
        sensor = random.Random(m)  # (its own draws: the world's stream stays as it was)
        if self.kinds[m] == MECH and self.o.r32(m + 0x114) and sensor.random() < 0.9:
            # (a mech's sensor slot, +0x137, as Mech::init sets it from its loadout; 0xff for one without a sensor)
            n = sum(self.o.read(m + 0x118, 3))
            if n:
                self.mover_set(m, fields=[(0x137, bytes([sensor.randrange(n)]))])

    sensor_rng = random.Random(327)  # (its own draws: the world's stream stays as it was)

    def tmap_lines(self, color):
        f = self.probe.probe_rf_tmap_lines
        f.argtypes, f.restype = [ctypes.c_int32], ctypes.c_int32
        return f(color)

    def salvage_round(self, rng, what):
        """TacticalMap::AddSalvage on an object: the list empty, short, with the object, or full (99 and 100)."""
        o, p = self.o, self.probe
        objects = [a for a in list(self.mine) + list(self.buildings) if a in self.kinds]
        a = rng.choice(objects)
        o.write(a + 0x30, bytes([rng.choice((0, 1, 2, 3))]))  # status: a destroyed mech (2) leaves none
        raw, words = self.port_words(a) if self.kinds[a] < 3 else (None, None)
        count = rng.choice((0, 1, 2, 5, 98, 99, 100, 101))
        entries = [rng.choice(objects) for _ in range(min(count, 100))]
        if entries and rng.random() < 0.4:
            entries[rng.randrange(len(entries))] = a
        self.salvage_set(count, entries)
        if self.kinds[a] == MECH and o.r32(a + 0x114) and self.sensor_rng.random() < 0.3:
            self.mover_set(a, fields=[(0x137, b'\xff')])  # (no sensor: as a mech whose sensor the lab took out)
        w = f'{what}: AddSalvage of {a:#x} (kind {self.kinds[a]}), list of {count}'
        self.set_status(a, o.read(a + 0x30, 1)[0])
        self.count(f'AddSalvage list {"full" if count >= 99 else "open"}')
        stub = o.stubs.pop(ADD_SALVAGE_STUB)  # (the real one runs: the pilots' tests log a stand-in)
        try:
            answer = self.call(ADD_SALVAGE, ecx=self.tmap, args=(a,))
        finally:
            o.stubs[ADD_SALVAGE_STUB] = stub
        port = p.probe_rf_tmap_add(self.ports[a])
        if answer != port:
            raise Fail(f'{w}: answer: original {answer}, port {port}')
        if self.kinds[a] == MECH and self.tmap_lines(0xb):  # (its lines printed: the header, 0xb)
            if o.read(a + 0x137, 1)[0] == 0xff:
                # (no sensor: no sensor line, where the original reads inventory[0xff], MC1-327)
                if self.tmap_lines(0x1f):
                    raise Fail(f'{w}: a mech with no sensor printed {self.tmap_lines(0x1f)} sensor lines')
                self.count('AddSalvage mech with no sensor')
            elif self.tmap_lines(0x1f):
                self.count('AddSalvage mech sensor line')
        self.count(f'AddSalvage answer {answer}')
        self.compare_salvage(w)
        self.compare_everything(w)

    def remove_round(self, rng, what):
        """TacticalMap::RemoveSalvage on an object: listed or not, in a list of 0 to 100 (AddSalvage keeps it there; entries past the count stay,
        as the original's shifting leaves them), with the refresh asked for or not."""
        o, p = self.o, self.probe
        objects = [a for a in list(self.mine) + list(self.buildings) if a in self.kinds]
        a = rng.choice(objects)
        count = rng.choice((0, 1, 2, 5, 40, 98, 99, 100))
        entries = [rng.choice(objects) for _ in range(100)]
        if count and rng.random() < 0.6:
            entries[rng.randrange(min(count, 100))] = a
        if rng.random() < 0.15:
            entries[min(count, 99)] = a  # (the stale entry just past the end the original's search then finds)
        refresh = rng.choice((0, 1, 2))
        self.salvage_set(count, entries)
        w = f'{what}: RemoveSalvage of {a:#x}, list of {count}, refresh {refresh}'
        self.count(f'RemoveSalvage list {"full" if count >= 99 else "open"}')
        stub = o.stubs.pop(REMOVE_SALVAGE_STUB)  # (the real one runs: the pilots' tests log a stand-in)
        try:
            answer = self.call(REMOVE_SALVAGE, ecx=self.tmap, args=(a, refresh))
        finally:
            o.stubs[REMOVE_SALVAGE_STUB] = stub
        port = p.probe_rf_tmap_remove(self.ports[a], refresh)
        if answer != port:
            raise Fail(f'{w}: answer: original {answer}, port {port}')
        if self.refreshes != p.probe_rf_tmap_refreshes():
            raise Fail(f'{w}: RefreshSalvage calls: original {self.refreshes}, port {p.probe_rf_tmap_refreshes()}')
        self.count(f'RemoveSalvage answer {answer}')
        self.compare_salvage(w)
        self.compare_everything(w)

    def slot_round(self, rng, what):
        """The mover and building slots: isCaptureable (0x120), getRefitPoints (0x1b0), burnRefitPoints (0x1b4)."""
        o, p = self.o, self.probe
        objects = [a for a in list(self.mine) + list(self.buildings) if a in self.kinds]
        a = rng.choice(objects)
        tidy = self.kinds[a] == MECH and rng.random() < 0.3  # (a mech short only in its arms: needsRefit's one case)
        if self.kinds[a] < 3:
            self.tidy = tidy
            self.unit_state(rng, a)
            self.tidy = False
        for a2 in self.mine:
            if not o.r32(a2 + 0x124):
                x = rng.choice(self.pilots)
                self.mover_set(a2, ptrs=[(0x124, x, self.o2p[x])])
        if self.kinds[a] < 3 and rng.random() < 0.3:
            return self.range_round(rng, what, a)
        which = 3 if tidy else rng.randrange(4) if self.kinds[a] < 3 else rng.randrange(3)
        points = f32(rng.choice((0.0, 1.0, 5.0, rng.uniform(0, 100), rng.uniform(0, 300))))
        w = f'{what}: slot {which} on {a:#x} (kind {self.kinds[a]}), points {points}'
        self.count(f'slot {which} kind {self.kinds[a]}')
        slot = (0x120, 0x1b0, 0x1b4, 0x2f8)[which]
        if which == 3:
            ammo_only = int(points) % 3
            points = float(ammo_only)
            answer = self.call(o.r32(o.r32(a) + slot), ecx=a, args=(ammo_only,))
        elif which == 2:
            bits = struct.unpack('<I', struct.pack('<f', points))[0]
            answer = self.call(o.r32(o.r32(a) + slot), ecx=a, args=(bits,))
        else:
            answer = self.call(o.r32(o.r32(a) + slot), ecx=a)
        port = p.probe_rf_slot(self.ports[a], which, points)
        if which == 1:  # (a float: the original answers in st(0))
            answer = struct.unpack('<I', struct.pack('<f', f32(o.st0())))[0]
        if answer & 0xffffffff != port & 0xffffffff:
            raise Fail(f'{w}: answer: original {answer:#x}, port {port & 0xffffffff:#x}')
        self.compare_everything(w)

    def range_round(self, rng, what, a):
        """Mover::calcOptimalRange (slot 0x2b8) on a unit with a target (another mover), or none (its pilot's last)."""
        o, p = self.o, self.probe
        movers = [x for x in self.mine if x in self.kinds and x != a]
        target = rng.choice(movers + [0, 0]) if movers else 0
        pilot = o.r32(a + 0x124)
        self.pilot_write_pointer(pilot, PILOT_VEHICLE, a, self.ports[a])
        w = f'{what}: calcOptimalRange on {a:#x} (kind {self.kinds[a]}), target {target:#x}'
        self.count('range with a target' if target else 'range with none')
        if self.net_rng.random() < 0.4:
            # (the range it had a NaN: unchanged to the x87's equal test; or 0, which the empty case compares)
            self.mover_set(a, fields=[(0x14c, struct.pack('<f', self.net_rng.choice((float('nan'), 0.0))))])
            self.count('range from NaN or 0')
        answer = self.call(o.r32(o.r32(a) + 0x2b8), ecx=a, args=(target,))
        port = p.probe_rf_range(self.ports[a], self.ports[target] if target else None)
        if answer != port:
            raise Fail(f'{w}: answer: original {answer}, port {port}')
        self.compare_everything(w)

    def status_round(self, rng, what):
        """BattleMech::calcLegStatus and calcTorsoStatus on a mech with its legs' and torso's states at random."""
        o, p = self.o, self.probe
        mechs = [a for a in self.mine if self.kinds.get(a) == MECH and o.r32(a + 0xf8) and o.read(a + 0xfc, 1)[0] >= 8]
        if not mechs:
            return
        m = rng.choice(mechs)
        body = o.r32(m + 0xf8)
        for i in (1, 6, 7):
            cur = struct.unpack('<f', o.read(body + 0x14 * i + 0xc, 4))[0]
            mx = o.read(body + 0x14 * i + 0x11, 1)[0]
            st = rng.choice((0, 1, 2, 2))
            o.write(body + 0x14 * i + 0x12, bytes([st]))
            p.probe_rf_body_set(self.ports[m], i, cur, mx, st)
        self.tail_set(m, [(0x8a8, bytes([rng.choice((0, 1, 2, 3)), rng.choice((0, 1))]))])
        for a in self.mine:
            if not o.r32(a + 0x124):
                x = rng.choice(self.pilots)
                self.mover_set(a, ptrs=[(0x124, x, self.o2p[x])])
        pilot = o.r32(m + 0x124)
        self.pilot_write_pointer(pilot, PILOT_VEHICLE, m, self.ports[m])
        which = rng.randrange(2)
        w = f'{what}: {"calcLegStatus" if which == 0 else "calcTorsoStatus"} on {m:#x}'
        self.count(f'status call {which}')
        answer = self.call((CALC_LEG, CALC_TORSO)[which], ecx=m)
        port = p.probe_rf_status(self.ports[m], which)
        if answer != port:
            raise Fail(f'{w}: answer: original {answer}, port {port}')
        self.compare_everything(w)

    def set_status(self, a, value):
        self.mover_set(a, fields=[(0x30, bytes([value]))]) if self.kinds[a] < 3 else self.go_set(a, fields=[(0x30, bytes([value]))])

    def step(self, rng, what):
        r = rng.random()
        if r < 0.1:
            return self.salvage_round(rng, what)
        if r < 0.2:
            return self.remove_round(rng, what)
        if r < 0.35:
            return self.status_round(rng, what)
        if r < 0.55:
            return self.slot_round(rng, what)
        o, p = self.o, self.probe
        if rng.random() < 0.4:
            self.refit_globals(rng)
        units = [a for a in self.mine if a in self.kinds]
        m = rng.choice(units)
        self.unit_state(rng, m)
        for a in self.mine:  # (every unit has a pilot, as in play: DoRefit's messages are the pilot's)
            if not o.r32(a + 0x124):
                x = rng.choice(self.pilots)
                self.mover_set(a, ptrs=[(0x124, x, self.o2p[x])])
        pilot = o.r32(m + 0x124)
        self.pilot_write_pointer(pilot, PILOT_VEHICLE, m, self.ports[m])
        points = f32(rng.choice((0.0, -1.0, 0.5, rng.uniform(0, 40), rng.uniform(0, 400), rng.uniform(0, 4000))))
        ammo_only = rng.choice((0, 0, 1, 2))
        used0 = f32(rng.choice((0.0, 0.0, rng.uniform(0, 5))))
        w = f'{what}: DoRefit on {m:#x} (kind {self.kinds[m]}), points {points}, ammo only {ammo_only}'
        self.count(f'DoRefit kind {self.kinds[m]}')
        self.compare_everything(w + ' (before)')
        slot = o.alloc(4)
        o.write(slot, struct.pack('<f', used0))
        bits = struct.unpack('<I', struct.pack('<f', points))[0]
        answer = self.call(DO_REFIT, args=(m, bits, slot, ammo_only))
        used = ctypes.c_float(used0)
        port = p.probe_rf_do_refit(self.ports[m], points, ctypes.byref(used), ammo_only)
        if answer != port:
            raise Fail(f'{w}: answer: original {answer}, port {port}')
        ou = struct.unpack('<f', o.read(slot, 4))[0]
        if abs(ou - used.value) > 1e-4 * max(1.0, abs(ou)):
            raise Fail(f'{w}: used: original {ou!r}, port {used.value!r}')
        self.count(f'answer {answer}')
        self.compare_everything(w)
        for a in self.pilots_made:
            self.carry_unset_order_bytes(a)


def main():
    worlds = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    rng = random.Random(10802)
    t = RefitDirect()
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
            t.world(rng, 60)
        t.drop_move_map()
        t.o.u32(0x00809ef4, 0)
        t.unload(name)
        t.probe.probe_mo_unhook()
        t.probe.probe_tm_unhook()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    fns = ', '.join(f'{k}: {v}' for k, v in sorted(t.counts.items()))
    cover = ', '.join(f'{k} {v}' for k, v in sorted(t.covered.items()) if k in NEEDED)
    missed = [n for n in NEEDED if n not in t.covered]
    missed += [k for k in ('AddSalvage mech with no sensor', 'AddSalvage mech sensor line') if k not in t.counts]
    finish(not missed, f'{"ok" if not missed else "NOT REACHED " + str(missed)}: {worlds} worlds ({fns}); reached {cover}: '
                       f'as the original')


if __name__ == '__main__':
    main()
