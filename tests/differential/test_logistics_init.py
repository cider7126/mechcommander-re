"""Logistics::init (logistics\\logistics.cpp, docs/logistics.md, L26) against the original x86 running the real function, in
sections: the original runs from 0x006edcc0 to each section's address, the port's section runs, and the two are compared
(the Logistics' fields, the objects they point at: class, event routine, back color, and a screen's elements' own fields,
the ports' sizes and pixels, the shape blocks, the color tables, the name tables, the globals, the window title).

    .venv/bin/python tests/differential/test_logistics_init.py [rounds] [seed]

The world is test_logistics_screens.py's, with the real art, the screens' FIT files, objsort.rsp and gamesys.fit written out
of ART.FST, MISC.FST and MISSION.FST. Each round sets the demo switch, how the user's name is found (MyGetUserName stands
in on the original's side; the port's hooks answer the same), and whether the lobby, a network player and turn 0 make the
last section show the ready room.

What the port stands in for (docs/fixes.md, Logistics::init): the heap (the one both sides share), the repair, purchase and
session screens (plain blocks), the screens' event routines (told apart by number), the registry, SetWindowTextA.
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_panes as tp  # noqa: E402
import test_logistics_screens as ts  # noqa: E402
import test_widgets as tw  # noqa: E402
import winfiles  # noqa: E402
from heaps import s32  # noqa: E402
from original import RETURN, STACK_TOP, child, finish  # noqa: E402
from test_widgets import Fail  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EBP, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP  # noqa: E402

tp.LOGISTICS_HEAP_SIZE = 0x6000000
I32, S = ctypes.c_int32, ctypes.c_char_p
ENTRY = 0x006edcc0
STOPS = (0x006ede2a, 0x006ee125, 0x006ee281, 0x006ee58a, 0x006ee611, 0x006ee86d, 0x006ee9bf, 0x006eeb94, 0x006eed69, 0x006eef3b,
         0x006ef3b8, 0x006ef6ed, 0x006ef7d5, 0x006f00cf, RETURN)
NAMES = ('A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O')
NETWORK = (5, 6, 7)  # the sections a demo skips
USER_HEAP_CTOR, USER_HEAP_INIT, REPAIR_INIT, PURCHASE_INIT, MY_GET_USER_NAME = 0x00647cd0, 0x00647d40, 0x00707410, 0x007064c0, 0x006edbf0
WINDOW_OF, SET_WINDOW_TEXT, CLOADSTRING, MALLOC = 0x006147c0, 0x0077a294, 0x0075aa30, 0x0075f870
GLOBAL_LOG, IN_DEMO, LOBBY, MPLAYER, TURN = 0x00808634, 0x00808798, 0x0080a850, 0x007a9e2c, 0x007f09c0
OBJECT_PATH, SAVE_PATH, MISSION_PATH, EMPTY_FILE, MED_WHITE = 0x007942ec, 0x007aa828, 0x0079433c, 0x0080864c, 0x007ab1a0
KILL_THE_GAME = 0x00758d50
CLASS = {0x781aac: 2, 0x7832b0: 3, 0x782cac: 4, 0x782b78: 5, 0x782a44: 6, 0x782910: 7, 0x782f14: 8, 0x7816f0: 9, 0x781838: 10,
         0x781f9c: 11, 0x781d14: 9}
HANDLERS = {0x705d30: 1, 0x705ae0: 2, 0x706020: 3, 0x705a70: 4, 0x705fb0: 5, 0x705f00: 6, 0x705be0: 7, 0x705dd0: 8, 0x706080: 9, 0x705a50: 10, 0x706090: 11, 0x7060b0: 12, 0x7060f0: 13, 0x706130: 14, 0x70b6e0: 15}
OBJECTS = (0x00, 0x4b4, 0x4b8, 0x4bc, 0x4c0, 0x4c4, 0x4c8, 0x4cc, 0x4d0, 0x4d4, 0x4d8, 0x4dc, 0x4e0, 0x4e4, 0x4e8, 0x50c, 0x18a4,
           0x18a8, 0x18ac, 0x18b0)
PORTS = (0x1130, 0x1134, 0x1138, 0x113c, 0x1144, 0x1148, 0x1150, 0x1158, 0x115c, 0x1160, 0x1164, 0x1168, 0x116c, 0x1170, 0x10ec,
         0x1174, 0x1178, 0x117c, 0x1180, 0x10f0, 0x10f4, 0x10f8, 0x10fc)
UNNAMED = (0x10e8, 0x10ec, 0x1100, 0x1104, 0x1108, 0x110c, 0x1110, 0x1114, 0x1118, 0x111c, 0x1120, 0x1124, 0x1128, 0x112c, 0x1140,
           0x114c, 0x1154)
SHAPES = ((0x510, 24), (0x570, 35), (0x5fc, 24), (0x65c, 35))
SIGNATURES = {
    'probe_li_setup': ([ctypes.c_void_p, I32, I32, S, S, S, S, I32, I32, I32], None),
    'probe_li_preset_empty': ([S], None),
    'probe_ar_fatal_hooks': ([], None), 'probe_ar_fatals': ([S], I32), 'probe_ar_fatal_report': ([I32, S, I32], I32),
    'probe_li_run': ([I32], None), 'probe_li_dump': ([ctypes.POINTER(I32)], I32),
    'probe_load_strings': ([S], I32), 'probe_cloadstring': ([ctypes.c_uint32, ctypes.c_void_p, I32], I32),
}


class Init(ts.Screens):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.seen.update(whole=0, rounds=0, demo=0, lobby=0, named=0, ints=0)
        exe = next(f for f in (tw.ROOT / 'game' / 'install').iterdir() if f.name.upper() == 'MCX.EXE')
        if not p.probe_load_strings(str(exe).encode()):
            raise SystemExit('FAIL: the port could not read the exe\'s strings')
        p.probe_ar_fatal_hooks()
        self.write_art()
        thunk = o.alloc(0x40)
        o.write(thunk, bytes([0x6a, 0x00]) + bytes([0xff, 0x74, 0x24, 0x18]) * 5 + bytes([0xe8]) +
                struct.pack('<i', tp.LOBJ_INIT - (thunk + 2 + 20 + 5)) + bytes([0xc2, 0x14, 0x00]))
        # (the session screen too: its init is a hook, and the port's stand-in is an lObject)
        for vtable in (0x0078317c,):
            o.write(vtable, o.read(tp.LOBJ_VTABLE, 0x134))
            o.u32(vtable + 4, thunk)
        self.name_mode = 0

        def load_string(o_):
            sid, buf, size = o_.arg(1), o_.arg(2), s32(o_.arg(3))
            out = ctypes.create_string_buffer(max(size, 1))
            n = p.probe_cloadstring(sid, out, size)
            if size > 0:
                o_.write(buf, out.raw[:size])
            return n
        o.stub_function(CLOADSTRING, load_string, 0)
        o.stub_function(USER_HEAP_CTOR, lambda o_: self.lheap[0], 0)
        o.stub_function(USER_HEAP_INIT, lambda o_: 0, 8)
        o.stub_function(REPAIR_INIT, lambda o_: o_.ecx, 0)
        o.stub_function(PURCHASE_INIT, lambda o_: o_.ecx, 0)
        o.stub_function(WINDOW_OF, lambda o_: 0, 0)
        o.stub_function(MALLOC, lambda o_: o_.alloc(o_.arg(0)), 0)
        o.stub_function(MY_GET_USER_NAME, self.user_name, 0)
        o.stub_import(SET_WINDOW_TEXT, lambda o_: 1, 8)
        o.stub_import(tw.GET_CURSOR_POS, lambda o_: (o_.write(o_.arg(0), bytes(8)), 1)[1], 4)

    def user_name(self, o_):
        if self.name_mode == 0:
            return 0
        o_.write(o_.arg(0), b'Pilot\0')
        return 1

    # --- the files ---
    def write_art(self):
        art = Path(self.art_dir.name)
        p = self.probe
        buf = ctypes.create_string_buffer(1 << 20)
        for archive, strip, base, only in (('ART.FST', 'data\\art\\', art, None), ('MISC.FST', 'data\\objects\\', art / 'objects', {'objsort.rsp'}),
                                           ('MISSION.FST', 'data\\missions\\', art / 'missions', {'gamesys.fit', 'mechcmdr1.fit', 'xmechcmdr1.fit'})):
            path = next(f for f in (tw.ROOT / 'game' / 'install').glob('*.[fF][sS][tT]') if f.name.upper() == archive)
            ff = p.probe_ff_new()
            if p.probe_ff_open(ff, str(path).encode()) != 0:
                raise SystemExit(f'FAIL: open {archive}')
            for _, _, size, name in winfiles.fst_entries(path):
                low = name.lower()
                if not low.startswith(strip) or (only and low[len(strip):] not in only):
                    continue
                target = base / name[len(strip):].replace('\\', '/')
                target.parent.mkdir(parents=True, exist_ok=True)
                i = p.probe_ff_openfast(ff, name.encode('latin-1'))
                n = p.probe_ff_read(ff, i, buf, size)
                p.probe_ff_closefast(ff, i)
                target.write_bytes(buf.raw[:n])
            p.probe_ff_close(ff)

    # --- the original's dump, as probe_li_dump's ---
    def text(self, v, addr, limit):
        o = self.o
        if addr == 0:
            v.append(-1)
            return
        for k in range(limit):
            b = o.read(addr + k, 1)[0]
            if b == 0:
                break
            v.append(b)
        v.append(-2)

    def hash(self, addr, n):
        h, data = 0, self.o.read(addr, n) if n else b''
        for k, b in enumerate(data):
            h = (h + (k + 1) * b) & 0x7fffffff
        return h

    def kind(self, a):
        return 0 if a == 0 else CLASS.get(self.o.r32(a), 12)

    def object(self, v, a):
        v.append(self.kind(a))
        if a:
            v += [HANDLERS.get(self.o.r32(a + 0x4a0), -1 if self.o.r32(a + 0x4a0) else 0), s32(self.o.r32(a + 0x494))]


    def element(self, v, e):
        o, r32 = self.o, self.o.r32
        self.object(v, e)
        k = self.kind(e)
        if k == 9:
            v.append(s32(r32(e + 0x4d4)))
        elif k == 10:
            v += [s32(r32(e + 0x4bc)), int(r32(e + 0x4e4) == r32(MED_WHITE)), s32(r32(e + 0x4dc))]
            self.text(v, r32(e + 0x4c0), 80)
        elif k == 11:
            v += [s32(r32(e + 0x4f4)), o.read(e + 0x4c0, 1)[0], s32(r32(e + 0x4c4))]

    def screen(self, v, a):
        r32 = self.o.r32
        self.object(v, a)
        if a == 0 or self.kind(a) != 2:
            return
        count = s32(r32(a + 0x4c0))
        v.append(count)
        for k in range(count if r32(a + 0x4bc) else 0):
            self.element(v, r32(r32(a + 0x4bc) + 4 * k))

    def port(self, v, p):
        r32 = self.o.r32
        if p == 0:
            v.append(-9)
            return
        w = r32(p + 0xc)
        buf = r32(w) if w else 0
        v += [s32(r32(p + 4)), s32(r32(p + 8)),
              self.hash(buf, (r32(w + 4) + 1) * (r32(w + 8) + 1)) if buf else -1]

    def orig_init_dump(self):
        o, r32 = self.o, self.o.r32
        lg = r32(GLOBAL_LOG)
        at = lambda off: r32(lg + off)  # noqa: E731
        sat = lambda off: s32(r32(lg + off))  # noqa: E731
        v = [sat(0x8), sat(0xc), sat(0x18a0), sat(0x18bc), sat(0x18c0), sat(0x18f4), sat(0x18f8), sat(0x18fc), sat(0x1900),
             sat(0x204), sat(0x238), sat(0x224), sat(0x21c), sat(0x490), s32(r32(0x808638)), s32(r32(0x808644))]
        v += [int(at(0x4) != 0), int(at(0x189c) != 0)]
        for k in range(12):
            v += [sat(0x2a0 + 8 * k), sat(0x2a4 + 8 * k), *[sat(0x300 + 12 * k + 4 * i) for i in range(3)], sat(0x240 + 4 * k),
                  sat(0x1d4 + 4 * k)]
        v += [sat(0x1484 + 4 * k) for k in range(6)]
        v += [s32(r32(0x808618 + 4 * k)) for k in range(6)]
        v += [s32(r32(0x80877c)), s32(r32(0x808750))]
        for k in range(4):
            v += [s32(r32(0x7932dc + 4 * k)), s32(r32(0x7932ec + 4 * k))]
        self.text(v, 0x7f050c, 80)
        self.text(v, 0x808fe0, 100)
        self.text(v, r32(EMPTY_FILE), 80)
        v += [int(at(off) != 0) for off in (0x1c4, 0x1bc, 0x1c0, 0x1c8, 0x1cc, 0x1d0, 0x214, 0x218, 0x1904, 0x18b4, 0x18b8, 0x480)]
        table = at(0x220)
        count = sat(0x21c)
        for k in range(count if table else 0):
            v.append(s32(r32(table + 4 * k)))
        if table:
            v += [sat(0x149c + 4 * k) for k in range(0x100)]
        for off in OBJECTS:
            self.screen(v, at(off))
        splash = at(0x4c0)
        kill = 0
        if splash and self.kind(splash) == 2 and s32(r32(splash + 0x4c0)) > 1:
            button = r32(r32(splash + 0x4bc) + 4)
            if self.kind(button) == 9 and r32(button + 0x4d0):
                kill = int(r32(r32(button + 0x4d0) + 4) == KILL_THE_GAME)
        v.append(kill)
        for off in PORTS + UNNAMED:
            self.port(v, at(off))
        v += [self.hash(lg + 0x6e8 + 0x100 * t, 0x100) for t in range(10)]
        for off, n in SHAPES:
            for k in range(n):
                block = at(off + 4 * k)
                v.append(self.hash(block, 32) if block else -1)
        return v

    def port_reports(self, what):
        buf, k, out = ctypes.create_string_buffer(512), 0, []
        while self.probe.probe_ar_fatal_report(k, buf, 512) >= 0:
            out.append(buf.value.decode('latin-1'))
            k += 1
        if out:
            raise Fail(f'{what}: the port asserted: {out}')

    def compare_init(self, what):
        self.port_reports(what)
        want = self.orig_init_dump()
        out = (I32 * 200000)()
        n = self.probe.probe_li_dump(out)
        got = list(out[:n])
        self.seen['ints'] += n
        if want != got:
            k = next((i for i, (a, b) in enumerate(zip(want, got)) if a != b), min(len(want), len(got)))
            dec = lambda xs: ''.join(chr(x) if 32 <= x < 127 else f'<{x}>' for x in xs)  # noqa: E731
            raise Fail(f'{what}: the dump differs at number {k} of {len(want)}/{len(got)}: original {want[max(0, k - 6):k + 6]}, '
                       f'port {got[max(0, k - 6):k + 6]}\n  original text: {dec(want[max(0, k - 60):k + 40])}\n  port text: {dec(got[max(0, k - 60):k + 40])}')

    # --- the run ---
    def run_original_to(self, start, stop, what):
        o = self.o
        hook = o.uc.hook_add(UC_HOOK_CODE, lambda uc, address, size, user: uc.emu_stop(), begin=stop, end=stop)
        try:
            o.uc.emu_start(start, RETURN, count=900_000_000)
            o.uc.hook_del(hook)
        except Exception as e:  # noqa: BLE001
            raise Fail(f'{what}: the original faulted at {o.uc.reg_read(UC_X86_REG_EIP):#x} ({e})')
        eip = o.uc.reg_read(UC_X86_REG_EIP)
        if eip != stop:
            raise Fail(f'{what}: the original stopped at {eip:#x}')

    def start_original(self):
        o = self.o
        lg = o.alloc(0x1908)
        o.write(lg, bytes(0x1908))
        o.u32(GLOBAL_LOG, lg)
        esp = STACK_TOP - 0x10000
        o.write(esp - 0x2000, bytes(0x2000))
        esp -= 4
        o.u32(esp, RETURN)
        o.uc.reg_write(UC_X86_REG_ESP, esp)
        o.uc.reg_write(UC_X86_REG_ECX, lg)

    def run_round(self, r, rnd):
        o, p = self.o, self.probe
        demo, name_mode = r.random() < (0.4 if rnd % 2 else 0.25), r.randrange(2)
        lobby, player, turn = r.random() < (0.7 if rnd % 2 else 0.5) and not demo, r.random() < 0.7, 0 if r.random() < 0.8 else 3
        self.name_mode = name_mode
        art = (self.art_dir.name + '/').encode()
        o.write(0x007ab080, art + b'\0')
        o.write(OBJECT_PATH, b'objects/\0')
        o.write(MISSION_PATH, b'missions/\0')
        o.write(SAVE_PATH, b's/\0')
        o.write(0x0079451c, bytes(80))
        o.u32(IN_DEMO, int(demo))
        o.u32(LOBBY, int(lobby))
        o.u32(MPLAYER, 0x1234 if player else 0)
        o.u32(TURN, turn)
        o.u32(EMPTY_FILE, 0)
        self.probe.probe_li_setup(self.lheap[1], int(demo), name_mode, art, b'objects/', b'missions/', b's/', int(lobby), int(player), turn)
        if r.random() < 0.35:  # EmptyFile already set (a second init): the string load is skipped on both sides
            text = o.alloc(8)
            o.write(text, b'xyz\0')
            o.u32(EMPTY_FILE, text)
            self.probe.probe_li_preset_empty(b'xyz')
        self.probe.probe_ar_fatals(ctypes.create_string_buffer(512))
        self.start_original()
        what = f'round {rnd}'
        pos = ENTRY
        if rnd % 2 == 1:  # the whole function, as the mission flow calls it
            self.run_original_to(pos, RETURN, f'{what}: the whole')
            p.probe_li_run(-1)
            self.compare_init(f'{what}: the whole')
            self.compare_heap(self.lheap, 'logisticsHeap', f'{what}: the whole')
            self.seen['whole'] += 1
            self.seen['rounds'] += 1
            self.seen['demo'] += int(demo)
            return
        for index, stop in enumerate(STOPS):
            if demo and index in NETWORK:
                continue
            target = stop
            if demo and index == NETWORK[0] - 1:
                target = STOPS[NETWORK[-1]]
            self.run_original_to(pos, target, f'{what}: section {NAMES[index]}')
            pos = target
            p.probe_li_run(index)
            self.compare_init(f'{what}: section {NAMES[index]}')
        self.compare_heap(self.lheap, 'logisticsHeap', f'{what}: the end')
        self.seen['rounds'] += 1
        self.seen['demo'] += int(demo)
        self.seen['lobby'] += int(lobby and player and turn == 0)
        self.seen['named'] += name_mode


def run_chunk(rounds, seed):
    r = random.Random(seed)
    t = Init()
    try:
        for rnd in range(rounds):
            t.run_round(r, rnd)
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: {s["rounds"]} rounds, {s["whole"]} whole, {s["demo"]} demo, {s["lobby"]} lobby, {s["named"]} named, {s["ints"]} ints')


def main():
    if len(sys.argv) > 3 and sys.argv[1] == 'chunk':
        return run_chunk(int(sys.argv[2]), int(sys.argv[3]))
    import re
    import subprocess
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 8
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 245
    total, done_rounds, k = {}, 0, 0
    while done_rounds < rounds:
        n = min(2, rounds - done_rounds)
        cmd, env = child(__file__, ['chunk', str(n), str(seed + k)])
        done = subprocess.run(cmd, capture_output=True, text=True, env=env)
        line = next((ln for ln in reversed(done.stdout.splitlines()) if ln.startswith(('OK', 'FAIL'))), '')
        if done.returncode != 0 or not line.startswith('OK'):
            finish(False, f'chunk {k} (seed {seed + k}): {line or done.stderr.strip()[-400:]}')
        for count, name in re.findall(r'(\d+) ([a-z ]+?)(?:,|$)', line[4:]):
            total[name] = total.get(name, 0) + int(count)
        done_rounds += n
        k += 1
    finish(True, f'OK: Logistics::init against the original ({", ".join(f"{v} {kk}" for kk, v in total.items())})')


if __name__ == '__main__':
    main()
