"""The runtime's number text (src/crt/atol.h, src/crt/fixed.h), against the original x86.

    .venv/bin/python tests/differential/test_crt_text.py

The original's _atol (0x007602bd), _atoi (0x00760348) and _atof (0x007615f0) read the text, and _sprintf
(0x0075f973) writes "%.Nf", "%.Ng" and "%06.2f";
__CIpow (0x00760d80) gives 10 to the n for the ABL scanner (-40 to 20, to the bit). Inputs: the edges (spaces, signs, overflow past 32 bits, exponents
with e, E, d and D, the forms the platform's library reads and VC6's doesn't: hex, inf, nan), the values the game's
data and screens carry, and random ones. atol and atoi compared exactly; atof to the bit below 1e16 and "%f" below
1e12 (VC6 works larger values in 80 bits, docs/fixes.md, crtAtol: no game input reaches them); the formats as text.
"""
import ctypes
import math
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import Original, finish, load_probe  # noqa: E402

ATOL, ATOI, ATOF, SPRINTF = 0x007602bd, 0x00760348, 0x007615f0, 0x0075f973
POW = 0x00760d80
CFLTCVT_INIT = 0x0075f92b  # the runtime's float conversions, which its startup (_fpmath) sets up


def key(v):
    return 'nan' if math.isnan(v) else struct.pack('<d', v).hex()


