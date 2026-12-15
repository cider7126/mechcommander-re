"""ABL's compiler (abl\\Ablexec's compile half, Ablscan, Ablsymt, Abldecl, Ablexpr, Ablstmt, Ablrtn, Ablenv, Ablstd's
parse side) against the original x86: the disc's ABL scripts compiled on both sides as the game compiles them, and
the results compared byte for byte. docs/abl.md.

    .venv/bin/python tests/differential/test_abl.py [count]       (six missions and six other scripts)
    .venv/bin/python tests/differential/test_abl_all.py [count]   (everything: about 15 minutes)

A session for each mission in MISSION.FST, as Mission::init loads it: ABLi_init with system.cfg's sizes, its
[ABLibraries] through ABLi_loadLibrary, its script through ABLi_preProcess and its module made (Scenario), each
warrior's brain likewise (MechWarrior::setBrain; a brain compiled already is found in the registry), then
ABLi_close. Then a session for each script no mission names, after the usual two libraries. The files come through
the FastFiles on both sides. After each step: its result and counts, the name it lowercased, how it stopped (Fatal,
_exit or not), every ABL global, the scanner's buffers and tables, the open files, the module instances, and the
three heaps (symbol table, stack and code: the compiled code, the symbol tables, the registry) byte for byte, each
heap at the original's address on both sides (heaps.py's way). `count` takes only the first sessions.
"""
import ctypes
import os
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import FAST_FILES, FF_INIT, MAX_FAST_FILES, NUM_FAST_FILES, archives, s32, scratch  # noqa: E402
from heaps import (CTOR as HEAP_CTOR, ERROR_HANDLER, GET_SYSTEM_INFO, INIT as HEAP_INIT,  # noqa: E402
                   VIRTUAL_ALLOC, VIRTUAL_FREE)
from original import finish  # noqa: E402
from packfiles import FATAL, SYSTEM_HEAP, Fits  # noqa: E402
from winfiles import HEAP_FREE as WF_HEAP_FREE, HEAP_MALLOC as WF_HEAP_MALLOC, fst_entries  # noqa: E402

ABLI_INIT, ABLI_PREPROCESS, ABLI_CLOSE, ABLI_LOAD_LIBRARY = 0x00623f40, 0x00624390, 0x00624ab0, 0x00624ba0
MODULE_INSTANCES, NUM_MODULE_INSTANCES = 0x007c3de8, 0x007c3df4
ABLMODULE_NEW, ABLMODULE_INIT, ABLMODULE_SET_NAME = 0x00622260, 0x006222c0, 0x006224a0
# Most missions' [ABLibraries], in their order: for the scripts no mission names.
LIBRARIES = ('orders', 'miscfunc')
MISSION_PATH, WARRIOR_PATH = 'data\\missions\\', 'data\\missions\\warriors\\'
EXIT, PRINTF = 0x00760c4e, 0x00760d41
NUM_OPEN_FILES, OPEN_FILES, HEAP_POINTERS = 0x007d6a88, 0x007c3ee0, (0x007d6a58, 0x007d6a5c, 0x007d6a60)
# system.cfg's: the symbol table, stack and code heaps, the stack, the code buffer, the modules, the static variables.
SIZES = (1023999, 511999, 307199, 20479, 51199, 200, 1000)
RESERVE, RESERVE_SIZE = 0x20000000, 0x08000000
SYSTEM_HEAP_SIZE = 0x400000
HEAP_NAMES = ('AblSymTableHeap', 'AblStackHeap', 'AblCodeHeap')
HEAP_FIELDS = ('memReserved', 'totalSize', 'committedSize', 'heapStart', 'heapEnd', 'firstNearBlock', 'heapSize',
               'mallocFatals', 'heapState', 'named')

