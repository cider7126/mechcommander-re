#!/usr/bin/env python3
"""What in MCX.EXE 2.99.7.2601 has no port (MC1-355, docs/port-inventory.md).

Every function the three lists know (docs/symbols.csv, analysis-output/debug-symbols.tsv and Ghidra's
analysis-output/functions.tsv), matched against the address lines ("MCX.EXE 2.99.7.2601 @ 0x...") under src/ at a
commit; each unported one with its callers from analysis-output/mcx.asm and whether they are ported; and every vtable
in the exe, slot by slot. Stdlib only.

    python3 -I tools/port_inventory.py [REV]             # the summary on stdout (REV defaults to HEAD)
    python3 -I tools/port_inventory.py [REV] --write     # also docs/port-inventory.md and docs/port-inventory.tsv
    python3 -I tools/port_inventory.py --reach [QUERY ...] [--rev REV]
        # every test that reaches a function, in full (the TSV keeps three): QUERY is an address (0x00613b70) or part of
        # a function's name; none means every ported function. One line each: address, function, then the differential
        # tests, the tests reached through one, and the port's own tests, each a comma-separated list. Writes nothing.
"""
import collections
import csv
import io
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'analysis'))
from exeinfo import Exe  # noqa: E402

LINE = re.compile(r'MCX\.EXE 2\.99\.7\.2601 @ (0x[0-9a-fA-F]{8})')
HEADER = re.compile(r'^([0-9a-f]{8}) <(.*)>:$')
INSN = re.compile(r'^\s+([0-9a-f]+):\s+\t(\w+)\s*(.*)$')
TARGET = re.compile(r'^0x([0-9a-f]+)(?: <.*>)?$')
IMAGE_BASE = 0x600000

# The C runtime and the import stubs of the Windows, DirectX and Smacker DLLs: the port's C++ runtime and SDL stand in.
APART_LIBS = {
    'libc.lib': 'the C runtime (the port uses its own compiler\'s, src/crt for what must match)',
    'libcimt.lib': 'the C++ runtime (exceptions, the port\'s compiler\'s own)',
    'kernel32.lib': 'a Windows import stub (SDL and the C++ library stand in)',
    'user32.lib': 'a Windows import stub (SDL stands in)',
    'gdi32.lib': 'a Windows import stub (SDL stands in)',
    'advapi32.lib': 'a Windows import stub (the registry: the port\'s settings files)',
    'version.lib': 'a Windows import stub',
    'ole32.lib': 'a Windows import stub',
    'comdlg32.lib': 'a Windows import stub',
    'winmm.lib': 'a Windows import stub (SDL\'s timer and audio stand in)',
    'ddraw.lib': 'a DirectDraw import stub (SDL stands in)',
    'dsound.lib': 'a DirectSound import stub (SDL stands in)',
    'dplayx.lib': 'a DirectPlay import stub (the port\'s own network layer)',
    'smackw32.lib': 'a Smacker import stub (the port\'s own decoder)',
}
# Functions the compiler writes, by the decorated name's special prefix.
COMPILER = {'??_G': 'a scalar deleting destructor', '??_E': 'a vector deleting destructor',
            '??_H': 'the vector constructor iterator', '??_I': 'the vector destructor iterator',
            '??_F': 'a default constructor closure', '??_D': 'a virtual base destructor',
            '??__E': 'a dynamic initializer', '??__F': 'a dynamic atexit destructor'}


def git(*args):
    return subprocess.run(['git', '-C', str(ROOT), *args], capture_output=True, text=True, check=False).stdout


def ported_addresses(rev):
    out = git('grep', '-h', '-o', '-E', r'MCX\.EXE 2\.99\.7\.2601 @ 0x[0-9a-fA-F]{8}', rev, '--', 'src/')
    return {int(m.group(1), 16) for m in LINE.finditer(out)}


def port_definitions(rev):
    """Each ported address -> (file, the first code line after its address line)."""
    out = {}
    listing = git('grep', '-n', '-E', r'MCX\.EXE 2\.99\.7\.2601 @ 0x[0-9a-fA-F]{8}', rev, '--', 'src/')
    files = {}
    for line in listing.splitlines():
        _, path, ln, text = line.split(':', 3)
        if path not in files:
            files[path] = git('show', f'{rev}:{path}').splitlines()
        lines, i = files[path], int(ln)
        while i < len(lines) and (not lines[i].strip() or lines[i].strip().startswith('//')
                                  or lines[i].strip().startswith('using ')):
            i += 1
        code = lines[i].strip() if i < len(lines) else ''
        for m in LINE.finditer(text):
            out.setdefault(int(m.group(1), 16), []).append((path, code))
    return out


