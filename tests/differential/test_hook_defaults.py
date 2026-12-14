"""MC1-332: every hooks struct's member reaches real code in the game, or is a listed seam.

A hook left empty where the ported function exists silently drops the original's call (MC1-326's DoExit stand-in,
MC1-332's Terrain::updateAllObjects). Each member of every `struct ...Hooks` in src/ must be set by one of:
its default member initializer, its instance's aggregate initializer, or an assignment somewhere in src/ (the
front end's wiring); or be listed in hook_seams.txt with the reason it may stay empty (unset runs the ported
function itself, a test-only seam, Windows only, never called). A listed member that is now set, or that no longer
exists, fails too, so the list stays true. docs/testing.md (hook defaults).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'src'
SEAMS = Path(__file__).with_name('hook_seams.txt')

MEMBER = re.compile(r'\(\s*\*\s*&?\s*(\w+)\s*\)\s*\((?:[^;]|\n)*?\)\s*(?:=\s*([^;]+?))?\s*;')
FUNCTION = re.compile(r'std::function<[^;]*>\s+(\w+)\s*(?:=\s*([^;{]+?)|\{\s*\})?\s*;')


def strip_comments(text):
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


def braced(text, start):
    depth, i = 1, start
    while depth and i < len(text):
        depth += text[i] == '{'
        depth -= text[i] == '}'
        i += 1
    return text[start:i - 1]


def top_level(body):
    out, depth, cur = [], 0, ''
    for c in body:
        depth += c in '({['
        depth -= c in ')}]'
        if c == ',' and depth == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += c
    if cur.strip():
        out.append(cur.strip())
    return out


def structs(sources):
    found = {}
    for path, text in sources.items():
        if path.suffix != '.h':
            continue
        for m in re.finditer(r'\bstruct\s+(\w+Hooks)\s*\{', text):
            members = []
            for line in braced(text, m.end()).split(';'):
                line += ';'
                mm = MEMBER.search(line) or FUNCTION.search(line)
                if mm:
                    members.append((mm.group(1), (mm.group(2) or '').strip()))
            found[m.group(1)] = members
    return found


def main():
    sources = {p: strip_comments(p.read_text(errors='replace')) for p in SRC.rglob('*') if p.suffix in ('.h', '.cpp', '.mm')}
    every = structs(sources)
    seams = {}
    for n, line in enumerate(SEAMS.read_text().splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        key, _, reason = line.partition(' ')
        if not reason.strip():
            print(f'FAIL hook_seams.txt:{n}: {key} has no reason')
            return 1
        seams[key] = reason.strip()
    unset, bad = [], []
    for name, members in sorted(every.items()):
        given = set()
        for text in sources.values():
            for m in re.finditer(r'\b' + name + r'\s+\w+\s*(?:=\s*)?\{', text):
                entries = top_level(braced(text, m.end()))
                for (member, _), entry in zip(members, entries):
                    if entry not in ('', 'nullptr', '{}'):
                        given.add(member)
        for member, default in members:
            key = f'{name}.{member}'
            assigned = any(re.search(r'(?:\.|->)\s*' + member + r'\s*=(?!=)\s*(?!nullptr\b)', t) for t in sources.values())
            is_set = (default not in ('', 'nullptr')) or member in given or assigned
            if is_set and key in seams:
                bad.append(f'{key} is set now: take it out of hook_seams.txt')
            elif not is_set and key not in seams:
                unset.append(key)
    known = {f'{n}.{m}' for n, ms in every.items() for m, _ in ms}
    bad += [f'{k} in hook_seams.txt is no hooks member' for k in seams if k not in known]
    for k in unset:
        print(f'FAIL {k}: empty in the game and not in hook_seams.txt (default it to the ported function, or list it with why)')
    for b in bad:
        print(f'FAIL {b}')
    gaps = sorted(k for k, r in seams.items() if r.startswith('GAP'))
    print(f'{len(every)} hooks structs, {sum(len(m) for m in every.values())} members, {len(seams)} listed seams, '
          f'{len(gaps)} known gaps' + ''.join(f'\n  {k}: {seams[k]}' for k in gaps))
    ok = not unset and not bad
    print('ok   diff_hook_defaults' if ok else 'FAIL diff_hook_defaults')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