I32, U32, P, S = ctypes.c_int32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_char_p
SIGNATURES = {
    'probe_abl_hooks': ([], None), 'probe_abl_stop_text': ([S, U32], None), 'probe_abl_printed': ([S, U32], None),
    'probe_abl_debug_text': ([ctypes.c_char_p, U32], None),
    'probe_abl_init': ([U32, ctypes.POINTER(U32), ctypes.c_int], ctypes.c_int),
    'probe_abl_preprocess': ([S, ctypes.POINTER(I32), ctypes.c_int], ctypes.c_int), 'probe_abl_close': ([], ctypes.c_int),
    'probe_abl_load_library': ([S, ctypes.POINTER(I32)], ctypes.c_int), 'probe_abl_module': ([U32], P),
    'probe_abl_start_module': ([I32, S, ctypes.c_int, ctypes.POINTER(U32)], ctypes.c_int),
    'probe_lzdecomp': ([S, S, U32], I32),
    'probe_abl_set_open_files': ([I32], None), 'probe_abl_heap': ([I32], P),
    'probe_abl_global_count': ([], I32), 'probe_abl_global': ([I32, ctypes.POINTER(S), ctypes.POINTER(U32)], U32),
    'probe_abl_area_count': ([], I32),
    'probe_abl_area': ([I32, ctypes.POINTER(S), ctypes.POINTER(U32), ctypes.POINTER(U32)], P),
    'probe_abl_open_file': ([I32, S, ctypes.POINTER(I32)], None),
    'probe_heap_new': ([], P), 'probe_heap_init': ([P, U32, U32, S], I32), 'probe_set_heaps': ([P, P], None),
    'probe_heap_fields': ([P, ctypes.POINTER(U32)], None), 'probe_heap_memory': ([P], P),
    'probe_heap_next_address': ([U32], None),
}
STOPS = ('returned', 'Fatal', '_exit')


class Fail(Exception):
    pass


class Stop(Exception):
    """The original called Fatal or _exit: the game would end there."""

    def __init__(self, kind, text):
        super().__init__(text)
        self.kind, self.text = kind, text