def virtual_names(rev):
    """Every method name src/ declares virtual or override."""
    names = set()
    text = git('grep', '-h', '-F', '-e', 'virtual', '-e', 'override', rev, '--', 'src/')
    for line in text.splitlines():
        m = re.search(r'\bvirtual\b[^(]*?(~?\w+)\s*\(', line)
        if m:
            names.add(m.group(1))
        m = re.search(r'(~?\w+)\s*\([^;{]*\)[^;{]*\boverride\b', line)
        if m:
            names.add(m.group(1))
    return names


def overridden(tables, slot, v):
    """The vtables related to one holding v at slot (sharing another slot's function with it) that hold a different
    function at that slot: the original overrides it there."""
    holders = [dict(slots) for _, _, slots in tables if dict(slots).get(slot) == v]
    out = []
    for _, name, slots in tables:
        d = dict(slots)
        if slot not in d or d[slot] == v:
            continue
        if any(any(h.get(k) == f for k, f in d.items() if k != slot and k > 2) for h in holders):
            out.append(name.replace('::vftable', ''))
    return out


def slot_reach(code, names):
    """How C++ dispatch reaches a slot's ported function: 'virtual' when its line declares it virtual or override, or
    defines Class::method with method declared virtual somewhere; else ''."""
    if re.search(r'\bvirtual\b|\boverride\b', code):
        return 'virtual'
    m = re.search(r'[A-Za-z_][\w:]*::(~?\w+)\s*\(', code)
    if m and m.group(1) in names:
        return 'virtual'
    return ''


def functions():
    """address -> {name, decorated, bytes, source, found: set of the lists that know it}."""
    fns = {}

    def get(a):
        return fns.setdefault(a, {'name': '', 'decorated': '', 'bytes': 0, 'source': '', 'found': set()})

    for r in csv.DictReader(open(ROOT / 'docs' / 'symbols.csv', newline='')):
        if r['kind'] not in ('function', 'function-found', 'static-function'):
            continue
        f = get(int(r['address'], 16))
        f['found'].add('symbols')
        f['name'] = f['name'] or r['name']
        f['decorated'] = f['decorated'] or r['decorated']
        f['bytes'] = f['bytes'] or int(r['bytes'] or 0)
        f['source'] = f['source'] or r['source']
    for line in open(ROOT / 'analysis-output' / 'debug-symbols.tsv'):
        p = line.rstrip('\n').split('\t')
        if len(p) < 2 or p[1] not in ('F', 'S'):
            continue
        f = get(int(p[0], 16))
        f['found'].add('debug')
        f['decorated'] = f['decorated'] or p[2]
        if not f['source'] and len(p) > 6:
            f['source'] = p[3] or p[6]
    for i, line in enumerate(open(ROOT / 'analysis-output' / 'functions.tsv')):
        p = line.rstrip('\n').split('\t')
        if i == 0 or len(p) < 5:
            continue
        f = get(int(p[0], 16))
        f['found'].add('ghidra')
        f['name'] = f['name'] or p[1]
        f['bytes'] = f['bytes'] or int(p[3] or 0)
    return fns


def asm_parents():
    """Addresses the disassembly names as a place inside another function (<parent+0x..>): address -> parent's start."""
    label = re.compile(r'0x([0-9a-f]+) <([^<>]+)\+0x([0-9a-f]+)>')
    out = {}
    for line in open(ROOT / 'analysis-output' / 'mcx.asm', errors='replace'):
        for m in label.finditer(line):
            a, off = int(m.group(1), 16), int(m.group(3), 16)
            out[a] = a - off
    return out


def read_asm():
    """The callers of each address (functions whose code calls or jumps to it) and each function's instructions."""
    callers = collections.defaultdict(set)
    body = collections.defaultdict(list)
    current = None
    for line in open(ROOT / 'analysis-output' / 'mcx.asm', errors='replace'):
        m = HEADER.match(line)
        if m:
            current = int(m.group(1), 16)
            continue
        m = INSN.match(line)
        if not m or current is None:
            continue
        op, arg = m.group(2), m.group(3).strip()
        if len(body[current]) < 4:
            body[current].append((op, arg))
        if op in ('call', 'jmp') or op.startswith('j'):
            t = TARGET.match(arg)
            if t:
                target = int(t.group(1), 16)
                if target != current:
                    callers[target].add(current)
    return callers, body


def area(source):
    s = source.replace('\\', '/')
    if ':' in s.split('/')[0] and '.lib' in s.split(':')[0]:
        return s.split(':')[0]
    if s.startswith('./relnodbg/') or s.startswith('.\\relnodbg\\'):
        return '(object only) ' + s.rsplit('/', 1)[-1]
    parts = s.split('/')
    return parts[0] if len(parts) > 1 else '(root)'


