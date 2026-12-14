"""Run functions from the original MCX.EXE in the Unicorn x86 emulator.

Only self-contained code works here: anything that calls Windows, DirectX or a file has no emulated system to call
into. That covers the logic the rebuild ports. The C runtime is linked into the exe (docs/exe.md), so its helpers
(_ftol, the math functions) run as they are, with no stand-in.

The exe is MechCommander Gold's MCX.EXE 2.99.7.2601, checked by its SHA-256. It is read from game/install/MCX.EXE
(or game/disc/MCX.EXE, the same file); MCG_EXE names another copy of it.

The x87 starts every run at 53-bit precision, rounding to nearest (control word 0x027f): what the exe's own runtime
sets at startup and nothing in the game changes (docs/testing.md, The FPU). MCG_X87=24 or 64 starts it at single
or extended precision instead, to see whether a result depends on it.

Adapted from the MechWarrior 3 rebuild's harness.
"""
import ctypes
import hashlib
import os
import struct
import sys
from fractions import Fraction
from pathlib import Path

from unicorn import UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32, Uc
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP,
                                UC_X86_REG_FP0, UC_X86_REG_FPCW, UC_X86_REG_FPSW, UC_X86_REG_FS, UC_X86_REG_GDTR,
                                UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES)

ROOT = Path(__file__).resolve().parents[2]
SHA256 = '5bf1fece0044874c9ec79dedafda889bf7e9f776ce54be66ea9dd386527044bb'
WHAT = 'MechCommander Gold MCX.EXE 2.99.7.2601'
PLACES = (ROOT / 'game' / 'install' / 'MCX.EXE', ROOT / 'game' / 'disc' / 'MCX.EXE')

STACK_TOP = 0x30000000
RETURN = 0x2fff0000  # a mapped address nothing executes; emulation stops there
HEAP = 0x10000000
STUBS = 0x2f000000   # one 16-byte slot per imported function we stand in for
CODE = 0x2f001000    # x86 written here for small routines and imports easier as machine code
TEB = 0x2e000000     # a thread block for fs:[0], the SEH chain MSVC code links into

# x87 control words: all exceptions masked, round to nearest; precision 24, 53 or 64 bits.
CW = {'24': 0x007f, '53': 0x027f, '64': 0x037f}


def exe_path():
    """MCG_EXE, else the first of PLACES that exists."""
    if os.environ.get('MCG_EXE'):
        return Path(os.environ['MCG_EXE'])
    for p in PLACES:
        if p.is_file():
            return p
    raise SystemExit(f'original.py: no MCX.EXE in game/install or game/disc (docs/game-files.md); MCG_EXE names one')


def load_probe():
    """The port's C interface (tests/probe.cpp): MCG_PROBE, else the build folder's mcgprobe library."""
    if os.environ.get('MCG_PROBE'):
        return ctypes.CDLL(os.environ['MCG_PROBE'])
    for name in ('libmcgprobe.dylib', 'libmcgprobe.so', 'mcgprobe.dll', 'Release/mcgprobe.dll', 'Debug/mcgprobe.dll'):
        p = ROOT / 'build' / name
        if p.is_file():
            return ctypes.CDLL(str(p))
    raise SystemExit('original.py: no mcgprobe library in build/ (cmake --build build); MCG_PROBE names one')


def x87_value(fp):
    """An x87 register as Unicorn gives it, (mantissa, sign and exponent), as an exact Fraction (or a float for
    the infinities and NaNs)."""
    mant, se = fp
    sign = -1 if se & 0x8000 else 1
    exp = se & 0x7fff
    if exp == 0x7fff:
        return float('nan') if mant & ((1 << 63) - 1) else sign * float('inf')
    if exp == 0:
        exp = 1  # denormal: no integer bit
    return sign * Fraction(mant) * Fraction(2) ** (exp - 16383 - 63)


