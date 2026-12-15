#!/usr/bin/env python3
"""Branch coverage of the original MCX.EXE under a differential test (docs/port-inventory.md, step 3).

  branch_coverage.py run --range LO-HI --out EDGES tests/differential/<test>.py [test args]
      Runs the test with a Unicorn code hook on every emulator it makes: each (instruction, next instruction)
      pair inside LO-HI (hex) is appended to EDGES when the test ends. Costs about 5x the test's normal time.
  branch_coverage.py report EDGES[,EDGES...] ADDR BYTES [ADDR BYTES ...]
      For each function, its conditional jumps: taken both ways, one way, never reached, and whether it was
      entered at all. One line per function: "ADDR both one never entered|not-entered missed...".

The exe is read from MCG_EXE, game/install/MCX.EXE or game/disc/MCX.EXE.
"""
import os
import re
import runpy
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def run(argv):
    lo = hi = out = None
    while argv and argv[0].startswith('--'):
        flag, value = argv[0], argv[1]
        argv = argv[2:]
        if flag == '--range':
            lo, hi = (int(x, 16) for x in value.split('-'))
        elif flag == '--out':
            out = value
        else:
            sys.exit(f'unknown option {flag}')
    if lo is None or out is None or not argv:
        sys.exit(__doc__)
    import unicorn

    edges = set()
    prev = [0]

    def hit(uc, addr, size, data):
        edges.add((prev[0], addr))
        prev[0] = addr

    make = unicorn.Uc.__init__

    def make_hooked(self, *a, **k):
        make(self, *a, **k)
        self.hook_add(unicorn.UC_HOOK_CODE, hit, begin=lo, end=hi)

    unicorn.Uc.__init__ = make_hooked
    import itertools, subprocess, threading
    kids, count, lock = [], itertools.count(), threading.Lock()

    def follow(cmd):
        if isinstance(cmd, list) and len(cmd) >= 3 and cmd[1] == '-I' and str(cmd[2]).endswith('.py') and Path(cmd[2]).is_file():
            with lock:
                kid = f'{out}.child{next(count)}'
                kids.append(kid)
            return [cmd[0], '-I', str(Path(__file__).resolve()), 'run', '--range', f'{lo:x}-{hi:x}', '--out', kid] + list(cmd[2:])
        return cmd

    run0, popen0 = subprocess.run, subprocess.Popen.__init__
    subprocess.run = lambda cmd, *a, **k: run0(follow(cmd), *a, **k)
    subprocess.Popen.__init__ = lambda self, cmd, *a, **k: popen0(self, follow(cmd), *a, **k)
    dumped = [False]

    def dump():
        if dumped[0]:
            return
        dumped[0] = True
        for kid in kids:
            if os.path.exists(kid):
                for line in open(kid):
                    a, b = line.split()
                    edges.add((int(a, 16), int(b, 16)))
                os.remove(kid)
        with open(out, 'a') as f:
            for a, b in edges:
                f.write(f'{a:x} {b:x}\n')

    leave = os._exit

    def leave_dumping(code):
        dump()
        leave(code)

    os._exit = leave_dumping
    test = str(Path(argv[0]).resolve())
    sys.argv = [test] + argv[1:]
    sys.path.insert(0, str(Path(test).parent))
    try:
        runpy.run_path(test, run_name='__main__')
    finally:
        dump()


def exe_bytes():
    places = [os.environ.get('MCG_EXE')] if os.environ.get('MCG_EXE') else []
    places += [ROOT / 'game' / 'install' / 'MCX.EXE', ROOT / 'game' / 'disc' / 'MCX.EXE']
    for p in places:
        if Path(p).is_file():
            return Path(p).read_bytes()
    sys.exit('MCX.EXE not found (game/install, game/disc or MCG_EXE)')


def read_va(exe, va, size):
    pe = struct.unpack_from('<I', exe, 0x3c)[0]
    sections, opt = struct.unpack_from('<H', exe, pe + 6)[0], struct.unpack_from('<H', exe, pe + 20)[0]
    base = struct.unpack_from('<I', exe, pe + 24 + 28)[0]
    for i in range(sections):
        s = pe + 24 + opt + 40 * i
        vsize, vaddr, rsize, raw = struct.unpack_from('<IIII', exe, s + 8)
        if vaddr <= va - base < vaddr + max(vsize, rsize):
            off = raw + va - base - vaddr
            return exe[off:off + size]
    sys.exit(f'{va:#x} is in no section')


def decode(exe, lo, size):
    # From the entry, following jumps and jump tables, so a table's bytes are never read as code.
    import capstone

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    code = read_va(exe, lo, size)
    found, todo = {}, [lo]
    while todo:
        a = todo.pop()
        while lo <= a < lo + size and a not in found:
            x = next(md.disasm(code[a - lo:a - lo + 16], a), None)
            if x is None:
                break
            found[a] = x
            a += x.size
            if x.mnemonic in ('ret', 'retn', 'int3', 'hlt'):
                break
            if x.mnemonic.startswith('j'):
                if re.fullmatch(r'0x[0-9a-f]+', x.op_str):
                    todo.append(int(x.op_str, 16))
                else:
                    m = re.fullmatch(r'dword ptr \[(?:\w+\*4|4\*\w+|\w+\*4 \+ \w+) \+ (0x[0-9a-f]+)\]', x.op_str)
                    t = int(m.group(1), 16) if m else 0
                    while m:  # the table may sit past the function's last instruction
                        entry = struct.unpack_from('<I', read_va(exe, t, 4))[0]
                        if not lo <= entry < lo + size:
                            break
                        todo.append(entry)
                        t += 4
                if x.mnemonic == 'jmp':
                    break
    return [found[a] for a in sorted(found)]


def report(argv):
    edges = set()
    for path in argv[0].split(','):
        for line in open(path):
            a, b = line.split()
            edges.add((int(a, 16), int(b, 16)))
    reached = {a for a, _ in edges} | {b for _, b in edges}
    exe = exe_bytes()
    for i in range(1, len(argv), 2):
        lo, size = int(argv[i], 16), int(argv[i + 1], 0)
        both = one = never = 0
        missed = []
        for x in decode(exe, lo, size):
            if not x.mnemonic.startswith('j') or x.mnemonic == 'jmp' or not re.fullmatch(r'0x[0-9a-f]+', x.op_str):
                continue
            target = int(x.op_str, 16)
            after = x.address + x.size
            taken, fell = (x.address, target) in edges, (x.address, after) in edges
            if taken and fell:
                both += 1
            elif taken or fell:
                one += 1
                missed.append(f'{x.address:x} {x.mnemonic} {"taken only" if taken else "not taken only"}')
            else:
                never += 1
                missed.append(f'{x.address:x} {x.mnemonic} never reached')
        entered = 'entered' if lo in reached else 'not-entered'
        print(f'{lo:#010x} {both} {one} {never} {entered} ' + '; '.join(missed))


if __name__ == '__main__':
    if len(sys.argv) < 2 or sys.argv[1] not in ('run', 'report'):
        sys.exit(__doc__)
    (run if sys.argv[1] == 'run' else report)(sys.argv[2:])
