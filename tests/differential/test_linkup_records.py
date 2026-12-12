"""LinkUp's groups, sessions, protocols and file transfers (MC1-270) against the original x86.

    .venv/bin/python tests/differential/test_linkup_records.py
"""
import ctypes
import os
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_linkup_lists as ll  # noqa: E402
from original import finish  # noqa: E402
from unicorn import UC_HOOK_CODE  # noqa: E402

U8, U32, I32, P, S = ctypes.c_uint8, ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
PU8, PU32, PI32 = ctypes.POINTER(U8), ctypes.POINTER(U32), ctypes.POINTER(I32)
same = ll.same

NEW = 0x7602a4
GR_NEW, GR_CTOR0, GR_CTOR, GR_REMOVE, GR_ADD, GR_SET_DATA, GR_CLEARLIST = (0x74bd10, 0x74bd50, 0x74bdd0, 0x74c0c0,
                                                                           0x74c2e0, 0x74c440, 0x74c4b0)
FT_CTOR, FT_PREPARE, FT_ADD, FT_BEGIN, FT_CLEARLIST = 0x74c6b0, 0x74c9d0, 0x74caa0, 0x74caf0, 0x74cbf0
SE_CTOR0, SE_CTOR_DESC, SE_CTOR_COPY, SE_SET_NAME, SE_SET_PASSWORD, SE_CLEARLIST = (0x74cf70, 0x74d040, 0x74d080,
                                                                                    0x74d1e0, 0x74d240, 0x74d2c0)
PR_SHORT, PR_TYPE, PR_CTOR, PR_SET_BUFFER, PR_SET_SHORT, PR_SET_LONG, PR_CLEARLIST = (0x74a3a0, 0x74a3c0, 0x74d930,
                                                                                      0x74da10, 0x74da90, 0x74dad0,
                                                                                      0x74db20)
FCLOSE, FWRITE, FOPEN, CLOSE, LSEEK, OPEN, FREAD = 0x761308, 0x76135e, 0x761488, 0x7620c4, 0x762177, 0x762211, 0x7624e1
HOME_DIRECTORY = 0x80a418
ORIGINAL_HOME = 'C:\\home'

SIGNATURES = {
    'probe_lu_group_new': ([I32, U32, S, S, U32], P), 'probe_lu_group_delete': ([P], None),
    'probe_lu_group_free_data': ([P], None), 'probe_lu_group_data': ([P], P),
    'probe_lu_group_add': ([P, U32], I32), 'probe_lu_group_remove': ([P, U32], I32),
    'probe_lu_group_set_data': ([P, S, U32], None), 'probe_lu_group_names': ([P], P),
    'probe_lu_group_state': ([P, PI32], I32), 'probe_lu_group_set_id': ([P, U32], None),
    'probe_lu_session_set_user1': ([P, U32], None),
    'probe_lu_glist_new': ([], P), 'probe_lu_glist_add': ([P, P], None), 'probe_lu_glist_clear': ([P], I32),
    'probe_lu_session_new': ([I32, PU32, S, S, P], P), 'probe_lu_session_set_name': ([P, S], None),
    'probe_lu_session_set_password': ([P, S], None), 'probe_lu_session_state': ([P, PU32], None),
    'probe_lu_session_text': ([P], P), 'probe_lu_session_delete': ([P], None),
    'probe_lu_slist_new': ([], P), 'probe_lu_slist_add': ([P, P], None), 'probe_lu_slist_clear': ([P], I32),
    'probe_lu_proto_new': ([], P), 'probe_lu_proto_delete': ([P], None), 'probe_lu_proto_set_short': ([P, S], None),
    'probe_lu_proto_set_long': ([P, S], None), 'probe_lu_proto_set_buffer': ([P, S, I32], I32),
    'probe_lu_proto_buffer': ([P], P), 'probe_lu_proto_short_is_own': ([P], I32), 'probe_lu_proto_type': ([P], I32),
    'probe_lu_proto_set_type': ([P, I32], None), 'probe_lu_proto_names': ([P], P),
    'probe_lu_prlist_new': ([], P), 'probe_lu_prlist_add': ([P, P], None), 'probe_lu_prlist_clear': ([P], I32),
    'probe_lu_home': ([S], None), 'probe_lu_ft_new': ([U32, U32, S, S, U32, I32], P),
    'probe_lu_ft_delete': ([P], None), 'probe_lu_ft_set_id': ([P, U32], None),
    'probe_lu_ft_state': ([P, PU32], None), 'probe_lu_ft_name': ([P], S), 'probe_lu_ft_folder': ([P], S),
    'probe_lu_ft_prepare': ([P], I32), 'probe_lu_ft_message': ([P, PU8], U32),
    'probe_lu_ft_add': ([P, S, I32], I32), 'probe_lu_ft_begin': ([P, PU8], I32),
    'probe_lu_ftlist_new': ([], P), 'probe_lu_ftlist_add': ([P, P], None), 'probe_lu_ftlist_clear': ([P], I32),
}


