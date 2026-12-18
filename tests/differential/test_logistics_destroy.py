"""Logistics::destroy (logistics\\logistics.cpp, docs/logistics.md, L15) against the original x86 running the real function,
on test_logistics_campaign.py's world: a campaign loaded (the mech, vehicle and pilot lists, the inventories, the purchase lists,
the screens, the ports, the strings), then the fields it doesn't fill (the unnamed ports and screens, the shape blocks, the table
of master IDs) filled at random, the multiplayer, demo and lobby switches set, and destroy called on both sides. Compared: which of
the 100-odd fields hold something afterwards (the original's block against the port's fields), the calls the function made to the
later stories' routines (the pilot list's, the purchase lists', the multiplayer's, the heap's destructor) and the logistics heap
block by block. The heap's destructor and delete are stood in for (the original gets another block to delete) so the heap can be
compared after.

Each round runs in a process of its own (destroy deletes the ticker and the screens the world keeps from round to round).

    python3 -I tests/differential/test_logistics_destroy.py [rounds] [seed]
"""
import ctypes
import random
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_brief as tbr  # noqa: E402
import test_logistics_briefscreen as tbs  # noqa: E402
import test_logistics_campaign as tcm  # noqa: E402
import test_widgets as tw  # noqa: E402
from heaps import NEW, s32  # noqa: E402
from original import child, finish  # noqa: E402
from test_logistics_panes import LOBJ_NEW, LOBJ_VTABLE, LOBJ_INIT  # noqa: E402
from test_widgets import Fail, u  # noqa: E402
from unicorn.x86_const import UC_X86_REG_EBX  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
USER_HEAP_DTOR, HEAP_MALLOC = 0x00647ed0, 0x00648020
SIGS = {
    'probe_c15_port': ([I32, I32, I32], None), 'probe_c15_block': ([I32, I32, I32], None),
    'probe_c15_screen': ([I32, I32, I32], None), 'probe_c15_set': ([I32, I32], None), 'probe_c15_call': ([], None),
    'probe_c15_dump': ([ctypes.POINTER(I32)], I32),
}
UNNAMED = (0x10e8, 0x10ec, 0x1100, 0x1104, 0x1108, 0x110c, 0x1110, 0x1114, 0x1118, 0x111c, 0x1120, 0x1124, 0x1128, 0x112c,
           0x1140, 0x114c, 0x1154)
CLEARABLE = ((10, 0x0), (11, 0x50c)) + tuple((12 + i, off) for i, off in enumerate((0x1130, 0x1134, 0x1138, 0x113c, 0x1144, 0x1148, 0x1150, 0x1158, 0x115c, 0x1160, 0x1164, 0x1168, 0x116c, 0x1170)))
ARRAYS = ((0, 0x510, 24), (1, 0x570, 35), (2, 0x5fc, 24), (3, 0x65c, 35))
SCREENS = ((0, 0x4bc), (1, 0x4c4), (2, 0x4d0), (3, 0x18ac), (4, 0x18b0), (5, 0x4d4), (6, 0x4d8), (7, 0x4dc), (8, 0x4c0),
           (9, 0x4c8))


