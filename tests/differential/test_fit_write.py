"""Writing FIT files and the text conversions under them (lib\\Inifile.cpp), against the original x86.

    .venv/bin/python tests/differential/test_fit_write.py

Each side makes its own file in its own folder: create, blocks, every writer (float, boolean, long, short, char,
ulong, ushort, uchar, string, and the ushort, long, float and uchar arrays) with ordinary values, edges and
negatives, then close (which writes the footer). The two files must be the same bytes and every call's result the
same; then each is opened again and read back on both sides. Then the conversions on their own: textTo* and
booleanToLong over a list of texts, the *ToText functions over values and buffer sizes (too small included),
getNextWord over lines (with how far it moved), and copyString over quoted texts.
"""
import ctypes
import os
import shutil
import struct
import sys
from fractions import Fraction
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import s32, scratch  # noqa: E402
from original import finish  # noqa: E402
from packfiles import (FIT_CLOSE, FIT_COPY_STRING, FIT_CREATE, FIT_CTOR, FIT_NEXT_WORD, FIT_OPEN,  # noqa: E402
                       FIT_READ_ARRAY, FIT_READ_ID, FIT_SEEK_BLOCK, FIT_TEXT_TO, FIT_TO_TEXT, FIT_WRITE,
                       FIT_WRITE_ARRAY, Fits)

READ = 1
CFLTCVT_INIT = 0x0075f92b