class Records(ll.LinkUp):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.p, name)
            fn.argtypes, fn.restype = args, res
        self.folder = Path.cwd()
        self.frees = []
        self.files = {}
        self.fds = {}
        self.hooked = set()
        o = self.o
        o.write(HOME_DIRECTORY, ORIGINAL_HOME.encode() + b'\0')
        self.p.probe_lu_home(str(self.folder / 'port').encode())
        o.stub_function(FOPEN, self.fopen)
        o.stub_function(FREAD, self.fread)
        o.stub_function(FWRITE, self.fwrite)
        o.stub_function(FCLOSE, self.fclose)
        o.stub_function(OPEN, self.open_)
        o.stub_function(LSEEK, self.lseek)
        o.stub_function(CLOSE, lambda o: 0)

    def free(self, a):
        self.frees.append(a)
        return super().free(a)

    def record_deletes(self, a, kind, offset):
        dtor = self.o.r32(self.o.r32(a))
        if dtor in self.hooked:
            return
        self.hooked.add(dtor)

        def hit(uc, address, size, data):
            self.deleted.append(kind + self.o.r32(self.o.ecx + offset))
        self.o.uc.hook_add(UC_HOOK_CODE, hit, begin=dtor, end=dtor)

    def delete(self, a):
        self.o.call(self.o.r32(self.o.r32(a)), ecx=a, stack_args=(1,))

    def cstr(self, text):
        if text is None:
            return 0
        a = self.o.alloc(len(text) + 1)
        self.o.write(a, text + b'\0')
        return a

    # ---- the original's files, under <folder>/orig
    def host(self, path):
        text = self.text(path)
        assert text.startswith(ORIGINAL_HOME), text
        return str(self.folder / 'orig') + text[len(ORIGINAL_HOME):].replace('\\', '/')

    def fopen(self, o):
        mode = self.text(o.arg(1))
        try:
            f = open(self.host(o.arg(0)), mode)
        except OSError:
            return 0
        a = o.alloc(16)
        self.files[a] = f
        return a

    def fread(self, o):
        data = self.files[o.arg(3)].read(o.arg(1) * o.arg(2))
        o.write(o.arg(0), data)
        return len(data) // o.arg(1)

    def fwrite(self, o):
        self.files[o.arg(3)].write(o.read(o.arg(0), o.arg(1) * o.arg(2)))
        return o.arg(2)

    def fclose(self, o):
        self.files.pop(o.arg(0)).close()
        return 0

    def open_(self, o):
        path = self.host(o.arg(0))
        if not os.path.exists(path):
            return 0xffffffff
        fd = 3 + len(self.fds)
        self.fds[fd] = os.path.getsize(path)
        return fd

    def lseek(self, o):
        return self.fds.get(o.arg(0), 0xffffffff)


def text_bytes(r, n):
    return bytes(r.choice(b'abcXYZ019 ') for _ in range(n))


def group_state(t, a, g):
    o = t.o

    def ident(link):
        return ctypes.c_int32(o.r32(o.r32(link + 8))).value if link else -1
    s = lambda off: ctypes.c_int32(o.r32(a + off)).value  # noqa: E731
    orig = [s(4), s(8), s(0x14c), s(0x154), 1 if s(0x150) else 0, s(0x160), ident(o.r32(a + 0x158)),
            ident(o.r32(a + 0x15c))]
    at = o.r32(a + 0x164)
    while at and len(orig) < 200:
        orig.append(ident(at))
        at = o.r32(at + 4)
    out = (I32 * 256)()
    n = t.p.probe_lu_group_state(g, out)
    return orig, list(out[:n])