def rel_targets(exe, fns, a):
    """The direct call and jump targets (E8, E9 rel32) and the pushed function addresses (68 imm32, an atexit
    destructor) in function a's bytes."""
    out = set()
    size = fns.get(a, {}).get('bytes') or 16
    o = exe.off(a - IMAGE_BASE)
    for i in range(min(size, 64)):
        op = exe.b[o + i]
        if op in (0xe8, 0xe9) and i + 5 <= size:
            t = a + i + 5 + struct.unpack_from('<i', exe.b, o + i + 1)[0]
            if t in fns:
                out.add(t)
        elif op == 0x68 and i + 5 <= size:
            t, = struct.unpack_from('<I', exe.b, o + i + 1)
            if t in fns:
                out.add(t)
    return out


def contiguous_parents(fns, exe):
    """A function only Ghidra found (no debug name) that starts where the function before it ends, with no padding
    between, continues it: address -> the named function it continues."""
    out = {}
    order = sorted(fns)
    for prev, a in zip(order, order[1:]):
        f, p = fns[a], fns[prev]
        if 'debug' in f['found'] or not p['bytes']:
            continue
        if prev + p['bytes'] == a:
            out[a] = out.get(prev, prev)
    return out


def initializers(exe, fns, symbols):
    """The functions the C runtime's initializer table (___xc_a to ___xc_z) runs, and what they call, jump to or
    register for exit."""
    a, z = symbols['___xc_a'], symbols['___xc_z']
    todo = []
    for p in range(a, z, 4):
        v, = struct.unpack_from('<I', exe.b, exe.off(p - IMAGE_BASE))
        if v in fns:
            todo.append((v, 0))
    seen = set()
    while todo:
        v, depth = todo.pop()
        if v in seen:
            continue
        seen.add(v)
        if depth < 3:
            todo += [(t, depth + 1) for t in rel_targets(exe, fns, v) if (fns[t]['bytes'] or 0) < 4096]
    return seen


def apart_reason(f, body, fns, ported, exe=None, inits=frozenset(), parts=None):
    src = f['source'].replace('\\', '/')
    lib = src.split(':')[0] if '.lib:' in src else ''
    if lib in APART_LIBS:
        return APART_LIBS[lib]
    dec = f['decorated']
    for prefix, what in sorted(COMPILER.items(), key=lambda kv: -len(kv[0])):
        if dec.startswith(prefix):
            return 'compiler-made: ' + what
    if f['name'].startswith('`') or f['name'].startswith('_$E'):
        return 'compiler-made: ' + f['name']
    a = f['address']
    if a in inits:
        return 'a global\'s initializer or exit destructor (the C runtime\'s table at 0x00789000)'
    parent = parts.get(a) if parts else None
    if parent is not None and parent in fns and parent != a:
        name = fns[parent]['name'] or hex(parent)
        return f'a piece of {name} (Ghidra split it off; {"ported" if parent in ported else "not ported"})'
    if exe is not None and f['bytes'] == 5 and exe.b[exe.off(a - IMAGE_BASE)] == 0xe9:
        target = a + 5 + struct.unpack_from('<i', exe.b, exe.off(a - IMAGE_BASE) + 1)[0]
        name = fns.get(target, {}).get('name') or hex(target)
        return f'a thunk to {name} ({"ported" if target in ported else "not ported"})'
    if src.endswith('.h'):
        return 'inline, from a header (' + src.rsplit('/', 1)[-1] + '): folded into its callers'
    if exe is not None and f['bytes'] == 1 and exe.b[exe.off(a - IMAGE_BASE)] == 0xc3:
        return 'empty (a lone ret)'
    return ''


def vtable_stores():
    """Every .rdata address the code stores into an object's first word: the constructors' vtables, named or not."""
    store = re.compile(r'mov\s+dword ptr \[[a-z]+\], 0x(7[7-9a-f][0-9a-f]{4})\b')
    out = set()
    for line in open(ROOT / 'analysis-output' / 'mcx.asm', errors='replace'):
        m = store.search(line)
        if m:
            out.add(int(m.group(1), 16))
    return out


