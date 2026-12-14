"""cLoadString (main.cpp), the game's text from the exe's string table, against the original x86.

    .venv/bin/python tests/differential/test_cloadstring.py

The original calls Windows' LoadStringA, which isn't here. Its stand-in reads the table as 7-Zip lists it
(`7zz x MCX.EXE .rsrc/string.txt`: one "id<tab>text" line a string, a newline written as \\n), a reader
independent of the port's own (FIX (A), docs/strings.md), and answers as Windows does: the text in the ANSI code
page (1252), at most size-1 characters and the NUL, the count back; 0 for an id with no string. Every id from 0 to
past the last, at sizes 256, 40, 8, 2 and 1, and with languageOffset 0, 1 and 1000: the result and the whole buffer
(cLoadString clears all of it first) must be the same.
"""
import ctypes
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import Both, scratch  # noqa: E402
from original import exe_path, finish  # noqa: E402

CLOADSTRING, LANGUAGE_OFFSET, LOADSTRINGA = 0x0075aa30, 0x0080a86c, 0x0077a2c0
UNESCAPE = {'n': '\n', 'r': '\r', 't': '\t', '\\': '\\'}


def seven_zip():
    """7-Zip: 7zz (the Mac's), else the Windows install's 7z.exe (a recent one names the resources this way), else 7z."""
    for name in ('7zz', str(Path(os.environ.get('ProgramFiles', 'C:/Program Files')) / '7-Zip' / '7z.exe'), '7z'):
        if shutil.which(name):
            return name
    finish(False, 'FAIL: 7-Zip (7zz or 7z) is needed to read the exe\'s string table')


def table(folder):
    subprocess.run([seven_zip(), 'x', f'-o{folder}', str(exe_path()), '.rsrc/string*', '-y'], check=True,
                   stdout=subprocess.DEVNULL)
    text = (folder / '.rsrc' / 'string.txt').read_bytes().decode('utf-16-le').lstrip('﻿')
    strings = {}
    for line in text.split('\r\n'):
        if not line:
            continue
        sid, s = line.split('\t', 1)
        out, i = [], 0
        while i < len(s):
            if s[i] == '\\' and i + 1 < len(s) and s[i + 1] in UNESCAPE:
                out.append(UNESCAPE[s[i + 1]])
                i += 2
            else:
                out.append(s[i])
                i += 1
        strings[int(sid)] = ''.join(out).encode('cp1252', errors='replace')
    return strings


def main():
    folder = scratch('test_cloadstring')
    strings = table(folder)
    if len(strings) < 800:
        finish(False, f'FAIL: only {len(strings)} strings in the table 7-Zip gave')
    b = Both()
    o, p = b.o, b.probe
    p.probe_load_strings.argtypes, p.probe_load_strings.restype = [ctypes.c_char_p], ctypes.c_int
    p.probe_set_language_offset.argtypes, p.probe_set_language_offset.restype = [ctypes.c_int32], None
    p.probe_cloadstring.argtypes = [ctypes.c_uint32, ctypes.c_char_p, ctypes.c_int]
    p.probe_cloadstring.restype = ctypes.c_int
    if not p.probe_load_strings(str(exe_path()).encode()):
        finish(False, 'FAIL: the port could not read the exe\'s strings')

    def load_string(o):
        sid, buf, size = o.arg(1), o.arg(2), o.arg(3)
        s = strings.get(sid & 0xffff, b'') if sid < 0x10000 else b''
        n = min(len(s), max(size - 1, 0))
        if size:
            o.write(buf, s[:n] + b'\0')
        return n
    o.stub_import(LOADSTRINGA, load_string, 16)

    buf = o.alloc(0x200)
    last = max(strings)
    calls = 0
    for offset in (0, 1, 1000):
        o.u32(LANGUAGE_OFFSET, offset)
        p.probe_set_language_offset(offset)
        for sid in range(0, last + 3):
            for size in (256, 40, 8, 2, 1):
                o.write(buf, b'\x55' * 0x110)
                pbuf = ctypes.create_string_buffer(b'\x55' * 0x110, 0x110)
                a = b.call(CLOADSTRING, args=(0, sid, buf, size))
                c = p.probe_cloadstring(sid, pbuf, size)
                if a != c or o.read(buf, 0x110) != pbuf.raw:
                    finish(False, f'FAIL: cLoadString({sid}, {size}) with languageOffset {offset}: original {a} '
                                  f'{o.read(buf, size)!r}, port {c} {pbuf.raw[:size]!r}')
                calls += 1
    os.chdir(folder.parent)
    shutil.rmtree(folder, ignore_errors=True)
    finish(True, f'ok: {len(strings)} strings; {calls} calls (every id to {last + 2}, five sizes, three language '
                 f'offsets) the same as the original')


if __name__ == '__main__':
    main()