def new_group(t, r, gid):
    o, p = t.o, t.p
    a = o.call(GR_NEW, stack_args=(0x168,))
    if r.random() < 0.2:
        o.call(GR_CTOR0, ecx=a)
        o.u32(a + 4, gid)
        g = p.probe_lu_group_new(0, gid, None, None, 0)
        p.probe_lu_group_set_id(g, gid)
    else:
        names = [text_bytes(r, r.choice([0, 5, 0x3f, 0x40, 0x41, 0xfe, 0xff, 0x130])) if r.random() < 0.9 else None
                 for _ in range(2)]
        dp = o.alloc(16)
        o.write(dp, struct.pack('<IIII', 16, 0, t.cstr(names[0]), t.cstr(names[1])))
        flags = r.randrange(1 << 32)
        o.call(GR_CTOR, ecx=a, stack_args=(gid, 0x1234, dp, flags))
        g = p.probe_lu_group_new(1, gid, names[0], names[1], flags)
        same('group names', o.read(a + 0xc, 0x140), ctypes.string_at(p.probe_lu_group_names(g), 0x140))
    t.record_deletes(a, 0x20000, 4)
    return a, g


def test_groups(t, r):
    o, p = t.o, t.p
    for game in range(30):
        a, g = new_group(t, r, 700 + game)
        ids = [r.randrange(1, 20) for _ in range(8)] + [r.randrange(1 << 32)]
        for step in range(200):
            what = f'group {game} step {step}'
            k = r.randrange(5)
            pid = r.choice(ids)
            cell = o.alloc(4)
            o.u32(cell, pid)
            if k <= 1:
                same(what + ' AddPlayer', o.call(GR_ADD, ecx=a, stack_args=(cell,)), p.probe_lu_group_add(g, pid))
            elif k <= 3:
                same(what + ' RemovePlayer', o.call(GR_REMOVE, ecx=a, stack_args=(cell,)),
                     p.probe_lu_group_remove(g, pid))
            else:
                data = bytes(r.randrange(256) for _ in range(r.randrange(1, 40)))
                src = t.cstr(data)
                o.call(GR_SET_DATA, ecx=a, stack_args=(src, len(data)))
                p.probe_lu_group_set_data(g, data, len(data))
                same(what + ' data', o.read(o.r32(a + 0x150), len(data)),
                     ctypes.string_at(p.probe_lu_group_data(g), len(data)))
            same(what + ' state', *group_state(t, a, g))
            t.check_events(what)
        data = o.r32(a + 0x150)
        t.delete(a)
        if data:
            same('the group data the destructor leaves', data in t.outstanding, True)
            t.outstanding.pop(data)
            p.probe_lu_group_free_data(p.probe_lu_group_data(g))
        p.probe_lu_group_delete(g)
        t.check_events(f'group {game} destroyed')


def build_list(t, items):
    o = t.o
    lst = o.alloc(16)
    o.write(lst, bytes(16))
    for item in items:
        link = o.alloc(12)
        o.write(link, struct.pack('<III', t.link_vtable, 0, item))
        if o.r32(lst + 0xc) == 0:
            o.u32(lst + 0xc, link)
        else:
            o.u32(o.r32(lst) + 4, link)
        o.u32(lst, link)
        o.u32(lst + 8, o.r32(lst + 8) + 1)
    return lst


