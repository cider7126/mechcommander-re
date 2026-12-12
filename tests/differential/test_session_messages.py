"""SessionManager's guaranteed layer (MC1-274, N7) against the original x86.

    .venv/bin/python tests/differential/test_session_messages.py [games] [seed]

Each game makes a manager on both sides (test_session_players.py's harness), fills its empty queue, gives it players
(enumerated, one of them this machine's), numbers and groups, then makes random calls: the sends (to a player, a
group, the server, everyone, SendMessageA), the receive (ReceiveThread and ProcessMessages over an inbox of the other
players' messages: guaranteed ones with their counts, verifies of what was sent, the id message, the not guaranteed
and the removed), ProcessApplicationMessages and ProcessGuaranteedMessages, the resends (UpdateGuaranteedMessages,
UpdatePlayerGuaranteedMessages, with the clock moved on), the pre-id lists, pings and latencies (SendPing,
HandlePingUpdate, SendLatencyInfo, ProcessLatencyMessage, TallyLatencies), the players in group messages, the file
transfers (BroadcastFile, a file received in pieces, UpdateFilesToSend), HandleApplicationMessage on every type, and
the never called (SendVerifies, ShiftPointerArray). After each: test_session_players.py's comparison, then every
player's verify list and incoming messages, the six verify buffers, the four message lists, the files, the counters.

Stood in for on both sides: DirectPlay (Send logged with its bytes and given a result; Receive answering the inbox),
the clocks (QueryPerformanceCounter, timeGetTime), the application, file and transfer callbacks (logged). Left out,
guarded in the port (docs/fixes.md, tests/test_linkup_bounds.cpp): verifies, server numbers and ping counts past the
message or the object, unterminated file names, file pieces under 9 bytes, the empty queue run out, a latency or group
message from no one, more than six players for SendPing.
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
import test_linkup_records as lr  # noqa: E402
import test_session_players as sp  # noqa: E402
import test_sessionmanager as sm  # noqa: E402
from original import STACK_TOP, finish  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32 = ctypes.POINTER(U8), ctypes.POINTER(U32)
same = ll.same
END = 0xffffffff
items, links = sp.items, sp.links

SEND_VERIFIES, PROCESS, SHIFT, PROCESS_GUARANTEED, PROCESS_APP = 0x751b70, 0x751c70, 0x751d50, 0x751e50, 0x751fa0
RECEIVE, RT_PROCESS, RT_NEW, RT_ID, RT_PLAYER = 0x752030, 0x7521b0, 0x752740, 0x752860, 0x752910
UPDATE_PLAYER, UPDATE_ALL, UPDATE_FILES, SETUP_COUNTS, PING, COMPARE = (0x7529b0, 0x752b10, 0x752bc0, 0x752df0,
                                                                        0x752f80, 0x753140)
IN_GROUP, PRE_ID, TO_GROUP, LIST_FOR_GROUP, TALLY, LATENCY_MSG, LATENCY_INFO = (0x7531c0, 0x753360, 0x753470, 0x7539d0,
                                                                                0x753b30, 0x753c10, 0x753d10)
TO_PLAYER, TO_SERVER_G, BROADCAST, TO_SERVER, SEND_A, BROADCAST_FILE, FROM_INFO = (0x753f80, 0x7541b0, 0x754260,
                                                                                   0x754280, 0x754350, 0x7543f0,
                                                                                   0x754570)
HANDLE_APP, PING_UPDATE = 0x7558d0, 0x756030
IN_RECEIVE_THREAD, MANAGER = 0x80a67c, 0x80a684

SIGNATURES = {
    'probe_sm7_inbox_left': ([], I32), 'probe_sm7_inbox_clear': ([], None), 'probe_sm7_msg_from': ([P, U32], None),
    'probe_sm7_msg_to': ([P, U32], None), 'probe_sm7_verify_bytes': ([P, PU8], None),
    'probe_sm7_zero_allocs': ([I32], None),
    'probe_sm7_set': ([P, I32, U32], None), 'probe_sm7_player_set': ([P, I32, I32, U32], None),
    'probe_sm7_list_add': ([P, I32, P], None), 'probe_sm7_state': ([P, PU32], I32),
    'probe_sm7_call': ([P, I32, U32, U32, U32, P, S, S, PU8], I32),
}
PLAYER_IDS = sp.PLAYER_IDS
GROUP_IDS = sp.GROUP_IDS
FOLDERS = [b'sub', b'a\\b']


class Messages(sp.Players):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.app_callback = o.code(b'\xc3')
        o.stub_function(self.app_callback, self.app_called, 0)
        self.file_callback = o.code(b'\xc3')
        o.stub_function(self.file_callback, lambda o: self.logged([0x128, o.arg(1)] + self.text_at(o.arg(0))), 0)
        self.file_done = o.code(b'\xc3')
        o.stub_function(self.file_done, lambda o: self.logged([0x24, o.arg(1)] + self.text_at(o.arg(0))), 0)
        for side in ('orig', 'port'):
            for d in ('sub', 'a/b'):
                (self.folder / side / d).mkdir(parents=True, exist_ok=True)

    def app_called(self, o):
        msg = o.arg(0)
        size = o.r32(msg + 4)
        return self.logged([0x110, o.r32(msg + 0xc), size, o.arg(1)] + self.bytes_at(o.r32(msg + 0x18), size))

    def check7(self, what, a, m):
        self.check6(what, a, m)
        orig = n7_state(self, a)
        out = (U32 * 262144)()
        n = self.p.probe_sm7_state(m, out)
        port = list(out[:n])
        if orig != port:
            at = next((i for i, (x, y) in enumerate(zip(orig, port)) if x != y), min(len(orig), len(port)))
            same(f'{what} messages (at {at} of {len(orig)}, {len(port)})', orig[max(at - 8, 0):at + 8],
                 port[max(at - 8, 0):at + 8])

    def message(self, mid, frm, data, size=0x200):
        ma, pm = self.new_msg(mid, size, data)
        self.o.u32(ma + 0xc, frm)
        self.p.probe_sm7_msg_from(pm, frm)
        return ma, pm


def message_words(o, msg):
    out = [o.r32(msg + off) for off in (4, 8, 0xc, 0x10, 0x1c, 0x20, 0x24)]
    n = min(o.r32(msg + 4), o.r32(msg + 0x14))
    return out + list(o.read(o.r32(msg + 0x18), n)) + [END]


def text_words(t, a):
    return [c for c in t.text(a).encode('latin1')] + [END]


def n7_state(t, a):
    o = t.o
    r32 = o.r32
    out = []
    for p in items(o, a + 0x24):
        out.append(r32(p + 0x194))
        for msg in items(o, p + 0x18c):
            out += message_words(o, msg)
        out += [r32(p + 0x59c)] + [r32(p + 0x5a0 + 4 * i) for i in range(5)] + [r32(p + 0x5b4)]
        out += [o.read(p + 0x5d1, 1)[0], o.read(p + 0x5d2, 1)[0], r32(p + 0x5d4), r32(p + 0x5e0), r32(p + 0x5e8)]
        for i in range(0x100):
            msg = r32(p + 0x19c + 4 * i)
            if msg:
                out += [i] + message_words(o, msg)
        out.append(END)
    for i in range(6):
        b = r32(a + 0xb4c + 4 * i)
        out += list(o.read(b, 3 + o.read(b + 2, 1)[0] * 6)) + [END]
    for off in (0x4c, 0x50, 0x54, 0x58):
        lst = r32(a + off)
        out.append(r32(lst + 4))
        at = r32(lst + 8)
        while at:
            out += message_words(o, r32(at + 8))
            at = r32(at + 4)
    for off in (0x5c, 0x6c):
        out.append(r32(a + off + 8))
        for f in items(o, a + off):
            out += [r32(f + 0xc), r32(f + 0x1c), int(r32(f + 0x24) != 0)]
            out += text_words(t, r32(f + 0x14)) + text_words(t, r32(f + 0x18))
    out += [r32(a + 0xb44), r32(a + 0xb94), r32(a + 0xb98), r32(IN_RECEIVE_THREAD), r32(r32(a + 0x44) + 4)]
    return out


def call7(t, a, m, op, orig_addr, orig_args, a_=0, b=0, c=0, msg=(0, None), text=None, text2=None, data=None,
          ecx=True):
    """op on both sides; data (bytes) is the message both sides send, compared after. Results as (orig, port)."""
    o = t.o
    t.ops[op] = t.ops.get(op, 0) + 1
    buf = (U8 * 0x200)()
    if data is not None:
        buf[:len(data)] = list(data)
    port = t.p.probe_sm7_call(m, op, a_ & 0xffffffff, b & 0xffffffff, c & 0xffffffff, msg[1], text, text2, buf)
    args = [x(o) if callable(x) else x for x in orig_args]
    # SendPing's message is stack the original never clears (the port's starts zeroed, docs/fixes.md): a clean stack
    o.write(STACK_TOP - 0x9000, bytes(0x8000))
    orig = o.call(orig_addr, ecx=a if ecx else 0, stack_args=tuple(args))
    return orig, port & 0xffffffff, buf


def players_of(t, a):
    return sp.players_of(t, a)


def pick_body(r, kind, size):
    body = bytearray(r.randrange(256) for _ in range(size))
    struct.pack_into('<H', body, 0, kind)
    for i in range(2, min(8, size)):
        body[i] = 0
    return body


def game(t, r, number):
    o, p = t.o, t.p
    p.probe_sm6_fresh_heap()
    a, m = sm.make(t, r, 100 + number)
    what = f'game {number}'
    lobby = int(r.random() < 0.15)
    globals_ = [0] * 6 + [r.choice([0, 0, 1]), 0, 0, lobby]
    for i in range(6):
        o.u32(sp.NEW_PLAYER_NUMBERS + 4 * i, 0)
    o.u32(sp.SESSION_LOCKED, globals_[6])
    o.u32(sp.DISABLED_CALLER_ID, 0)
    o.u32(sp.REMOVING, 0)
    o.u32(sp.FROM_LOBBY, lobby)
    p.probe_sm6_globals(1, (U32 * 10)(*globals_))
    mid = t.fill_queue(a, m, 100000 * (number + 1), 200)
    # the verify buffers as the heap left them (the original never clears them before the first receive)
    verify = (U8 * 0xd800)()
    p.probe_sm7_verify_bytes(m, verify)
    o.write(o.r32(a + 0xb48), bytes(verify))
    # the players: this machine's first or among them
    ids = r.sample(PLAYER_IDS, r.randrange(2, 7))
    me = r.choice(ids)
    o.u32(a + 0xc0, me)
    p.probe_sm6_set(m, 5, me)
    for pid in ids:
        dp = o.alloc(16)
        name = f'P{pid}'.encode()
        o.write(dp, struct.pack('<4I', 16, 0, t.cstr(name), 0))
        sp.call(t, a, m, what + ' players', 0, sp.ENUM_PLAYERS_CB, (pid, 1, dp, 0, a), pid, 1, 0, 1, name,
                orig_ecx=False)
    numbers = r.sample(range(6), len(ids))
    for i, x in enumerate(players_of(t, a)):
        n = numbers[i] if r.random() < 0.9 else -1
        o.u32(x['at'] + 0x5d8, n & 0xffffffff)
        p.probe_sm6_player_set(m, i, 2, n & 0xffffffff)
        o.u32(x['at'] + 0x5e4, 1)
        p.probe_sm6_player_set(m, i, 1, 1)
    for field, value in ((1, r.choice([0, 1])), (2, r.choice([1, 1, 1, 0]))):
        o.u32(a + sp.SET_FIELDS[field], value)
        p.probe_sm6_set(m, field, value)
    server = r.choice(ids)
    o.u32(a + 0xc4, server)
    p.probe_sm7_set(m, 5, server)
    o.u32(a + 0xb98, 100)
    p.probe_sm7_set(m, 2, 100)
    for gid in r.sample(GROUP_IDS, r.randrange(0, 3)):
        dp = o.alloc(16)
        o.write(dp, struct.pack('<4I', 16, 0, t.cstr(b'g'), 0))
        sp.call(t, a, m, what + ' groups', 1, sp.ENUM_GROUPS_CB, (gid, 0, dp, 0, a), gid, 0, 0, 1, b'g', orig_ecx=False)
        for pid in ids:
            if r.random() < 0.6:
                sp.call(t, a, m, what + ' group players', 17, sp.ADD_TO_GROUP, (gid, pid), gid, pid)
    if r.random() < 0.8:
        o.u32(a + 0x110, t.app_callback)
        o.u32(a + 0x114, 0x77)
        p.probe_sm7_set(m, 0, 0x77)
    if r.random() < 0.8:
        o.u32(a + 0x128, t.file_callback)
        o.u32(a + 0x12c, 0x66)
        p.probe_sm7_set(m, 1, 0x66)
    clock = r.randrange(1 << 31)
    t.set_counter(clock)
    t.set_ms(clock // 1000)
    t.check7(what + ' set', a, m)
    receiving = {}  # a transfer being received: id -> its folder place and name
    for step in range(r.randrange(60, 120)):
        w = f'{what} step {step}'
        if o.r32(o.r32(a + 0x44) + 4) < 60:
            mid = t.fill_queue(a, m, mid, 100)
        t.set_send_result(r.choice([0, 0, 0, 0x88770096]))
        clock += r.choice([0, 1000, 50 * 1000, 900 * 1000, 2000 * 1000, 5000 * 1000])
        t.set_counter(clock)
        t.set_ms(clock // 1000 + r.choice([0, 0, 3]))
        players = players_of(t, a)
        local = o.r32(a + 0xc8)
        local_n = ctypes.c_int32(o.r32(local + 0x5d8)).value if local else None
        others = [x for x in players if x['at'] != local]
        groups = [o.r32(g + 4) for g in items(o, a + 0x34)]
        pid = r.choice(PLAYER_IDS + [0])
        k = r.randrange(42)
        k = 25 if k >= 34 else k  # (more HandleApplicationMessage: the files take a begin and its pieces)
        if k <= 2:  # a guaranteed send to a player
            kind = r.choice([0x10, 0x20, 0xf, 9, 0x810]) | r.choice([0, 0x1000])
            data = pick_body(r, kind, r.randrange(8, 0x40))
            to = r.choice([x['id'] for x in others] + [pid])
            count = r.choice([0, 1])
            msg = t.cstr(bytes(data))
            orig, port, buf = call7(t, a, m, 21, TO_PLAYER, (to, msg, len(data), count), to, len(data), count,
                                    data=data)
            same(w + ' player message', o.read(msg, len(data)), bytes(buf[:len(data)]))
        elif k <= 4:  # to a group or everyone
            gid = r.choice([0, 0] + groups)
            data = pick_body(r, r.choice([0x10, 0x20, 0x810]), r.randrange(8, 0x40))
            msg = t.cstr(bytes(data))
            orig, port, buf = call7(t, a, m, 16, TO_GROUP, (gid, msg, len(data)), gid, len(data), data=data)
            same(w + ' group message', o.read(msg, len(data)), bytes(buf[:len(data)]))
        elif k == 5:  # to the server, guaranteed or not
            data = pick_body(r, r.choice([0x10, 0x1010]), r.randrange(8, 0x40))
            if r.random() < 0.5:
                call7(t, a, m, 22, TO_SERVER_G, (lambda o_: t.cstr(bytes(data)), len(data)), 0, len(data), data=data)
            else:
                call7(t, a, m, 24, TO_SERVER, (lambda o_: t.cstr(bytes(data)), len(data)), 0, len(data), data=data)
        elif k == 6:  # everyone, not guaranteed; SendMessageA
            data = pick_body(r, 0x30, r.randrange(8, 0x240))
            if r.random() < 0.5:
                call7(t, a, m, 23, BROADCAST, (lambda o_: t.cstr(bytes(data)), len(data)), 0, len(data),
                      data=data[:0x200])
            else:
                to = r.choice([x['id'] for x in players] + [pid])
                orig, port, _ = call7(t, a, m, 25, SEND_A, (to, lambda o_: t.cstr(bytes(data)), len(data)), to,
                                      len(data), data=data[:0x200])
                same(w + ' SendMessageA', orig, port)
        elif k <= 12 and local:  # an inbox from the other players, then ReceiveThread or ProcessMessages
            for _ in range(r.randrange(1, 6)):
                inbox_message(t, r, a, local_n, others, players)
            if k <= 9:
                orig, port, _ = call7(t, a, m, 4, RECEIVE, ())
                same(w + ' ReceiveThread', orig, port)
            else:
                if o.r32(MANAGER) != a:  # (SendPing's sort reads GetGlobalPointer's manager)
                    o.u32(a + 0xb94, END)
                    p.probe_sm7_set(m, 3, END)
                call7(t, a, m, 1, PROCESS, ())
            t.inbox = []
            p.probe_sm7_inbox_clear()
        elif k == 13:
            orig, port, _ = call7(t, a, m, 3, PROCESS_APP, ())
            same(w + ' ProcessApplicationMessages', orig, port)
        elif k == 14:
            call7(t, a, m, 2, PROCESS_GUARANTEED, ())
        elif k == 15:
            call7(t, a, m, 10, UPDATE_ALL, ())
        elif k == 16 and players:
            i = r.randrange(len(players))
            call7(t, a, m, 9, UPDATE_PLAYER, (players[i]['at'], clock), i, clock)
        elif k == 17:
            call7(t, a, m, 15, PRE_ID, ())
        elif k == 18 and local and o.r32(MANAGER) == a and len(players) <= 6:
            orig, port, _ = call7(t, a, m, 13, PING, ())
        elif k == 19 and local:
            call7(t, a, m, 20, LATENCY_INFO, ())
            orig, port, _ = call7(t, a, m, 18, TALLY, ())
            same(w + ' TallyLatencies', orig, port)
        elif k == 20 and players:  # a latency message from a player
            x = r.choice(players)
            data = struct.pack('<HHII', 0x100c, 0, 0, r.choice([0, 0, 40, 300]))
            call7(t, a, m, 19, LATENCY_MSG, (lambda o_: t.cstr(data), x['id']), x['id'], data=data)
        elif k == 21:  # the players in group messages
            to = r.choice([0] + [x['id'] for x in others])
            call7(t, a, m, 14, IN_GROUP, (to,), to)
        elif k == 22 and groups:
            gid = r.choice(groups)
            lst = o.alloc(0x10)
            o.write(lst, bytes(0x10))
            orig, port, buf = call7(t, a, m, 17, LIST_FOR_GROUP, (gid, lst), gid)
            same(w + ' GetPlayerListForGroup', [sp.index_in(o, a + 0x24, x) & 0xff for x in items(o, lst)],
                 list(buf[:port]))
        elif k == 23:
            n = r.randrange(-1, 7)
            orig, port, _ = call7(t, a, m, 7, RT_ID, (n & 0xffffffff,), n)
            same(w + ' RTGetIDFromPlayerNumber', orig, port)
            orig, port, _ = call7(t, a, m, 8, RT_PLAYER, (pid,), pid)
            same(w + ' RTGetPlayer', sp.index_in(o, a + 0x24, orig) & 0xffffffff, port)
        elif k == 24:  # SetupMessageSendCounts on the players or a group's
            gid = r.choice([0] + groups)
            data = pick_body(r, 0x20, 0x10)
            msg = t.cstr(bytes(data))
            if gid:
                lst = o.alloc(0x10)
                o.write(lst, bytes(0x10))
                o.call(LIST_FOR_GROUP, ecx=a, stack_args=(gid, lst))
            else:
                lst = a + 0x24
            orig, port, buf = call7(t, a, m, 12, SETUP_COUNTS, (msg, lst), gid, data=data)
            same(w + ' SetupMessageSendCounts', o.read(msg, 0x10), bytes(buf[:0x10]))
        elif k == 25:  # HandleApplicationMessage
            mid += 1
            kind, body = app_body(t, r, a, players, receiving, groups)
            frm = r.choice([x['id'] for x in players] + [o.r32(a + 0xc4)])
            if kind == 0xc:  # (a latency message from no one: guarded)
                frm = r.choice([x['id'] for x in players])
            ma, pm = t.message(mid, frm, body)
            if kind == 10 and r.random() < 0.5:
                call7(t, a, m, 29, PING_UPDATE, (ma,), msg=(ma, pm))
                o.call(sm.SM_QUEUE_ADD, ecx=a, stack_args=(ma,))
                p.probe_sm_queue_add(m, pm)
            else:
                call7(t, a, m, 28, HANDLE_APP, (ma,), msg=(ma, pm))
            t.count(f'type {kind}')
            if o.r32(a + 0x74):
                t.count('receiving')
        elif k == 26 and len(receiving) < 3 and r.random() < 0.5:  # BroadcastFile
            name, place, folder = new_file(t, r)
            done = r.random() < 0.5
            orig, port, _ = call7(t, a, m, 26, BROADCAST_FILE, (t.cstr(name), t.cstr(folder),
                                                                t.file_done if done else 0), 0, 0, int(done),
                                  text=name, text2=folder)
            same(w + ' BroadcastFile', orig, port)
        elif k == 27 and o.r32(a + 0x64):  # UpdateFilesToSend (never called; preserved)
            call7(t, a, m, 11, UPDATE_FILES, ())
        elif k == 28:
            orig, port, _ = call7(t, a, m, 0, SEND_VERIFIES, ())
            same(w + ' SendVerifies', orig, port)
        elif k == 29:  # SendMessageFromInfo on a message of a pre-id list's kind
            mid += 1
            kind = r.choice([0x10, 0x810, 0x1010, 0x1810])
            to = r.choice([0, 0] + [x['id'] for x in players] + groups)
            if kind & 0x800 and to and to not in groups:
                to = 0
            ma, pm = t.message(mid, 0, bytes(pick_body(r, kind, r.randrange(8, 0x30))))
            o.u32(ma + 8, to)
            p.probe_sm7_msg_to(pm, to)
            call7(t, a, m, 27, FROM_INFO, (ma,), msg=(ma, pm))
            o.u32(ma + 8, mid)
            p.probe_sm7_msg_to(pm, mid)
            o.call(sm.SM_QUEUE_ADD, ecx=a, stack_args=(ma,))
            p.probe_sm_queue_add(m, pm)
        elif k == 30:  # ShiftPointerArray (never called; preserved)
            words = [r.randrange(1 << 32) for _ in range(10)]
            arr = o.alloc(40)
            o.write(arr, struct.pack('<10I', *words))
            frm, last = sorted(r.sample(range(10), 2))
            orig, port, buf = call7(t, a, m, 30, SHIFT, (arr, frm, last), frm, last, data=struct.pack('<10I', *words),
                                    ecx=False)
            same(w + ' ShiftPointerArray', o.read(arr, 40), bytes(buf[:40]))
        elif k == 31 and o.r32(MANAGER) == a and players:  # the latency comparison (GetGlobalPointer's manager)
            ns = [x['number'] for x in players if x['number'] >= 0]
            if ns:
                x, y = r.choice(ns), r.choice(ns)
                cells = o.alloc(8)
                o.write(cells, struct.pack('<ii', x, y))
                orig, port, _ = call7(t, a, m, 31, COMPARE, (cells, cells + 4), x, y, ecx=False)
                same(w + ' comparePlayerLatencies', orig, port)
        elif k == 32 and players:  # a player's latencies or resend time
            i = r.randrange(len(players))
            field = r.randrange(3)
            value = [r.choice([0, 0, 5, 700]), r.choice([0x5dc, 0x5dc, 10, 0]),
                     r.randrange(5) << 24 | r.choice([0, 20, 300, 900])][field]
            x = players[i]
            if field == 2:
                o.u32(x['at'] + 0x5a0 + 4 * (value >> 24), value & 0xffffff)
            else:
                o.u32(x['at'] + (0x5e0, 0x5e8)[field], value)
            p.probe_sm7_player_set(m, i, field, value)
        elif k == 33 and local:  # a message straight to RTProcessApplicationMessage or RTHandleNewGuaranteedMessage
            if not others:
                continue
            x = r.choice(others)
            mid += 1
            body = guaranteed_body(t, r, a, local_n, x)
            ma, pm = t.message(mid, x['id'], body)
            if r.random() < 0.5:
                call7(t, a, m, 5, RT_PROCESS, (ma,), msg=(ma, pm))
            else:
                call7(t, a, m, 6, RT_NEW, (ma, x['at']), players.index(x), msg=(ma, pm))
        else:
            continue
        t.check7(w, a, m)
    sm.destroy(t, a, m)
    t.check(what + ' gone')
    # the files received (closed by the destructor), the same on both sides
    got = {side: sorted((str(f.relative_to(t.folder / side)), f.read_bytes()) for f in (t.folder / side).rglob('*')
                        if f.is_file()) for side in ('orig', 'port')}
    same(what + ' files', got['orig'], got['port'])
    out = (U32 * 65536)()
    n = t.p.probe_sm6_log(out, 65536)
    same(what + ' gone calls', t.log, list(out[:n]))
    t.log = []


def new_file(t, r):
    """A file to send, the same on both sides: its name, folder place and the folder as LinkUp writes it."""
    t.files_made = getattr(t, 'files_made', 0) + 1
    folder = r.choice(FOLDERS)
    place = folder.decode().replace('\\', '/')
    name = f's{t.files_made}.dat'.encode()
    data = bytes(r.randrange(1, 256) for _ in range(r.choice([0, 5, 300, 1000]))) + b'\0'
    for side in ('orig', 'port'):
        (t.folder / side / place / name.decode()).write_bytes(data)
    return name, place, folder


def guaranteed_body(t, r, a, local_n, x):
    """A guaranteed message from player x: its count for this machine near the next one x's incoming expects."""
    o = t.o
    kind = r.choice([0x1010, 0x1020, 0x1009, 0x100f])
    body = pick_body(r, kind, r.randrange(8, 0x40))
    expect = o.read(x['at'] + 0x5d2, 1)[0]
    count = (expect + r.choice([0, 0, 0, 1, 2, -1, 5, 0x90])) & 0xff
    if 0 <= local_n < 6:
        body[2 + local_n] = count
    return bytes(body)


