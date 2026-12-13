"""UserHeap::sort (0x00648760, never called) against the original x86: the block in EBX, as the callers' register
would hold it (docs/heaps.md).

    .venv/bin/python tests/differential/test_heap_sort.py
"""
import ctypes
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from heaps import FREE, MALLOC, Heaps  # noqa: E402
from original import finish  # noqa: E402

SORT = 0x00648760


def fail(what):
    finish(False, f'FAIL: {what}')


def sort_stub(t):
    """mov ebx, [slot]; push argument; call sort; ret: the call a caller would make with its block in EBX."""
    slot = t.o.alloc(8)
    arg = slot + 4
    at = t.o.code(b'\x00' * 20)
    code = b'\x8b\x1d' + struct.pack('<I', slot) + b'\x68' + struct.pack('<I', arg)
    code += b'\xe8' + struct.pack('<i', SORT - (at + len(code) + 5)) + b'\xc3'
    t.o.write(at, code)
    return at, slot


def main():
    t = Heaps()
    t.probe.probe_heap_sort.argtypes, t.probe.probe_heap_sort.restype = [ctypes.c_void_p, ctypes.c_uint32], None
    r = random.Random(648760)
    stub, slot = sort_stub(t)
    sorted_blocks = 0
    lists = {}
    for size in (0x2000, 0x10000):
        for rnd in range(25):
            pair = t.new_heap()
            _, _, address = t.init(pair, size, 'sort')
            h, p = pair
            live = []
            while len(live) < 120:
                n = r.randint(1, 60)
                x = t.call(MALLOC, ecx=h, args=(n,))
                y = t.probe.probe_heap_malloc(p, n)
                if x != y:
                    fail(f'malloc({n}): original {x:#x}, port {y:#x}')
                if not x:
                    break
                live.append(x)
            for _ in range(r.randint(10, 70)):
                if live:
                    got = live.pop(r.randrange(len(live)))
                    t.call(FREE, ecx=h, args=(got,))
                    t.probe.probe_heap_free(p, got)
            for _ in range(8):
                head = t.o.r32(h + 0x24)
                blocks, b = [], head
                while b and b not in blocks:
                    blocks.append(b)
                    b = t.o.r32(b + 0xc)
                if not blocks:
                    break
                lists[len(blocks)] = lists.get(len(blocks), 0) + 1
                victim = r.choice(blocks)
                if r.random() < 0.8:
                    new = r.choice((0x10, 0x18, r.randint(0x10, 0x400) & ~7, t.o.r32(victim) + 8 * r.randint(-3, 40)))
                    t.o.u32(victim, new & 0xffffffff)
                    t.probe.probe_heap_poke(p, victim, new & 0xffffffff)
                t.o.u32(slot, victim)
                t.o.call(stub, ecx=h)
                t.probe.probe_heap_sort(p, victim)
                sorted_blocks += 1
                x, y = t.fields(pair)
                if x != y:
                    fail(f'sort({victim:#x}) in heap {size:#x}, round {rnd}: fields original {x}, port {y}')
                ma, mb = t.memory(pair, address, size)
                if ma != mb:
                    at = next(k for k in range(size) if ma[k] != mb[k])
                    fail(f'sort({victim:#x}) in heap {size:#x}, round {rnd}: memory differs at +{at:#x}')
    finish(True, f'PASS: UserHeap::sort on {sorted_blocks} free blocks (free list lengths {min(lists)} to {max(lists)}), the head and the whole heap as the original')


if __name__ == '__main__':
    main()