def new_session(t, r, kind, user1, other=None):
    o, p = t.o, t.p
    a = t.malloc(0xd4)
    words = [r.randrange(1 << 32) for _ in range(20)]
    words[0] = r.choice([0x50, 0x50, 0x10, 0x4c, 0x60, 0xd0])
    words[16] = user1
    name = text_bytes(r, r.choice([0, 3, 0x3e, 0x3f, 0x40, 0x90])) if r.random() < 0.85 else None
    password = text_bytes(r, r.choice([0, 3, 0x3f, 0x50])) if r.random() < 0.6 else None
    if kind == 0:
        guid = bytes(r.randrange(256) for _ in range(16))
        o.write(ll.APP_GUID, guid)
        io = (U8 * 16)(*guid)
        p.probe_lu_guid(io, 0)
        o.call(SE_CTOR0, ecx=a)
        o.u32(a + 0x44, user1)
        s = p.probe_lu_session_new(0, None, None, None, None)
        p.probe_lu_session_set_user1(s, user1)
    elif kind == 1:
        args = list(words)
        args[12], args[13] = t.cstr(name), t.cstr(password)
        o.call(SE_CTOR_DESC, ecx=a, stack_args=tuple(args))
        s = p.probe_lu_session_new(1, (U32 * 20)(*words), name, password, None)
    else:
        oa, os_ = other
        o.call(SE_CTOR_COPY, ecx=a, stack_args=(oa,))
        s = p.probe_lu_session_new(2, None, None, None, os_)
    t.record_deletes(a, 0x30000, 0x44)
    return a, s


def session_state(t, a, s):
    o = t.o
    orig = [o.r32(a + 4 + 4 * i) for i in range(20)]
    for slot, own in ((12, a + 0x54), (13, a + 0x94)):
        orig[slot] = 1 if orig[slot] == own else 2 if orig[slot] else 0
    out = (U32 * 20)()
    t.p.probe_lu_session_state(s, out)
    return orig, list(out)


def test_sessions(t, r):
    o, p = t.o, t.p
    made = []
    for i in range(400):
        kind = r.choice([0, 1, 1, 2]) if made else r.choice([0, 1])
        a, s = new_session(t, r, kind, 900 + i, r.choice(made) if kind == 2 else None)
        what = f'session {i} kind {kind}'
        for step in range(4):
            if step:
                text = text_bytes(r, r.choice([0, 7, 0x3f, 0x45])) if r.random() < 0.7 else None
                if r.random() < 0.5:
                    o.call(SE_SET_NAME, ecx=a, stack_args=(t.cstr(text),))
                    p.probe_lu_session_set_name(s, text)
                else:
                    o.call(SE_SET_PASSWORD, ecx=a, stack_args=(t.cstr(text),))
                    p.probe_lu_session_set_password(s, text)
            same(f'{what} step {step} desc', *session_state(t, a, s))
            same(f'{what} step {step} text', o.read(a + 0x54, 0x80),
                 ctypes.string_at(p.probe_lu_session_text(s), 0x80))
        made.append((a, s))
        if len(made) > 6:
            da, ds = made.pop(r.randrange(len(made)))
            t.delete(da)
            p.probe_lu_session_delete(ds)
        t.check_events(what)
    for round_ in range(30):
        items = [new_session(t, r, 1, 2000 + 10 * round_ + k) for k in range(r.randrange(0, 6))]
        lst = build_list(t, [a for a, _ in items])
        pl = p.probe_lu_slist_new()
        for _, s in items:
            p.probe_lu_slist_add(pl, s)
        o.call(SE_CLEARLIST, stack_args=(lst,))
        same('session ClearList count', o.r32(lst + 8), p.probe_lu_slist_clear(pl))
        t.check_events(f'session ClearList {round_}')
    for a, s in made:
        t.delete(a)
        p.probe_lu_session_delete(s)
    t.check_events('sessions')


def new_protocol(t, r, kind):
    o, p = t.o, t.p
    a = t.malloc(0x14c)
    o.call(PR_CTOR, ecx=a)
    pr = p.probe_lu_proto_new()
    o.u32(a + 0x148, kind)
    p.probe_lu_proto_set_type(pr, kind)
    t.record_deletes(a, 0x40000, 0x148)
    return a, pr