class Original:
    def __init__(self, exe=None):
        self.exe = Path(exe) if exe else exe_path()
        data = self.exe.read_bytes()
        if hashlib.sha256(data).hexdigest() != SHA256:
            raise SystemExit(f'{self.exe} is not {WHAT}')
        pe = struct.unpack_from('<I', data, 0x3c)[0]
        count = struct.unpack_from('<H', data, pe + 6)[0]
        optsize = struct.unpack_from('<H', data, pe + 20)[0]
        self.image_base = struct.unpack_from('<I', data, pe + 24 + 28)[0]  # 0x00600000: no relocations, always there
        self.uc = Uc(UC_ARCH_X86, UC_MODE_32)
        end = 0
        sections = []
        for i in range(count):
            o = pe + 24 + optsize + i * 40
            vsize, va, rsize, raw = struct.unpack_from('<IIII', data, o + 8)
            sections.append((va, data[raw:raw + rsize]))
            end = max(end, va + max(vsize, rsize))
        size = (end + 0xfff) & ~0xfff
        self.uc.mem_map(self.image_base, size)
        self.uc.mem_write(self.image_base, data[:0x400])
        for va, body in sections:
            self.uc.mem_write(self.image_base + va, body)
        self.uc.mem_map(STACK_TOP - 0x100000, 0x100000)
        self.uc.mem_map(HEAP, 0x1000000)
        self.heap_next = HEAP
        self.uc.mem_map(STUBS, 0x1000)
        self.uc.mem_write(STUBS, b'\xc3' * 0x1000)
        self.stubs, self.stub_hooks, self.stub_when = {}, set(), {}
        self.uc.hook_add(UC_HOOK_CODE, self._stub_hit, begin=STUBS, end=STUBS + 0xfff)
        self.uc.mem_map(CODE, 0x1000)
        self.code_next = CODE
        self.uc.mem_map(TEB, 0x2000)
        self.u32(TEB, 0xffffffff)
        # A GDT with flat 32-bit data (1) and an FS segment based at TEB (2).
        gdt = TEB + 0x1000

        def seg(base, limit, access):
            return (limit & 0xffff) | ((base & 0xffffff) << 16) | (access << 40) | \
                (((limit >> 16) & 0xf) << 48) | (0xc << 52) | ((base >> 24) << 56)
        self.write(gdt + 8, struct.pack('<Q', seg(0, 0xfffff, 0x92)))
        self.write(gdt + 16, struct.pack('<Q', seg(TEB, 0x1, 0x92)))
        self.uc.reg_write(UC_X86_REG_GDTR, (0, gdt, 0x18 - 1, 0))
        for reg in (UC_X86_REG_SS, UC_X86_REG_DS, UC_X86_REG_ES):
            self.uc.reg_write(reg, 1 << 3)
        self.uc.reg_write(UC_X86_REG_FS, 2 << 3)
        x87 = os.environ.get('MCG_X87', '53')
        if x87 not in CW:
            raise SystemExit(f'MCG_X87={x87}: 24, 53 or 64')
        self.fpu_control(CW[x87])

    # Memory.
    def alloc(self, size):
        addr = self.heap_next
        self.heap_next += (size + 0xf) & ~0xf
        return addr

    def write(self, addr, data):
        self.uc.mem_write(addr, bytes(data))

    def read(self, addr, size):
        return bytes(self.uc.mem_read(addr, size))

    def u32(self, addr, value):
        self.uc.mem_write(addr, struct.pack('<I', value & 0xffffffff))

    def r32(self, addr):
        return struct.unpack('<I', self.read(addr, 4))[0]

    def floats(self, values):
        """Single-precision floats written to fresh memory; returns their address."""
        addr = self.alloc(4 * len(values))
        self.write(addr, struct.pack(f'<{len(values)}f', *values))
        return addr

    # The x87.
    def fpu_control(self, cw):
        """Loads the x87 control word with fldcw, as code would (0x027f the game's, 0x037f power-on)."""
        slot = self.alloc(4)
        self.u32(slot, cw)
        self.call(self.code(b'\xd9\x2d' + struct.pack('<I', slot) + b'\xc3'))

    @property
    def fpcw(self):
        return self.uc.reg_read(UC_X86_REG_FPCW)

    def st0(self):
        """ST(0), the x87 stack's top, where a function returns a float or double: an exact Fraction."""
        top = (self.uc.reg_read(UC_X86_REG_FPSW) >> 11) & 7
        # Unicorn's FP0..FP7 are the physical registers R0..R7; ST(0) is R[top].
        return x87_value(self.uc.reg_read(UC_X86_REG_FP0 + top))

    # Calls.
    def call(self, addr, ecx=0, edx=0, stack_args=(), count=50_000_000):
        """Call a function (cdecl, stdcall, thiscall with ecx, fastcall with ecx and edx); returns when it returns."""
        esp = STACK_TOP - 0x1000
        for arg in reversed(stack_args):
            esp -= 4
            self.u32(esp, arg)
        esp -= 4
        self.u32(esp, RETURN)
        self.uc.reg_write(UC_X86_REG_ESP, esp)
        self.uc.reg_write(UC_X86_REG_ECX, ecx & 0xffffffff)
        self.uc.reg_write(UC_X86_REG_EDX, edx & 0xffffffff)
        self.uc.emu_start(addr, RETURN, count=count)
        if self.uc.reg_read(UC_X86_REG_EIP) != RETURN:
            raise RuntimeError(f'{addr:#x} did not return within {count} instructions')
        return self.uc.reg_read(UC_X86_REG_EAX)

    def arg(self, n):
        """Stack argument n (0-based) of the function being entered (in a stub)."""
        esp = self.uc.reg_read(UC_X86_REG_ESP)
        return self.r32(esp + 4 + 4 * n)

    @property
    def ecx(self):
        return self.uc.reg_read(UC_X86_REG_ECX)

    @property
    def edx(self):
        return self.uc.reg_read(UC_X86_REG_EDX)

    # Stand-ins.
    def code(self, code):
        """Write a little x86 routine; returns its address."""
        addr = self.code_next
        self.write(addr, code)
        self.code_next += (len(code) + 0xf) & ~0xf
        return addr

    def stub_import(self, iat_slot, fn, pop_bytes=0):
        """Stand in for an imported Windows function: `iat_slot` is the import table address the exe calls
        through; `fn(self)` returns EAX; `pop_bytes` is what the callee pops (stdcall), 0 for cdecl."""
        addr = STUBS + 16 * len(self.stubs)
        self.stubs[addr] = (fn, pop_bytes)
        self.u32(iat_slot, addr)

    def stub_function(self, addr, fn, pop_bytes=0, when=None):
        """Stand in for one of the exe's own functions: runs `fn(self)` on entry and returns EAX from it. With
        `when`, only for the calls `when(self)` answers true; the rest run the original's."""
        # (one hook per address, however often it is stood in for: two would both return)
        if addr not in self.stub_hooks:
            self.stub_hooks.add(addr)
            self.uc.hook_add(UC_HOOK_CODE, self._stub_hit, begin=addr, end=addr)
        self.stubs[addr] = (fn, pop_bytes)
        self.stub_when[addr] = when

    def _stub_hit(self, uc, address, size, user_data):
        if address not in self.stubs:
            return
        when = self.stub_when.get(address)
        if when is not None and not when(self):
            return
        fn, pop_bytes = self.stubs[address]
        eax = fn(self)
        esp = uc.reg_read(UC_X86_REG_ESP)
        ret = self.r32(esp)
        uc.reg_write(UC_X86_REG_EAX, (eax or 0) & 0xffffffff)
        uc.reg_write(UC_X86_REG_ESP, esp + 4 + pop_bytes)
        uc.reg_write(UC_X86_REG_EIP, ret)