class Abl(Fits):
    def __init__(self):
        super().__init__()
        for name, (args, res) in SIGNATURES.items():
            fn = getattr(self.probe, name)
            fn.argtypes, fn.restype = args, res
        o, p = self.o, self.probe
        p.probe_abl_hooks()
        self.calls = 0
        # The heaps run as the original's: UserHeap's own malloc and free, VirtualAlloc from a region of its own.
        del o.stubs[WF_HEAP_MALLOC]
        del o.stubs[WF_HEAP_FREE]
        o.uc.mem_map(RESERVE, RESERVE_SIZE)
        o.uc.mem_map(0x11000000, 0x4000000)  # more room for the plain allocations (the files' images)
        self.next_reserve = RESERVE
        self.reservations = []
        o.stub_import(VIRTUAL_ALLOC, self.virtual_alloc, 16)
        o.stub_import(VIRTUAL_FREE, lambda o: 1, 12)
        o.stub_import(GET_SYSTEM_INFO, self.system_info, 4)

        def heap_error(o):
            raise Fail(f'the original\'s heap called ErrorHandler({o.arg(0):#x}, {self.text(o.arg(1))!r})')
        o.stub_import(ERROR_HANDLER, heap_error, 0)

        def fatal(o):
            # Fatal's line, as both sides make it: "<code> - <message>", the second message after it when both fit.
            code, m1, m2 = o.arg(0), self.text(o.arg(1)) if o.arg(1) else None, self.text(o.arg(2)) if o.arg(2) else None
            line = f'{code:08X} - {m1}' if m1 is not None and len(m1) < 0xf9 else ''
            if m2 is None and m1 is None:
                line = f'Fatal Error: {code:08X} '
            elif m2 is not None and m1 is not None and len(m1) + len(m2) < 0xf9:
                line += m2
            raise Stop(1, line)
        o.stub_function(FATAL, fatal)
        o.stub_function(EXIT, lambda o: (_ for _ in ()).throw(Stop(2, str(s32(o.arg(0))))))
        self.printed = []
        o.stub_function(PRINTF, lambda o: self.printed.append(self.text(o.arg(0))) or 0)
        # MISSION.FST through the FastFiles on both sides, as the game registers it.
        found = archives()
        self.scripts = [e[3] for e in fst_entries(found['MISSION.FST']) if e[3].lower().endswith('.abl')]
        self.missions = self.read_missions(found['MISSION.FST'])
        self.folder = scratch('test_abl')
        slots = o.alloc(4)
        o.u32(FAST_FILES, slots)
        o.u32(NUM_FAST_FILES, 0)
        o.u32(MAX_FAST_FILES, 1)
        p.probe_fastfiles_setup(1)
        fst = str(found['MISSION.FST'])
        a, c = self.call(FF_INIT, args=(self.cstr(fst),)), p.probe_fastfile_init(fst.encode())
        if a != c:
            raise Fail(f'FastFileInit MISSION.FST: original {a}, port {c}')
        # systemHeap, first in the region on both sides.
        sys_orig = o.alloc(0x40)
        self.call(HEAP_CTOR, ecx=sys_orig)
        a = self.call(HEAP_INIT, ecx=sys_orig, args=(SYSTEM_HEAP_SIZE, 0))
        sys_port = p.probe_heap_new()
        c = p.probe_heap_init(sys_port, RESERVE, SYSTEM_HEAP_SIZE, None)
        if a != c:
            raise Fail(f'systemHeap init: original {a}, port {c}')
        o.u32(SYSTEM_HEAP, sys_orig)
        p.probe_set_heaps(sys_port, None)
        self.sys_port = sys_port
        self.after_system_heap = self.next_reserve
        self.globals = []
        for i in range(p.probe_abl_global_count()):
            name, address = S(), U32()
            p.probe_abl_global(i, ctypes.byref(name), ctypes.byref(address))
            self.globals.append((i, name.value.decode(), address.value))
        self.areas = []
        for i in range(p.probe_abl_area_count()):
            name, address, size = S(), U32(), U32()
            p.probe_abl_area(i, ctypes.byref(name), ctypes.byref(address), ctypes.byref(size))
            self.areas.append((i, name.value.decode(), address.value, size.value))

    def read_missions(self, fst):
        """Each mission in the archive (data\\missions\\<name>.fit with a [Script]): its name, its libraries, its
        script and its warriors' brains (Warrior1..NumWarriors), as Mission::init reads them."""
        data = Path(fst).read_bytes()
        out = []
        for off, packed, size, name in fst_entries(fst):
            if not (name.lower().endswith('.fit') and name.count('\\') == 2):
                continue
            if packed != size:
                buf = ctypes.create_string_buffer(size + 16)
                n = self.probe.probe_lzdecomp(buf, data[off:off + packed], packed)
                text = buf.raw[:n]
            else:
                text = data[off:off + size]
            blocks, block = {}, None
            for line in text.decode('latin-1').splitlines():
                line = line.split('//')[0].strip()
                if line.startswith('['):
                    block = blocks.setdefault(line.strip('[]').lower(), {})
                elif block is not None and '=' in line:
                    key, value = line.split('=', 1)
                    block[key.split()[-1].lower()] = value.strip().strip('"')
            if 'scenarioscript' not in blocks.get('script', {}):
                continue
            libraries = []
            while f'library{len(libraries)}' in blocks.get('ablibraries', {}):
                libraries.append(blocks['ablibraries'][f'library{len(libraries)}'])
            brains = [blocks[f'warrior{k}']['brain']
                      for k in range(1, int(blocks.get('warriors', {}).get('numwarriors', 0)) + 1)]
            out.append((name.split('\\')[-1], libraries, blocks['script']['scenarioscript'], brains))
        return out

    # Stand-ins.
    def virtual_alloc(self, o):
        addr, size, kind = o.arg(0), o.arg(1), o.arg(2)
        if kind == 0x2000:
            a = self.next_reserve
            self.next_reserve += (size + 0xffff) & ~0xffff
            if self.next_reserve > RESERVE + RESERVE_SIZE:
                raise Fail('out of reservation room')
            o.write(a, bytes(self.next_reserve - a))  # fresh pages are zero (an earlier session's heap was here)
            self.reservations.append((a, size))
            return a
        return addr

    def system_info(self, o):
        o.write(o.arg(0), bytes(0x24))
        o.u32(o.arg(0) + 4, 0x1000)
        return 0

    def call(self, addr, ecx=0, args=()):
        self.calls += 1
        return super().call(addr, ecx=ecx, args=args)

    def check(self, what, orig, port):
        if orig != port:
            raise Fail(f'{what}: original {orig}, port {port}')

    # Both sides.
    def both(self, what, orig, port):
        """Runs orig() on the original (Fatal and _exit stop it) and port() on the port (its stop kind); checks they
        stopped the same way, with the same text."""
        try:
            orig()
            kind, text = 0, ''
        except Stop as s:
            kind, text = s.kind, s.text
        self.last_stop = text
        pkind = port()
        buf = ctypes.create_string_buffer(0x2000)
        self.probe.probe_abl_stop_text(buf, len(buf))
        ptext = buf.value.decode('latin-1')
        if (kind, pkind) != (0, 0):
            if kind != pkind or (text not in ptext if kind == 1 else text != ptext):
                raise Fail(f'{what}: the original {STOPS[kind]} ({text!r}), the port {STOPS[pkind]} ({ptext!r})')
        self.probe.probe_abl_printed(buf, len(buf))
        self.check(f'{what}: printed', ''.join(self.printed), buf.value.decode('latin-1'))
        self.printed.clear()
        return kind, text

    sizes = SIZES  # ABLi_init's heaps and tables (tests that starve one set their own)
    debug_mode = 0  # ABLi_init's debugMode: 1 makes the debugger (tests that run with it set it)

    def init(self):
        """ABLi_init on both sides, its heaps after systemHeap's."""
        if self.debug_mode and not hasattr(self, 'debug_callback'):
            self.debug_lines = []
            self.debug_callback = self.o.alloc(0x10)
            self.o.stub_function(self.debug_callback, lambda o: self.debug_lines.append(self.text(o.arg(0))))
        self.next_reserve = self.after_system_heap
        self.reservations.clear()
        self.probe.probe_heap_next_address(self.after_system_heap)
        sizes = (U32 * 7)(*self.sizes)
        callback = getattr(self, 'debug_callback', 0) if self.debug_mode else 0
        kind, _ = self.both('ABLi_init', lambda: self.call(ABLI_INIT, args=tuple(self.sizes) +
                                                           (callback, 0, self.debug_mode, 0)),
                            lambda: self.probe.probe_abl_init(self.after_system_heap, sizes, self.debug_mode))
        self.compare('after ABLi_init')
        return kind

    def preprocess(self, name, library=False, nulls=0):
        """ABLi_preProcess(name) on both sides (ABLi_loadLibrary with library, numFilesProcessed 0 as the game
        passes); returns (result, how it stopped)."""
        o, p = self.o, self.probe
        raw = name.encode('latin-1') + b'\0'
        oname = o.alloc(len(raw) + 0x10)
        o.write(oname, raw)
        counts = o.alloc(12)
        o.write(counts, b'\xaa' * 12)
        pname = ctypes.create_string_buffer(raw, len(raw))
        pout = (I32 * 4)()
        result = []
        if library:
            kind, _ = self.both(f'{name}: ABLi_loadLibrary',
                                lambda: result.append(s32(self.call(ABLI_LOAD_LIBRARY,
                                                                    args=(oname, counts, counts + 4, 0, 0)))),
                                lambda: p.probe_abl_load_library(pname, pout))
        else:
            kind, _ = self.both(f'{name}: ABLi_preProcess',
                                lambda: result.append(s32(self.call(ABLI_PREPROCESS,
                                                                    args=(oname, 0 if nulls & 1 else counts,
                                                                          0 if nulls & 2 else counts + 4,
                                                                          0 if nulls & 4 else counts + 8, 0)))),
                                lambda: p.probe_abl_preprocess(pname, pout, nulls))
        self.check(f'{name}: the name after', o.read(oname, len(raw)), pname.raw[:len(raw)])
        if kind == 0:
            n = 3 if library else 4
            orig = [result[0]] + [s32(o.r32(counts + 4 * k)) for k in range(n - 1)]
            self.check(f'{name}: result and counts', orig, list(pout)[:n])
            return orig[0], kind
        return None, kind

    def start_module(self, what, handle, name, scenario):
        """What the game does with a module it compiled: an ABLModule, init(handle), setName (Mission::init and
        MechWarrior::setBrain)."""
        o, p = self.o, self.probe
        orig = []

        def original():
            m = self.call(ABLMODULE_NEW, args=(0x48,))
            orig.extend([0, m])
            if not m:
                return
            o.u32(m, 0xffffffff)
            o.write(m + 4, b'\0')
            o.u32(m + 0x20, 0xffffffff)
            o.u32(m + 0x24, 0)
            for off in range(0x2c, 0x48, 4):
                o.u32(m + off, 0)
            orig[0] = self.call(ABLMODULE_INIT, ecx=m, args=(handle,))
            if orig[0] == 0:
                self.call(ABLMODULE_SET_NAME, ecx=m, args=(self.cstr(name),))
            if scenario:
                o.u32(m + 0x3c, 1)
        port = (U32 * 2)()
        kind, _ = self.both(f'{what}: its ABLModule', original,
                            lambda: p.probe_abl_start_module(handle, name.encode('latin-1'), scenario, port))
        if kind == 0:
            self.check(f'{what}: its ABLModule: init, address', orig, list(port))
        return kind

    def close(self):
        self.both('ABLi_close', lambda: self.call(ABLI_CLOSE), lambda: self.probe.probe_abl_close())
        self.compare('after ABLi_close')

    def after_stop(self):
        """The game ends at a Fatal or _exit; the test goes on with a fresh ABLi_init, no file counted open."""
        self.o.u32(NUM_OPEN_FILES, 0)
        self.probe.probe_abl_set_open_files(0)

    # Comparing.
    def compare(self, what):
        o = self.o
        d = o.r32(0x007bbdd8) if self.debug_mode else 0  # (the debugger's callback: the port keeps its number, 1)
        if not d:
            return self.compare_all(what)
        was = o.r32(d + 0x2c)
        o.u32(d + 0x2c, 1)
        try:
            return self.compare_all(what)
        finally:
            o.u32(d + 0x2c, was)

    def compare_all(self, what):
        o, p = self.o, self.probe
        for i, name, address in self.globals:
            n, a = S(), U32()
            port = p.probe_abl_global(i, ctypes.byref(n), ctypes.byref(a))
            orig = o.r32(address)
            if name in ('AblSymTableHeap', 'AblStackHeap', 'AblCodeHeap', 'ProfileLog', 'debugger', 'sourceFile',
                        'CurGroup', 'CurObject', 'CurWarrior', 'CurContact'):
                orig = int(orig != 0)
            self.check(f'{what}: {name} ({address:#010x})', hex(orig), hex(port))
        for i, name, address, size in self.areas:
            n, a, z = S(), U32(), U32()
            data = ctypes.string_at(p.probe_abl_area(i, ctypes.byref(n), ctypes.byref(a), ctypes.byref(z)), size)
            self.bytes(f'{what}: {name}', address, o.read(address, size), data)
        pname, pout = ctypes.create_string_buffer(256), (I32 * 3)()
        for i in range(6):  # (the port's seventh is its own: the original's is curLiteral, docs/fixes.md)
            entry = o.read(OPEN_FILES + 0x10c * i, 0x10c)
            p.probe_abl_open_file(i, pname, pout)
            self.bytes(f'{what}: openFiles[{i}].fileName', OPEN_FILES + 0x10c * i, entry[:256], pname.raw)
            orig = [entry[0x100], s32(int.from_bytes(entry[0x108:0x10c], 'little')),
                    int(int.from_bytes(entry[0x104:0x108], 'little') != 0)]
            self.check(f'{what}: openFiles[{i}] fileNumber, lastLineNumber, has a file', orig, list(pout))
        # The module instances (the libraries' and those made after a compile, in systemHeap). Not compared: name's
        # last two bytes, +0x1e and +0x1f, never written, and +0x28, returnVal, which the game's constructors leave:
        # whatever systemHeap held there, which differs (the two sides' files use it differently).
        registry = o.r32(MODULE_INSTANCES)
        if o.r32(HEAP_POINTERS[1]) and registry:
            for k in range(s32(o.r32(NUM_MODULE_INSTANCES))):
                module = o.r32(registry + 4 * k)
                mask = lambda b: b[:0x1e] + b[0x20:0x28] + b[0x2c:]  # noqa: E731
                self.bytes(f'{what}: module instance {k} (but +0x1e, +0x1f, +0x28)', module,
                           mask(o.read(module, 0x48)), mask(ctypes.string_at(p.probe_abl_module(module), 0x48)))
        for k, heap_name in enumerate(HEAP_NAMES):
            h, ph = o.r32(HEAP_POINTERS[k]), p.probe_abl_heap(k)
            self.check(f'{what}: {heap_name} made', int(h != 0), int(ph is not None))
            if not h:
                continue
            orig = [o.r32(h + off) for off in (0x08, 0x0c, 0x10, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x30)]
            orig.append(int(o.r32(h + 0x34) != 0))
            port = (U32 * 10)()
            p.probe_heap_fields(ph, port)
            if orig != list(port):
                diff = {HEAP_FIELDS[j]: (hex(orig[j]), hex(port[j])) for j in range(10) if orig[j] != port[j]}
                raise Fail(f'{what}: {heap_name} fields (original, port) {diff}')
            base, size = self.reservations[k]
            self.bytes(f'{what}: {heap_name}', base, o.read(base, size),
                       ctypes.string_at(p.probe_heap_memory(ph), size))

    def bytes(self, what, address, orig, port):
        if orig == port:
            return
        at = next(j for j in range(len(orig)) if orig[j] != port[j])
        raise Fail(f'{what}: differs from {address + at:#010x} (+{at:#x}): original {orig[at:at + 16].hex()}, '
                   f'port {port[at:at + 16].hex()}')