def inbox_message(t, r, a, local_n, others, players):
    """One message into the inbox on both sides, from one of the other players."""
    o = t.o
    if not others:
        return
    x = r.choice(others)
    k = r.randrange(10)
    if k <= 3:
        body = guaranteed_body(t, r, a, local_n, x)
    elif k <= 5:  # a verify of what was sent to x
        sent = [o.read(o.r32(msg + 0x18), 8) for msg in items(o, x['at'] + 0x18c)]
        n = r.randrange(0, min(len(sent), 6) + 2)
        body = bytearray(3 + 6 * n)
        struct.pack_into('<H', body, 0, 1)
        body[2] = n
        for i in range(n):
            entry = bytes(r.randrange(256) for _ in range(6))
            body[3 + 6 * i:9 + 6 * i] = entry
            if sent and 0 <= x['number'] < 6 and 0 <= local_n + 0 < 6:
                body[3 + 6 * i + local_n] = r.choice(sent)[2 + x['number']]
        body = bytes(body)
    elif k == 6 and not o.r32(a + 0x138):  # the server's id message (0x21 bytes)
        body = bytearray(0x21)
        struct.pack_into('<H', body, 0, 0x1002)
        ids = [p['id'] for p in players] + [0] * 6
        r.shuffle(ids)
        for i in range(6):
            struct.pack_into('<I', body, 8 + 4 * i, ids[i])
        body[0x20] = r.randrange(6)
        body = bytes(body)
    elif k == 7:  # removed
        body = bytes(pick_body(r, 0x1009, 0xc))
    else:  # not guaranteed (a ping update's count within six: past it, guarded)
        body = pick_body(r, r.choice([0x10, 0x30, 0x0a]), r.randrange(0x10, 0x30))
        if body[0] == 0x0a:
            body[8] = r.randrange(7)
        body = bytes(body)
    t.receive_later(x['id'], body)