def bits(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def to_float_bits(value):
    """ST(0) (an exact Fraction, or inf/nan) rounded to a float as the caller stores it."""
    if isinstance(value, Fraction):
        value = float(value)
    try:
        return bits(value)
    except OverflowError:
        return bits(float('inf') if value > 0 else float('-inf'))


FLOATS = [0.0, 1.0, -1.5, 3.14159265, 1e-7, 123456.789, -0.0, 1e30, 2.5e-3, -1e-9, -4e-7, -6e-7]
LONGS = [0, 1, -1, 2147483647, -2147483648, 12345, -98765]
SHORTS = [0, 1, -1, 32767, -32768, 1234]
CHARS = [0, 1, -1, 127, -128, 65]
ULONGS = [0, 1, 0xffffffff, 0x80000000, 3000000000]
USHORTS = [0, 1, 0xffff, 0x8000, 40000]
UCHARS = [0, 1, 255, 128, 200]
TEXTS = [b'0', b'12', b'-12', b'  42', b'+7', b'0x1f', b'0X1F', b'0xffffffff', b'0x80000000', b'1.5', b'-2.25e3',
         b'3.5d2', b'1e', b'.5', b'abc', b'', b'99999999999', b'-99999999999', b'65535', b'65536', b'-1', b'255',
         b'256', b'TRUE', b'true', b'FALSE', b'false', b'1', b'0', b'yes', b'12abc', b'0x', b'x0x10', b'0xG']
WORDS = [b'1,2,3', b'  4 , 5', b'abc', b'', b',,', b'1234567890,1', b'7\r\n', b'  ', b'x y', b'"s",t']


def main():
    b = Fits()
    o, p = b.o, b.probe
    b.call(CFLTCVT_INIT)  # the CRT's startup sets sprintf's float formatters
    folder = scratch('test_fit_write')
    (folder / 'orig').mkdir()
    (folder / 'port').mkdir()
    calls = 0

    def both(what, a, c):
        nonlocal calls
        calls += 1
        if a != c:
            finish(False, f'FAIL: {what}: original {a!r}, port {c!r}')

    f = o.alloc(0x60)
    b.call(FIT_CTOR, ecx=f)
    pf = p.probe_fit_new()
    both('create', b.call(FIT_CREATE, ecx=f, args=(b.cstr('orig/out.fit'),)), p.probe_fit_create(pf, b'port/out.fit'))

    def write(kind, name, v=0, s=None):
        nm = b.cstr(name)
        if kind == 8:
            a = b.call(FIT_WRITE[8], ecx=f, args=(nm, b.cstr(s.decode('latin-1'))))
        elif kind == 9:
            a = b.call(FIT_WRITE[9], ecx=f, args=(nm,))
        else:
            a = b.call(FIT_WRITE[kind], ecx=f, args=(nm, v & 0xffffffff))
        c = p.probe_fit_write(pf, kind, name.encode('latin-1'), v & 0xffffffff, s)
        both(f'writer {kind} {name}', a, c)

    write(9, 'Values')
    for i, x in enumerate(FLOATS):
        write(0, f'Float{i}', bits(x))
    for i, v in enumerate([0, 1, -1, 2]):
        write(1, f'Bool{i}', v)
    for i, v in enumerate(LONGS):
        write(2, f'Long{i}', v)
    for i, v in enumerate(SHORTS):
        write(3, f'Short{i}', v)
    for i, v in enumerate(CHARS):
        write(4, f'Char{i}', v)
    for i, v in enumerate(ULONGS):
        write(5, f'ULong{i}', v)
    for i, v in enumerate(USHORTS):
        write(6, f'UShort{i}', v)
    for i, v in enumerate(UCHARS):
        write(7, f'UChar{i}', v)
    write(9, 'Strings')
    for i, s in enumerate([b'plain', b'', b'with spaces and, commas', b'x' * 200]):
        write(8, f'Str{i}', s=s)
    write(9, 'Arrays')
    arrays = [(0, 'H', USHORTS), (1, 'i', LONGS), (2, 'f', FLOATS), (3, 'B', UCHARS)]
    for kind, fmt, values in arrays:
        for n in (len(values), 1, 0):
            data = struct.pack(f'<{n}{fmt}', *values[:n])
            mem = o.alloc(max(len(data), 4))
            o.write(mem, data)
            name = f'Array{kind}_{n}'
            both(f'array writer {kind} {name}',
                 b.call(FIT_WRITE_ARRAY[kind], ecx=f, args=(b.cstr(name), mem, n)),
                 p.probe_fit_write_array(pf, kind, name.encode(), data, n))
    b.call(FIT_CLOSE, ecx=f)
    p.probe_fit_close(pf)
    a, c = (folder / 'orig' / 'out.fit').read_bytes(), (folder / 'port' / 'out.fit').read_bytes()
    if a != c:
        at = next((i for i in range(min(len(a), len(c))) if a[i] != c[i]), min(len(a), len(c)))
        finish(False, f'FAIL: the files differ from byte {at}: original {a[at - 20:at + 40]!r}, '
                      f'port {c[at - 20:at + 40]!r}')

    # Read back on both sides.
    f = o.alloc(0x60)
    b.call(FIT_CTOR, ecx=f)
    pf = p.probe_fit_new()
    both('open again', b.call(FIT_OPEN, ecx=f, args=(b.cstr('orig/out.fit'), READ, 50)),
         p.probe_fit_open(pf, b'port/out.fit', READ))
    b.compare_fit(f, pf, 'after opening again')
    out, pout = o.alloc(0x400), ctypes.create_string_buffer(0x400)
    for block, keys in (('Values', [(0, 'Float', len(FLOATS)), (2, 'Bool', 4), (1, 'Long', len(LONGS)),
                                    (3, 'Short', len(SHORTS)), (4, 'Char', len(CHARS)), (5, 'ULong', len(ULONGS)),
                                    (6, 'UShort', len(USHORTS)), (7, 'UChar', len(UCHARS))]),):
        both(f'seekBlock {block}', b.call(FIT_SEEK_BLOCK, ecx=f, args=(b.cstr(block),)),
             p.probe_fit_seek_block(pf, block.encode()))
        for kind, stem, n in keys:
            for i in range(n):
                o.write(out, b'\x55' * 4)
                ctypes.memmove(pout, b'\x55' * 4, 4)
                name = f'{stem}{i}'
                both(f'read {name}', b.call(FIT_READ_ID[kind], ecx=f, args=(b.cstr(name), out)),
                     p.probe_fit_read_id(pf, kind, name.encode(), pout))
                both(f'read {name}: the value', o.read(out, 4), pout.raw[:4])
    both('seekBlock Arrays', b.call(FIT_SEEK_BLOCK, ecx=f, args=(b.cstr('Arrays'),)),
         p.probe_fit_seek_block(pf, b'Arrays'))
    # The writers' kinds (ushort, long, float, uchar) as the readers' (4, 1, 0, 6).
    for kind, rkind, size, values in ((0, 4, 2, USHORTS), (1, 1, 4, LONGS), (2, 0, 4, FLOATS), (3, 6, 1, UCHARS)):
        for n in (len(values), 1):
            name = f'Array{kind}_{n}'
            o.write(out, b'\x55' * 0x100)
            ctypes.memmove(pout, b'\x55' * 0x100, 0x100)
            both(f'read {name}', b.call(FIT_READ_ARRAY[rkind], ecx=f, args=(b.cstr(name), out, n)),
                 p.probe_fit_read_array(pf, rkind, name.encode(), pout, n))
            both(f'read {name}: the values', o.read(out, n * size), pout.raw[:n * size])
    b.call(FIT_CLOSE, ecx=f)
    p.probe_fit_close(pf)

    # Floats whose text is not 0 but rounds to a float 0 (the zero test is on atof's double, 0x64a157, 0x64ade0: -0.0
    # stays), and texts that are 0.
    tiny = [b'-1e-50', b'1e-50', b'-0', b'0', b'-1e-46', b'-0.0000000000000000000000000000000000000000000001']
    body = b'FITini \r\n\r\n[Tiny]\r\n' + b''.join(b'f Tiny%d=%s\r\n' % (i, t) for i, t in enumerate(tiny))
    body += b'f[%d] TinyArray=%s\r\nFITend \r\n' % (len(tiny), b','.join(tiny))
    for side in ('orig', 'port'):
        (folder / side / 'tiny.fit').write_bytes(body)
    f = o.alloc(0x60)
    b.call(FIT_CTOR, ecx=f)
    pf = p.probe_fit_new()
    both('open tiny', b.call(FIT_OPEN, ecx=f, args=(b.cstr('orig/tiny.fit'), READ, 50)),
         p.probe_fit_open(pf, b'port/tiny.fit', READ))
    both('seekBlock Tiny', b.call(FIT_SEEK_BLOCK, ecx=f, args=(b.cstr('Tiny'),)), p.probe_fit_seek_block(pf, b'Tiny'))
    for i in range(len(tiny)):
        o.write(out, b'\x55' * 4)
        ctypes.memmove(pout, b'\x55' * 4, 4)
        both(f'read Tiny{i}', b.call(FIT_READ_ID[0], ecx=f, args=(b.cstr(f'Tiny{i}'), out)),
             p.probe_fit_read_id(pf, 0, f'Tiny{i}'.encode(), pout))
        both(f'read Tiny{i}: the value', o.read(out, 4), pout.raw[:4])
    o.write(out, b'\x55' * 0x100)
    ctypes.memmove(pout, b'\x55' * 0x100, 0x100)
    both('read TinyArray', b.call(FIT_READ_ARRAY[0], ecx=f, args=(b.cstr('TinyArray'), out, len(tiny))),
         p.probe_fit_read_array(pf, 0, b'TinyArray', pout, len(tiny)))
    both('read TinyArray: the values', o.read(out, 4 * len(tiny)), pout.raw[:4 * len(tiny)])
    b.call(FIT_CLOSE, ecx=f)
    p.probe_fit_close(pf)

    # The conversions on their own (members that use no field: any this will do).
    this = o.alloc(0x60)
    text = o.alloc(0x200)
    for t in TEXTS:
        for kind in range(8):
            o.write(text, t + b'\0')
            a = b.call(FIT_TEXT_TO[kind], ecx=this, args=(text,))
            if kind == 0:
                a = to_float_bits(o.st0())
            elif kind in (2, 5):
                a &= 0xffff
            elif kind in (3, 6):
                a &= 0xff
            c = p.probe_fit_text_to(kind, ctypes.create_string_buffer(t, 0x200))
            both(f'text conversion {kind} of {t!r}', a & 0xffffffff, c)
    values = {0: [bits(x) for x in FLOATS], 1: LONGS, 2: LONGS, 3: SHORTS, 4: SHORTS, 5: UCHARS, 6: UCHARS}
    for kind, vs in values.items():
        for v in vs:
            for room in (80, 12, 5, 2, 1):
                o.write(text, b'\x55' * 0x100)
                buf = ctypes.create_string_buffer(b'\x55' * 0x100, 0x100)
                a = b.call(FIT_TO_TEXT[kind], ecx=this, args=(text, v & 0xffffffff, room))
                c = p.probe_fit_to_text(kind, buf, v & 0xffffffff, room)
                both(f'to text {kind} of {v:#x} in {room}', a, c)
                both(f'to text {kind} of {v:#x} in {room}: the text', o.read(text, 0x100), buf.raw)
    slot, word = o.alloc(4), o.alloc(0x40)
    used = ctypes.c_int32()
    for line in WORDS:
        for room in (9, 3, 1):
            o.write(text, line + b'\0')
            o.u32(slot, text)
            o.write(word, b'\x55' * 0x20)
            pline, pword = ctypes.create_string_buffer(line, 0x200), ctypes.create_string_buffer(b'\x55' * 0x20, 0x40)
            a = b.call(FIT_NEXT_WORD, ecx=this, args=(slot, word, room))
            c = p.probe_fit_next_word(pline, pword, room, ctypes.byref(used))
            both(f'getNextWord {line!r} max {room}', (a, s32(o.r32(slot) - text)), (c, used.value))
            both(f'getNextWord {line!r} max {room}: the word', o.read(word, 0x20), pword.raw[:0x20])
    for src in (b'"abc"', b' = "hello world" x', b'""', b'x"long text here"', b'"a\\"b"'):
        for room in (64, 5, 3, 0):
            o.write(text, src + b'\0')
            o.write(word, b'\x55' * 0x40)
            pword = ctypes.create_string_buffer(b'\x55' * 0x40, 0x40)
            a = b.call(FIT_COPY_STRING, ecx=this, args=(word, text, room))
            c = p.probe_fit_copy_string(pword, ctypes.create_string_buffer(src, 0x200), room)
            both(f'copyString {src!r} in {room}', a, c)
            both(f'copyString {src!r} in {room}: the text', o.read(word, 0x40), pword.raw)

    # (no opening quote: the original reads on past the line to the next one in memory and copies from there; with
    # a long text after it, it fills the room: 0xfada0003, as the port answers at the line's end. The text isn't compared.)
    for src in (b'abc', b' = foo', b'', b'x\'y'):
        for room in (64, 5, 1):
            o.write(text, src + b'\0' + b'\0' * 0x10 + b'"' + b'x' * 0x100 + b'\0')
            o.write(word, b'\x55' * 0x40)
            pword = ctypes.create_string_buffer(b'\x55' * 0x40, 0x40)
            a = b.call(FIT_COPY_STRING, ecx=this, args=(word, text, room))
            c = p.probe_fit_copy_string(pword, ctypes.create_string_buffer(src, 0x200), room)
            both(f'copyString {src!r} with no opening quote in {room}', a, c)

    os.chdir(folder.parent)
    shutil.rmtree(folder, ignore_errors=True)
    finish(True, f'ok: a FIT file written by every writer the same bytes as the original and read back, and the '
                 f'conversions; {calls} calls with the same results')


if __name__ == '__main__':
    main()
