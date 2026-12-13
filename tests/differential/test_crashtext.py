"""The crash report's text (main.cpp, mainwin.cpp) against the original x86.

    .venv/bin/python tests/differential/test_crashtext.py

DecNumber, Hex8Number, FixedLengthString << int, the three time strings, GetExceptionMessage, GetMapiError,
GetProcessor (what the processor says, through CPUID), GetMachineDetails, GetGameDetails, GetFullErrorMessage and
GetLineFromFile. What the original asks of Windows (the clock, the file time, the boot time, the memory, the
registry, MAPI's DLL scan) is stood in for the same on both sides (the port's CrashHooks).
"""
import ctypes
import os
import random
import re
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from fastfiles import Both, s32, scratch  # noqa: E402
from original import finish  # noqa: E402
from unicorn import UC_HOOK_INSN  # noqa: E402
from unicorn.x86_const import (UC_X86_INS_CPUID, UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,  # noqa: E402
                               UC_X86_REG_EDX)

DEC_NUMBER, HEX8, FLS_INT, GET_TIME, GET_EXE_TIME, GET_SYSTEM_TIME = 0x75cb80, 0x75cb50, 0x75dbe0, 0x75cf40, 0x75cfc0, 0x75ceb0
EXCEPTION_MESSAGE, MAPI_ERROR, GET_PROCESSOR = 0x75f340, 0x75b970, 0x75cc20
MACHINE, GAME, FULL_MESSAGE, LINE_FROM_FILE = 0x75d7b0, 0x75e180, 0x75ca00, 0x75e4d0
READ_REGISTRY, SCAN_CARDS, DLL_VERSIONS, GET_BUG_NOTES = 0x75aa70, 0x75aad0, 0x75d420, 0x75e5c0
WSPRINTF, GET_LOCAL_TIME, CREATE_FILE, GET_FILE_TIME, FILE_TO_LOCAL, FILE_TO_SYSTEM, CLOSE_HANDLE = (
    0x77a2c4, 0x77a120, 0x77a0c4, 0x77a128, 0x77a124, 0x77a0fc, 0x77a0a4)
GET_FILE_SIZE, READ_FILE = 0x77a0c0, 0x77a0b8
TIME_GET, MEMORY_STATUS = 0x77a2f4, 0x77a098
PGMPTR, ERROR_MESSAGE = 0x80bb8c, 0x80ad44
TURN, SCENARIO_TIME, FREQUENCIES, MISSION_APP, VFX, EXCEPTION_GAME_MSG = 0x7f09c0, 0x7f09c4, 0x7a9e18, 0x808fe0, 0x7f0984, 0x80bb04
DETAILS_TEXT = 0x80b860

P, S, U32, I32, F32 = ctypes.c_void_p, ctypes.c_char_p, ctypes.c_uint32, ctypes.c_int32, ctypes.c_float