def test_protocols(t, r):
    o, p = t.o, t.p
    for i in range(200):
        a, pr = new_protocol(t, r, 3000 + i)
        what = f'protocol {i}'
        same(what + ' GetShortName', o.call(PR_SHORT, ecx=a) == a + 4, p.probe_lu_proto_short_is_own(pr) == 1)
        same(what + ' GetProtocolType', o.call(PR_TYPE, ecx=a), p.probe_lu_proto_type(pr))
        for step in range(5):
            k = r.randrange(3)
            if k < 2:
                text = text_bytes(r, r.choice([0, 9, 0x3f, 0x40, 0x41, 0xff, 0x120])) if r.random() < 0.85 else None
                o.call((PR_SET_SHORT, PR_SET_LONG)[k], ecx=a, stack_args=(t.cstr(text),))
                (p.probe_lu_proto_set_short, p.probe_lu_proto_set_long)[k](pr, text)
            else:
                data = bytes(r.randrange(256) for _ in range(r.randrange(1, 64)))
                same(what + ' SetConnectionBuffer', o.call(PR_SET_BUFFER, ecx=a, stack_args=(t.cstr(data), len(data))),
                     p.probe_lu_proto_set_buffer(pr, data, len(data)))
                same(what + ' connection', o.read(o.r32(a + 0x144), len(data)),
                     ctypes.string_at(p.probe_lu_proto_buffer(pr), len(data)))
            same(f'{what} step {step} names', o.read(a + 4, 0x140), ctypes.string_at(p.probe_lu_proto_names(pr), 0x140))
        t.delete(a)
        p.probe_lu_proto_delete(pr)
        t.check_events(what)
    for round_ in range(40):
        items = []
        for k in range(r.randrange(0, 6)):
            a, pr = new_protocol(t, r, 5000 + 10 * round_ + k)
            if r.random() < 0.7:
                data = bytes(r.randrange(256) for _ in range(8))
                o.call(PR_SET_BUFFER, ecx=a, stack_args=(t.cstr(data), 8))
                p.probe_lu_proto_set_buffer(pr, data, 8)
            items.append((a, pr))
        buffers = [o.r32(a + 0x144) for a, _ in items if o.r32(a + 0x144)]
        lst = build_list(t, [a for a, _ in items])
        pl = p.probe_lu_prlist_new()
        for _, pr in items:
            p.probe_lu_prlist_add(pl, pr)
        t.frees = []
        o.call(PR_CLEARLIST, stack_args=(lst,))
        same('protocol ClearList frees each connection twice', [t.frees.count(b) for b in buffers],
             [2] * len(buffers))
        same('protocol ClearList count', o.r32(lst + 8), p.probe_lu_prlist_clear(pl))
        t.check_events(f'protocol ClearList {round_}')


def ft_state(t, a, f):
    o = t.o
    m = o.r32(a + 8)
    orig = [o.r32(m + 8), o.r32(m + 0x14), o.r32(a + 0xc), o.r32(a + 0x1c), o.r32(a + 0x20), o.r32(a + 0x24),
            1 if o.r32(a + 0x10) else 0, 1 if o.r32(a + 4) else 0]
    out = (U32 * 8)()
    t.p.probe_lu_ft_state(f, out)
    return orig, list(out)


def new_transfer(t, r, tid, name, folder, size, kind):
    o, p = t.o, t.p
    a = o.call(NEW, stack_args=(0x28,))
    mp, to = r.randrange(1 << 32), r.randrange(1 << 32)
    o.call(FT_CTOR, ecx=a, stack_args=(mp, to, t.cstr(name), t.cstr(folder), size, kind))
    f = p.probe_lu_ft_new(mp, to, name, folder, size, kind)
    o.u32(a + 0xc, tid)
    p.probe_lu_ft_set_id(f, tid)
    t.record_deletes(a, 0x50000, 0xc)
    same('transfer name', t.text(o.r32(a + 0x14)).encode('latin1'), p.probe_lu_ft_name(f))
    same('transfer folder', t.text(o.r32(a + 0x18)).encode('latin1'), p.probe_lu_ft_folder(f))
    same('transfer state', *ft_state(t, a, f))
    return a, f


FOLDERS = [b'sub', b'sub\\', b'a\\b', b'a\\b\\', b'\\sub', b'\\sub\\']


