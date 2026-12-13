"""tools/precheck.py (MC1-151) on a small repository: a base commit with a hook declared, a head commit that adds one
comment with no trace, one that has an address, an absence claim in a document, a use of the hook (whose function the
head also ports) and nothing that sets it. The three lists must name each, and the traced comment not at all.
MC1-158: a second file holds comments that are traces (a +N offset, a table's hex index, a hex range, a size) and
prose that is not (a size with words around it, a "+ 1" with spaces, a comment with no number); the first list must
name only the prose.

    python3 tests/differential/test_precheck.py [path of a precheck.py to run instead of tools/precheck.py]
"""
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import child  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PRECHECK = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / 'tools' / 'precheck.py'

# (a line of src/b.cpp, whether precheck lists it). Each comment stands alone between code lines.
B_LINES = [
    ('struct S {', False),
    ('  int a;  // +4', False),
    ('  int b;  // +0xc', False),
    ('  int c;  // a count of the items', True),
    ('  int d = n + 1;  // strlen + 1', True),
    ('};', False),
    ('void* table[] = {', False),
    ('  nullptr, nullptr,  // 0x04', False),
    ('  nullptr, nullptr,  // 0x0c', False),
    ('};', False),
    ('// 0x04-0x0f', False),
    ('int e;', False),
    ('// 0x00..0x1f', False),
    ('int f;', False),
    ('// 0x20 to 0x3f', False),
    ('int g;', False),
    ('// SoundBite (0x18 bytes).', False),
    ('int h;', False),
    ('// ---- BaseObject: 0x14 bytes.', False),
    ('int i;', False),
    ('// 8 bytes, systemHeap.', False),
    ('int j;', False),
    ("// A watched variable (0x14 bytes, in its WatchManager's list).", True),
    ('int k;', False),
    ('// this still explains something and has no number', True),
    ('int l;', False),
    ('// the first 4 of them', True),
    ('int m;', False),
]


def git(repo, *args):
    subprocess.run(['git', '-C', str(repo), '-c', 'user.name=t', '-c', 'user.email=t@example.invalid', *args],
                   check=True, capture_output=True)


def write(repo, name, text):
    path = Path(repo) / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        repo = Path(tmp) / 'repo'
        repo.mkdir()
        git(repo, 'init', '-q', '-b', 'main')
        write(repo, 'src/h.h', 'struct ThingHooks {\n  // Thing::go (0x00601000): the call.\n'
                               '  void (*go)() = nullptr;\n'
                               '  void (*seen)() = nullptr;  // reads Global 0x00602000\n'
                               '  void (*field)() = nullptr;  // reads Widget +0x10\n'
                               '  void (*lost)() = nullptr;  // reads Widget +0x20\n'
                               '  void (*part)() = nullptr;  // inline in 0x00603000\n'
                               '  void (*win)() = nullptr;  // FIX (A): Windows\n'
                               '  void (*made)(int x,\n             int y) = nullptr;  // stands for Thing::make 0x00604000\n'
                               '  void (*real)(int x) = realFn;  // stands for Thing::real 0x00605000\n'
                               '  void (*scoped)(int x) = ::scopedFn;  // stands for Thing::scoped 0x00606000\n'
                               '};\nextern ThingHooks thingHooks;\n')
        git(repo, 'add', '-A')
        git(repo, 'commit', '-q', '-m', 'base')
        git(repo, 'checkout', '-q', '-b', 'work')
        write(repo, 'src/a.cpp', '// this explains something with no trace\nint x;\n// MCX.EXE 2.99.7.2601 @ 0x00601000 (Thing::go)\n'
                                 '// a wrapped line of the traced comment\nvoid f() { thingHooks.go(); }\n')
        write(repo, 'src/g.h', 'int g = 0;  // 0x00602000\nclass Widget {\n  int a;  // +0x10\n};\n')
        write(repo, 'src/m.cpp', '// MCX.EXE 2.99.7.2601 @ 0x00604000 (Thing::make)\nvoid make() {}\n'
                                 'void setup() { thingHooks.made = nullptr; }\n'
                                 'void use() { thingHooks.seen(); thingHooks.field(); thingHooks.lost(); '
                                 'thingHooks.part(); thingHooks.win(); thingHooks.made(1, 2); thingHooks.real(1); thingHooks.scoped(1); }\n')
        write(repo, 'src/b.cpp', '\n'.join(text for text, _ in B_LINES) + '\n')
        write(repo, 'docs/x.md', 'This never happens in a mission.\n')
        git(repo, 'add', '-A')
        git(repo, 'commit', '-q', '-m', 'head')
        cmd, env = child(str(PRECHECK), ['main', '--head', 'HEAD'])
        out = subprocess.run(cmd, cwd=repo, capture_output=True, text=True, env=env).stdout
    expect = ['src/a.cpp:1: // this explains something with no trace', 'docs/x.md:1: This never happens in a mission.',
              'thingHooks.go', '0x00601000', 'ported on the head: 0x00601000 (the hook should go)',
              'nothing sets it']
    rows = {}
    lines = out.splitlines()
    for number, text in enumerate(lines):
        if text.startswith('  thingHooks.'):
            rows[text.split()[0]] = text + '\n' + '\n'.join(lines[number + 1:number + 3])
    forms = {'thingHooks.seen': ['reads 0x00602000', 'ported on the head: 0x00602000 (the hook should go)'],
             'thingHooks.field': ['reads Widget +0x10', 'ported on the head: Widget +0x10 (the hook should go)'],
             'thingHooks.lost': ['reads Widget +0x20', 'ported on the head: no'],
             'thingHooks.part': ['inline in 0x00603000', 'ported on the head: no'],
             'thingHooks.win': ['no original function (FIX (A))', 'ported on the head: no'],
             'thingHooks.made': ['stands for 0x00604000', 'ported on the head: 0x00604000 (the hook should go)',
                                 'set in src/: src/m.cpp'],
             'thingHooks.real': ['stands for 0x00605000', 'set in src/: src/h.h (default realFn)'],
             'thingHooks.scoped': ['stands for 0x00606000', 'set in src/: src/h.h (default ::scopedFn)']}
    wrong = [f'{name}: {want}' for name, wants in forms.items() for want in wants if want not in rows.get(name, '')]
    if wrong or 'nothing sets it' in rows.get('thingHooks.made', ''):
        print(out)
        raise SystemExit(f'FAIL: precheck did not give the hooks their targets: {wrong}')
    missing = [e for e in expect if e not in out]
    if missing:
        print(out)
        raise SystemExit(f'FAIL: precheck did not list {missing}')
    if 'src/a.cpp:3' in out or 'src/a.cpp:4' in out:
        print(out)
        raise SystemExit('FAIL: precheck listed the traced comment block')
    for number, (text, listed) in enumerate(B_LINES, 1):
        line = f'src/b.cpp:{number}: {text.strip()}'
        if listed and line not in out:
            print(out)
            raise SystemExit(f'FAIL: precheck did not list the prose {line}')
        if not listed and f'src/b.cpp:{number}:' in out:
            print(out)
            raise SystemExit(f'FAIL: precheck listed the trace {line}')
    print('ok: precheck lists the comment, the claim and the hook, and not the traced comments (MC1-158: +N, '
          'index, range, size); each hook form (stands for, reads a global or a field, inline in, FIX (A)) and what sets it')


if __name__ == '__main__':
    main()
