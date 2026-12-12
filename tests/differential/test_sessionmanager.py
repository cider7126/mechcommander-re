"""SessionManager's life, connections and queues (MC1-271) against the original x86. The destructor's
LeaveSession and SetCurrentConnection's GetSessions run on both sides (MC1-273): GetSessions' EnumSessions logged.

    .venv/bin/python tests/differential/test_sessionmanager.py
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
import test_linkup_records as lr  # noqa: E402
from original import finish  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32, PI32 = ctypes.POINTER(U8), ctypes.POINTER(U32), ctypes.POINTER(I32)
same = ll.same

SM_NEW, SM_CTOR, SM_CREATE_DP, SM_DESTROY_DP = 0x74dd70, 0x74ddb0, 0x74e900, 0x74e9a0
SM_QUEUE_ADD, SM_QUEUE_GET, SM_ENUM_CB, SM_SET_TYPE, SM_ADD_CONNECTION = 0x74ea00, 0x74ea40, 0x74eaf0, 0x74eb30, 0x74ec80
SM_SET_CURRENT, SM_CONNECT_TCP, SM_GET_CONNECTIONS, SM_GLOBAL, SM_RELEASE, SM_REPORT = (0x750260, 0x750490, 0x7514e0,
                                                                                    0x7546b0, 0x7546d0, 0x7560a0)
LOBBY_CREATE = 0x775818
QPF, TIME_GET_TIME, CO_INIT, CO_UNINIT, CO_CREATE = 0x77a0a0, 0x77a304, 0x77a32c, 0x77a328, 0x77a324
MESSAGE_BOX, FORMAT_MESSAGE, REG_OPEN, REG_QUERY, REG_SET, REG_CLOSE = (0x77a29c, 0x77a108, 0x77a01c, 0x77a020,
                                                                       0x77a018, 0x77a010)
MADE, MANAGER, OWNER, TICKS_PER_MS, APP_GUID = 0x80a680, 0x80a684, 0x80a688, 0x80a630, 0x80a650
DPERR_BUFFERTOOSMALL = 0x8877001e

SIGNATURES = {
    'probe_sm_setup': ([I32], None), 'probe_sm_events': ([PI32, I32], I32),
    'probe_sm_connection': ([PU8], I32), 'probe_sm_init_result': ([I32], None),
    'probe_sm_new': ([PU8], P), 'probe_sm_delete': ([P], None), 'probe_sm_state': ([P, PU32], I32),
    'probe_sm_globals': ([P, PU32], None), 'probe_sm_connection_type': ([P, PU8, PI32], I32),
    'probe_sm_add_connection': ([P, PU8, S, U32, S, S, I32], I32), 'probe_sm_connections': ([P, PI32, S], I32),
    'probe_sm_connection_buffer': ([P, I32], P), 'probe_sm_clear_connections': ([P], None),
    'probe_sm_global': ([U32], U32), 'probe_sm_release': ([U32], I32), 'probe_sm_report': ([P, U32], I32),
    'probe_sm_queue_add': ([P, P], None), 'probe_sm_queue_get': ([P], P), 'probe_sm_set_current': ([P, I32], I32),
    'probe_sm_connect_tcp': ([P, S], None), 'probe_sm_set_type': ([P, I32], None),
    'probe_sm_zero_types': ([P], None), 'probe_sm_hooks_clear': ([], None),
}
# DPSPGUID_MODEM, _SERIAL, _TCPIP, _IPX and the one at 0x784a38, as SetConnectionType compares them
SP_GUIDS = {}


class Manager(lr.Records):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        o = self.o
        self.events = []
        self.connection = b''
        self.init_result = 0
        self.create_fails = 0
        self.boxes = []
        self.managers = 0
        o.stub_import(QPF, self.qpf, 4)
        o.stub_import(TIME_GET_TIME, lambda o: 0, 0)
        o.stub_import(CO_INIT, lambda o: 0, 4)
        o.stub_import(CO_UNINIT, lambda o: 0, 0)
        o.stub_import(CO_CREATE, self.co_create, 20)
        o.stub_import(MESSAGE_BOX, self.message_box, 16)
        o.stub_import(FORMAT_MESSAGE, lambda o: 0, 28)
        o.stub_import(REG_OPEN, lambda o: 2, 20)
        o.stub_import(REG_QUERY, lambda o: 2, 24)
        o.stub_import(REG_SET, lambda o: 2, 24)
        o.stub_import(REG_CLOSE, lambda o: 0, 4)
        o.stub_function(LOBBY_CREATE, self.lobby_create, 20)
        self.dp_vtable = o.alloc(0x100)
        o.stub_import(self.dp_vtable + 0x08, self.dp_release, 4)
        o.stub_import(self.dp_vtable + 0x8c, self.dp_enum_connections, 20)
        o.stub_import(self.dp_vtable + 0x98, self.dp_initialize, 12)
        o.stub_import(self.dp_vtable + 0x34, lambda o: (self.events.append(5), 0)[1], 24)
        self.lobby = o.alloc(4)
        lobby_vtable = o.alloc(0x80)
        o.u32(self.lobby, lobby_vtable)
        o.stub_import(lobby_vtable + 0x00, self.lobby_query, 12)
        o.stub_import(lobby_vtable + 0x08, lambda o: 0, 4)
        o.stub_import(lobby_vtable + 0x38, self.lobby_compound, 20)

    def qpf(self, o):
        o.u32(o.arg(0), 1000000000 & 0xffffffff)
        o.u32(o.arg(0) + 4, 0)
        return 1

    def co_create(self, o):
        if self.create_fails:
            o.u32(o.arg(4), 0)
            return 0x80040154
        dp = o.alloc(4)
        o.u32(dp, self.dp_vtable)
        o.u32(o.arg(4), dp)
        return 0

    def message_box(self, o):
        self.boxes.append(self.text(o.arg(1)))
        return 0

    def dp_release(self, o):
        self.events.append(2)
        return 0

    def dp_enum_connections(self, o):
        self.events.append(1)
        return 0

    def dp_initialize(self, o):
        self.events.append(3)
        a = o.arg(1)
        count = o.r32(a)
        n = 4
        for _ in range(count):
            n += 20 + o.r32(a + n + 16)
        self.connection = o.read(a, n)
        return self.init_result

    def lobby_create(self, o):
        o.u32(o.arg(1), self.lobby)
        return 0

    def lobby_query(self, o):
        o.u32(o.arg(2), self.lobby)
        return 0

    def lobby_compound(self, o):
        elements, count, address, size = o.arg(1), o.arg(2), o.arg(3), o.arg(4)
        b = struct.pack('<I', count)
        for i in range(count):
            e = elements + i * 0x18
            n = o.r32(e + 0x10)
            b += o.read(e, 16) + struct.pack('<I', n) + o.read(o.r32(e + 0x14), n)
        room = o.r32(size)
        o.u32(size, len(b))
        if address == 0 or room < len(b):
            return DPERR_BUFFERTOOSMALL
        o.write(address, b)
        return 0

    def port_events(self):
        out = (I32 * 256)()
        n = self.p.probe_sm_events(out, 256)
        return list(out[:n])

    def check(self, what):
        same(what + ' events', self.events, self.port_events())
        self.events = []
        self.check_events(what)


def orig_state(t, a):
    o = t.o
    out = [o.r32(a + off + 8) for off in (4, 0x14, 0x24, 0x34)]
    for off in (0x44, 0x48, 0x4c, 0x50, 0x54, 0x58):
        lst = o.r32(a + off)
        out += [1 if lst else 0, o.r32(lst + 4) if lst else 0]
    out += [o.r32(a + off + 8) for off in (0x5c, 0x6c, 0x7c)]
    it = o.r32(a + 0x8c)
    out.append((1 if o.r32(it) == a + 0x24 else 2) if it else 0)
    out.append(1 if it and o.r32(it + 4) else 0)
    out += [o.r32(a + 0x90 + 4 * i) for i in range(6)]
    header = o.r32(a + 0xa8)
    out += list(o.read(header, 12)) if header else [0xffff] * 12
    out.append(1 if o.r32(a + 0xac) else 0)
    out.append(o.r32(a + 0xb0))
    out += [1 if o.r32(a + 0xb4) else 0, 1 if o.r32(a + 0xb8) else 0]
    out += [o.r32(a + off) for off in (0xbc, 0xc0, 0xc4, 0xcc, 0xd0, 0xd8, 0xe0, 0xec, 0x110, 0x114, 0x118, 0x11c,
                                       0x120, 0x124, 0x128, 0x12c, 0x130, 0x134, 0x138, 0xb44, 0xb94, 0xb98)]
    out.append(1 if o.r32(a + 0x13c) else 0)
    buf = o.r32(a + 0xb48)
    out.append(1 if buf else 0)
    out += [o.r32(a + 0xb4c + 4 * i) - buf for i in range(6)]
    out += [o.r32(a + 0xb7c + 4 * i) for i in range(6)]
    return out


def port_state(t, m):
    out = (U32 * 256)()
    n = t.p.probe_sm_state(m, out)
    return list(out[:n])


def check_state(t, what, a, m):
    same(what + ' state', orig_state(t, a), port_state(t, m))
    g = (U32 * 8)()
    t.p.probe_sm_globals(m, g)
    o = t.o
    manager = o.r32(MANAGER)
    same(what + ' globals', [o.r32(MADE), 1 if manager == a else (2 if manager else 0), o.r32(OWNER),
                             o.r32(TICKS_PER_MS)] + [o.r32(APP_GUID + 4 * i) for i in range(4)], list(g))


def make(t, r, counter):
    # each manager keeps its verifyBuffer (0xd800) in LinkUp's 1,900,000-byte heap: at most 30 a run
    guid = bytes(r.randrange(256) for _ in range(16))
    t.set_counter(counter)
    t.managers += 1
    a = t.o.call(SM_NEW, stack_args=(0xba0,))
    t.o.call(SM_CTOR, ecx=a, stack_args=struct.unpack('<4I', guid))
    m = t.p.probe_sm_new((U8 * 16)(*guid))
    return a, m


def destroy(t, a, m):
    t.delete(a)
    t.p.probe_sm_delete(m)


def test_life(t, r):
    for i in range(15):
        a, m = make(t, r, r.randrange(1 << 32))
        what = f'manager {i}'
        t.check(what + ' made')
        check_state(t, what + ' made', a, m)
        owner = r.choice([0, 0x1234, 0x5678])
        same(what + ' GetGlobalPointer', t.o.call(SM_GLOBAL, stack_args=(owner,)) == a,
             t.p.probe_sm_global(owner) == 1)
        for other in (0, owner, 0x9999, owner):
            same(what + ' ReleaseGlobalPointer', t.o.call(SM_RELEASE, stack_args=(other,)),
                 t.p.probe_sm_release(other))
        for code in (0, 1, 0x8877001e, 0x80004005, 0x887700fa, r.randrange(1 << 32)):
            same(what + ' ReportError', t.o.call(SM_REPORT, ecx=a, stack_args=(code,)), t.p.probe_sm_report(m, code))
        check_state(t, what + ' used', a, m)
        destroy(t, a, m)
        t.check(what + ' gone')
        g = (U32 * 8)()
        t.p.probe_sm_globals(None, g)
        same(what + ' globals gone', [t.o.r32(MADE), t.o.r32(MANAGER), t.o.r32(OWNER)], [g[0], g[1], g[2]])
        same(what + ' GetGlobalPointer after', t.o.call(SM_GLOBAL, stack_args=(7,)), t.p.probe_sm_global(7))


def test_create_fails(t, r):
    t.create_fails = 1
    t.p.probe_sm_setup(1)
    a, m = make(t, r, 5)
    t.check('no DirectPlay')
    check_state(t, 'no DirectPlay', a, m)
    destroy(t, a, m)
    t.check('no DirectPlay gone')
    t.create_fails = 0
    t.p.probe_sm_setup(0)


def test_connections(t, r):
    a, m = make(t, r, 9)
    t.check('connections made')
    names = ['Modem', 'Serial', 'Internet TCP/IP', 'IPX', 'Other', 'Unknown']
    sps = list(SP_GUIDS.values()) + [bytes(r.randrange(256) for _ in range(16))]
    for round_ in range(60):
        t.o.u32(a + 0x140, 0)
        t.p.probe_sm_zero_types(m)
        for i in range(r.randrange(8)):
            k = r.randrange(len(sps))
            sp = sps[k]
            what = f'connection {round_}.{i}'
            guid = t.o.alloc(16)
            t.o.write(guid, sp)
            proto = t.malloc(0x14c)
            t.o.call(lr.PR_CTOR, ecx=proto)
            t.o.call(SM_SET_TYPE, ecx=a, stack_args=(proto, guid))
            types = I32()
            port_type = t.p.probe_sm_connection_type(m, (U8 * 16)(*sp), ctypes.byref(types))
            same(what + ' SetConnectionType', [t.o.r32(proto + 0x148), t.o.r32(a + 0x140)],
                 [port_type & 0xffffffff, types.value & 0xffffffff])
            t.delete(proto)
            data = bytes(r.randrange(256) for _ in range(r.randrange(1, 40)))
            short = lr.text_bytes(r, r.choice([0, 5, 0x3f, 0x40, 0x50]))
            longn = lr.text_bytes(r, r.choice([0, 9, 0xff, 0x120]))
            context = r.choices([1, 0, 2], [8, 1, 1])[0]
            guid = t.o.alloc(16)
            t.o.write(guid, sp)
            dpname = t.o.alloc(16)
            t.o.write(dpname, struct.pack('<4I', 16, 0, t.cstr(short), t.cstr(longn)))
            if context == 2:
                orig = t.o.call(SM_ADD_CONNECTION, stack_args=(a, guid, t.cstr(data), len(data), dpname, 0, 0x1000))
            else:
                ctx = a if context == 1 else 0
                orig = t.o.call(SM_ENUM_CB, stack_args=(guid, t.cstr(data), len(data), dpname, 0, ctx))
            port = t.p.probe_sm_add_connection(m, (U8 * 16)(*sp), data, len(data), short, longn, context)
            same(what + ' AddConnection', orig, port)
            same(what + ' message boxes', len(t.boxes), context == 2 and 1 or 0)
            if t.boxes:
                same(what + ' message box text', t.boxes, ['Wrong object receiving callback'])
            t.boxes = []
        same(f'round {round_} GetConnections', t.o.call(SM_GET_CONNECTIONS, ecx=a), a + 4)
        out = (I32 * 64)()
        names_out = ctypes.create_string_buffer(64 * 0x140)
        n = t.p.probe_sm_connections(m, out, names_out)
        orig_types, orig_names = [], b''
        link = t.o.r32(a + 4 + 0xc)
        while link:
            proto = t.o.r32(link + 8)
            orig_types.append(t.o.r32(proto + 0x148))
            orig_names += t.o.read(proto + 4, 0x140)
            link = t.o.r32(link + 4)
        same(f'round {round_} connections', orig_types, [v & 0xffffffff for v in out[:n]])
        same(f'round {round_} connection names', orig_names, names_out.raw[:n * 0x140])
        t.check(f'round {round_}')
        if r.random() < 0.5:
            t.o.call(lr.PR_CLEARLIST, stack_args=(a + 4,))
            t.p.probe_sm_clear_connections(m)
    destroy(t, a, m)
    t.check('connections gone')


def add_connections(t, a, m, tag):
    for k, (type_, sp) in enumerate([(8, 'modem'), (1, 'tcpip'), (2, 'ipx')]):
        data = struct.pack('<I', 1) + SP_GUIDS[sp] + struct.pack('<I', 4) + struct.pack('<I', tag + k)
        guid = t.o.alloc(16)
        t.o.write(guid, SP_GUIDS[sp])
        dpname = t.o.alloc(16)
        t.o.write(dpname, struct.pack('<4I', 16, 0, t.cstr(b'n'), t.cstr(b'l')))
        t.o.call(SM_ENUM_CB, stack_args=(guid, t.cstr(data), len(data), dpname, 0, a))
        t.p.probe_sm_add_connection(m, (U8 * 16)(*SP_GUIDS[sp]), data, len(data), b'n', b'l', 1)


def test_current_connection(t, r):
    for i in range(12):
        a, m = make(t, r, 11)
        what = f'current {i}'
        t.check(what + ' made')
        for step in range(r.randrange(5, 40)):
            if t.o.r32(a + 4 + 8) == 0:
                add_connections(t, a, m, 100 * i + 10 * step)
            choice = r.randrange(3)
            result = r.choice([0, 0, 0x88770082])
            t.init_result = result
            t.p.probe_sm_init_result(result)
            if choice < 2:
                # the recreate path reads a freed buffer in the original: tests/test_dpobject.cpp
                t.o.u32(a + 0xb0, 0xffffffff)
                t.p.probe_sm_set_type(m, -1)
                type_ = r.choice([1, 2, 8])
                same(f'{what}.{step} SetCurrentConnection',
                     t.o.call(SM_SET_CURRENT, ecx=a, stack_args=(type_,)), t.p.probe_sm_set_current(m, type_) & 0xffffffff)
            else:
                address = r.choice([b'', b'127.0.0.1', b'game.example:27940', lr.text_bytes(r, 60)])
                t.o.call(SM_CONNECT_TCP, ecx=a, stack_args=(t.cstr(address),))
                t.p.probe_sm_connect_tcp(m, address)
            port_connection = (U8 * 512)()
            n = t.p.probe_sm_connection(port_connection)
            same(f'{what}.{step} connection given', t.connection, bytes(port_connection[:n]))
            t.check(f'{what}.{step}')
            check_state(t, f'{what}.{step}', a, m)
        destroy(t, a, m)
        t.check(what + ' gone')


def test_queue(t, r):
    a, m = make(t, r, 13)
    t.check('queue made')
    held = []
    for step in range(400):
        if r.random() < 0.55:
            mid = 7000 + step
            ma, pm = t.new_msg(mid, r.randrange(1, 64), b'')
            t.o.call(SM_QUEUE_ADD, ecx=a, stack_args=(ma,))
            t.p.probe_sm_queue_add(m, pm)
            held.append((ma, pm))
        else:
            ma = t.o.call(SM_QUEUE_GET, ecx=a)
            pm = t.p.probe_sm_queue_get(m)
            same(f'queue {step} GetMessageFromEmptyQueue', t.msgs.get(ma, 0),
                 next((t.msgs[x] for x, y in held if y == pm), 0))
            if ma:
                same(f'queue {step} cleared', *t.msg_fields(ma, pm))
                held = [(x, y) for x, y in held if x != ma]
                t.del_msg(ma, pm)
        q = t.o.r32(a + 0x44)
        same(f'queue {step} size', t.o.r32(q + 4), port_state(t, m)[5])
    destroy(t, a, m)
    t.check('queue gone')


def read_guids(t):
    for name, at in (('modem', 0x785b30), ('serial', 0x785b40), ('tcpip', 0x785b50), ('ipx', 0x785b60),
                     ('x784a38', 0x784a38)):
        SP_GUIDS[name] = t.o.read(at, 16)


def main():
    t = Manager()
    r = random.Random(int(sys.argv[1]) if len(sys.argv) > 1 else 271)
    t.p.probe_sm_setup(0)
    read_guids(t)
    before = t.p.probe_lu_core_left()
    test_life(t, r)
    test_create_fails(t, r)
    test_connections(t, r)
    test_current_connection(t, r)
    test_queue(t, r)
    t.p.probe_sm_hooks_clear()
    kept = [size for size in t.outstanding.values() if size == 0xd800]
    same('the original keeps each verifyBuffer', len(kept), t.managers)
    lost = before - t.p.probe_lu_core_left()
    same('the port keeps at least each verifyBuffer', lost >= t.managers * 0xd800, True)
    finish(True, f'ok: {ll.checks} checks')


if __name__ == '__main__':
    main()