def test_transfers(t, r):
    o, p = t.o, t.p
    for side in ('orig', 'port'):
        for d in ('sub', 'a/b'):
            (t.folder / side / d).mkdir(parents=True, exist_ok=True)
    for i in range(60):
        folder = r.choice(FOLDERS)
        place = folder.decode().strip('\\').replace('\\', '/')
        name = f'f{i}.dat'.encode()
        what = f'transfer {i}'
        if r.random() < 0.5:
            size = r.choice([0, 1, 99, 100, 101, 250, 1000])
            data = bytearray(r.randrange(256) for _ in range(size))
            for k in range(99, size, 100):
                if r.random() < 0.3:
                    data[k] = 0
            for side in ('orig', 'port'):
                (t.folder / side / place / name.decode()).write_bytes(bytes(data))
            a, f = new_transfer(t, r, 100 + i, name, folder, 0, 1)
            begin = o.alloc(4)
            got = o.call(FT_BEGIN, ecx=a, stack_args=(begin,))
            n = o.r32(begin)
            out = (U8 * 1024)()
            same(what + ' CreateBeginTransferMessage', o.read(got, n), bytes(out[:p.probe_lu_ft_begin(f, out)]))
            t.outstanding.pop(got)
            for step in range(15):
                done = o.call(FT_PREPARE, ecx=a)
                same(f'{what} step {step} PrepareNextMessage', done, p.probe_lu_ft_prepare(f))
                m = o.r32(a + 8)
                k = p.probe_lu_ft_message(f, out)
                same(f'{what} step {step} message', o.read(o.r32(m + 0x18), o.r32(m + 4)), bytes(out[:k]))
                if done:
                    break
        else:
            size = r.randrange(1 << 20)
            a, f = new_transfer(t, r, 100 + i, name, folder, size, 0)
            written = b''
            for step in range(r.randrange(0, 8)):
                chunk = bytes(r.randrange(256) for _ in range(r.randrange(1, 120)))
                if r.random() < 0.3:
                    chunk = chunk[:-1] + b'\0'
                same(f'{what} step {step} AddBytes', o.call(FT_ADD, ecx=a, stack_args=(t.cstr(chunk), len(chunk))),
                     p.probe_lu_ft_add(f, chunk, len(chunk)))
                written += chunk
        t.delete(a)
        p.probe_lu_ft_delete(f)
        t.check_events(what)
        files = [(t.folder / side / place / name.decode()).read_bytes() for side in ('orig', 'port')]
        same(what + ' file', files[0], files[1])
    for round_ in range(20):
        items = []
        for k in range(r.randrange(0, 5)):
            items.append(new_transfer(t, r, 300 + 10 * round_ + k, f'l{round_}_{k}.dat'.encode(), b'sub', 5, 0))
        lst = build_list(t, [a for a, _ in items])
        pl = p.probe_lu_ftlist_new()
        for _, f in items:
            p.probe_lu_ftlist_add(pl, f)
        o.call(FT_CLEARLIST, stack_args=(lst,))
        same('transfer ClearList count', o.r32(lst + 8), p.probe_lu_ftlist_clear(pl))
        t.check_events(f'transfer ClearList {round_}')


def test_group_lists(t, r):
    o, p = t.o, t.p
    for round_ in range(40):
        items = [new_group(t, r, 4000 + 10 * round_ + k) for k in range(r.randrange(0, 6))]
        for a, g in items:
            for pid in range(r.randrange(0, 4)):
                cell = o.alloc(4)
                o.u32(cell, pid)
                o.call(GR_ADD, ecx=a, stack_args=(cell,))
                p.probe_lu_group_add(g, pid)
        lst = build_list(t, [a for a, _ in items])
        pl = p.probe_lu_glist_new()
        for _, g in items:
            p.probe_lu_glist_add(pl, g)
        o.call(GR_CLEARLIST, stack_args=(lst,))
        same('group ClearList count', o.r32(lst + 8), p.probe_lu_glist_clear(pl))
        t.check_events(f'group ClearList {round_}')


def main():
    t = Records()
    r = random.Random(int(sys.argv[1]) if len(sys.argv) > 1 else 270)
    before = t.p.probe_lu_core_left()
    test_groups(t, r)
    test_group_lists(t, r)
    test_sessions(t, r)
    test_protocols(t, r)
    test_transfers(t, r)
    same('the port heap back where it started', before, t.p.probe_lu_core_left())
    finish(True, f'ok: {ll.checks} checks')


if __name__ == '__main__':
    main()
