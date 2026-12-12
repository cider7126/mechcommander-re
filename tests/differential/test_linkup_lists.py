"""LinkUp's lists, messages and players (MC1-269) against the original x86.

    .venv/bin/python tests/differential/test_linkup_lists.py
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import scratch  # noqa: E402
from original import Original, finish, load_probe  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32, PI32 = ctypes.POINTER(U8), ctypes.POINTER(U32), ctypes.POINTER(I32)

USERHEAP_MALLOC, USERHEAP_FREE, NEW, DELETE, ASSERT, FATAL = 0x648020, 0x648230, 0x7602a4, 0x7602b2, 0x644250, 0x644180
QPC, LEAVE_CS, ENTER_CS, INIT_CS, DELETE_CS = 0x77a0ac, 0x77a088, 0x77a08c, 0x77a0b0, 0x77a0b4
LINKUP_HEAP, TICKS_PER_MS, APP_GUID = 0x80a690, 0x80a630, 0x80a650

MSG_NEW, MSG_CTOR, MSG_DDTOR, MSG_SET, MSG_CLEAR, MSG_RECEIVE = 0x74a4b0, 0x74a4f0, 0x74a5a0, 0x74a600, 0x74a660, 0x74a6a0
PL_NEW, PL_CTOR0, PL_CTOR2, PL_DDTOR = 0x74a720, 0x74a760, 0x74a940, 0x74a910
PL_ADD_VERIFY, PL_AVERAGE, PL_REMOVE_VERIFY, PL_FULL, PL_DIFF = 0x74af50, 0x74b060, 0x74b110, 0x74b3f0, 0x74b420
PL_INCOMING, PL_NEXT, PL_JOIN, PL_LEAVE, PL_CLEARLIST, PL_IN_GROUP = (0x74b520, 0x74b690, 0x74b720, 0x74b7f0,
                                                                       0x74ba00, 0x74bbf0)
ML_CTOR, ML_DTOR, ML_ADD, ML_TOSS, ML_HEAD, ML_SIZE, ML_CLEAR, ML_CLEARLIST = (0x74cdd0, 0x74cde0, 0x74ce00, 0x74cec0,
                                                                               0x74cef0, 0x74cf00, 0x74cf50, 0x74d4f0)
LL_HEAD, LL_SIZE, LL_READ = 0x74a420, 0x74a450, 0x74a470
LL_DELS = [0x756e50, 0x756fb0, 0x757110, 0x757270, 0x7006f0]
TAGGER_CLEAR, GUID_CLEAR = 0x607810, 0x74d4b0
DPERR_BUFFERTOOSMALL = 0x8877001e

SIGNATURES = {
    'probe_lu_setup': ([U32, S], None), 'probe_lu_counter': ([U32], None), 'probe_lu_core_left': ([], U32),
    'probe_lu_asserts': ([], S), 'probe_lu_asserts_clear': ([], None), 'probe_lu_deleted': ([PI32, I32], I32),
    'probe_lu_msg_new': ([U32, U32], P), 'probe_lu_msg_delete': ([P], None), 'probe_lu_msg_buffer': ([P], PU8),
    'probe_lu_msg_set_buffer': ([P, ctypes.c_char_p, U32], U32), 'probe_lu_msg_clear': ([P], None),
    'probe_lu_msg_fields': ([P, PU32], None), 'probe_lu_msg_set_resend': ([P, U32], None),
    'probe_lu_msg_receive': ([P, I32, U32, ctypes.c_char_p, U32], I32),
    'probe_lu_player_new': ([], P), 'probe_lu_player_named': ([U32, S, S, U32], P),
    'probe_lu_player_delete': ([P], None), 'probe_lu_player_poke': ([P, I32, I32], None),
    'probe_lu_player_name': ([P, I32], P), 'probe_lu_player_latency': ([P, I32, I32], None), 'probe_lu_player_state': ([P, PI32], I32),
    'probe_lu_add_verify': ([P, P], None), 'probe_lu_remove_verify': ([P, I32], I32), 'probe_lu_full': ([P], I32),
    'probe_lu_difference': ([P], I32), 'probe_lu_average': ([P], I32), 'probe_lu_incoming': ([P, P, I32], I32),
    'probe_lu_next': ([P], I32), 'probe_lu_join': ([P, U32], None), 'probe_lu_leave': ([P, U32], None),
    'probe_lu_in_group': ([P, U32], I32),
    'probe_lu_plist_new': ([], P), 'probe_lu_plist_add': ([P, P], None), 'probe_lu_plist_current': ([P, I32], None),
    'probe_lu_plist_clear': ([P], I32),
    'probe_lu_list_new': ([], P), 'probe_lu_list_append': ([P, I32], None), 'probe_lu_list_current': ([P, I32], None),
    'probe_lu_list_del': ([P, I32], None), 'probe_lu_list_head': ([P], I32), 'probe_lu_list_read': ([P], I32),
    'probe_lu_list_size': ([P], I32), 'probe_lu_list_state': ([P, PI32], I32),
    'probe_lu_mlist_new': ([], P), 'probe_lu_mlist_delete': ([P], None), 'probe_lu_mlist_add': ([P, P], None),
    'probe_lu_mlist_toss': ([P], None), 'probe_lu_mlist_head': ([P], I32), 'probe_lu_mlist_size': ([P], I32),
    'probe_lu_mlist_clear': ([P], None), 'probe_lu_mlist_clear_list': ([P], None),
    'probe_lu_mlist_set_count': ([P, I32], None), 'probe_lu_mlist_state': ([P, PI32], I32),
    'probe_lu_tagger_clear': ([PU8], None), 'probe_lu_guid': ([PU8, I32], None),
}
TICKS = 1000
checks = 0


def fail(what):
    finish(False, f'FAIL: {what}')


def same(what, orig, port):
    global checks
    checks += 1
    if orig != port:
        fail(f'{what}: original {orig!r}, port {port!r}')


class LinkUp:
    def __init__(self):
        p = self.p = load_probe()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        p.probe_lu_setup(TICKS, str(scratch('test_linkup_lists')).encode())
        o = self.o = Original()
        self.outstanding = {}
        self.deleted = []
        self.asserts = []
        self.counter = 0
        self.msgs = {}
        self.by_id = {}
        self.players = {}
        o.u32(LINKUP_HEAP, o.alloc(0x40))
        o.u32(TICKS_PER_MS, TICKS)
        o.stub_function(USERHEAP_MALLOC, lambda o: self.malloc(o.arg(0)), 4)
        o.stub_function(USERHEAP_FREE, lambda o: self.free(o.arg(0)), 4)
        o.stub_function(NEW, lambda o: self.malloc(o.arg(0)))
        o.stub_function(DELETE, lambda o: self.free(o.arg(0)))
        o.stub_function(ASSERT, self.on_assert)
        o.stub_function(FATAL, self.on_fatal)
        o.stub_import(QPC, self.qpc, 4)
        for slot in (LEAVE_CS, ENTER_CS, INIT_CS, DELETE_CS):
            o.stub_import(slot, lambda o: 0, 4)
        o.uc.hook_add(UC_HOOK_CODE, self.player_deleting, begin=PL_DDTOR, end=PL_DDTOR)
        self.link_vtable = o.alloc(16)
        o.stub_import(self.link_vtable, self.link_deleted, 4)
        self.dp = o.alloc(4)
        dp_vtable = o.alloc(0x80)
        o.u32(self.dp, dp_vtable)
        o.stub_import(dp_vtable + 0x64, self.receive, 24)
        self.dp_result = (0, 0, b'')

    # ---- the original's stand-ins
    def malloc(self, size):
        a = self.o.alloc(max(size, 1))
        self.outstanding[a] = size
        return a

    def free(self, a):
        if a in self.msgs:
            self.deleted.append(self.msgs.pop(a))
        self.players.pop(a, None)
        self.outstanding.pop(a, None)
        return 0

    def player_deleting(self, uc, address, size, data):
        a = self.o.ecx
        if a in self.players:
            self.deleted.append(0x10000 + self.players[a])

    def text(self, a):
        if a == 0:
            return ''
        b = self.o.read(a, 300)
        return b[:b.index(0)].decode('latin1')

    def on_assert(self, o):
        if o.arg(0) == 0:
            self.asserts.append((o.arg(1), self.text(o.arg(2))))
        return 0

    def on_fatal(self, o):
        self.asserts.append((o.arg(0), self.text(o.arg(1))))
        return 0

    def qpc(self, o):
        o.u32(o.arg(0), self.counter)
        o.u32(o.arg(0) + 4, 0)
        return 1

    def link_deleted(self, o):
        if o.r32(o.ecx + 8) < 0x1000:
            self.deleted.append(o.r32(o.ecx + 8))
        return o.ecx

    def receive(self, o):
        result, frm, data = self.dp_result
        o.u32(o.arg(1), frm)
        room = o.r32(o.arg(5))
        o.u32(o.arg(5), len(data))
        if result == 0:
            o.write(o.arg(4), data[:room])
        return result

    # ---- checks shared by both sides
    def set_counter(self, value):
        self.counter = value & 0xffffffff
        self.p.probe_lu_counter(self.counter)

    def check_events(self, what):
        out = (I32 * 4096)()
        n = self.p.probe_lu_deleted(out, 4096)
        same(f'{what}: deleted', self.deleted, list(out[:n]))
        self.deleted = []
        port = self.p.probe_lu_asserts().decode('latin1').split('\n')[:-1]
        self.p.probe_lu_asserts_clear()
        same(f'{what}: asserts', len(self.asserts), len(port))
        for (code, msg), line in zip(self.asserts, port):
            want = f'{code:08X} - {msg}' if msg else ''
            same(f'{what}: assert text', want, line[:len(want)])
        self.asserts = []

    # ---- messages
    def new_msg(self, mid, size, data):
        o = self.o
        a = o.call(MSG_NEW, stack_args=(0x28,))
        o.call(MSG_CTOR, ecx=a, stack_args=(mid, size))
        self.msgs[a] = mid
        pm = self.p.probe_lu_msg_new(mid, size)
        self.by_id[mid] = (a, pm)
        if data:
            src = o.alloc(len(data))
            o.write(src, data)
            same('SetMessageBuffer', o.call(MSG_SET, ecx=a, stack_args=(src, len(data))),
                 self.p.probe_lu_msg_set_buffer(pm, data, len(data)))
        return a, pm

    def msg_fields(self, a, pm):
        o = self.o
        orig = [o.r32(a + off) for off in (4, 8, 0xc, 0x10, 0x14, 0x1c, 0x20, 0x24)]
        out = (U32 * 8)()
        self.p.probe_lu_msg_fields(pm, out)
        return orig, list(out)

    def del_msg(self, a, pm):
        self.o.call(MSG_DDTOR, ecx=a, stack_args=(1,))
        self.p.probe_lu_msg_delete(pm)


def test_messages(t, r):
    o, p = t.o, t.p
    for i in range(300):
        size = r.choice([1, 8, 0x40, 0x200])
        data = bytes(r.randrange(256) for _ in range(r.choice([0, 1, size // 2 + 1, size, size + 9])))
        a, pm = t.new_msg(1000 + i, size, data)
        same('message fields', *t.msg_fields(a, pm))
        n = o.r32(a + 4)
        same('message buffer', o.read(o.r32(a + 0x18), n), bytes(p.probe_lu_msg_buffer(pm)[:n]))
        o.u32(a + 0x20, 5), p.probe_lu_msg_set_resend(pm, 5)
        o.call(MSG_CLEAR, ecx=a), p.probe_lu_msg_clear(pm)
        same('Clear', *t.msg_fields(a, pm))
        result = r.choice([0, 0, 0, DPERR_BUFFERTOOSMALL, 0x88770118])
        got = bytes(r.randrange(256) for _ in range(r.randrange(1, size + 1)))
        frm = r.randrange(1, 1 << 32)
        t.dp_result = (result, frm, got)
        same('ReceiveMessage', o.call(MSG_RECEIVE, ecx=a, stack_args=(t.dp,)) & 0xffffffff,
             p.probe_lu_msg_receive(pm, ctypes.c_int32(result).value, frm, got, len(got)) & 0xffffffff)
        same('received fields', *t.msg_fields(a, pm))
        n = o.r32(a + 4)
        same('received buffer', o.read(o.r32(a + 0x18), n), bytes(p.probe_lu_msg_buffer(pm)[:n]))
        t.del_msg(a, pm)
        t.check_events('messages')


def player_state(t, a, pm):
    o = t.o
    out = (I32 * 4096)()
    n = t.p.probe_lu_player_state(pm, out)
    port = list(out[:n])

    def mid(m):
        return t.msgs.get(m, '?') if m else 0

    def link_msg(link):
        return mid(o.r32(link + 8)) if link else -1

    def link_group(link):
        return ctypes.c_int32(o.r32(o.r32(link + 8))).value if link else -1

    s = lambda off: ctypes.c_int32(o.r32(a + off)).value  # noqa: E731
    orig = [s(0x184), s(0x188), s(0x59c)] + [s(0x5a0 + 4 * i) for i in range(5)]
    orig += [s(0x5b4), o.read(a + 0x5d0, 1)[0], o.read(a + 0x5d1, 1)[0], o.read(a + 0x5d2, 1)[0], s(0x5d4)]
    orig += [s(0x5d8), s(0x5dc), s(0x5e0), s(0x5e4), s(0x5e8), s(0x5ec)]
    vcount = s(0x194)
    orig += [vcount, link_msg(o.r32(a + 0x18c)), link_msg(o.r32(a + 0x190))]
    gcount = s(0x5f8)
    orig += [gcount, link_group(o.r32(a + 0x5f0)), link_group(o.r32(a + 0x5f4))]
    orig += [mid(o.r32(a + 0x19c + 4 * i)) for i in range(256)]
    at, k = o.r32(a + 0x198), 0
    while at and k < vcount + 2:
        orig.append(link_msg(at))
        at, k = o.r32(at + 4), k + 1
    at = o.r32(a + 0x5fc)
    while at and len(orig) < 2000:
        orig.append(link_group(at))
        at = o.r32(at + 4)
    return orig, port


def new_player(t, r, pid):
    o, p = t.o, t.p
    a = o.call(PL_NEW, stack_args=(0x600,))
    if r.random() < 0.2:
        o.call(PL_CTOR0, ecx=a)
        pm = p.probe_lu_player_new()
    else:
        names = [bytes(r.choice(b'abcXYZ ') for _ in range(r.choice([0, 3, 0x7e, 0x7f, 0x90, 0xff, 0x120])))
                 if r.random() < 0.9 else None for _ in range(2)]
        cells = [o.alloc(len(n) + 1) if n is not None else 0 for n in names]
        for c, n in zip(cells, names):
            if n is not None:
                o.write(c, n + b'\0')
        name = o.alloc(16)
        o.write(name, struct.pack('<IIII', 16, 0, *cells))
        idcell = o.alloc(4)
        o.u32(idcell, pid)
        flags = r.randrange(1 << 32)
        o.call(PL_CTOR2, ecx=a, stack_args=(idcell, name, flags))
        pm = p.probe_lu_player_named(pid, names[0], names[1], flags)
        for which, off, cap in ((0, 4, 0x7f), (1, 0x84, 0xff)):
            port = ctypes.string_at(p.probe_lu_player_name(pm, which), cap)
            same('player name', o.read(a + off, cap).split(b'\0')[0], port.split(b'\0')[0])
    t.players[a] = o.r32(a + 0x184)
    return a, pm


def test_players(t, r):
    o, p = t.o, t.p
    next_id = 1
    for game in range(12):
        a, pm = new_player(t, r, 50 + game)
        number = r.randrange(6)
        send = r.randrange(256)
        o.u32(a + 0x5d8, number), o.write(a + 0x5d0, bytes([send]))
        p.probe_lu_player_poke(pm, number, send)
        counts = []
        groups = list(range(1, 9))
        for step in range(500):
            t.set_counter(t.counter + r.randrange(0, 50 * TICKS))
            op = r.randrange(12)
            what = f'game {game} step {step} op {op}'
            if op in (0, 1):
                count = r.randrange(256) if not counts or r.random() < 0.3 else r.choice(counts)
                data = bytearray(r.randrange(256) for _ in range(16))
                data[2 + number] = count
                counts.append(count)
                ma, mp = t.new_msg(next_id, 16, bytes(data))
                next_id += 1
                if r.random() < 0.3:
                    o.u32(ma + 0x20, 1), p.probe_lu_msg_set_resend(mp, 1)
                o.call(PL_ADD_VERIFY, ecx=a, stack_args=(ma,))
                p.probe_lu_add_verify(pm, mp)
            elif op == 2:
                count = r.choice(counts) if counts and r.random() < 0.8 else r.randrange(256)
                got = o.call(PL_REMOVE_VERIFY, ecx=a, stack_args=(count,))
                same(what + ' RemoveFromVerifyList', t.msgs.get(got, 0) if got else 0,
                     p.probe_lu_remove_verify(pm, count))
            elif op == 3:
                send = r.randrange(256)
                o.write(a + 0x5d0, bytes([send]))
                p.probe_lu_player_poke(pm, number, send)
                same(what + ' VerifyCountDifference', ctypes.c_int32(o.call(PL_DIFF, ecx=a)).value,
                     p.probe_lu_difference(pm))
                same(what + ' IsVerifyListFull', o.call(PL_FULL, ecx=a), p.probe_lu_full(pm))
            elif op == 4:
                same(what + ' AverageLatency', ctypes.c_int32(o.call(PL_AVERAGE, ecx=a)).value, p.probe_lu_average(pm))
            elif op in (5, 6):
                nxt = o.read(a + 0x5d2, 1)[0]
                count = (nxt + r.choice([0, 0, 1, 2, 5, 0x7f, 0x80, 0xff, r.randrange(256)])) & 0xff
                data = bytearray(r.randrange(256) for _ in range(8))
                guaranteed = r.random() < 0.95
                data[1] = (data[1] | 0x10) if guaranteed else (data[1] & ~0x10)
                ma, mp = t.new_msg(next_id, 8, bytes(data))
                next_id += 1
                kept = o.call(PL_INCOMING, ecx=a, stack_args=(ma, count))
                same(what + ' HandleIncomingMessage', kept, p.probe_lu_incoming(pm, mp, count))
            elif op == 7:
                got = o.call(PL_NEXT, ecx=a)
                port = p.probe_lu_next(pm)
                same(what + ' NextMessageToProcess', t.msgs.get(got, 0) if got else 0, port)
            elif op == 8:
                g = r.choice(groups)
                o.call(PL_JOIN, ecx=a, stack_args=(g,))
                p.probe_lu_join(pm, g)
            elif op == 9:
                g = r.choice(groups + [99])
                o.call(PL_LEAVE, ecx=a, stack_args=(g,))
                p.probe_lu_leave(pm, g)
            elif op == 10:
                g = r.choice(groups + [99])
                same(what + ' IsInGroup', o.call(PL_IN_GROUP, ecx=a, stack_args=(g,)), p.probe_lu_in_group(pm, g))
            else:
                k = r.randrange(5)
                v = r.randrange(-5, 3000)
                o.u32(a + 0x5a0 + 4 * k, v)
                p.probe_lu_player_latency(pm, k, v)
                same(what + ' AverageLatency', ctypes.c_int32(o.call(PL_AVERAGE, ecx=a)).value, p.probe_lu_average(pm))
            same(what + ' state', *player_state(t, a, pm))
            t.check_events(what)
        o.call(PL_DDTOR, ecx=a, stack_args=(1,))
        p.probe_lu_player_delete(pm)
        t.check_events(f'game {game} destroyed')
        for ma, mp in list(t.by_id.values()):
            if ma in t.msgs:
                t.del_msg(ma, mp)
        t.check_events(f'game {game} messages')


def test_clear_list(t, r):
    o, p = t.o, t.p
    for round_ in range(40):
        n = r.randrange(0, 7)
        lst = o.alloc(16)
        o.write(lst, bytes(16))
        pl = p.probe_lu_plist_new()
        made = []
        for i in range(n):
            a, pm = new_player(t, r, 200 + i)
            made.append((a, pm))
            link = o.alloc(12)
            o.write(link, struct.pack('<III', t.link_vtable, 0, a))
            if o.r32(lst + 0xc) == 0:
                o.u32(lst + 0xc, link)
            else:
                o.u32(o.r32(lst) + 4, link)
            o.u32(lst, link)
            o.u32(lst + 8, o.r32(lst + 8) + 1)
            p.probe_lu_plist_add(pl, pm)
        o.call(PL_CLEARLIST, stack_args=(lst,))
        left = p.probe_lu_plist_clear(pl)
        same('ClearList count', o.r32(lst + 8), left)
        t.check_events(f'ClearList round {round_}')


def test_lists(t, r):
    o, p = t.o, t.p
    for del_fn in LL_DELS:
        for round_ in range(200):
            n = r.randrange(1, 9)
            lst = o.alloc(16)
            o.write(lst, bytes(16))
            pl = p.probe_lu_list_new()
            links = {}
            for i in range(n):
                item = 100 + i
                link = o.alloc(12)
                o.write(link, struct.pack('<III', t.link_vtable, 0, item))
                links[link] = item
                if o.r32(lst + 0xc) == 0:
                    o.u32(lst + 0xc, link)
                else:
                    o.u32(o.r32(lst) + 4, link)
                o.u32(lst, link)
                o.u32(lst + 8, o.r32(lst + 8) + 1)
                p.probe_lu_list_append(pl, item)

            def state():
                ident = lambda a: o.r32(a + 8) if a else -1  # noqa: E731
                count = ctypes.c_int32(o.r32(lst + 8)).value
                orig = [count, ident(o.r32(lst)), ident(o.r32(lst + 4))]
                at = o.r32(lst + 0xc)
                while at and len(orig) < 3 + count + 2:
                    orig.append(ident(at))
                    at = o.r32(at + 4)
                out = (I32 * 64)()
                k = p.probe_lu_list_state(pl, out)
                return orig, list(out[:k])

            cur = r.randrange(n + 1)
            at = o.r32(lst + 0xc)
            for _ in range(cur):
                at = o.r32(at + 4) if at else 0
            o.u32(lst + 4, at)
            p.probe_lu_list_current(pl, cur)
            for step in range(12):
                if o.r32(lst + 0xc) == 0:
                    break
                what = f'Del {del_fn:#x} round {round_} step {step}'
                k = r.randrange(5)
                if k == 0 and del_fn == LL_DELS[3]:
                    same(what + ' Head', o.call(LL_HEAD, ecx=lst), p.probe_lu_list_head(pl))
                elif k == 1 and del_fn == LL_DELS[3]:
                    same(what + ' ReadAndNext', o.call(LL_READ, ecx=lst), p.probe_lu_list_read(pl))
                    same(what + ' Size', o.call(LL_SIZE, ecx=lst), p.probe_lu_list_size(pl))
                else:
                    item = 100 + r.randrange(n + 2)
                    o.call(del_fn, ecx=lst, stack_args=(item,))
                    p.probe_lu_list_del(pl, item)
                same(what, *state())
                t.check_events(what)


def test_msg_lists(t, r):
    o, p = t.o, t.p
    mid = 5000
    for round_ in range(60):
        lst = o.alloc(12)
        o.call(ML_CTOR, ecx=lst)
        pl = p.probe_lu_mlist_new()
        made = []
        for step in range(60):
            k = r.randrange(9)
            what = f'msglist round {round_} step {step} op {k}'
            if k <= 3:
                ma, mp = t.new_msg(mid, 4, b'')
                mid += 1
                made.append((ma, mp))
                o.call(ML_ADD, ecx=lst, stack_args=(ma,))
                p.probe_lu_mlist_add(pl, mp)
            elif k == 4:
                o.call(ML_TOSS, ecx=lst), p.probe_lu_mlist_toss(pl)
            elif k == 5:
                got = o.call(ML_HEAD, ecx=lst)
                same(what, t.msgs.get(got, 0) if got else 0, p.probe_lu_mlist_head(pl))
            elif k == 6:
                same(what, ctypes.c_int32(o.call(ML_SIZE, ecx=lst)).value, p.probe_lu_mlist_size(pl))
            elif k == 7:
                if r.random() < 0.5:
                    o.call(ML_CLEAR, ecx=lst), p.probe_lu_mlist_clear(pl)
                else:
                    o.call(ML_CLEARLIST, stack_args=(lst,)), p.probe_lu_mlist_clear_list(pl)
            else:
                good = o.r32(lst + 4)
                bad = good + r.choice([1, 2, -1])
                o.u32(lst + 4, bad), p.probe_lu_mlist_set_count(pl, bad)
                same(what + ' trashed', ctypes.c_int32(o.call(ML_SIZE, ecx=lst)).value, p.probe_lu_mlist_size(pl))
                t.check_events(what + ' trashed')
                o.u32(lst + 4, good), p.probe_lu_mlist_set_count(pl, good)
            count = ctypes.c_int32(o.r32(lst + 4)).value
            orig = [count]
            at = o.r32(lst + 8)
            while at and len(orig) < 64:
                orig.append(t.msgs.get(o.r32(at + 8), '?'))
                at = o.r32(at + 4)
            out = (I32 * 64)()
            n = p.probe_lu_mlist_state(pl, out)
            same(what + ' state', orig, list(out[:n]))
            t.check_events(what)
        o.call(ML_DTOR, ecx=lst), p.probe_lu_mlist_delete(pl)
        for ma, mp in made:
            t.del_msg(ma, mp)
        t.check_events(f'msglist round {round_} end')


def test_small(t, r):
    o, p = t.o, t.p
    for _ in range(20):
        tags = bytes(r.randrange(256) for _ in range(8))
        a = o.alloc(8)
        o.write(a, tags)
        o.call(TAGGER_CLEAR, ecx=a)
        cell = (U8 * 8)(*tags)
        p.probe_lu_tagger_clear(cell)
        same('MessageTagger::Clear', o.read(a, 8), bytes(cell))
        guid = bytes(r.randrange(256) for _ in range(16))
        o.write(APP_GUID, guid)
        io = (U8 * 16)(*guid)
        p.probe_lu_guid(io, 0)
        o.call(GUID_CLEAR)
        p.probe_lu_guid(io, 1)
        same('thisAppGUID cleared', o.read(APP_GUID, 16), bytes(io))


def main():
    t = LinkUp()
    r = random.Random(int(sys.argv[1]) if len(sys.argv) > 1 else 269)
    before = t.p.probe_lu_core_left()
    test_small(t, r)
    test_messages(t, r)
    test_lists(t, r)
    test_msg_lists(t, r)
    test_clear_list(t, r)
    test_players(t, r)
    same('the port heap back where it started', before, t.p.probe_lu_core_left())
    finish(True, f'ok: {checks} checks')


if __name__ == '__main__':
    main()