def main():
    folder = scratch('test_crashtext')
    b = Both()
    o, p = b.o, b.probe
    p.probe_crash_setup.argtypes = [P, P, U32, P, S, S, S, S, S]
    p.probe_crash_setup.restype = None
    for name in ('probe_dec_number', 'probe_get_time', 'probe_get_exe_time', 'probe_get_system_time', 'probe_hex8',
                 'probe_exception_message', 'probe_mapi_error'):
        getattr(p, name).restype = None
    p.probe_dec_number.argtypes = [I32, P]
    p.probe_hex8.argtypes = [I32, P]
    p.probe_exception_message.argtypes = [I32, P]
    p.probe_mapi_error.argtypes = [I32, P]
    for name in ('probe_get_time', 'probe_get_exe_time', 'probe_get_system_time'):
        getattr(p, name).argtypes = [P]
    p.probe_fls_int.argtypes, p.probe_fls_int.restype = [I32, S, I32, P], None
    p.probe_processor_text.argtypes, p.probe_processor_text.restype = [S, U32, U32, U32, I32, I32, P], None
    p.probe_machine_details.argtypes, p.probe_machine_details.restype = [I32, P], None
    p.probe_game_details.argtypes = [I32, F32, I32, P, S, S, S, S, P]
    p.probe_game_details.restype = None
    p.probe_full_error_message.argtypes, p.probe_full_error_message.restype = [S, S, P], None
    p.probe_line_from_file.argtypes, p.probe_line_from_file.restype = [S, I32, P], None
    out = ctypes.create_string_buffer(0x4000)
    runs = 0

    def same(what, original, port):
        nonlocal runs
        if original != port:
            finish(False, f'FAIL: {what}: original {original!r}, port {port!r}')
        runs += 1

    def text(addr):
        res = bytearray()
        while addr and len(res) < 0x4000:
            c = o.read(addr + len(res), 1)[0]
            if not c:
                break
            res.append(c)
        return res.decode('latin-1')

    def get(fn, *args):
        fn(*args, out)
        return out.value.decode('latin-1')

    # wsprintfA: the formats the report uses.
    def wsprintf(o_):
        fmt = text(o_.arg(1))
        n = [2]

        def spec(m):
            arg = o_.arg(n[0])
            n[0] += 1
            kind, width = m.group(3), m.group(2)
            if kind == 's':
                return text(arg)
            value = arg if kind in 'xX' else s32(arg)
            return ('%' + (('0' + width) if m.group(1) else width) + kind) % value
        res = re.sub(r'%(0?)(\d*)([sdxX])', spec, fmt).encode('latin-1')
        o_.write(o_.arg(0), res + b'\0')
        return len(res)
    o.stub_import(WSPRINTF, wsprintf, 0)

    # DecNumber, Hex8Number.
    for value in (0, 1, 9, 10, 99, 100, 999, 1000, 12345, 123456, 1234567, 0x7fffffff, -1, -999, -1000, -123456789,
                  0x100000, 0x7ffff, 0x500007, -0x80000000, 0x40000000):
        orig = text(b.call(DEC_NUMBER, args=(value & 0xffffffff,)) & 0xffffffff)
        same(f'DecNumber({value})', orig, get(p.probe_dec_number, value))
    for value in (0, 1, 0x7fffffff, -1, 0x12345678, -0x80000000):
        same(f'Hex8Number({value})', text(b.call(HEX8, args=(value & 0xffffffff,)) & 0xffffffff),
             get(p.probe_hex8, value))

    # FixedLengthString << int.
    def fls_orig(room, prefix, value):
        buf = o.alloc(room + 16)
        o.write(buf, prefix.encode() + b'\0')
        fls = o.alloc(16)
        o.u32(fls, room)
        o.u32(fls + 4, len(prefix))
        o.u32(fls + 8, buf)
        o.call(FLS_INT, ecx=fls, stack_args=(value & 0xffffffff,))
        return text(buf)
    for room, prefix, value in ((100, '', 0), (100, 'x=', 12345), (100, 'neg ', -77), (5, 'ab', 12345), (3, 'ab', 7),
                                (8, '12345678', 1), (100, '', -0x80000000), (12, 'abcdefghij', 123)):
        orig = fls_orig(room, prefix, value)
        same(f'FixedLengthString({room}, {prefix!r}) << {value}', orig,
             get(p.probe_fls_int, room, prefix.encode(), value))

    # The clock, the file time, the boot time.
    rng = random.Random(1209)
    state = {}

    def local_time(o_):
        o_.write(o_.arg(0), struct.pack('<8H', *state['clock'], 0))
        return 1
    o.stub_import(GET_LOCAL_TIME, local_time, 4)
    o.stub_import(CREATE_FILE, lambda o_: 5, 28)
    o.stub_import(GET_FILE_TIME, lambda o_: 1, 16)
    o.stub_import(FILE_TO_LOCAL, lambda o_: 1, 8)

    def to_system(o_):
        o_.write(o_.arg(1), struct.pack('<8H', *state['exe'], 0))
        return 1
    o.stub_import(FILE_TO_SYSTEM, to_system, 8)
    o.stub_import(CLOSE_HANDLE, lambda o_: 1, 4)

    def boot(o_):
        o_.u32(o_.arg(0) + 4, state['boot'])
        return 0
    o.stub_import(TIME_GET, boot, 8)

    def fixed(clock, exe, boot_ms, memory, exe_path, user, machine, os_name, os_version):
        state.update(clock=clock, exe=exe, boot=boot_ms)
        state['path'] = exe_path.encode() if exe_path is not None else None  # the probe keeps the pointer
        p.probe_crash_setup((ctypes.c_uint16 * 7)(*clock), (ctypes.c_uint16 * 7)(*exe), boot_ms,
                            (U32 * 7)(*memory), state['path'], user.encode(),
                            machine.encode(), os_name.encode(), os_version.encode())

    def stamp():
        # year, month, day of week, day, hour, minute, second
        return (rng.randrange(1996, 2031), rng.randrange(1, 13), rng.randrange(0, 7), rng.randrange(1, 32),
                rng.randrange(0, 24), rng.randrange(0, 60), rng.randrange(0, 60))
    for _ in range(40):
        clock, exe, boot_ms = stamp(), stamp(), rng.choice((0, 59999, 3600000, 123456789, 0xffffffff, 86400000 * 3 + 1,
                                                            rng.randrange(0, 1 << 32)))
        fixed(clock, exe, boot_ms, (0,) * 7, '', '', '', '', '')
        same(f'GetTime {clock}', text(b.call(GET_TIME) & 0xffffffff), get(p.probe_get_time))
        same(f'GetExeTime {exe}', text(b.call(GET_EXE_TIME) & 0xffffffff), get(p.probe_get_exe_time))
        same(f'GetSyetemTime {boot_ms}', text(b.call(GET_SYSTEM_TIME) & 0xffffffff), get(p.probe_get_system_time))

    # GetExceptionMessage, GetMapiError.
    codes = [0, 1, 0x80000000, 0x80000001, 0x80000002, 0x80000003, 0x80000004, 0x80000005, 0xc0000004, 0xc0000005,
             0xc0000006, 0xc0000007, 0xc000001c, 0xc000001d, 0xc000001e, 0xc0000024, 0xc0000025, 0xc0000026,
             0xc0000027, 0xc000008b, 0xc000008c, 0xc000008d, 0xc000008e, 0xc000008f, 0xc0000090, 0xc0000091,
             0xc0000092, 0xc0000093, 0xc0000094, 0xc0000095, 0xc0000096, 0xc0000097, 0xc00000fc, 0xc00000fd,
             0xc00000fe, 0xffffffff, 0x12345678] + [rng.randrange(0, 1 << 32) for _ in range(20)]
    buf = o.alloc(0x100)
    for code in codes:
        o.write(buf, b'\xaa' * 0x100)
        b.call(EXCEPTION_MESSAGE, args=(buf, code))
        same(f'GetExceptionMessage({code:#x})', text(buf), get(p.probe_exception_message, s32(code)))
    for code in range(-3, 31):
        same(f'GetMapiError({code})', text(b.call(MAPI_ERROR, args=(code & 0xffffffff,)) & 0xffffffff),
             get(p.probe_mapi_error, code))

    # GetProcessor through CPUID: the emulated processor answers what we say.
    cpu = {}

    def cpuid(uc, user):
        leaf = uc.reg_read(UC_X86_REG_EAX)
        v = cpu['leaves'].get(leaf, (0, 0, 0, 0))
        uc.reg_write(UC_X86_REG_EAX, v[0])
        uc.reg_write(UC_X86_REG_EBX, v[1])
        uc.reg_write(UC_X86_REG_ECX, v[2])
        uc.reg_write(UC_X86_REG_EDX, v[3])
        return True
    o.uc.hook_add(UC_HOOK_INSN, cpuid, None, 1, 0, UC_X86_INS_CPUID)
    for vendor, sig, feat, cache in (
            (b'GenuineIntel', 0x0521, 0x008001bf, 0x40), (b'GenuineIntel', 0x0611, 0x0080f9ff, 0x41),
            (b'GenuineIntel', 0x0632, 0x0183fbff, 0x42), (b'AuthenticAMD', 0x0661, 0x0183f9ff, 0x43),
            (b'GenuineIntel', 0x06b1, 0x0007f9ff, 0x44), (b'CyrixInstead', 0x0450, 0x00000001, 0x45),
            (b'GenuineIntel', 0x0f29, 0x3febfbff, 0x46), (b'GenuineIntel', 0x3612, 0x00000000, 0x00),
            (b'GenuineIntel', 0x0ff0, 0x00800000, 0x40)):
        cpu['leaves'] = {1: (sig, 0, 0, feat), 2: (0, 0, 0, cache)}
        ebx, edx, ecx = struct.unpack('<3I', vendor)
        cpu['leaves'][0] = (2, ebx, ecx, edx)
        orig = text(b.call(GET_PROCESSOR) & 0xffffffff)
        port = get(p.probe_processor_text, vendor, sig, feat, cache, 1, 0)
        same(f'GetProcessor {vendor!r} {sig:#x} {feat:#x} {cache:#x}', orig, port)

    # GetMachineDetails, with the registry, the card scan and the DLL scan stood in for.
    registry = {}

    def read_registry(o_):
        key, value = text(o_.arg(0)), text(o_.arg(1))
        answer = registry.get((key, value))
        if answer is None:
            return 0
        a = o_.alloc(len(answer) + 1)
        o_.write(a, answer.encode() + b'\0')
        return a
    o.stub_function(READ_REGISTRY, read_registry)
    o.stub_function(SCAN_CARDS, lambda o_: 0)
    o.stub_function(DLL_VERSIONS, lambda o_: 0)
    o.stub_function(GET_PROCESSOR, lambda o_: processor_text_addr)
    processor_text_addr = b.cstr('Test Processor')
    exe_path_addr = b.cstr('C:\\Games\\MCX.EXE')

    def memory_status(o_):
        o_.write(o_.arg(0), struct.pack('<8I', 32, *state['memory']))
        return 0
    o.stub_import(MEMORY_STATUS, memory_status, 4)
    for exe_path in ('C:\\Games\\MCX.EXE', None):
        for user, machine, os_name, version, memory in (
                ('user', 'DESKTOP', 'Windows 95', '4.00.950', (31, 134217728, 67108864, 268435456, 201326592, 2147352576, 2000000000)),
                ('', '', '', '', (0,) * 7), ('x' * 40, 'y' * 40, 'Windows 98', '4.10.1998', (100, 0x7fffffff, 1, 1000, 999999999, -1 & 0xffffffff, 12))):
            registry.clear()
            if os_name or user:
                registry.update({('Network\\Logon', 'username'): user, ('System\\CurrentControlSet\\Services\\VxD\\VNETSUP', 'ComputerName'): machine,
                                 ('Software\\Microsoft\\Windows\\CurrentVersion', 'Version'): os_name,
                                 ('Software\\Microsoft\\Windows\\CurrentVersion', 'VersionNumber'): version})
            clock, exe, boot_ms = stamp(), stamp(), rng.randrange(0, 1 << 32)
            fixed(clock, exe, boot_ms, memory, exe_path, user, machine, os_name, version)
            state['memory'] = memory
            o.u32(PGMPTR, exe_path_addr if exe_path is not None else 0)
            for room in (0x2000, 700, 120, 0x10):
                fls = o.alloc(16)
                buf = o.alloc(room + 16)
                o.write(buf, b'\0')
                o.u32(fls, room)
                o.u32(fls + 4, 0)
                o.u32(fls + 8, buf)
                b.call(MACHINE, args=(fls,))
                same(f'GetMachineDetails({exe_path!r}, {user!r}, room {room:#x})', text(buf),
                     get(p.probe_machine_details, room))

    # GetGameDetails (its _sprintf, 0x0075f973, is the C runtime's: stood in for with %s, %d and %f).
    def sprintf(o_):
        fmt = text(o_.arg(1))
        at = [2]

        def spec(m):
            if m.group(3) == 'f':
                lo, hi = o_.arg(at[0]), o_.arg(at[0] + 1)
                at[0] += 2
                return m.group(0) % struct.unpack('<d', struct.pack('<II', lo, hi))[0]
            arg = o_.arg(at[0])
            at[0] += 1
            return text(arg) if m.group(3) == 's' else m.group(0) % s32(arg)
        res = re.sub(r'%(0?)(\d*(?:\.\d+)?)([sdf])', spec, fmt).encode('latin-1')
        o_.write(o_.arg(0), res + b'\0')
        return len(res)
    o.stub_function(0x75f973, sprintf)
    o.u32(DETAILS_TEXT, 0x400)
    o.u32(DETAILS_TEXT + 4, 0)
    details_buf = o.alloc(0x400)
    o.u32(DETAILS_TEXT + 8, details_buf)
    for time_s, turn, freq, mission, vfx, vfx2, exc in (
            (12.345, 77, (1.0, 2.5, 0.25, 4.0), 'mc1_01.fit', 'wave', 'smoke', None),
            (0.0, 0, (0.0, 0.0, 0.0, 0.0), '', '', '', 'The game said this\n'),
            (123456.789, -5, (1e6, 3.14159, 100.5, 0.001), 'M' * 0x100, 'abc', 'defgh', 'x')):
        o.write(MISSION_APP, mission.encode() + b'\0')
        o.write(VFX, vfx.encode() + b'\0'.ljust(8 - len(vfx), b'\0'))
        o.write(VFX + 8, vfx2.encode() + b'\0')
        o.u32(TURN, turn & 0xffffffff)
        o.write(SCENARIO_TIME, struct.pack('<f', time_s))
        o.write(FREQUENCIES, struct.pack('<4f', *freq))
        ex_addr = b.cstr(exc) if exc is not None else 0
        o.u32(EXCEPTION_GAME_MSG, ex_addr)
        for room in (0x2000, 200, 40):
            fls = o.alloc(16)
            buf = o.alloc(room + 16)
            o.write(buf, b'\0')
            o.u32(fls, room)
            o.u32(fls + 4, 0)
            o.u32(fls + 8, buf)
            b.call(GAME, args=(fls,))
            same(f'GetGameDetails(room {room:#x}, {mission[:8]!r}, {exc!r})', text(buf),
                 get(p.probe_game_details, room, time_s, turn, (F32 * 4)(*freq), mission.encode(), vfx.encode(),
                     vfx2.encode(), exc.encode() if exc is not None else None))

    # GetFullErrorMessage (the port takes the notes the dialog's edit box held).
    notes_now = {}
    o.stub_function(GET_BUG_NOTES, lambda o_: notes_now['addr'])
    for message, notes in (('the report', None), ('the report\nwith lines', 'it crashed when I clicked'), ('', 'n'),
                           ('m' * 3000, 'z' * 700)):
        o.u32(ERROR_MESSAGE, b.cstr(message))
        notes_now['addr'] = b.cstr(notes) if notes is not None else 0
        orig = text(b.call(FULL_MESSAGE, args=(0,)) & 0xffffffff)
        same(f'GetFullErrorMessage({message[:12]!r}, {notes!r})', orig,
             get(p.probe_full_error_message, message.encode(), notes.encode() if notes is not None else None))

    # GetLineFromFile.
    os.chdir(folder)
    files = {
        'plain.txt': b'first\r\nsecond line\r\nthird\r\n',
        'tabs.txt': b'\tindented\twith tabs\r\n   spaces first\r\n\t \tmixed\r\n',
        'long.txt': b'a' * 0x300 + b'\r\nshort\r\n' + b'b' * 0xfb + b'\r\n' + b'c' * 0xfc + b'\r\n' + b'd' * 0xfd + b'\r\n',
        'nonl.txt': b'one\ntwo\nlast without newline',
        'empty.txt': b'',
        'blank.txt': b'\n\n\r\n  \n',
        'unix.txt': b'alpha\nbeta\ngamma\n',
    }
    for name, data in files.items():
        Path(name).write_bytes(data)
    opened = {}

    def create_file(o_):  # a real file by name; handle 0x100
        path = Path(text(o_.arg(0)))
        if not path.exists():
            return 0xffffffff
        opened['data'] = path.read_bytes()
        return 0x100
    o.stub_import(CREATE_FILE, create_file, 28)
    o.stub_import(GET_FILE_SIZE, lambda o_: len(opened['data']), 8)

    def read_file(o_):
        data = opened['data'][:o_.arg(2)]
        o_.write(o_.arg(1), data)
        o_.u32(o_.arg(3), len(data))
        return 1
    o.stub_import(READ_FILE, read_file, 20)
    for name in list(files) + ['missing.txt']:
        for line in (-1, 0, 1, 2, 3, 4, 5, 6, 7, 50):
            if name == 'empty.txt' and line > 1:
                continue
            path = b.cstr(name)
            orig = text(b.call(LINE_FROM_FILE, args=(path, line & 0xffffffff)) & 0xffffffff)
            same(f'GetLineFromFile({name}, {line})', orig, get(p.probe_line_from_file, name.encode(), line))

    os.chdir(folder.parent)
    shutil.rmtree(folder, ignore_errors=True)
    finish(True, f'ok: {runs} crash-report texts (DecNumber, Hex8Number, <<int, the three times, GetExceptionMessage, '
                 f'GetMapiError, GetProcessor, GetMachineDetails, GetGameDetails, GetFullErrorMessage, '
                 f'GetLineFromFile) the same as the original')


if __name__ == '__main__':
    main()
