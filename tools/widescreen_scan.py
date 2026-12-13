#!/usr/bin/env python3
"""Where MCX.EXE assumes a 640x480 screen (docs/widescreen.md): every instruction using the immediates 640, 639,
480 and 479, the float constants of the screen's size (640, 480, their halves and the like), and the screen-size
globals, with its function, the original's source file and the port's file.

    python3 tools/widescreen_scan.py [--asm analysis-output/mcx.asm] > widescreen-scan.tsv

Columns: address, function, original file, port file, kind, instruction.
"""
import argparse
import json
import os
import re
import struct
import subprocess
import sys

IMMEDIATES = {'0x280': '640', '0x27f': '639', '0x1e0': '480', '0x1df': '479'}
# The screen-size globals: shell.gWidth/gHeight (0x00789f70/74) and aSystem's screenWidth/screenHeight (+0x8fc, +0x900
# on the object at application, 0x007aae80).
GLOBALS = {'0x789f70': 'gWidth', '0x789f74': 'gHeight'}
FIELDS = {'0x8fc': 'screenWidth', '0x900': 'screenHeight'}
VALUES = {640.0, 480.0, 320.0, 240.0, 639.0, 479.0, 319.0, 239.0, 640.0 / 480.0, 1 / 640.0, 1 / 480.0,
          1 / 320.0, 1 / 240.0}


def real_value(name):
    """__real@4@<80-bit hex> (VC6's names of float constants) to its value."""
    m = re.match(r'__real@[48]@([0-9a-f]{20})', name)
    if not m:
        return None
    raw = int(m.group(1), 16)
    exponent = (raw >> 64) & 0x7fff
    mantissa = raw & ((1 << 64) - 1)
    if exponent == 0 and mantissa == 0:
        return 0.0
    value = mantissa / float(1 << 63) * 2.0 ** (exponent - 0x3fff)
    return -value if raw >> 79 else value


def port_files(root):
    """The port's file for each original address ('// MCX.EXE 2.99.7.2601 @ 0x00...' lines)."""
    out = subprocess.run(['grep', '-rno', r'MCX.EXE 2.99.7.2601 @ 0x00[0-9a-f]*', os.path.join(root, 'src')],
                         capture_output=True, text=True).stdout
    files = {}
    for line in out.splitlines():
        path, _, rest = line.split(':', 2)
        files.setdefault(int(rest.split('@ ')[1], 16), os.path.relpath(path, root))
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--asm', default='analysis-output/mcx.asm')
    ap.add_argument('--func2file', default='analysis-output/func2file.json')
    args = ap.parse_args()
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    original = {int(k, 16): v for k, v in json.load(open(args.func2file)).items()}
    ported = port_files(root)
    imm = re.compile(r'(?<![0-9a-fx])(' + '|'.join(re.escape(k) for k in IMMEDIATES) + r')(?![0-9a-f])')
    glob = re.compile(r'0x(?:00)?(789f70|789f74)\b')
    field = re.compile(r'\+ (0x8fc|0x900)\]')
    real = re.compile(r'<(__real@[48]@[0-9a-f]{20})>')
    application_users = set()
    current = None
    for line in open(args.asm, errors='replace'):
        head = re.match(r'^([0-9a-f]{8}) <(.*)>:', line)
        if head:
            current = head.group(2)
        elif '0x7aae80' in line:
            application_users.add(current)
    func, start = None, None
    print('address\tfunction\toriginal file\tport file\tkind\tinstruction')
    for line in open(args.asm, errors='replace'):
        head = re.match(r'^([0-9a-f]{8}) <(.*)>:', line)
        if head:
            start, func = int(head.group(1), 16), head.group(2)
            continue
        m = re.match(r'^\s+([0-9a-f]+):\s+\t(.*)$', line.rstrip('\n'))
        if not m or func is None or func.startswith('.'):
            continue
        address, text = int(m.group(1), 16), m.group(2).strip()
        bare = re.sub(r'<[^>]*>', '', text)  # a symbol's +offset is not a constant
        kinds = []
        for k in imm.findall(bare):
            # a stack or structure offset is not a size: [reg + 0x280], [esp + 0x1e0], sub esp, 0x1e0
            if re.search(r'[+-] ' + re.escape(k) + r'\]', bare) or re.match(r'(sub|add)\s+esp', bare):
                continue
            kinds.append('imm ' + IMMEDIATES[k])
        for g in glob.findall(bare):
            kinds.append('global ' + GLOBALS['0x' + g])
        for f in field.findall(bare):
            if func in application_users:
                kinds.append('application ' + FIELDS[f])
        for r in real.findall(text):
            v = real_value(r)
            if v is not None and any(abs(v - w) < 1e-9 * max(1.0, abs(w)) for w in VALUES):
                kinds.append('float %g' % v)
        if not kinds:
            continue
        print('0x%08x\t%s\t%s\t%s\t%s\t%s' % (address, func, original.get(start, ''), ported.get(start, ''),
                                              ', '.join(sorted(set(kinds))), re.sub(r'\s+', ' ', text)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