def main():
    probe = load_probe()
    probe.probe_crt_atol.argtypes, probe.probe_crt_atol.restype = [ctypes.c_char_p], ctypes.c_int32
    probe.probe_crt_atof.argtypes, probe.probe_crt_atof.restype = [ctypes.c_char_p], ctypes.c_double
    probe.probe_crt_fixed.argtypes = [ctypes.c_double, ctypes.c_int32, ctypes.c_char_p, ctypes.c_int32]
    probe.probe_crt_fixed.restype = None
    probe.probe_crt_g.argtypes = [ctypes.c_double, ctypes.c_int32, ctypes.c_char_p, ctypes.c_int32]
    probe.probe_crt_g.restype = None
    probe.probe_crt_fixed_pad.argtypes = [ctypes.c_double, ctypes.c_int32, ctypes.c_int32, ctypes.c_char_p,
                                          ctypes.c_int32]
    probe.probe_crt_fixed_pad.restype = None
    probe.probe_crt_pow10.argtypes, probe.probe_crt_pow10.restype = [ctypes.c_int32], ctypes.c_double
    o = Original()
    o.call(CFLTCVT_INIT)
    text = o.alloc(512)
    out = o.alloc(512)
    fmt = o.alloc(16)
    rng = random.Random(11)
    bad = []

    ints = ['', ' ', '0', '12', ' 12', '\t-5', '\n\v\f\r 9', '+7', '-0', '- 3', '+-3', '12abc', 'abc', '0x10', '1e3',
            '2147483647', '2147483648', '-2147483648', '-2147483649', '4294967295', '4294967296', '99999999999',
            '123456789012345678901234567890', '-99999999999999999999', '007', '3.9', '\xa09', '\x859']
    ints += [str(rng.randrange(-10 ** 12, 10 ** 12)) for _ in range(500)]
    ints += [' ' * rng.randrange(3) + rng.choice('+-') + str(rng.randrange(10 ** rng.randrange(1, 25))) for _ in range(500)]
    for s in ints:
        b = s.encode('latin-1')
        o.write(text, b + b'\0')
        port = probe.probe_crt_atol(b)
        for name, addr in (('atol', ATOL), ('atoi', ATOI)):
            orig = o.call(addr, stack_args=(text,))
            orig = orig - (1 << 32) if orig & 0x80000000 else orig
            if orig != port:
                bad.append(f'{name}({s!r}): port {port} original {orig}')

    floats = ['', '.', '-', '1.5', '.5', '5.', '-.25', '1e5', '1E-5', '1d3', '1D+3', '1e', '1e+', '2.5e-3x', ' -0.0',
              '0', '-0', 'inf', 'INF', 'nan', 'infinity', '0x1p3', '0x10', '1e308', '1e309', '1e400', '1e-300',
              '1e-320', '1e-400', '123456789012345678901234567890', '0.1', '0.15', '0.2', '0.3', '1.1', '33.333',
              '0.0000001', '4.35', '1.005', '2.675', '9007199254740993', '\t7.25', '1,5', '+3.']
    for _ in range(3000):
        digits = rng.randrange(1, 21)
        v = str(rng.randrange(10 ** digits))
        dot = rng.randrange(len(v) + 1)
        s = rng.choice(('', '-', '+')) + v[:dot] + '.' + v[dot:]
        if rng.random() < 0.3:
            s += rng.choice('eEdD') + rng.choice(('', '+', '-')) + str(rng.randrange(0, 40))
        floats.append(s)
    floats += [repr(rng.uniform(-1000, 1000)) for _ in range(1000)]
    floats += ['-1e-400', '-0.000000', '-0.0000001e-330']
    floats += [f'{rng.uniform(0, 100):.{rng.randrange(0, 8)}f}' for _ in range(1000)]
    for s in floats:
        b = s.encode('latin-1')
        o.write(text, b + b'\0')
        o.call(ATOF, stack_args=(text,))
        orig = o.st0()
        orig = float(orig) if not isinstance(orig, float) else orig
        port = probe.probe_crt_atof(b)
        if key(port) != key(orig) and not abs(orig) >= 1e16:
            bad.append(f'atof({s!r}): port {port!r} original {orig!r}')

    values = [0.0, -0.0, 0.5, 1.5, 2.5, -2.5, 0.125, 0.375, 1.005, 2.675, 0.05, 0.15, 0.25, 0.35, 1e-10, 123.456,
              1e15, 1e16, 1e17, 1e20, 1e22, 1e300, 9007199254740993.0, 0.1 + 0.2, 1 / 3, 2 / 3, -1e-7, 99.995,
              float('inf'), float('-inf'), float('nan'), 4.35, 45.0, 37.5, 72.5]
    values += [rng.uniform(-1000, 1000) for _ in range(2000)]
    values += [rng.randrange(-4000, 4000) / rng.choice((2, 4, 8, 16, 20, 40, 100, 200, 1000)) for _ in range(2000)]
    values += [struct.unpack('<f', struct.pack('<f', rng.uniform(0, 500)))[0] for _ in range(1000)]
    values += [rng.uniform(-1, 1) * 10.0 ** rng.randrange(-12, 25) for _ in range(1500)]
    values += [0.0001, 0.00001, 123456.5, 1234565.0, 999999.5, 9999995.0, 0.1234565, 1e-5, 100000.0, 1e6, -0.0005]
    buf = ctypes.create_string_buffer(512)
    for x in values:
        for precision in (0, 1, 2, 3, 4, 6, 8):
            o.write(fmt, f'%.{precision}f'.encode() + b'\0')
            lo, hi = struct.unpack('<II', struct.pack('<d', x))
            o.call(SPRINTF, stack_args=(out, fmt, lo, hi))
            orig = o.read(out, 512).split(b'\0')[0]
            probe.probe_crt_fixed(x, precision, buf, 512)
            if buf.value != orig and abs(x) < 1e12:
                bad.append(f'%.{precision}f of {x!r}: port {buf.value!r} original {orig!r}')
        for precision in (1, 3, 6, 10):
            o.write(fmt, f'%.{precision}g'.encode() + b'\0')
            o.call(SPRINTF, stack_args=(out, fmt, lo, hi))
            orig = o.read(out, 512).split(b'\0')[0]
            probe.probe_crt_g(x, precision, buf, 512)
            if buf.value != orig:
                bad.append(f'%.{precision}g of {x!r}: port {buf.value!r} original {orig!r}')
        o.write(fmt, b'%06.2f\0')
        o.call(SPRINTF, stack_args=(out, fmt, lo, hi))
        orig = o.read(out, 512).split(b'\0')[0]
        probe.probe_crt_fixed_pad(x, 6, 2, buf, 512)
        if buf.value != orig and abs(x) < 1e12:
            bad.append(f'%06.2f of {x!r}: port {buf.value!r} original {orig!r}')

    slot = o.alloc(16)
    stub = o.code_next
    o.code(b'\xdd\x05' + struct.pack('<I', slot + 8) + b'\xdb\x05' + struct.pack('<I', slot) + b'\xe8' +
           struct.pack('<i', POW - (stub + 17)) + b'\xdd\x1d' + struct.pack('<I', slot + 8) + b'\xc3')
    for n in range(-40, 21):
        o.write(slot, struct.pack('<iid', n, 0, 10.0))
        o.call(stub)
        orig = struct.unpack('<d', o.read(slot + 8, 8))[0]
        if key(probe.probe_crt_pow10(n)) != key(orig):
            bad.append(f'pow(10, {n}): port {probe.probe_crt_pow10(n)!r} original {orig!r}')

    total = 2 * len(ints) + len(floats) + 12 * len(values) + 61
    finish(not bad, f'{total} conversions: ' + ('the port matched the original' if not bad else
                                                f'{len(bad)} differ, first {bad[0]}' +
                                                ''.join(f'; {b}' for b in bad[1:6])))


if __name__ == '__main__':
    main()