class Destroy(tcm.Campaign):
    def __init__(self):
        super().__init__()
        p, o = self.probe, self.o
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        self.dummy = o.call(NEW, stack_args=(0x30,))

        def heap_dtor(o_):
            self.l12log.append(130)
            o_.uc.reg_write(UC_X86_REG_EBX, self.dummy)
            return 0
        o.stub_function(USER_HEAP_DTOR, heap_dtor, 0)
        self.seen.update(destroys=0, ports=0, blocks=0, screens=0, tables=0, lobbies=0, multi=0, demo=0, required=0, kept=0)

    def lobject(self, w, h):
        o = self.o
        a = o.call(LOBJ_NEW, stack_args=(0x4bc,))
        o.call(tw.OBJ_CTOR, ecx=a)
        o.u32(a, LOBJ_VTABLE)
        o.call(LOBJ_INIT, ecx=a, stack_args=(0, 0, w, h, 0, 0))
        return a

    def fill(self, r):
        """What loadCampaign and the world leave empty, filled on both sides in the same order."""
        o, p, lg = self.o, self.probe, self.logistics
        slots = [(k, off) for k, off in enumerate(UNNAMED)] + [(17 + k, 0x10f0 + 4 * k) for k in range(4)] + \
                [(21 + k, 0x1174 + 4 * k) for k in range(4)]
        for slot, off in slots:
            if r.random() < 0.7:
                w, h = r.randrange(1, 60), r.randrange(1, 40)
                port = self.new_lport()
                o.call(tbr.LPORT_INIT, ecx=port, stack_args=(w, h, u(-1)))
                o.u32(lg + off, port)
                p.probe_c15_port(slot, w, h)
                self.seen['ports'] += 1
        for array, base, count in ARRAYS:
            for i in range(count):
                if r.random() < 0.5:
                    size = r.randrange(8, 200)
                    o.u32(lg + base + 4 * i, o.call(HEAP_MALLOC, ecx=self.lheap[0], stack_args=(size,)))
                    p.probe_c15_block(array, i, size)
                    self.seen['blocks'] += 1
        for which, off in SCREENS:
            if r.random() < 0.7:
                w, h = r.randrange(4, 120), r.randrange(4, 80)
                o.u32(lg + off, self.lobject(w, h))
                p.probe_c15_screen(which, w, h)
                self.seen['screens'] += 1
        # The session screen is a stand-in of the world's that has no destructor: a screen of its own, or none.
        if r.random() < 0.7:
            o.u32(lg + 0x4b8, self.lobject(30, 30))
            p.probe_c15_screen(12, 30, 30)
        else:
            o.u32(lg + 0x4b8, 0)
            p.probe_c15_set(2, 0)
        # The lobby's screen is the session screen too in this world: a screen of its own, or none.
        lobby = r.random() < 0.6
        o.u32(lg + 0x18a4, self.lobject(40, 20) if lobby else 0)
        if lobby:
            p.probe_c15_screen(10, 40, 20)
            self.seen['lobbies'] += 1
        # BriefingScreen::destroy 0x6db6e0 takes itself off the screen window.
        o.u32(tbs.SCREEN_WINDOW, self.main)
        p.probe_c15_set(1, 1)
        if r.random() < 0.6:
            o.u32(lg + 0x220, o.call(NEW, stack_args=(16,)))
            p.probe_c15_set(0, 1)
            self.seen['tables'] += 1

    def switches(self, r):
        o, p, lg = self.o, self.probe, self.logistics
        demo = int(r.random() < 0.4)
        self.misc(2, demo, tbs.IN_DEMO)
        self.seen['demo'] += demo
        multi = r.random() < 0.4
        self.mp_world(multi, 0, 1, b'Alpha', r)
        self.seen['multi'] += int(multi)
        required = r.choice((0, 0, 1, 2))
        o.u32(lg + 0x18f4, required)
        p.probe_s13_set(12, required)
        self.seen['required'] += int(required != 0)

    def dump15(self):
        o, lg = self.o, self.logistics
        v = []
        out = (I32 * 1024)()
        n = self.probe.probe_c15_dump(out)
        for k in range(0, n, 2):
            v += [out[k], int(o.r32(lg + out[k]) != 0)]
        return list(out[:n]), v

    def run(self, r):
        o, p, lg = self.o, self.probe, self.logistics
        if not self.make_round(r, 0):
            return False
        self.mp_world(False, 0, 1, b'Alpha', r)
        self.misc(4, 500, tbs.RESOURCE)
        self.make_screen()
        self.build13(r)
        self.prime13(r)
        scen = self.string('scenario')
        array = o.alloc(0x100)
        for i in range(16):
            o.u32(array + 4 * i, scen)
        o.u32(self.mission + 0x24, array)
        p.probe_c14_scenarios(b'scenario', 16)
        p.probe_c14_blocks()
        self.call14(r, 0, 0)
        o.u32(lg + 0x18a4, 0)
        self.fill(r)
        self.switches(r)
        for which, off in CLEARABLE:  # what the campaign always leaves, taken away before some calls (the null side of each test)
            if r.random() < 0.3:
                o.u32(lg + off, 0)
                p.probe_c15_set(which, 0)
        # The ticker, chat window and network window hang off no screen when destroy deletes them (as drop14 leaves them).
        self.chat_parent(False)
        for obj in (self.ticker, self.chat):
            parent = o.r32(obj + 0x474)
            if parent:
                self.vslot(parent, tcm.sw.VT_REMOVE_CHILD, obj)
        p.probe_s13_detach()
        if r.random() < 0.6:
            o.u32(lg + 0x4, self.lobject(0x40, 0x20))
            p.probe_c15_screen(11, 0x40, 0x20)
        self.finish14(0)
        heap = o.r32(lg + 0x23c)
        self.l12log = []
        p.probe_s12_log((I32 * 8192)(), 8192)
        try:
            o.call(0x006f0d90, ecx=lg)
        except Exception as e:  # noqa: BLE001
            from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP
            esp = o.uc.reg_read(UC_X86_REG_ESP)
            near = [hex(w) for w in (o.r32(esp + 4 * k) for k in range(60)) if 0x600000 <= w < 0x780000]
            raise SystemExit(f'FAIL: the original faulted at {o.uc.reg_read(UC_X86_REG_EIP):#x} ({e}), stack {near[:12]}')
        p.probe_c15_call()
        want_log = self.l12log
        self.l12log = []
        out = (I32 * 8192)()
        n = p.probe_s12_log(out, 8192)
        got_log = list(out[:n])
        if got_log != want_log:
            k = next((j for j in range(min(len(got_log), len(want_log))) if got_log[j] != want_log[j]),
                     min(len(got_log), len(want_log)))
            self.fail(f'the calls differ at {k}: port {got_log[max(0, k - 6):k + 6]}, original {want_log[max(0, k - 6):k + 6]}')
        got, want = self.dump15()
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), 0)
            self.fail(f'the fields differ at {k // 2} (offset {got[k - k % 2]:#x}): port {got[k - k % 2:k - k % 2 + 2]}, original '
                      f'{want[k - k % 2:k - k % 2 + 2]}')
        self.seen['kept'] += sum(got[1::2])
        o.u32(lg + 0x23c, heap)
        self.compare_heap(self.lheap, 'logisticsHeap', 'after destroy')
        self.seen['destroys'] += 1
        return True