def app_body(t, r, a, players, receiving, groups):
    """A message of one of HandleApplicationMessage's types: its type and bytes."""
    o = t.o
    kind = r.choice([2, 3, 5, 6, 7, 7, 8, 8, 8, 8, 10, 0xb, 0xc, 0x20, 9])
    body = bytearray(pick_body(r, kind | r.choice([0, 0x1000]), 0x40))
    if kind == 2:
        ids = ([p['id'] for p in players] + [0, 0, r.choice(PLAYER_IDS)] + [0] * 6)[:6]
        r.shuffle(ids)
        for i in range(6):
            struct.pack_into('<I', body, 8 + 4 * i, ids[i])
    elif kind == 3:
        gid = r.choice(groups + [r.choice(GROUP_IDS)])
        struct.pack_into('<I', body, 8, gid)
        members = r.sample([p['id'] for p in players] + [r.choice(PLAYER_IDS)], r.randrange(0, 4)) + [0]
        for i, pid in enumerate(members[:7]):
            struct.pack_into('<I', body, 0xc + 4 * i, pid)
    elif kind == 6:
        struct.pack_into('<I', body, 8, r.choice([p['id'] for p in players] + [o.r32(a + 0xc0)]))
    elif kind == 7:
        tid = r.randrange(256)
        t.files_made = getattr(t, 'files_made', 0) + 1
        name = f'r{t.files_made}.dat'.encode()
        folder = r.choice(FOLDERS)
        text = name + b'\\' + folder + b'\0'
        body = bytearray(pick_body(r, kind, 7)) + text
        struct.pack_into('<I', body, 2, r.randrange(1 << 20))
        body[6] = tid
        receiving[tid] = (folder.decode().replace('\\', '/'), name.decode())
    elif kind == 8:
        tid = r.choice(list(receiving) + [r.randrange(256)]) if receiving else r.randrange(256)
        chunk = bytes(r.randrange(1, 256) for _ in range(r.randrange(1, 40)))
        if r.random() < 0.5:
            chunk = chunk[:-1] + b'\0'
            receiving.pop(tid, None)
        body = bytearray(pick_body(r, kind, 9)) + chunk
        body[8] = tid
    elif kind == 10:
        body[8] = r.randrange(7)
    elif kind == 0xc:
        struct.pack_into('<I', body, 8, r.choice([0, 1, 400]))
        if not players:
            kind = 0x20
            struct.pack_into('<H', body, 0, kind)
    return kind, bytes(body)


def main():
    t = Messages()
    games = int(sys.argv[1]) if len(sys.argv) > 1 else 40
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 274)
    t.p.probe_sm_setup(0)
    t.p.probe_sm6_setup()
    t.p.probe_sm7_zero_allocs(1)  # (the original's heap here gives zeros: the slack sent past a begin message's text)
    sm.read_guids(t)
    for number in range(games):
        game(t, r, number)
    t.p.probe_sm7_zero_allocs(0)
    t.p.probe_sm_hooks_clear()
    if len(sys.argv) > 3:
        print('calls', sorted(t.ops.items()), 'logged', sorted((hex(k), v) for k, v in t.sent.items()), t.results)
    finish(True, f'ok: {ll.checks} checks in {games} games ({len(t.ops)} kinds of call), against the original')


if __name__ == '__main__':
    main()
