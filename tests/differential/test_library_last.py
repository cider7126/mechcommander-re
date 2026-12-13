"""The library's last functions (MC1-294) against the original x86: the heap's memory report (NTBug_VirtualQuery,
HeapManager::VMQuery, GetMemStorageText, GetProtectText, ConstructRgnInfoLine, ConstructBlkInfoLine) over a model
address space both sides' VirtualQuery, GetSystemInfo, GetModuleFileNameA and GetProcessHeap answer from; the registry
version check and write over a model registry; createTrafficLog; SignedRandomNumber.

    .venv/bin/python tests/differential/test_library_last.py [rounds]
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import Both, s32, scratch  # noqa: E402
from original import ROOT, finish  # noqa: E402

NTBUG, VMQUERY, STORAGE_TEXT, PROTECT_TEXT = 0x00647330, 0x006473d0, 0x00647770, 0x00647800
RGN_LINE, BLK_LINE = 0x006479b0, 0x00647ad0
CHECK_REG, WRITE_REG, CLOAD = 0x00700840, 0x00700950, 0x0075aa30
VEC_MUL, VEC_ADD = 0x0063dee0, 0x006af3f0
TRAFFIC, TRAFFIC_FILE, SIGNED_RANDOM, RAND_SEED = 0x006452f0, 0x007d8fa4, 0x00644bb0, 0x007a7074
GRANULARITY_AT = 0x007d8fbc
IAT = {'VirtualQuery': 0x77a0d4, 'GetSystemInfo': 0x77a0d0, 'GetModuleFileNameA': 0x77a0dc, 'GetProcessHeap': 0x77a0d8,
       'RegOpenKeyExA': 0x77a01c, 'RegQueryValueExA': 0x77a020, 'RegSetValueExA': 0x77a018, 'RegCloseKey': 0x77a010}
FREE, RESERVE, COMMIT, PRIVATE, MAPPED, IMAGE = 0x10000, 0x2000, 0x1000, 0x20000, 0x40000, 0x1000000
PROCESS_HEAP, GRANULARITY = 0x00340000, 0x10000
KEY = 'Software\\Fasa Interactive\\MechCommander Expansion'

U32, I32, P, S = ctypes.c_uint32, ctypes.c_int32, ctypes.c_void_p, ctypes.c_char_p
VQ_CB = ctypes.CFUNCTYPE(U32, U32, P, U32)
GRAN_CB = ctypes.CFUNCTYPE(U32)
MOD_CB = ctypes.CFUNCTYPE(U32, U32, P, U32)
HEAP_CB = ctypes.CFUNCTYPE(U32)
OPEN_CB = ctypes.CFUNCTYPE(I32, S, ctypes.POINTER(U32))
QUERY_CB = ctypes.CFUNCTYPE(I32, U32, S, P, ctypes.POINTER(U32))
SET_CB = ctypes.CFUNCTYPE(None, U32, S, P, U32)
CLOSE_CB = ctypes.CFUNCTYPE(None, U32)
SIGNATURES = {
    'probe_lt_vm_hooks': ([P, P, P, P], None), 'probe_lt_vm_unhook': ([], None), 'probe_lt_granularity': ([], U32),
    'probe_lt_ntbug': ([U32, ctypes.POINTER(U32), U32], U32), 'probe_lt_vmquery': ([U32, ctypes.POINTER(U32)], I32),
    'probe_lt_storage_text': ([U32, ctypes.c_char_p], None), 'probe_lt_protect_text': ([U32, I32, ctypes.c_char_p], None),
    'probe_lt_rgn_line': ([ctypes.POINTER(U32), ctypes.c_char_p, I32], None),
    'probe_lt_blk_line': ([ctypes.POINTER(U32), ctypes.c_char_p, I32], None),
    'probe_lt_registry_hooks': ([P, P, P, P], None), 'probe_lt_registry_unhook': ([], None),
    'probe_lt_load_strings': ([S], I32), 'probe_lt_cload': ([U32, ctypes.c_char_p, I32], I32),
    'probe_lt_check': ([], I32), 'probe_lt_write': ([], None), 'probe_lt_seed': ([U32], None),
    'probe_lt_seed_now': ([], U32), 'probe_lt_signed_random': ([I32], I32), 'probe_lt_traffic': ([], None),
    'probe_lt_traffic_file': ([], P), 'probe_lt_traffic_name': ([ctypes.c_char_p], None), 'probe_lt_traffic_reset': ([], None), 'probe_lt_vec_mul': ([ctypes.POINTER(ctypes.c_float), ctypes.c_float, I32], None),
    'probe_lt_vec_add': ([ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float)], None),
}


class Fail(Exception):
    pass


def check(what, orig, port):
    if orig != port:
        raise Fail(f'{what}: original {orig!r}, port {port!r}')


class Space:
    """A model address space: pages with an allocation, a state, a protection and a type, in runs."""

    def __init__(self, rng):
        self.pages = {}
        self.rng = rng
        self.bug = False  # the NT bug: sizes and the allocation base one short, the allocation protection 0
        page = 0x100
        for _ in range(rng.randrange(3, 7)):
            page += rng.randrange(0, 4)
            base = page
            kind = rng.choice(('stack', 'heap', 'image', 'free', 'mapped', 'mixed'))
            if kind == 'free':
                for _ in range(rng.randrange(1, 6)):
                    self.pages[page] = (0, 0, FREE, 1, 0)
                    page += 1
                continue
            alloc_protect = rng.choice((1, 2, 4, 0x40, 0x80))
            runs = {'stack': [(RESERVE, 0), (COMMIT, 1), (COMMIT, 4), (RESERVE, 0)],
                    'heap': [(COMMIT, 4)] * rng.randrange(1, 4) + [(RESERVE, 0)],
                    'image': [(COMMIT, 2), (COMMIT, 0x20), (COMMIT, 4), (COMMIT, 8)],
                    'mapped': [(COMMIT, 2)] * rng.randrange(1, 3),
                    'mixed': [(rng.choice((COMMIT, RESERVE)), rng.choice((1, 2, 4, 0x104, 0x204, 0x40, 8)))
                              for _ in range(rng.randrange(1, 8))]}[kind]
            typ = {'image': IMAGE, 'mapped': MAPPED}.get(kind, PRIVATE)
            if kind == 'stack' and rng.random() < 0.5:
                runs = [(RESERVE, 0)] + runs  # a stack with more than four blocks: the last four
            for state, protect in runs:
                for _ in range(rng.randrange(1, 4)):
                    self.pages[page] = (base, alloc_protect, state, protect, typ)
                    page += 1

    def query(self, address):
        """The 7 words of a _MEMORY_BASIC_INFORMATION, or None."""
        page = (address >> 12) & 0xfffff
        if page not in self.pages:
            return None
        attrs = self.pages[page]
        n = 1
        while self.pages.get(page + n) == attrs:
            n += 1
        base, aprot, state, protect, typ = attrs
        size = n * 0x1000
        if self.bug and state != FREE:
            base, aprot, size = (base << 12) - 1 if base else 0, 0, size - 1
        else:
            base <<= 12
        return [page << 12, base, aprot, size, state, protect, typ]


class Machine(Both):
    def __init__(self, rng):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        self.rng = rng
        self.space = Space(rng)
        self.log = []   # the Windows calls, in order, per side
        self.plog = []
        self.registry = {}
        o = self.o

        def orig_vq(o):
            words = self.space.query(o.arg(0))
            self.log.append(('VirtualQuery', o.arg(0), o.arg(2)))
            if words is None or o.arg(2) < 0x1c:
                return 0
            o.write(o.arg(1), struct.pack('<7I', *words))
            return 0x1c
        o.stub_import(IAT['VirtualQuery'], orig_vq, 12)

        def orig_si(o):
            o.write(o.arg(0) + 0x1c, struct.pack('<I', GRANULARITY))
            self.log.append(('GetSystemInfo',))
        o.stub_import(IAT['GetSystemInfo'], orig_si, 4)

        def orig_mod(o):
            name = self.module_name(o.arg(0))[:max(o.arg(2) - 1, 0)]
            if o.arg(2):
                o.write(o.arg(1), name.encode() + b'\0')
            self.log.append(('GetModuleFileNameA', o.arg(0), o.arg(2)))
            return len(name)
        o.stub_import(IAT['GetModuleFileNameA'], orig_mod, 12)
        o.stub_import(IAT['GetProcessHeap'], lambda o: PROCESS_HEAP, 0)

        def port_vq(address, mbi, length):
            words = self.space.query(address)
            self.plog.append(('VirtualQuery', address, length))
            if words is None or length < 0x1c:
                return 0
            ctypes.memmove(mbi, struct.pack('<7I', *words), 0x1c)
            return 0x1c

        def port_gran():
            self.plog.append(('GetSystemInfo',))
            return GRANULARITY

        def port_mod(module, buf, size):
            name = self.module_name(module)[:max(size - 1, 0)]
            if size:
                ctypes.memmove(buf, name.encode() + b'\0', len(name) + 1)
            self.plog.append(('GetModuleFileNameA', module, size))
            return len(name)
        self.cbs = (VQ_CB(port_vq), GRAN_CB(port_gran), MOD_CB(port_mod), HEAP_CB(lambda: PROCESS_HEAP))
        self.probe.probe_lt_vm_hooks(*[ctypes.cast(c, P) for c in self.cbs])
        self.manager = o.alloc(0x40)

    @staticmethod
    def module_name(module):
        return f'C:\\Windows\\mod{module:08x}.dll'

    def call_vq(self, address, mbi_words, length=0x1c):
        o = self.o
        buf = o.alloc(0x20)
        o.write(buf, struct.pack('<7I', *mbi_words))
        got = self.call(NTBUG, args=(address, buf, length)) & 0xffffffff
        orig = struct.unpack('<7I', o.read(buf, 0x1c))
        port = (U32 * 7)(*mbi_words)
        pgot = self.probe.probe_lt_ntbug(address, port, length)
        return (got, orig), (pgot, tuple(port))


def run_memory(m, rounds):
    rng, o, p = m.rng, m.o, m.probe
    counts = {}
    # The text: every storage value, every protection (and with the flags).
    out = ctypes.create_string_buffer(64)
    for storage in (FREE, RESERVE, IMAGE, MAPPED, PRIVATE, 0, 1, 0x1001, 0xffffffff, rng.randrange(1 << 32)):
        a = m.o.alloc(64)
        text = m.call(STORAGE_TEXT, ecx=m.manager, args=(storage,))
        p.probe_lt_storage_text(storage, out)
        check(f'GetMemStorageText({storage:#x})', o.read(text, 8).split(b'\0')[0], out.value)
    for protect in list(range(0, 0x400)) + [rng.randrange(1 << 32) for _ in range(200)]:
        for flags in (0, 1, 7):
            buf = o.alloc(32)
            o.write(buf, b'\xaa' * 32)
            got = m.call(PROTECT_TEXT, ecx=m.manager, args=(protect, buf, flags))
            p.probe_lt_protect_text(protect, flags, out)
            check(f'GetProtectText({protect:#x}, {flags}) returns its buffer', got, buf)
            check(f'GetProtectText({protect:#x}, {flags})', o.read(buf, 32).split(b'\0')[0], out.value)
    counts['texts'] = 1
    for r in range(rounds):
        m.space = Space(rng)
        m.space.bug = rng.random() < 0.5
        addresses = [rng.choice(list(m.space.pages)) << 12 | rng.choice((0, 0x123, 0xfff)) for _ in range(6)]
        addresses += [rng.randrange(0, 1 << 32) for _ in range(2)]
        for address in addresses:
            # NTBug_VirtualQuery on random contents: the workaround or none (a length it didn't ask for).
            words = [rng.randrange(1 << 32) for _ in range(7)]
            length = rng.choice((0x1c, 0x1c, 0x20))
            (a, ao), (b, bo) = m.call_vq(address, words, length)
            check(f'round {r}: NTBug_VirtualQuery({address:#x}, {length:#x})', (a, ao), (b, bo))
            m.log.clear(), m.plog.clear()
            # VMQuery: the 11 words, the answer, the page size cache, the calls made.
            o.u32(GRANULARITY_AT, 0)
            m.probe.probe_lt_vm_hooks(*[ctypes.cast(c, P) for c in m.cbs])
            vq = o.alloc(0x30)
            o.write(vq, b'\xcd' * 0x30)
            got = m.call(VMQUERY, ecx=m.manager, args=(address, vq))
            pw = (U32 * 11)()
            pgot = p.probe_lt_vmquery(address, pw)
            what = f'round {r}: VMQuery({address:#x})'
            check(what + ' answer', got, pgot)
            if got:
                ow = struct.unpack('<11I', o.read(vq, 0x2c))
                check(what + ' words', ow, tuple(pw))
            else:
                check(what + ' words (not found: zeroed)', struct.unpack('<11I', o.read(vq, 0x2c)), tuple(pw))
            check(what + ' calls', m.log, m.plog)
            check(what + ' granularity cache', o.r32(GRANULARITY_AT), p.probe_lt_granularity())
            counts['VMQuery found' if got else 'VMQuery not found'] = counts.get(
                'VMQuery found' if got else 'VMQuery not found', 0) + 1
            if got:
                counts['stacks'] = counts.get('stacks', 0) + (struct.unpack('<11I', o.read(vq, 0x2c))[6] != 0)
            # The lines, from this query's words and from random ones.
            for words in ([struct.unpack('<11I', o.read(vq, 0x2c))] if got else []) + [random_query(rng)]:
                for fn, probe_fn, label in ((RGN_LINE, p.probe_lt_rgn_line, 'ConstructRgnInfoLine'),
                                            (BLK_LINE, p.probe_lt_blk_line, 'ConstructBlkInfoLine')):
                    qa = o.alloc(0x30)
                    o.write(qa, struct.pack('<11I', *words))
                    line = o.alloc(0x300)
                    o.write(line, b'\xaa' * 0x300)
                    pline = ctypes.create_string_buffer(0x300)
                    m.log.clear(), m.plog.clear()
                    m.call(fn, ecx=m.manager, args=(qa, line, 0x300))
                    probe_fn((U32 * 11)(*words), pline, 0x300)
                    check(f'round {r}: {label} {words}', o.read(line, 0x300).split(b'\0')[0], pline.value)
                    check(f'round {r}: {label} calls', m.log, m.plog)
                    counts[label] = counts.get(label, 0) + 1
    return counts


def random_query(rng):
    storage = rng.choice((FREE, RESERVE, IMAGE, MAPPED, PRIVATE, 0, 0x7777))
    base = rng.choice((0, PROCESS_HEAP, rng.randrange(1 << 32)))
    return [base, rng.randrange(0, 0x400), rng.randrange(1 << 32), storage, rng.randrange(0, 100), rng.randrange(0, 4),
            rng.randrange(0, 3), rng.randrange(1 << 32), rng.randrange(0, 0x400), rng.randrange(1 << 32),
            rng.choice((FREE, RESERVE, IMAGE, MAPPED, PRIVATE, 0))]


def run_registry(m, rounds):
    rng, o, p = m.rng, m.o, m.probe
    exe = ROOT / 'game' / 'install' / 'MCX.EXE'
    check('the string table loads', p.probe_lt_load_strings(str(exe).encode()), 1)
    strings = {}
    for sid in (0x282, 0x384):
        buf = ctypes.create_string_buffer(0x100)
        p.probe_lt_cload(sid, buf, 0x100)
        strings[sid] = buf.value
    wanted = strings[0x282]
    counts = {'check true': 0, 'check false': 0, 'write': 0}

    def cload(o):
        text = strings.get(o.arg(1), b'')[:max(o.arg(3) - 1, 0)]
        if o.arg(3) > 0:
            o.write(o.arg(2), text + b'\0')
        return len(text)
    o.stub_function(CLOAD, cload, 0)

    state = {'exists': False, 'value': b'', 'query_ok': True}
    olog, plog = [], []

    def key_ok(hkey, sub, access):
        if hkey != 0x80000002 or sub != KEY or access != 0x20019:
            raise Fail(f'the key opened is {hkey:#x} {sub!r} {access:#x}')

    def orig_open(o):
        sub = o.read(o.arg(1), len(KEY) + 1).split(b'\0')[0].decode()
        key_ok(o.arg(0), sub, o.arg(3))
        olog.append(('open',))
        if not state['exists']:
            return 2
        o.u32(o.arg(4), 0x1234)
        return 0
    o.stub_import(IAT['RegOpenKeyExA'], orig_open, 20)

    def orig_query(o):
        name = o.read(o.arg(1), 16).split(b'\0')[0].decode()
        size = o.r32(o.arg(5))
        olog.append(('query', o.arg(0), name, size))
        if not state['query_ok']:
            return 2
        data = state['value'][:size]
        o.write(o.arg(4), data)
        o.u32(o.arg(5), len(data))
        return 0
    o.stub_import(IAT['RegQueryValueExA'], orig_query, 24)

    def orig_set(o):
        name = o.read(o.arg(1), 16).split(b'\0')[0].decode()
        olog.append(('set', o.arg(0), name, o.arg(3), o.read(o.arg(4), o.arg(5)), o.arg(5)))
        return 0
    o.stub_import(IAT['RegSetValueExA'], orig_set, 24)

    def orig_close(o):
        if not state['exists']:  # a key that didn't open: the original closes its unset handle; the port doesn't (FIX (A))
            counts['unopened closes'] = counts.get('unopened closes', 0) + 1
            return 0
        olog.append(('close', o.arg(0)))
        return 0
    o.stub_import(IAT['RegCloseKey'], orig_close, 4)

    def port_open(sub, handle):
        key_ok(0x80000002, sub.decode(), 0x20019)
        plog.append(('open',))
        if not state['exists']:
            return 2
        handle[0] = 0x1234
        return 0

    def port_query(handle, name, data, size):
        plog.append(('query', handle, name.decode(), size[0]))
        if not state['query_ok']:
            return 2
        d = state['value'][:size[0]]
        ctypes.memmove(data, d, len(d))
        size[0] = len(d)
        return 0

    def port_set(handle, name, data, size):
        plog.append(('set', handle, name.decode(), 1, ctypes.string_at(data, size), size))

    def port_close(handle):
        plog.append(('close', handle))
    cbs = (OPEN_CB(port_open), QUERY_CB(port_query), SET_CB(port_set), CLOSE_CB(port_close))
    p.probe_lt_registry_hooks(*[ctypes.cast(c, P) for c in cbs])
    for r in range(rounds * 4):
        state['exists'] = rng.random() < 0.8
        state['query_ok'] = rng.random() < 0.9
        value = rng.choice((wanted + b'\0', wanted[:13] + b'.9\0', wanted[:13] + b'x\0', wanted[:12] + b'\0', wanted[:12] + b'Z.' + b'\0',
                            b'\0', wanted.upper() + b'\0', wanted[:13] + b'.' + b'z' * 120,
                            bytes(rng.randrange(1, 256) for _ in range(rng.randrange(0, 30))) + b'\0'))
        state['value'] = value
        olog.clear(), plog.clear()
        if rng.random() < 0.6:
            a = o.call(CHECK_REG) & 0xff
            b = p.probe_lt_check()
            check(f'registry round {r}: Check answer (key {state["exists"]}, value {value[:20]!r})', a, b)
            counts['check true' if b else 'check false'] += 1
            check(f'registry round {r}: Check calls', olog, plog)
        else:
            o.call(WRITE_REG)
            p.probe_lt_write()
            check(f'registry round {r}: Write calls (key {state["exists"]})', olog, plog)
            counts['write'] += 1
    p.probe_lt_registry_unhook()
    return counts


def run_vectors(m):
    rng, o, p = m.rng, m.o, m.probe

    def number():
        return rng.choice((0.0, -0.0, 1.0, -1.0, rng.uniform(-1000, 1000), rng.uniform(-1, 1), float(rng.randrange(-5, 5))))
    for k in range(400):
        v = [number() for _ in range(3)]
        w = [number() for _ in range(3)] if k % 2 else [number()]
        at = o.alloc(0x20)
        o.write(at, struct.pack('<3f', *v))
        if k % 2:
            wa = o.alloc(0x20)
            o.write(wa, struct.pack('<3f', *w))
            m.call(VEC_ADD, ecx=at, args=(wa,))
            pv = (ctypes.c_float * 3)(*v)
            p.probe_lt_vec_add(pv, (ctypes.c_float * 3)(*w))
            what = 'operator+='
        else:
            alias = k % 4 == 0
            sa = at if alias else o.alloc(8)
            if not alias:
                o.write(sa, struct.pack('<f', w[0]))
            m.call(VEC_MUL, ecx=at, args=(sa,))
            pv = (ctypes.c_float * 3)(*v)
            p.probe_lt_vec_mul(pv, w[0], int(alias))
            what = 'operator*= (by its own x)' if alias else 'operator*='
        check(f'{what} of {v}, {w}', o.read(at, 12), struct.pack('<3f', *pv))
    return {'vector operators': 400}


def run_misc(m):
    rng, o, p = m.rng, m.o, m.probe
    # SignedRandomNumber: the answers and the generator's seed.
    for _ in range(300):
        seed = rng.randrange(1 << 32)
        o.u32(RAND_SEED, seed)
        p.probe_lt_seed(seed)
        rangev = rng.choice((1, 2, 5, 100, 32767, rng.randrange(1, 40000), 0, -3))
        a = s32(m.call(SIGNED_RANDOM, args=(rangev & 0xffffffff,)))
        check(f'SignedRandomNumber({rangev}) answer', a, p.probe_lt_signed_random(rangev))
        check(f'SignedRandomNumber({rangev}) seed', o.r32(RAND_SEED), p.probe_lt_seed_now())
    # createTrafficLog: the file made once, then left (open); with the earlier one closed, another.
    folder = scratch('test_library_last')
    o.u32(TRAFFIC_FILE, 0)
    p.probe_lt_traffic_reset()
    m.call(TRAFFIC)
    p.probe_lt_traffic()
    of, pf = o.r32(TRAFFIC_FILE), p.probe_lt_traffic_file()
    check('createTrafficLog made a file', (of != 0, pf is not None), (True, True))
    check('createTrafficLog: its fields', m.file_fields(of), m.port_file_fields(pf))
    name = o.read(o.r32(of + 4), 32).split(b'\0')[0]
    pname = ctypes.create_string_buffer(64)
    p.probe_lt_traffic_name(pname)
    check('createTrafficLog: its name', name, pname.value)
    check('createTrafficLog: the name', name, b'filetraffic.log')
    m.call(TRAFFIC)
    p.probe_lt_traffic()
    check('createTrafficLog twice: the same file', (o.r32(TRAFFIC_FILE) == of, p.probe_lt_traffic_file() == pf), (True, True))
    return {'SignedRandomNumber': 300, 'createTrafficLog': 2}


def main():
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 60
    rng = random.Random(294)
    m = Machine(rng)
    counts = {}
    try:
        counts.update(run_memory(m, rounds))
        m.probe.probe_lt_vm_unhook()
        counts.update(run_registry(m, rounds))
        counts.update(run_vectors(m))
        counts.update(run_misc(m))
    except Fail as e:
        finish(False, f'FAIL: {e} (after {counts})')
    finish(True, f'PASS: the memory report, the registry version check and write, createTrafficLog and '
                 f'SignedRandomNumber as the original ({counts})')


if __name__ == '__main__':
    main()