GAME_DIFFICULTY, PLAYER_WEAPONS, ENEMY_WEAPONS = 0x007a5510, 0x00808c90, 0x00808fc8


def difficulty(o, probe, level, player, enemy):
    """GameDifficulty and the weapons' percentages for it (applyDifficultyWeapon's, 0x0072fd00, docs/scenario.md) on
    both sides: level, the player's side's pair, the enemy's."""
    o.u32(GAME_DIFFICULTY, level & 0xffffffff)
    o.write(PLAYER_WEAPONS, struct.pack('<2i', *player))
    o.write(ENEMY_WEAPONS, struct.pack('<2i', *enemy))
    probe.probe_difficulty.argtypes = [ctypes.c_int32, ctypes.POINTER(ctypes.c_int32), ctypes.POINTER(ctypes.c_int32)]
    probe.probe_difficulty(level, (ctypes.c_int32 * 2)(*player), (ctypes.c_int32 * 2)(*enemy))


def child(script, args):
    """A command and environment running `script` with `args` in a process of its own, under asan_python.py's set-up when
    this one runs under it (the interpreter with ASan's runtime and the environment's packages)."""
    cmd = [sys.executable, '-I', script] + list(args)
    site = os.environ.get('MCG_SITE_PACKAGES')
    if site:
        cmd = [os.environ.get('MCG_ASAN_PYTHON', sys.executable), '-I', '-c', 'import runpy, sys; sys.path.insert(0, {!r}); '
               'sys.argv = {!r}; runpy.run_path({!r}, run_name="__main__")'.format(site, [script] + list(args), script)]
    env = dict(os.environ)
    if 'MCG_ASAN_RUNTIME' in os.environ:
        env['DYLD_INSERT_LIBRARIES'] = os.environ['MCG_ASAN_RUNTIME']
    return cmd, env


def finish(ok, line):
    """Print the result line and leave: exit 0 when it matched, 1 when it didn't. os._exit, past ctypes' and
    Unicorn's teardown; on Windows TerminateProcess, since os._exit there still detaches the probe DLL and runs its
    static destructors (docs/testing.md)."""
    print(line)
    sys.stdout.flush()
    sys.stderr.flush()
    if os.name == 'nt':
        from ctypes import wintypes
        k = ctypes.WinDLL('kernel32')
        k.GetCurrentProcess.restype = wintypes.HANDLE
        k.TerminateProcess.argtypes = (wintypes.HANDLE, wintypes.UINT)
        k.TerminateProcess(k.GetCurrentProcess(), 0 if ok else 1)
    os._exit(0 if ok else 1)