def vtables(exe, fns, ported, symbol_starts):
    """Each vtable: (address, name, [(slot, function address)]) read from the exe until the next symbol or a value
    that isn't a function's start."""
    out = []
    text = [s for s in exe.sections if s[0] == '.text'][0]
    lo, hi = IMAGE_BASE + text[1], IMAGE_BASE + text[1] + text[2]
    rows = [r for r in csv.DictReader(open(ROOT / 'docs' / 'symbols.csv', newline='')) if r['kind'] == 'vtable']
    for r in rows:
        a = int(r['address'], 16)
        nxt = min((s for s in symbol_starts if s > a), default=a + 4 * 256)
        slots = []
        p = a
        while p < nxt:
            v, = struct.unpack_from('<I', exe.b, exe.off(p - IMAGE_BASE))
            if not (lo <= v < hi) or v not in fns:
                break
            slots.append(((p - a) // 4, v))
            p += 4
        out.append((a, r['name'], slots))
    return out


def main():
    argv = sys.argv[1:]
    reach = '--reach' in argv
    rev_flag = argv[argv.index('--rev') + 1] if '--rev' in argv else None
    args = [a for i, a in enumerate(argv) if not a.startswith('--') and not (i and argv[i - 1] == '--rev')]
    rev = rev_flag or ('HEAD' if reach else args[0] if args else 'HEAD')
    write = '--write' in argv
    ported = ported_addresses(rev)
    fns = functions()
    for a, f in fns.items():
        f['address'] = a
    callers, body = read_asm()
    exe = Exe(ROOT / 'game' / 'disc' / 'MCX.EXE')
    symbol_starts = sorted(int(r['address'], 16) for r in csv.DictReader(open(ROOT / 'docs' / 'symbols.csv', newline=''))
                           if r['address'].startswith('0x'))
    symbols = {r['name']: int(r['address'], 16) for r in csv.DictReader(open(ROOT / 'docs' / 'symbols.csv', newline=''))
               if r['address'].startswith('0x')}
    for line in open(ROOT / 'analysis-output' / 'debug-symbols.tsv'):
        p = line.split('\t')
        if len(p) > 2 and p[2] in ('___xc_a', '___xc_z'):
            symbols[p[2]] = int(p[0], 16)
    inits = initializers(exe, fns, symbols)
    parts = contiguous_parents(fns, exe)
    labels = asm_parents()
    for a, f in fns.items():
        if 'debug' in f['found'] or a in parts:
            continue
        inside = [labels[x] for x in range(a, a + max(f['bytes'], 1)) if x in labels and labels[x] != a]
        if inside:
            parts[a] = inside[0]
    tables = vtables(exe, fns, ported, sorted(set(symbol_starts) | vtable_stores()))
    in_vtable = collections.defaultdict(list)
    for a, name, slots in tables:
        for slot, v in slots:
            in_vtable[v].append(f'{name.replace("::vftable", "")}[{slot}]')

    defs = port_definitions(rev)
    direct, reached, port_tests = test_reach(rev, fns, callers, ported, defs, virtual_calls(tables))
    if reach:
        queries = [q.lower() for q in args]
        for a in sorted(ported):
            f = fns.get(a)
            if f is None:
                continue
            name = f['name'] or f['decorated']
            if queries and not any(q == f'0x{a:08x}' or q in name.lower() for q in queries):
                continue
            print('\t'.join([f'0x{a:08x}', name] + [', '.join(sorted(d.get(a, ()))) for d in (direct, reached, port_tests)]))
        return
    rechecked = recheck_marks(rev)

    def few(names, n=3):
        names = sorted(names)
        return ', '.join(names[:n]) + (f' and {len(names) - n} more' if len(names) > n else '')

    stems = {}
    for f in fns.values():
        src = f['source'].replace('\\', '/')
        if not src.startswith('./relnodbg/') and recheck_story(src):
            stems.setdefault(src.rsplit('/', 1)[-1].rsplit('.', 1)[0].lower(), recheck_story(src))

    rows = []
    for a in sorted(fns):
        f = fns[a]
        is_ported = a in ported
        reason = '' if is_ported else apart_reason(f, body, fns, ported, exe, inits, parts)
        status = 'yes' if is_ported else ('apart' if reason else 'no')
        cs = sorted(callers.get(a, ()))
        caller_text = ', '.join(f'{fns.get(c, {}).get("name") or hex(c)} ({"ported" if c in ported else "not ported"})'
                                for c in cs[:8]) + (f', and {len(cs) - 8} more' if len(cs) > 8 else '')
        rows.append({'area': area(f['source']), 'function': f['name'] or f['decorated'], 'address': f'0x{a:08x}',
                     'bytes': f['bytes'], 'ported': status, 'reason': reason,
                     'found_in': '+'.join(sorted(f['found'])), 'vtables': ' '.join(in_vtable.get(a, [])[:3]) + (f' and {len(in_vtable[a]) - 3} more' if len(in_vtable.get(a, [])) > 3 else ''),
                     'callers': caller_text if not is_ported else '', 'ported_callers': sum(c in ported for c in cs), 'all_callers': len(cs),
                     'diff_tests': few(direct.get(a, ())) if is_ported else '',
                     'reached_by': few(reached.get(a, ())) if is_ported and not direct.get(a) else '',
                     'port_tests': few(port_tests.get(a, ())) if is_ported else '',
                     'rechecked': rechecked.get(a, '') if is_ported else '',
                     'recheck_story': recheck_story(f['source'], stems) if is_ported else ''})

    names = virtual_names(rev)
    slot_checks = []
    for _, name, slots in tables:
        for slot, v in slots:
            places = defs.get(v, [('', '')])
            method = fns[v]['name'].split('::')[-1]
            if v in ported and method not in names and not any(slot_reach(code, names) for _, code in places):
                slot_checks.append((name, slot, v, places[0], overridden(tables, slot, v)))
    starts = sorted(fns)
    import bisect

    def containing(u):
        i = bisect.bisect_right(starts, u) - 1
        if i >= 0 and u < starts[i] + max(fns[starts[i]]['bytes'], 1):
            return starts[i]
        return None
    unknown_all = sorted(a for a in ported if a not in fns)
    data_starts = sorted(int(r['address'], 16) for r in csv.DictReader(open(ROOT / 'docs' / 'symbols.csv', newline=''))
                         if r['address'].startswith('0x') and r['kind'] in ('data', 'string', 'vtable'))
    text_end = IMAGE_BASE + [x for x in exe.sections if x[0] == '.text'][0][1] + [x for x in exe.sections if x[0] == '.text'][0][2]
    outside = [u for u in unknown_all if containing(u) is None]
    globals_ = [u for u in outside if u >= text_end]
    unknown = [u for u in outside if u < text_end]
    by = collections.Counter(r['ported'] for r in rows)
    kb = collections.Counter()
    for r in rows:
        kb[r['ported']] += r['bytes']
    gaps = [r for r in rows if r['ported'] == 'no']
    slot_total = sum(len(s) for _, _, s in tables)
    slot_gaps = [(name, slot, v) for _, name, slots in tables for slot, v in slots
                 if v not in ported and not apart_reason(fns[v], body, fns, ported, exe, inits, parts)]

    summary = [
        f'At {git("rev-parse", "--short", rev).strip()}: {len(rows)} functions known '
        f'(symbols.csv, the debug information and Ghidra together).',
        f'- ported: {by["yes"]} ({kb["yes"] / 1024:.1f} KB)',
        f'- set apart (runtime, import stubs, compiler-made, thunks): {by["apart"]} ({kb["apart"] / 1024:.1f} KB)',
        f'- not ported: {by["no"]} ({kb["no"] / 1024:.1f} KB)',
        f'- address lines in src/ at a place inside a function (call-site traces): {len(unknown_all) - len(outside)}',
        f'- address lines in src/ naming data (a global, a table): {len(globals_)}',
        f'- address lines in src/ in the code but inside no known function: {len(unknown)}'
        + (f' ({", ".join(hex(a) for a in unknown[:10])}{", ..." if len(unknown) > 10 else ""})' if unknown else ''),
        f'- vtables: {len(tables)}, {slot_total} slots; slots whose function is not ported: {len(slot_gaps)}; '
        f'ported but not seen as virtual in the port: {len(slot_checks)} ({sum(1 for c in slot_checks if c[4])} of them overridden elsewhere)',
    ]
    tested = collections.Counter()
    for r in rows:
        if r['ported'] == 'yes':
            k = 'diff' if r['diff_tests'] else 'reached' if r['reached_by'] else 'port' if r['port_tests'] else 'none'
            tested[k] += r['bytes']
    summary.append(f'- ported code by its tests: differential {tested["diff"] / 1024:.1f} KB, reached through one '
                   f'{tested["reached"] / 1024:.1f} KB, the port\'s own only {tested["port"] / 1024:.1f} KB, none '
                   f'{tested["none"] / 1024:.1f} KB; re-checked: {sum(1 for r in rows if r["rechecked"])} of {by["yes"]} functions')
    print('\n'.join(summary))
    if not write:
        return
    with open(ROOT / 'docs' / 'port-inventory.tsv', 'w', newline='') as out:
        w = csv.DictWriter(out, fieldnames=list(rows[0].keys()), delimiter='\t', lineterminator='\n')
        w.writeheader()
        w.writerows(rows)
    write_markdown(rev, summary, rows, gaps, tables, slot_gaps, fns, ported, slot_checks)


HEX = re.compile(r'\b0x00([67][0-9a-fA-F]{5})\b')
STUB = re.compile(r'(?:stubs\s*\[\s*|stub_function\(\s*)([A-Za-z_][A-Za-z0-9_.\[\]]*|0x[0-9a-fA-F]+)')
DEFNAME = re.compile(r'([A-Za-z_][A-Za-z0-9_]*)::([A-Za-z_~][A-Za-z0-9_]*)\s*\(|([A-Za-z_][A-Za-z0-9_]*)\s*\(')


def file_constants(text):
    """NAME = 0x00..., and A, B = 0x00..., 0x00... in a test's source."""
    out = {}
    for m in re.finditer(r'^\s*([A-Za-z_][\w, ]*?)\s*=\s*(\(?0x[0-9a-fA-F]{8}[^\n#]*)', text, re.M):
        names = [n.strip() for n in m.group(1).split(',')]
        values = [int(v, 16) for v in re.findall(r'0x[0-9a-fA-F]{8}', m.group(2))]
        if len(names) == len(values):
            out.update(zip(names, values))
        elif len(names) == 1:
            out[names[0]] = values
    return out


# The re-check's stories (MC1-366, docs/port-inventory.md "Re-check"), in order: each ported function goes to the first
# whose pattern matches its source file in the debug information.
RECHECK = [
    ('R1', 'Movers: the shared core', r'Object/(Mover|Gameobj)\.cpp|^object/'),
    ('R2', 'Mechs', r'Object/Mech'),
    ('R3', 'Pilots and their orders', r'Object/(Warrior|Plyrctrl)|ai/(Tacordr|Genordr|tacordr)'),
    ('R4', 'Movement and paths', r'^ai/'),
    ('R5', 'Vehicles and Elementals', r'Object/(Gvehicl|Gvehdyn|Elemntl)'),
    ('R6', 'Weapons, shots and effects', r'Object/(Laser|prjlase|bullet|fire|smoke|explode|jet|debris|artlry)|Engine/crater|artlry\.obj'),
    ('R7', 'The map\'s objects', r'Object/(turret|train|gate|bridge|bldng|tbldng|tree|terrobj|ObjBlck)'),
    ('R8', 'The object system', r'^Object/|Objtype\.obj'),
    ('R9', 'Missions and scenarios', r'^mission/'),
    ('R10', 'ABL\'s library', r'abl/Abl(x)?std'),
    ('R11', 'ABL: the language', r'^abl/'),
    ('R12', 'Terrain', r'^Terrain/'),
    ('R13', 'The campaign (logistics.cpp)', r'^logistics\.cpp|logistics\.obj|loggen\.obj'),
    ('R14', 'Purchasing and the mech bay', r'logistics/(mrblock|purchase|logpur)'),
    ('R15', 'Inventory and the logistics frame', r'logistics/(invblock|loggen|smuti|ticker)'),
    ('R16', 'Logistics: sessions and mission logs', r'logistics/(logmain|logsession|misslog)'),
    ('R17', 'Logistics: briefing and screens', r'^logistics/'),
    ('R18', 'The game\'s frame and libraries', r'^(main|HonorB|rmain)\.cpp|^Lib/|^lib/|^Engine/|^Game OS|^Game'),
    ('R19', 'Camera, sprites and appearances', r'^(Camera|sprite|Appear)/'),
    ('R20', 'Drawing (VFX) and color', r'^Vfx/|vfx|^Color/'),
    ('R21', 'The GUI', r'^gui/'),
    ('R22', 'The interface and sound', r'^(iface|Sound)/'),
    ('R23', 'Multiplayer', r'^(LinkUp|Linkup|network)/|multplyr\.obj'),
    ('R24', 'The C runtime', r'^libc'),
]
RECHECK_KEYS = {f'R{i}': f'MC1-{366 + i}' for i in range(1, 25)}


def recheck_story(source, stems=None):
    """The story for a source file; an object-only one (./relnodbg/X.obj) goes with the story of its X.cpp."""
    s = source.replace('\\', '/').replace('./relnodbg/', '')
    for label, _, pattern in RECHECK:
        if re.search(pattern, s):
            return RECHECK_KEYS.get(label, label)
    stem = s.rsplit('/', 1)[-1].rsplit('.', 1)[0].lower()
    return (stems or {}).get(stem, '')


def recheck_marks(rev):
    """docs/recheck.tsv at rev: address, the commit the re-check read, the story, what was found."""
    try:
        text = git('show', f'{rev}:docs/recheck.tsv')
    except subprocess.CalledProcessError:
        return {}
    out = {}
    for row in csv.DictReader(io.StringIO(text), delimiter='\t'):
        out[int(row['address'], 16)] = f"{row['commit']} {row['story']}"
    return out


VCALL = re.compile(r'^\s+[0-9a-f]+:\s+\tcall\s+dword ptr \[e(?:ax|bx|cx|dx|si|di)(?: \+ 0x([0-9a-f]+))?\]')


def virtual_calls(tables):
    """Each function -> the functions its virtual calls (call [reg + slot*4]) can reach: every vtable's function at
    that slot, for a slot at most 8 vtables have (one family's: a mover's slot 160, not every object's slot 1, as the
    object's class isn't known here)."""
    at_slot, holders = collections.defaultdict(set), collections.Counter()
    for _, _, slots in tables:
        for slot, v in slots:
            at_slot[slot].add(v)
            holders[slot] += 1
    at_slot = {k: v for k, v in at_slot.items() if holders[k] <= 8}
    out = collections.defaultdict(set)
    current = None
    for line in open(ROOT / 'analysis-output' / 'mcx.asm', errors='replace'):
        m = HEADER.match(line)
        if m:
            current = int(m.group(1), 16)
            continue
        m = VCALL.match(line)
        if m and current is not None:
            off = int(m.group(1) or '0', 16)
            if off % 4 == 0:
                out[current] |= at_slot.get(off // 4, set())
    return out


IMPORT = re.compile(r'^\s*(?:import|from)\s+(\w+)', re.M)


def test_reach(rev, fns, callers, ported, defs, vcalls=None):
    """Each function's tests at rev.
    - diff: a differential test (tests/differential) calls the original at its address and compares the port's answer;
    - reached: called, directly or further down, by a function a differential test calls (the callees run on both
      sides), stopping at the functions that test stubs;
    - port: a test in tests/*.cpp names the port's function (its class too, for a method): the port's own checks
      (bounds, the screens, play through the game), not against the original."""
    callees = collections.defaultdict(set)
    for target, cs in callers.items():
        for c in cs:
            if target in fns:
                callees[c].add(target)
    for c, ts in (vcalls or {}).items():
        callees[c] |= ts
    direct, reached, port = (collections.defaultdict(set) for _ in range(3))
    tree = git('ls-tree', '-r', '--name-only', rev, '--', 'tests/').split()
    for path in tree:
        if not (path.startswith('tests/differential/') and path.endswith('.py')):
            continue
        text = git('show', f'{rev}:{path}')
        consts = file_constants(text)
        stubs = set()
        for m in STUB.finditer(text):
            k = m.group(1)
            v = int(k, 16) if k.startswith('0x') else consts.get(k.split('[')[0])
            for x in (v if isinstance(v, list) else [v]):
                if x is not None:
                    stubs.add(x)
        name = path.rsplit('/', 1)[-1][:-3]
        called = {int(h, 16) for h in HEX.findall(text)}
        called = {a for a in called if a in fns and a not in stubs}
        for a in called:
            direct[a].add(name)
        seen, todo = set(called), list(called)
        while todo:
            for c in callees.get(todo.pop(), ()):
                if c not in seen and c not in stubs:
                    seen.add(c)
                    todo.append(c)
        for a in seen - called:
            reached[a].add(name)
    # A helper module (not test_*) runs its calls for the tests that import it, directly or through other helpers.
    imports = {}
    for path in tree:
        if path.startswith('tests/differential/') and path.endswith('.py'):
            imports[path.rsplit('/', 1)[-1][:-3]] = set(IMPORT.findall(git('show', f'{rev}:{path}')))
    users = {}
    for helper in (m for m in imports if not m.startswith('test_')):
        found, todo = set(), [helper]
        while todo:
            m = todo.pop()
            for t, mods in imports.items():
                if m in mods and t not in found:
                    found.add(t)
                    todo.append(t)
        users[helper] = {t for t in found if t.startswith('test_')}
    for table in (direct, reached):
        for a, names in table.items():
            helpers = {n for n in names if n in users}
            if helpers:
                table[a] = (names - helpers).union(*(users[h] for h in helpers))
    by_name = collections.defaultdict(list)
    for a, places in defs.items():
        for _, code in places:
            m = DEFNAME.search(code.split('//')[0])
            if m:
                cls, meth, free = m.group(1), m.group(2), m.group(3)
                by_name[meth or free].append((a, cls))
    for path in tree:
        if not (path.startswith('tests/test_') and path.endswith('.cpp')):
            continue
        text = git('show', f'{rev}:{path}')
        idents = set(re.findall(r'\b([A-Za-z_~][A-Za-z0-9_]*)\s*\(', text))
        words = set(re.findall(r'\b[A-Za-z_][A-Za-z0-9_]*\b', text))
        name = path.rsplit('/', 1)[-1][:-4]
        for ident in idents:
            for a, cls in by_name.get(ident, ()):
                if a in ported and (cls is None or cls in words):
                    port[a].add(name)
    return direct, reached, port


def write_markdown(rev, summary, rows, gaps, tables, slot_gaps, fns, ported, slot_checks):
    path = ROOT / 'docs' / 'port-inventory.md'
    text = path.read_text() if path.exists() else ''
    start, end = '<!-- port_inventory -->', '<!-- /port_inventory -->'
    lines = [start, '', *summary, '']
    done = [r for r in rows if r['ported'] == 'yes']

    def kind(r):
        return 'diff' if r['diff_tests'] else 'reached' if r['reached_by'] else 'port' if r['port_tests'] else 'none'
    lines += ['### Re-check stories', '',
              'KB of the original\'s code. Differential: a differential test calls it; reached: called by one that is; '
              'port only: only the port\'s own tests name it; none: no test names it or reaches it.', '',
              '| Story | What | Functions | KB | Differential | Reached | Port only | None | Re-checked |',
              '|---|---|--:|--:|--:|--:|--:|--:|--:|']
    for label, title, _ in RECHECK:
        key = RECHECK_KEYS.get(label, label)
        mine = [r for r in done if r['recheck_story'] == key]
        kb = collections.Counter()
        for r in mine:
            kb[kind(r)] += r['bytes'] / 1024
        lines.append(f'| {key} | {title} | {len(mine)} | {sum(r["bytes"] for r in mine) / 1024:.1f} | '
                     f'{kb["diff"]:.1f} | {kb["reached"]:.1f} | {kb["port"]:.1f} | {kb["none"]:.1f} | '
                     f'{sum(1 for r in mine if r["rechecked"])} |')
    lines.append('')
    by_area = collections.defaultdict(list)
    for r in gaps:
        by_area[r['area']].append(r)
    lines += ['### Not ported, by area', '', '| Area | Functions | KB |', '|---|--:|--:|']
    for a in sorted(by_area, key=lambda k: -sum(r['bytes'] for r in by_area[k])):
        lines.append(f'| {a} | {len(by_area[a])} | {sum(r["bytes"] for r in by_area[a]) / 1024:.1f} |')
    lines += ['', '### Not ported, each', '',
              '| Area | Function | Address | Bytes | Callers (ported of all) | In vtables |', '|---|---|---|--:|---|---|']
    for r in sorted(gaps, key=lambda r: (r['area'], r['address'])):
        lines.append(f'| {r["area"]} | `{r["function"]}` | `{r["address"]}` | {r["bytes"]} | '
                     f'{r["ported_callers"]} of {r["all_callers"]} | {r["vtables"]} |')
    lines += ['', '### Vtable slots whose function is not ported', '', '| Vtable | Slot | Function | Address |',
              '|---|--:|---|---|']
    for name, slot, v in slot_gaps:
        lines.append(f'| {name} | {slot} | `{fns[v]["name"]}` | `0x{v:08x}` |')
    crt = [r for r in rows if r['ported'] == 'apart' and r['ported_callers'] and r['area'] in ('libc.lib', 'libcimt.lib')]
    lines += ['', '### C runtime functions the original game code calls', '',
              'Set apart above (the port uses its own compiler\'s runtime, or `src/crt` where the result must match), '
              'listed for the logic re-check: where the port calls its own runtime instead, the results can differ.', '',
              '| Function | Address | Ported callers | The port\'s own (src/crt) |', '|---|---|--:|---|']
    own = set(re.findall(r'\bcrt_(\w+)\s*\(', git('grep', '-h', 'crt_', rev, '--', 'src/crt/')))
    for r in sorted(crt, key=lambda r: -r['ported_callers']):
        bare = r['function'].lstrip('_')
        mine = f'`crt_{bare}`' if bare in own else ''
        lines.append(f'| `{r["function"]}` | `{r["address"]}` | {r["ported_callers"]} | {mine} |')
    lines += ['', '### Vtable slots ported but not seen as virtual in the port', '',
              'A slot\'s function has its address line, but the line after it neither declares it `virtual` or `override` nor '
              'defines a method of a name some class declares virtual. Each needs a look: a free function or a hook stands in, '
              'or the tool misread the line. "Overridden in" names the related vtables that hold another function at that slot: '
              'only those can call the wrong one.', '',
              '| Vtable | Slot | Function | Address | Port | Overridden in |', '|---|--:|---|---|---|---|']
    for name, slot, v, (where, code), over in slot_checks:
        lines.append(f'| {name} | {slot} | `{fns[v]["name"]}` | `0x{v:08x}` | {where}: `{code[:70]}` | '
                     f'{", ".join(over[:4]) if over else "none"} |')
    lines += ['', end]
    block = '\n'.join(lines)
    if start in text and end in text:
        text = text[:text.index(start)] + block + text[text.index(end) + len(end):]
    else:
        text = text.rstrip('\n') + '\n\n' + block + '\n'
    path.write_text(text)


if __name__ == '__main__':
    main()