def run(everything):
    """The quick look (the first six missions and six of the other scripts), or with everything all of them;
    a count on the command line takes only the first sessions."""
    limit = int(sys.argv[1]) if len(sys.argv) > 1 else None
    t = Abl()
    used = set()
    for _, libraries, script, brains in t.missions:
        used.add((MISSION_PATH + script + '.abl').lower())
        used.update((WARRIOR_PATH + b + '.abl').lower() for b in brains)
    # Each mission as the game loads it; then each script no mission names alone, with the usual libraries.
    sessions = [(f'mission {m}', libraries, [(MISSION_PATH + script + '.abl', 'Scenario', 1)] +
                 [(WARRIOR_PATH + b + '.abl', f'Pilot {b}', 0) for b in brains])
                for m, libraries, script, brains in t.missions]
    others = [(name, LIBRARIES, [(name, 'Scenario', 0)]) for name in t.scripts if name.lower() not in used]
    sessions = sessions + others if everything else sessions[:6] + others[:6]
    compiled = again = stops = 0
    try:
        for what, libraries, scripts in sessions[:limit]:
            t.init()
            for lib in libraries:
                name = MISSION_PATH + lib + '.abx'
                result, kind = t.preprocess(name, library=True)
                t.compare(f'{what}: {name}: after ABLi_loadLibrary')
                if kind or result != 0:
                    raise Fail(f'{what}: {name}: ABLi_loadLibrary gave {result}, {STOPS[kind]} ({t.last_stop!r})')
            for name, module, scenario in scripts:
                before = t.o.r32(0x007c3df0)  # NumModulesRegistered
                result, kind = t.preprocess(name)
                t.compare(f'{what}: {name}: after ABLi_preProcess')
                if not kind:
                    if result < 0:
                        raise Fail(f'{what}: {name}: ABLi_preProcess gave {result}')
                    kind = t.start_module(f'{what}: {name}', result, module, scenario)
                    t.compare(f'{what}: {name}: after its ABLModule')
                if kind:
                    if os.environ.get('ABL_VERBOSE'):
                        print(what, name, STOPS[kind], t.last_stop)
                    stops += 1
                    t.after_stop()
                    break
                if result < before:
                    again += 1
                else:
                    compiled += 1
            else:
                t.close()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    os.chdir(t.folder.parent)
    shutil.rmtree(t.folder, ignore_errors=True)
    finish(True, f'ok: {"every" if everything else "the first six"} of the {len(t.missions)} missions\' scripts '
                 f'and {"every" if everything else "six"} of the {len(others)} other scripts, {len(sessions[:limit])} '
                 f'sessions: {compiled} compiled as the original ({again} found compiled already, {stops} stopped '
                 f'as it did), the heaps, globals and buffers byte for byte after each step ({t.calls} calls)')


if __name__ == '__main__':
    run(False)