def run_one(seed):
    r = random.Random(seed)
    t = Destroy()
    try:
        if not t.run(r):
            finish(True, 'SKIP')
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: {s["ports"]} ports, {s["blocks"]} blocks, {s["screens"]} screens, {s["tables"]} tables, {s["lobbies"]} '
                 f'lobbies, {s["multi"]} multiplayer, {s["demo"]} demo, {s["required"]} required, {s["kept"]} fields left')


def main():
    if len(sys.argv) > 2 and sys.argv[1] == 'one':
        return run_one(int(sys.argv[2]))
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 6
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 242
    notes = []
    for rnd in range(rounds):
        cmd, env = child(__file__, ['one', str(seed + rnd)])
        done = subprocess.run(cmd, capture_output=True, text=True, env=env)
        line = (done.stdout.strip().splitlines() or [''])[-1]
        if done.returncode != 0 or not line.startswith(('OK', 'SKIP')):
            finish(False, f'round {rnd} (seed {seed + rnd}): {line or done.stderr.strip()[-300:]}')
        notes.append(line)
    total = {}
    for line in notes:
        for count, name in re.findall(r'(\d+) ([a-z ]+?)(?:,|$)', line):
            total[name] = total.get(name, 0) + int(count)
    finish(True, f'OK: Logistics::destroy, {rounds} rounds against the original ({", ".join(f"{v} {k}" for k, v in total.items())})')


if __name__ == '__main__':
    main()
