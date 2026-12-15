"""ABL's interpreter on hand-written scripts, against the original x86: the built-ins and statements the disc's
scripts reach rarely or never, the ways a run stops (runtime errors, fatal, assert, a key the dispatcher doesn't
know), a module's and a function's parameters, the static setters, findSymbol, and a network game's messages.
docs/abl.md, "Running a module".

    .venv/bin/python tests/differential/test_abl_run_cases.py

Each case is compiled in a session of its own (as test_abl_run.py, no libraries), then its steps run on both sides
with everything compared after each: the result, the module's return value, the stand-ins' calls, every ABL
global, the module instances and the heaps. Each case names how its last step ends (None for a clean run, or text
the stop must hold), so a script that misses its path fails too.
"""
import ctypes
import os
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from test_abl import I32, SIZES, STOPS, U32, Fail, s32  # noqa: E402
from test_abl_run import ABLMODULE_DESTROY, MPLAYER, AblRun  # noqa: E402
from packfiles import FIT_CLOSE, FIT_CTOR, FIT_OPEN  # noqa: E402

ABLI_CREATE_PARAM_LIST, ABLI_SET_INTEGER_PARAM, ABLI_SET_REAL_PARAM = 0x00624c80, 0x00624ce0, 0x00624d00
ABLI_GET_MODULE = 0x00624d40
ABLMODULE_GET_SOURCE_FILE = 0x00622bd0
ABLMODULE_FIND_SYMBOL = 0x00622910
ABLMODULE_SET_STATIC = [0x00622a50, 0x00622ac0, 0x00622b30, 0x00622b80]  # integer, real, integer array, real array
MW_LOAD_BRAIN = 0x006ab200  # MechWarrior::loadBrainParameters (MC1-104)
MW_CHECK_ALARMS, CUR_ALARM = 0x006a7460, 0x007d86b8  # MechWarrior::checkAlarms (MC1-104), Warrior.obj's CurAlarm
ALARM_FNS, ALARMS, ALARM_SIZE, MW_SIZE = 0x38c, 0xa84, 0x2c, 0x1e5c  # the pilot's alarm functions and records
BRAIN_RUN = 0x404  # the pilot's plain data from +0x068 to +0x46c: its brain at +0x388, the cells from +0x2c0
NAN_BITS = 0x7fc00000  # a quiet NaN's bits, as an integer the scripts pass where a real is read raw

HEAD = 'module Cases : integer;\n'
VARS = ('const\n    NANBITS = 2143289344;\n    ONEHALF = 1069547520;\n'
        'type\n    triple = integer[3];\n'
        'var\n    integer x;\n    integer y;\n    integer i;\n    real r;\n    real n;\n    boolean b;\n'
        '    char c;\n    char[80] s;\n    real[3] p;\n    real[3] q;\n    triple a;\n'
        '    static integer runs;\n    static real sr;\n    static integer[4] sa;\n    static real[2] sra;\n'
        '    eternal integer e;\n')
FUNCTIONS = ('function init;\n    code\n        e = 40;\nendfunction;\n'
             'function twice (integer v) : integer;\n    code\n        return(v * 2);\nendfunction;\n'
             'function bump (@integer v);\n    code\n        v = v + 1;\nendfunction;\n'
             'function half (real v) : real;\n    code\n        return(v / 2);\nendfunction;\n'
             # (never called: an array returned is copied over the frame's header, docs/abl.md)
             'function three : triple;\n    var\n        triple t;\n    code\n        t[0] = 1;\n'
             '        t[1] = 2;\n        t[2] = 3;\n        return(t);\nendfunction;\n'
             'function onalarm (integer v, real w) : integer;\n    code\n        runs = runs + v;\n'
             '        sr = sr + w;\n        return(v + 1);\nendfunction;\n')

# Alarm functions for checkAlarms' case: each folds its own number into runs, so the order they ran in shows.
ALARM_FUNCTIONS = ''.join(f'function alarm{k};\n    code\n        runs = runs * {k + 2} + {k};\n'
                          f'        sr = sr + {k}.5;\nendfunction;\n' for k in range(3))


def brain_fit(index, cells=(), statics=(), counts=None):
    """A brain parameters file (Scenario::init's): block Warrior<index> with its counts (counts: (NumCells,
    NumStaticVars) in their place, None for a missing line), then each cell (Cell, MemType, Value: None leaves the
    Value out) and each static (type, Name, Value or an array's values; an array's NumValues given as a third item
    when it differs) in blocks of their own."""
    def num(v):
        return repr(v) if isinstance(v, float) else str(v)
    n_cells, n_statics = counts if counts else (len(cells), len(statics))
    lines = ['FITini', '', f'[Warrior{index}]']
    lines += [f'l NumCells={n_cells}'] if n_cells is not None else []
    lines += [f'l NumStaticVars={n_statics}'] if n_statics is not None else []
    for i, (cell, mem_type, value) in enumerate(cells):
        lines += ['', f'[Warrior{index}Cell{i}]', f'l Cell={cell}', f'l MemType={mem_type}']
        if value is not None:
            lines.append(f'{"f" if isinstance(value, float) else "l"} Value={num(value)}')
    for i, static in enumerate(statics):
        kind, name, value = static[:3]
        lines += ['', f'[Warrior{index}Static{i}]', f'l type={kind}', f'st Name="{name}"']
        if isinstance(value, list):
            n = static[3] if len(static) > 3 else len(value)
            lines += [f'l NumValues={n}', f'{"f" if kind == 3 else "l"}[{len(value)}] Values=' +
                      ','.join(num(v) for v in value)]
        elif value is not None:
            lines.append(f'{"f" if isinstance(value, float) else "l"} Value={num(value)}')
    return '\r\n'.join(lines + ['FITend', ''])


BRAIN_STATICS = [(0, 'runs', 12), (1, 'sr', 0.75), (2, 'sa', [1, -2, 3, 40000]), (3, 'SRA', [0.5, 1.5]),
                 (0, 'nothere', 1), (1, 'runs', 3.0), (2, 'x', [5]), (0, 'sr', 9)]


def module(body, decls=VARS + FUNCTIONS, head=HEAD):
    # (assert and print are compiled only after these, docs/abl.md)
    return '#assert_on\n#print_on\n' + head + decls + 'code\n' + body + 'endmodule.\n'


BUILTINS = '''    runs = runs + 1;
    e = e + 1;
    s = "n:";
    concat(s, runs);
    concat(s, "k");
    concat(s, 1.25);
    concat(s, -0.00005);
    concat(s, " end");
    print(s);
    r = abs(-2.5);
    x = round(2.5);
    x = round(-2.5);
    r = sqrt(16);
    r = sqrt(2.0);
    x = trunc(-3.7);
    x = trunc(9);
    for i = 0 to 4 do
        a[i mod 3] = random(10);
    endfor;
    x = getmodulehandle;
    r = gettime;
    r = gettimeleft;
    for i = -1 to 5 do
        x = getwarriorstatus(i);
    endfor;
    x = setordermode(1);
    x = ordertest(7);
    x = playsmacker(2);
    for i = 0 to 5 do
        r = checktimer(i * 37);
    endfor;
    x = getterrainobjectpartid(10, 20);
    x = getvehiclepartid(1, 2);
    setglobalvalue(3, runs);
    setglobalvalue(60, 1);
    setglobalvalue(-1, 1);
    r = getglobalvalue(3);
    r = getglobalvalue(50);
    r = getglobalvalue(-1);
    setglobalvalue(5, 2.5);
    r = getglobalvalue(5);
    setglobalvalue(6, NANBITS);
    p[0] = 1.5;
    p[1] = 2.5;
    getrelativepositiontopoint(p, 30.0, 10.0, 7, q);
    r = 1000000.0;
    r = r * r * r * r * r * r * r;
    n = r - r;
    concat(s, r);
    concat(s, n);
    print(r);
    print(n);
    print(-0.00005);
    print(runs);
    print("z");
    getrelativepositiontopoint(p, n, -2.0, 258, q);
    // each comparison a bit of y, kept in s: the heap is compared after the run, not each b
    y = 0;
    if (n < 1.0) then
        y = y + 1;
    endif;
    if (n <= 1.0) then
        y = y + 2;
    endif;
    if (n == n) then
        y = y + 4;
    endif;
    if (n > 0.0) then
        y = y + 8;
    endif;
    if (n >= 0.0) then
        y = y + 16;
    endif;
    if (n <> n) then
        y = y + 32;
    endif;
    concat(s, y);
    y = 0;
    if (3 < 3) then
        y = y + 1;
    endif;
    if (3 <= 3) then
        y = y + 2;
    endif;
    if (2 < 3) then
        y = y + 4;
    endif;
    if (3 > 3) then
        y = y + 8;
    endif;
    if (3 >= 3) then
        y = y + 16;
    endif;
    if (3 <> 3) then
        y = y + 32;
    endif;
    if (3 == 3) then
        y = y + 64;
    endif;
    if (4 > 3) then
        y = y + 128;
    endif;
    concat(s, y);
    y = 0;
    if (1.5 < 1.5) then
        y = y + 1;
    endif;
    if (1.5 <= 1.5) then
        y = y + 2;
    endif;
    if (1.0 < 1.5) then
        y = y + 4;
    endif;
    if (1.5 > 1.5) then
        y = y + 8;
    endif;
    if (1.5 >= 1.5) then
        y = y + 16;
    endif;
    if (1.5 <> 1.5) then
        y = y + 32;
    endif;
    if (1.5 == 1.5) then
        y = y + 64;
    endif;
    if (2 > 1.5) then
        y = y + 128;
    endif;
    concat(s, y);
    r = abs(n);
    concat(s, r);
    print(s);
    x = round(n);
    x = trunc(n);
    sendmessage(5, runs);
    x = getmessage(y);
    b = isserver;
    c = "g";
    y = 0;
    if (c < "h") then
        y = y + 1;
    endif;
    if (c > "h") then
        y = y + 2;
    endif;
    if (c <= "g") then
        y = y + 4;
    endif;
    if (c >= "h") then
        y = y + 8;
    endif;
    if (c == "g") then
        y = y + 16;
    endif;
    if (c <> "g") then
        y = y + 32;
    endif;
    if ("h" > c) then
        y = y + 64;
    endif;
    concat(s, y);
    x = 7 / 0;
    x = 7 mod 0;
    x = -7 / 2;
    x = -7 mod 2;
    r = 1.0 / 0.0;
    r = n / 2.0;
    r = half(5);
    x = 0;
    for i = 1 to 3 do
        x = x * 10 + i;
    endfor;
    for i = 3 to 1 do
        x = 0;
    endfor;
    while (x > 100) do
        x = x / 3;
    endwhile;
    repeat
        x = x + 7;
    until (x > 200);
    switch (runs mod 3)
        case 0:
            x = twice(x);
        endcase;
        case 1, 2:
            bump(x);
        endcase;
    endswitch;
    if (b) then
        x = x + 1;
    else
        if (x > 5) then
            x = x + 2;
        else
            x = x + 3;
        endif;
    endif;
    return(x + a[2] + e);
'''

# MC1-395: a return from inside each statement that loops or branches (its ExitWithReturn leaves the statement), a
# switch on a char and on an enumeration with a label that matches and one that doesn't, a for loop over a char, and
# the loop limit on a repeat.
RETURNS = (
    'function infor (integer v) : integer;\n    var\n        integer k;\n    code\n'
    '        for k = 1 to 5 do\n            if (k == v) then\n                return(k * 10);\n            endif;\n'
    '        endfor;\n        return(0);\nendfunction;\n'
    'function inwhile (integer v) : integer;\n    var\n        integer k;\n    code\n'
    '        k = 0;\n        while (k < 9) do\n            k = k + 1;\n            if (k == v) then\n'
    '                return(k * 11);\n            endif;\n        endwhile;\n        return(1);\nendfunction;\n'
    'function inrepeat (integer v) : integer;\n    var\n        integer k;\n    code\n'
    '        k = 0;\n        repeat\n            k = k + 1;\n            if (k == v) then\n'
    '                return(k * 12);\n            endif;\n        until (k > 6);\n        return(2);\nendfunction;\n'
    'function inswitch (integer v) : integer;\n    code\n'
    '        switch (v)\n            case 1:\n                return(100);\n            endcase;\n'
    '            case 2, 3:\n                v = v + 5;\n            endcase;\n        endswitch;\n'
    '        return(v);\nendfunction;\n'
    'function inif (integer v) : integer;\n    code\n'
    '        if (v == 1) then\n            return(5);\n        else\n            if (v == 2) then\n'
    '                return(6);\n            else\n                v = v + 1;\n            endif;\n'
    '        endif;\n        return(v);\nendfunction;\n'
    'function onchar (char ch) : integer;\n    code\n'
    '        switch (ch)\n            case LA:\n                return(1);\n            endcase;\n'
    '            case LB, LC:\n                return(2);\n            endcase;\n        endswitch;\n'
    '        return(0);\nendfunction;\n'
    'function onenum (color v) : integer;\n    code\n'
    '        switch (v)\n            case red:\n                return(1);\n            endcase;\n'
    '            case blue:\n                return(3);\n            endcase;\n        endswitch;\n'
    '        return(0);\nendfunction;\n')
RETURNS_BODY = (
    '    x = 0;\n    for i = 0 to 7 do\n        x = x + infor(i) + inwhile(i) + inrepeat(i) + inswitch(i) + inif(i);\n'
    '    endfor;\n    c = "a";\n    x = x + onchar(c);\n    c = "c";\n    x = x + onchar(c);\n    c = "z";\n'
    '    x = x + onchar(c);\n    k = red;\n    x = x + onenum(k);\n    k = green;\n    x = x + onenum(k);\n'
    '    k = blue;\n    x = x + onenum(k);\n   '
    '    return(x);\n')
RETURNS_DECLS = ('const\n    LA = "a";\n    LB = "b";\n    LC = "c";\n    NANBITS = 2143289344;\n    ONEHALF = 1069547520;\ntype\n    triple = integer[3];\n'
                 '    color = (red, green, blue);\nvar\n    integer x;\n    integer y;\n    integer i;\n    real r;\n'
                 '    color k;\n    char c;\n    static integer runs;\n') + RETURNS

# MC1-395: arrays in every position (a local, a value parameter copied onto the stack heap, a reference parameter,
# one or two subscripts, a static or eternal array), a constant of each kind in an expression, an index out of
# range at each end, and a function entered from a function (a frame's static link).
ARRAY_DECLS = ('const\n    LETTER = "q";\n    WORD = "hi";\n    BIG = 70000;\n    HALF = 2.5;\n'
               'type\n    triple = integer[3];\n    grid = real[2,3];\n    color = (red, green, blue);\n'
               'var\n    integer x;\n    integer i;\n    real r;\n    char c;\n    char[8] s;\n    triple a;\n    grid g;\n'
               '    color k;\n    static triple st;\n    static grid sg;\n    eternal triple et;\n'
               'function sum3 (triple t) : integer;\n    var\n        triple local;\n        integer j;\n    code\n'
               '        for j = 0 to 2 do\n            local[j] = t[j] * 2;\n        endfor;\n'
               '        t[0] = 99;\n        return(local[0] + local[1] + local[2]);\nendfunction;\n'
               'function fill (@triple t, integer v);\n    var\n        integer j;\n    code\n'
               '        for j = 0 to 2 do\n            t[j] = v + j;\n        endfor;\nendfunction;\n'
               'function inner (integer v) : integer;\n    var\n        triple m;\n    code\n'
               '        fill(m, v);\n        return(sum3(m));\nendfunction;\n'
               'function outer (integer v) : integer;\n    code\n        return(inner(v) + inner(v + 1));\nendfunction;\n'
               'function tail (real v, char ch, color q) : real;\n    code\n'
               '        if (q == blue) then\n            return(v);\n        endif;\n        return(v * 2);\nendfunction;\n')
ARRAY_BODY = (
    '    fill(a, 3);\n    x = sum3(a) + a[0];\n    fill(st, 10);\n    fill(et, 20);\n    x = x + st[1] + et[2];\n'
    '    g[1,2] = 4.5;\n    g[0][1] = 1.5;\n    sg[1,0] = g[1][2] + g[0,1];\n    r = sg[1,0] + HALF;\n'
    '    c = LETTER;\n    s = WORD;\n    x = x + BIG + outer(2);\n    k = blue;\n    r = r + tail(1.5, "w", k);\n'
    '    k = green;\n    r = r + tail(1.5, c, k);\n    x = x + trunc(r);\n')

# MC1-395: every operator on every pair of operand types the compiler lets through (an integer or a real on each
# side, an enumeration, a char, a char array), the unary signs, and the divisors that make the original's cases
# (0 and -1).
def operators():
    lines = ['    n = 1000000.0;\n    n = n * n * n * n * n * n * n;\n    n = n - n;\n', '    y = 0;\n    z = 0;\n']
    operands = ['x', 'r', '3', '2.5', '0 - x', 'n']
    bit = 0
    for left in operands:
        for right in operands:
            for op in ('*', '/', '+', '-'):
                lines.append(f'    r2 = {left} {op} {right};\n' if ('.' in left + right or 'r' in (left, right) or 'n' in
                                                                       (left, right)) else f'    y = {left} {op} {right};\n')
    for left in ('x', 'r', '3', '2.5', 'n'):
        for right in ('x', 'r', '3', '2.5', 'n'):
            for op in ('<', '>', '==', '<=', '>=', '<>'):
                lines.append(f'    if ({left} {op} {right}) then\n        z = z + {1 << (bit % 20)};\n    endif;\n')
                bit += 1
    for op in ('<', '>', '==', '<=', '>=', '<>'):
        lines.append(f'    if (k {op} blue) then\n        z = z + 1;\n    endif;\n')
        lines.append(f'    if (c {op} "m") then\n        z = z + 2;\n    endif;\n')
        lines.append(f'    if (s {op} t) then\n        z = z + 4;\n    endif;\n')
    for k, (left, op, right) in enumerate([('x == 1', 'and', 'r > 1.0'), ('x == 0', 'and', 'r > 1.0'), ('x == 1', 'and', 'r > 9.0'),
                                           ('x == 0', 'and', 'r > 9.0'), ('x == 1', 'or', 'r > 9.0'),
                                           ('x == 0', 'or', 'r > 9.0'), ('x == 0', 'or', 'r > 1.0')]):
        lines.append(f'    b = ({left}) {op} ({right});\n    if (b) then\n        z = z + {1 << (20 + k)};\n    endif;\n')
    lines.append('    y = x / (0 - 1);\n    y = x mod (0 - 1);\n    y = x / 0;\n    y = x mod 0;\n    y = 0 - x;\n'
                 '    y = +x;\n    r2 = -r;\n    r2 = +r;\n    r2 = -n;\n    r2 = r / 0.0;\n    r2 = r / n;\n    y = x * x;\n'
                 '    y = 2000000000;\n    y = y * 3;\n    y = y + y;\n    y = 0 - y - y;\n')
    return ''.join(lines)


OPERATOR_DECLS = ('type\n    color = (red, green, blue);\nvar\n    integer x;\n    integer y;\n    integer z;\n    real r;\n'
                  '    real r2;\n    real n;\n    boolean b;\n    char c;\n    char[4] s;\n    char[4] t;\n    color k;\n')

# MC1-395: a library (ABLi_loadLibrary) and calls into it: a function of its own (a frame whose static link is
# nothing), one that calls back into the module's own library, and its static variable and its eternal one.
LIB_TEXT = ('library Util;\nvar\n    integer v;\n    static integer count;\n    static integer[3] hist;\n'
            'function bumpit (integer by) : integer;\n    var\n        integer here;\n    code\n'
            '        here = by * 2;\n        count = count + here;\n        hist[by mod 3] = count;\n'
            '        return(count + hist[0]);\nendfunction;\n'
            'function again (integer by) : integer;\n    code\n        return(bumpit(by) + bumpit(by + 1));\nendfunction;\n'
            'function init;\n    code\n        count = 100;\nendfunction;\n'
            'code\nendlibrary.\n')
LIBS = {'library_calls': [('util.abx', LIB_TEXT)]}
LIB_BODY = ('    x = util.bumpit(2);\n    x = x + util.again(3);\n    x = x + util.count + util.hist[1];\n'
            '    runs = runs + x;\n    return(runs);\n')

CASES = [
    # (name, source, steps, how the last step ends). Steps: ('run', params), ('child', function, params,
    # function params), ('static', which, name, values), ('symbol', name, function or '', searchLibraries),
    # ('server', on), ('state', time, limit, warriors, tick). params: a list of ints and floats (None: no list).
    ('builtins', module(BUILTINS),
     [('state', 12.5, 600, 3, 101000), ('run', None), ('state', 650.0, 600, 2, 104000), ('run', None),
      ('state', 0.0, -1, 0, 0), ('run', None),
      ('server', True), ('run', None), ('run', None), ('child', 'onalarm', None, [4, 0.5])], None),
    ('child_first_init', module('    x = 1;\n    return(e);\n'), [('child', 'twice', None, [3]), ('run', None)], None),
    ('child_init_itself', module('    x = 1;\n    return(e);\n'), [('child', 'init', None, None), ('run', None)], None),
    ('statics', module('    runs = runs + sa[1] + trunc(sr + sra[1]);\n    return(runs);\n'),
     [('static', 0, 'Runs', [7]), ('static', 1, 'sr', [2.5]), ('static', 0, 'sr', [1]), ('static', 1, 'runs', [1.0]),
      ('static', 0, 'x', [1]), ('static', 0, 'nothere', [1]), ('static', 1, 'r', [1.0]), ('static', 1, 'nothere', [1.0]),
      ('static', 1, 'sr', [3.5]), ('static', 2, 'SA', [1, 2, 3, 4]),
      ('static', 3, 'sra', [0.25, 8.5]), ('static', 2, 'x', [5]), ('static', 3, 'nothere', [1.0]),
      ('symbol', 'runs', 'twice', 0), ('symbol', 'nothere', 'twice', 1), ('symbol', 'TWICE', '', 0), ('symbol', 'V', 'twice', 0), ('symbol', 'v', '', 1), ('symbol', 'nothere', '', 1),
      ('run', None), ('run', None)], None),
    # MechWarrior::loadBrainParameters (MC1-104), the module the pilot's brain: its cells (+0x2c0 on, past the 50
    # onto the pilot's other fields while inside its plain data) and the statics (a name it lacks, the wrong type,
    # not static: each set answers no and goes on), then the module run on them. Then each way it stops: no block,
    # a count missing, a cell's or a static's kind it doesn't know (0x29a, 0x29b), a Value missing, an array longer
    # than its NumValues; what came before kept. Cells and arrays past the original's memory, and NumValues past the
    # line's count (the rest the original's stack's old bytes): test_warrior_bounds.
    ('brain_parameters', module('    runs = runs + sa[1] + trunc(sr + sra[1]);\n    return(runs);\n'),
     [('brain', brain_fit(0, [(0, 0, 7), (5, 1, 2.5), (49, 0, -3), (60, 1, 1.25), (-100, 0, 9), (106, 0, 11),
                              (1, 1, -0.0), (2, 0, 1000000)], BRAIN_STATICS), 0, True),
      ('run', None),
      ('brain', brain_fit(12, [(3, 1, 3.75)], [(0, 'runs', -5)]), 12, True), ('run', None),
      ('brain', brain_fit(-1, [], [(1, 'sr', 6.5)]), -1, True), ('run', None),
      ('brain', brain_fit(0, [(0, 0, 1)]), 2, True),
      ('brain', brain_fit(0, [(0, 0, 1)], counts=(1, None)), 0, True),
      ('brain', brain_fit(0, [(0, 0, 1)], counts=(None, 0)), 0, True),
      ('brain', brain_fit(0, [(4, 0, 8), (5, 2, 9), (6, 0, 10)]), 0, True),
      ('brain', brain_fit(0, [(7, 0, None)]), 0, True),
      ('brain', brain_fit(0, [(7, 0, 3)], counts=(2, 0)), 0, True),
      ('brain', brain_fit(0, [], [(0, 'runs', 4), (4, 'sr', 1.0), (0, 'runs', 6)]), 0, True),
      ('brain', brain_fit(0, [], [(0, 'runs', 8), (1, 'sr', None)]), 0, True),
      ('brain', brain_fit(0, [], [(2, 'sa', [9, 8, 7, 6], 3)]), 0, True),
      ('brain', brain_fit(0, [], [(3, 'sra', [2.0, 4.0, 8.0], 2)]), 0, True),
      ('brain', brain_fit(0, [], [(2, 'sa', [5, 6], 0)]), 0, True),
      # The cell's address wraps in 32 bits as the original's [pilot + 4*Cell + 0x2c0]: 0x40000003 is cell 3,
      # -0x3ffffffb cell 5, 0x7fffffff cell -1; 0x4000006b wraps to +0x46c, past the plain data (not stored).
      ('brain', brain_fit(0, [(0x40000003, 0, 77), (-0x3ffffffb, 1, 6.25), (0x7fffffff, 0, 13),
                              (0x4000006b, 0, 21)]), 0, True),
      # NumValues below 0: the reader takes it unsigned (any line fits), the set answers no for a name the module
      # lacks or one not static before its copy, and the statics after are set.
      ('brain', brain_fit(0, [], [(2, 'nothere', [1, 2], -1), (3, 'nothere', [1.5], -7), (2, 'x', [4], -2),
                                  (3, 'r', [0.5, 2.0], -3), (0, 'runs', 31), (1, 'sr', 0.25)]), 0, True),
      # Cell 50 is the brain itself: a cell naming a second instance of the module first, the statics after go to it
      # (the original reads +0x388 again for each).
      ('second', 'Pilot2'),
      ('brain', brain_fit(0, [(50, 0, 'SECOND')], [(0, 'runs', 77), (2, 'sa', [3, 1, 4, 1]), (1, 'sr', 2.5)]), 0,
       True),
      ('run', None)], None),
    # MechWarrior::checkAlarms (MC1-104) on a pilot whose brain is the module, with real alarm functions: each alarm
    # set off (its count) runs its handler, then its function (when it has one, CurAlarm its number, unless a
    # network game's client), and its count is cleared. The handlers chosen need no world (2, 4, 5, 11, 13, 16 do
    # nothing; 1, 14, 15 nothing with these causes, status and order). Steps: (alarms, {alarm: function},
    # {alarm: count}, network: 0 none, 1 server, 2 client, CurAlarm before).
    ('check_alarms', module('    return(runs);\n', decls=VARS + FUNCTIONS + ALARM_FUNCTIONS),
     [('alarms', {2: 'alarm0', 5: 'alarm1', 16: 'alarm2', 11: 'alarm0', 4: 'alarm2'},
       {2: 1, 5: 3, 11: 1, 16: 2, 13: 1, 1: 1}, 0, 99),
      ('run', None),
      ('alarms', {14: 'alarm1', 15: 'alarm0', 0: 'alarm2'}, {14: 255, 15: 1, 1: 4}, 1, 7),
      ('alarms', {2: 'alarm2', 5: 'alarm1'}, {2: 1, 5: 1}, 2, 7),
      ('alarms', {}, {1: 1, 14: 1, 15: 1, 2: 2}, 0, 3),
      ('alarms', {13: 'alarm0', 4: 'alarm1', 5: 'alarm2', 16: 'alarm0'}, {16: 9, 4: 1, 13: 0x80, 5: 1}, 0, -1),
      ('run', None)], None),
    # No brain: it says so (Fatal) before anything else.
    ('brain_parameters_no_brain', module('    x = 1;\n'),
     [('brain', brain_fit(0, [(0, 0, 7)], [(0, 'runs', 12)]), 0, False)], 'NULL brain'),
    ('module_params', module('    return(k + trunc(m) + j + trunc(l));\n',
                             head='module Cases (integer k, real m, @integer j, @real l) : integer;\n'),
     [('run', [5, 2.5, 7, 1.5]), ('run', [5, 3, 7, 1.0]), ('run', [5, 2.5, 7, 1.5]), ('run', [2.5, 1, 1, 1.0]),
      ('child', 'twice', [5, 2.5, 7, 1.5], [21]), ('child', 'twice', [5, 3, 7, 1.0], [4]),
      ('child', 'twice', [2.5, 1, 1, 1.0], [3])], None),
    ('module_params_unset', module('    return(trunc(m) + k);\n', head='module Cases (real m, integer k) : integer;\n'),
     [('run', [None, 5]), ('run', [3, 5]), ('run', [2.5, None]), ('child', 'twice', [None, 7], [4])], None),
    ('module_params_mismatch', module('    return(k);\n', head='module Cases (integer k) : integer;\n'),
     [('run', [2.5]), ('run', [4]), ('child', 'twice', [2.5], [4])], None),
    ('module_params_other_types', module('    return(k);\n', head='module Cases (boolean flag, integer k) : integer;\n'),
     [('run', [1, 7]), ('run', [7]), ('child', 'twice', [1, 7], [4])], None),
    ('module_params_reference_char', module('    return(1);\n', head='module Cases (@char ch, integer k) : integer;\n'),
     [('run', [1, 7]), ('child', 'twice', [1, 7], [4])], None),
    ('module_params_reference_integer', module('    j = j + 1;\n    return(j);\n', head='module Cases (@integer j, @real l) : integer;\n'),
     [('run', [1, 7]), ('run', [2.5, 7.5]), ('child', 'twice', [2.5, 7.5], [4])], None),
    # A function reading and writing the module's own variables walks the static link; a module with no init
    # function entered through a child first finds none.
    ('outer_variables', module('    x = 3;\n    return(peek(1) + poke(2));\n',
                               decls=VARS + 'function peek (integer v) : integer;\n    code\n        return(x + v);\nendfunction;\n'
                               'function poke (integer v) : integer;\n    code\n        x = x + v;\n        i = x;\n        return(i);\nendfunction;\n'),
     [('run', None), ('run', None)], None),
    ('child_first_no_init', module('    x = 1;\n', decls=VARS + 'function twice (integer v) : integer;\n    code\n        return(v * 2);\nendfunction;\n'),
     [('child', 'twice', None, [3]), ('run', None)], None),
    ('function_params', module('    x = 1;\n'),
     [('run', [3]), ('run', None), ('child', 'onalarm', [1], [3, 1.5]), ('child', 'onalarm', None, [2, 2]),
      ('child', 'twice', None, [21]), ('child', 'onalarm', None, [1.5, 2.0])], None),
    ('enum_loop_and_constants', module('    x = 0;\n    k = blue;\n    for k = red to blue do\n'
                                       '        x = x * 10 + 1;\n    endfor;\n    if (k == green) then\n        x = x + 5;\n    endif;\n    c = LETTER;\n'
                                       '    s = "w:";\n    concat(s, WORD);\n    print(s);\n    return(x);\n',
                                       decls='const\n    LETTER = "q";\n    WORD = "hello";\n' +
                                       VARS[6:].replace('type\n', 'type\n    color = (red, green, blue);\n')
                                       .replace('var\n', 'var\n    color k;\n') + FUNCTIONS),
     [('run', None), ('run', None)], None),
    ('returns_and_labels', module(RETURNS_BODY, decls=RETURNS_DECLS), [('run', None), ('run', None)], None),
    ('loop_limit_repeat', module('    setmaxloops(4);\n    x = 0;\n    repeat\n        x = x + 1;\n    until (x > 9);\n'),
     [('run', None)], '(type 1)'),
    ('arrays_and_frames', module(ARRAY_BODY + '    return(x);\n', decls=ARRAY_DECLS), [('run', None), ('run', None)], None),
    # findFunction without the library search (0x006229f1); a module with no static variables (0x00622351)
    ('find_without_libraries', module('    x = 1;\n'),
     [('find', 'nothere', 0), ('find', 'nothere', 1), ('find', 'twice', 0), ('run', None)], None),
    # ABLModule::destroy as the game calls it on a brain's module: the instance found in the registry, found after another, gone, none left
    ('destroy_instances', module('    x = 1;\n'),
     [('run', None), ('second', 'Pilot2'), ('destroy', 'first'), ('destroy', 'first'), ('destroy', 'second'), ('destroy', 'second')], None),
    # an array parameter too big to copy (0x00637a7f); a parameter list too big to allocate (0x00624ca4)
    ('array_param_too_big', module('    x = f(a);\n', decls='type\n    big = integer[75000];\nvar\n    big a;\n    integer x;\n'
                                   'function f (big t) : integer;\n    code\n        return(t[0]);\nendfunction;\n'),
     [('run', None)], 'actual array param'),
    ('param_list_too_big', module('    x = 1;\n'), [('bigparams', 200000)], 'malloc paramList'),
    ('no_statics', module('    x = 1;\n    return(x);\n', decls='var\n    integer x;\n'), [('run', None)], None),
    # integer / and mod: ordinary, by zero, by -1; if with a false condition and an else (0x00637e09)
    ('divide_and_else', module('    x = 17;\n    y = x / 5;\n    i = x mod 5;\n    y = y + x / (x - x);\n    y = y + x / (x - x - 1);\n'
                            '    i = i + x mod (x - x - 1);\n    if (y < 100) then\n        x = 1;\n    else\n        x = 2;\n    endif;\n'
                            '    if (x > 100) then\n        x = 3;\n    endif;\n    return(x + y + i);\n'), [('run', None)], None),
    ('index_high', module(ARRAY_BODY + '    x = a[x - x + 3];\n', decls=ARRAY_DECLS), [('run', None)], '(type 4)'),
    ('index_negative', module(ARRAY_BODY + '    x = a[x - x - 1];\n', decls=ARRAY_DECLS), [('run', None)], '(type 4)'),
    ('index_second', module(ARRAY_BODY + '    r = g[1, 3];\n', decls=ARRAY_DECLS), [('run', None)], '(type 4)'),
    ('operators', module('    x = 5;\n    r = 1.5;\n    k = green;\n    c = "k";\n    s = "abc";\n    t = "abd";\n' + operators() + '    return(z);\n', decls=OPERATOR_DECLS), [('run', None), ('run', None)], None),
    ('bookkeeping', module('    x = 1;\n'), [('run', None), ('book',), ('compile', 1), ('compile', 2), ('compile', 4), ('compile', 7)], None),
    ('empty_bodies', module('    x = 1;\n    repeat\n    until (x > 0);\n    while (x < 0) do\n    endwhile;\n    for i = 1 to 3 do\n    endfor;\n    if (x > 0) then\n    endif;\n    if (x > 5) then\n    endif;\n    if (x > 0) then\n    else\n        x = 2;\n    endif;\n    if (x > 5) then\n    else\n    endif;\n    if (x > 5) then\n        x = 3;\n    else\n    endif;\n    switch (x)\n        case 1:\n        endcase;\n        case 2:\n            x = 4;\n        endcase;\n    endswitch;\n    switch (x)\n        case 7:\n            x = 4;\n        endcase;\n    endswitch;\n    return(x);\n'), [('run', None)], None),
    ('semicolons_and_empty_calls', module('    x = 1;;;\n    if (x > 0) then\n        x = x + 1;\n    else\n        x = 2;\n    endif;;\n'
                                          '    x = twice(x);\n    init;\n    return(x);\n'), [('run', None)], None),
    ('loop_limit_empty_while', module('    setmaxloops(5);\n    x = 0;\n    while (x < 3) do\n    endwhile;\n'), [('run', None)], '(type 1)'),
    ('loop_limit_empty_repeat', module('    setmaxloops(5);\n    x = 0;\n    repeat\n    until (x > 3);\n'), [('run', None)], '(type 1)'),
    ('library_calls', module(LIB_BODY),
     [('run', None), ('symbol', 'bumpit', '', 1), ('symbol', 'count', '', 1), ('symbol', 'nothere', '', 1),
      ('child', 'bumpit', None, [3]), ('child', 'again', None, [1]), ('run', None),
      ('library', 'util.abx'), ('close',)], None),
    ('sqrt_negative', module('    r = sqrt(-1.0);\n'), [('run', None)], '(type 6)'),
    ('sqrt_nan', module('    r = 1000000.0;\n    r = r * r * r * r * r * r * r;\n    r = sqrt(r - r);\n'),
     [('run', None)], '(type 6)'),
    ('loop_limit', module('    setmaxloops(5);\n    x = 0;\n    while (x < 10) do\n        x = x + 1;\n    endwhile;\n'),
     [('run', None)], '(type 1)'),
    ('loop_limit_for', module('    setmaxloops(3);\n    for x = 1 to 3 do\n        y = x;\n    endfor;\n'
                              '    for x = 1 to 4 do\n        y = x;\n    endfor;\n'), [('run', None)], '(type 1)'),
    ('fatal', module('    x = 1;\n    fatal(3, "stopped here");\n'), [('run', None)], 'stopped here'),
    ('assert', module('    assert(x == 0, 7, "fine");\n    assert(x == 1, 7, "no good");\n'), [('run', None)],
     'ABL ASSERT: [7] no good'),
    ('undefined_key', module('    getmodulename;\n'), [('run', None)], 'Undefined ABL RoutineKey'),
    # getglobalvalue is a real when compiled and an integer when run: into a real, the stored bits are converted.
    ('global_values', module('    setglobalvalue(5, 2.5);\n    r = getglobalvalue(5);\n    return(trunc(r / 1000));\n'),
     [('run', None)], None),
    # A one-character string names its node by its letter in the module's table: "g" finds the variable g and
    # writes the character over its kind, so g gets no slot (docs/discoveries.md).
    ('literal_names_a_variable', module('    g = 5;\n    c = "g";\n    x = g + 1;\n    return(x);\n',
                                        decls='var\n    integer x;\n    char c;\n    integer g;\n'),
     [('run', None), ('run', None)], None),
    # (the compiler has no case for selectunit: no arguments, no type; its interpreter reads one anyway)
    ('selectunit', module('    x = 3;\n    selectunit;\n    x = 4;\n'), [('run', None)], None),
    # (compiled with two arguments, an integer and a real; its interpreter reads one, and the real is left)
    ('playwavefile', module('    x = 3;\n    playwavefile(4, 0.5);\n    x = 4;\n'), [('run', None)], '(type 3)'),
    ('server_messages', module('    for i = 1 to 5 do\n        sendmessage(i, runs * 10 + i);\n    endfor;\n'
                               '    runs = runs + 1;\n    x = getmessage(y);\n    return(x + y);\n'),
     [('run', None), ('server', True), ('run', None), ('run', None), ('server', False), ('run', None)], None),
]


# The same scripts with the debugger made (ABLi_init's debugMode): every statement, call, store and fetch asks it
# first, its traces all off.
DEBUGGED = ('builtins', 'returns_and_labels', 'arrays_and_frames', 'operators', 'empty_bodies', 'library_calls',
            'module_params', 'function_params', 'enum_loop_and_constants',
            'no_statics', 'divide_and_else')
CASES += [('debug_' + name, text, steps, want) for name, text, steps, want in CASES if name in DEBUGGED]
CASES += [('traced_' + name, text, [('trace', 1, 1, 1)] + steps, want) for name, text, steps, want in CASES
          if name in ('returns_and_labels', 'arrays_and_frames', 'library_calls', 'module_params', 'empty_bodies')]
LIBS.update({prefix + name: libs for name, libs in list(LIBS.items()) for prefix in ('debug_', 'traced_')})


SWEEP_MODULE = module('    runs = runs + 1;\n    return(runs);\n')


MODULE_SOURCE = module


def starved(index, value):
    sizes = list(SIZES)
    sizes[index] = value
    return tuple(sizes)


# ABLi_init's tables and heaps made too small for what is asked of them: each Fatal the allocations raise.
SWEEPS = ([(f'stack heap {n}', starved(1, n)) for n in range(24000, 36000, 41)] +
          [(f'stack heap {n}', starved(1, n)) for n in range(26000, 29000, 7)] +
          [(f'stack heap {n}', starved(1, n)) for n in range(1000, 24000, 701)] +
          [(f'code heap {n}', starved(2, n)) for n in range(51000, 52500, 61)] +
          [(f'stack {n}', starved(3, n)) for n in (0, 600000)] +
          [(f'code buffer {n}', starved(4, n)) for n in (0, 400000)] +
          [(f'modules {n}', starved(5, n)) for n in (0, 2, 100000)] +
          [(f'statics {n}', starved(6, n)) for n in (0, 1, 3, 5000)])


class Cases(AblRun):
    def __init__(self):
        super().__init__()
        fn = self.probe.probe_abl_load_brain
        fn.argtypes, fn.restype = [ctypes.c_void_p, I32, ctypes.c_char_p, ctypes.POINTER(I32)], I32
        fn = self.probe.probe_abl_check_alarms
        fn.argtypes = [ctypes.c_uint32, ctypes.POINTER(U32), ctypes.POINTER(ctypes.c_uint8), I32, I32,
                       ctypes.POINTER(I32)]
        fn.restype = I32

    def param_list(self, what, values, fatal=False):
        """ABLi_createParamList and its setters on both sides; returns the list (the same address on both)."""
        if values is None:
            return 0
        o, p = self.o, self.probe
        n = len(values)
        kinds = [0 if v is None else 1 if isinstance(v, int) else 2 for v in values]
        result, port = [], (U32 * 1)()

        def original():
            lst = self.call(ABLI_CREATE_PARAM_LIST, args=(n,))
            result.append(lst)
            for i, v in enumerate(values):
                if kinds[i] == 1:
                    self.call(ABLI_SET_INTEGER_PARAM, args=(lst, i, v & 0xffffffff))
                elif kinds[i] == 2:
                    self.call(ABLI_SET_REAL_PARAM, args=(lst, i, struct.unpack('<I', struct.pack('<f', v))[0]))
        kind, _ = self.both(f'{what}: the parameters', original,
                            lambda: p.probe_abl_param_list(n, (I32 * n)(*kinds),
                                                           (I32 * n)(*[v if k == 1 else 0 for v, k in zip(values, kinds)]),
                                                           (ctypes.c_float * n)(*[v if k == 2 else 0 for v, k in
                                                                                  zip(values, kinds)]), port))
        if kind and fatal:
            return kind
        if kind:
            raise Fail(f'{what}: the parameters: {STOPS[kind]}')
        self.check(f'{what}: the parameter list', result[0], port[0])
        self.compare(f'{what}: the parameters')
        return result[0]

    def destroy(self, what, module):
        """ABLModule::destroy on a module instance, both sides."""
        kind, _ = self.both(f'{what}: destroy', lambda: self.call(ABLMODULE_DESTROY, ecx=module),
                            lambda: self.probe.probe_abl_destroy(module))
        self.compare(f'{what}: destroyed')
        return kind

    def book(self, what, module):
        """ABLi_getModule on ids on both sides of the registry (below 0, valid, the count, past it), the parameter
        setters on no list, and a list of none."""
        p = self.probe
        for op, a, b, address in [(1, -1, 0, ABLI_GET_MODULE), (1, 0, 0, ABLI_GET_MODULE), (1, 1, 0, ABLI_GET_MODULE),
                                  (1, 7, 0, ABLI_GET_MODULE), (2, 3, 9, ABLI_SET_INTEGER_PARAM),
                                  (3, 3, 0x3fc00000, ABLI_SET_REAL_PARAM), (4, 0, 0, ABLI_CREATE_PARAM_LIST),
                                  (5, module, 0, ABLMODULE_GET_SOURCE_FILE)]:
            result, port = [], (U32 * 1)()
            args = (a & 0xffffffff,) if op in (1, 4) else (b,) if op == 5 else (0, a, b)
            kind, _ = self.both(f'{what}: book {op} {a}', lambda: result.append(self.call(address, ecx=module if op == 5 else 0, args=args)),
                                lambda: p.probe_abl_book(op, a, b, port))
            if kind:
                raise Fail(f'{what}: book {op}: {STOPS[kind]}')
            if op in (1, 4, 5):
                self.check(f'{what}: book {op} {a}', result[0], port[0])
            self.compare(f'{what}: book {op} {a}')

    def find_symbol(self, what, module, name, function, search):
        o, p = self.o, self.probe
        raw = name.encode('latin-1') + b'\0'
        oname = o.alloc(len(raw) + 0x10)
        o.write(oname, raw)
        pname = ctypes.create_string_buffer(raw, len(raw))
        result, port = [], (U32 * 1)()
        kind, _ = self.both(f'{what}: findSymbol({name})',
                            lambda: result.append(self.call(ABLMODULE_FIND_SYMBOL, ecx=module,
                                                            args=(oname, function, search))),
                            lambda: p.probe_abl_find_symbol(module, pname, function, search, port))
        if kind:
            raise Fail(f'{what}: findSymbol({name}): {STOPS[kind]}')
        self.check(f'{what}: findSymbol({name})', result[0], port[0])
        self.check(f'{what}: findSymbol({name}): the name after', o.read(oname, len(raw)), pname.raw[:len(raw)])
        self.compare(f'{what}: findSymbol({name})')

    def load_brain(self, what, module, text, index, brain):
        """loadBrainParameters on both sides: a pilot whose plain data is a pattern with the module its brain (or
        none), the file brain.fit (text) open; the answer and the pilot's plain data compared, then everything."""
        o, p = self.o, self.probe
        (self.folder / 'brain.fit').write_bytes(text.encode('latin-1'))
        run = bytearray((i * 7 + 3) & 0xff for i in range(BRAIN_RUN))
        struct.pack_into('<I', run, 0x388 - 0x68, module if brain else 0)
        pilot = o.alloc(0x1e5c)
        o.write(pilot, bytes(0x1e5c))
        o.write(pilot + 0x68, bytes(run))
        f = o.alloc(0x60)
        self.call(FIT_CTOR, ecx=f)
        pf = p.probe_fit_new()
        self.check(f'{what}: open', s32(self.call(FIT_OPEN, ecx=f, args=(self.cstr('brain.fit'), 1, 50))),
                   p.probe_fit_open(pf, b'brain.fit', 1))
        result, out = [], (I32 * 1)()
        prun = ctypes.create_string_buffer(bytes(run), BRAIN_RUN)
        kind, _ = self.both(what, lambda: result.append(s32(self.call(MW_LOAD_BRAIN, ecx=pilot,
                                                                      args=(f, index & 0xffffffff)))),
                            lambda: p.probe_abl_load_brain(pf, index, prun, out))
        if not kind:
            self.check(f'{what}: the answer', hex(result[0] & 0xffffffff), hex(out[0] & 0xffffffff))
            self.brain_answers.add(result[0])
        self.check(f'{what}: the pilot\'s +0x68 to +0x46c', o.read(pilot + 0x68, BRAIN_RUN).hex(),
                   prun.raw[:BRAIN_RUN].hex())
        self.call(FIT_CLOSE, ecx=f)
        p.probe_fit_close(pf)
        p.probe_fit_delete(pf)
        self.compare(what)
        return kind

    def check_alarms(self, what, module, functions, counts, net, cur_alarm):
        """checkAlarms on both sides: a pilot whose brain is the module, each alarm's function (found by name on
        both sides) and count, its unit a zeroed stand-in; the answer, CurAlarm and the counts after compared, then
        everything."""
        o, p = self.o, self.probe
        fns = [0] * 17
        for alarm, name in functions.items():
            kind, fns[alarm] = self.find_function(what, module, name)
            if kind or not fns[alarm]:
                raise Fail(f'{what}: no function {name}')
        pilot, unit = o.alloc(MW_SIZE), o.alloc(0x900)
        o.write(pilot, bytes(MW_SIZE))
        o.write(unit, bytes(0x900))
        o.u32(pilot + 0x64, unit)
        o.u32(pilot + 0x388, module)
        o.write(pilot + ALARM_FNS, struct.pack('<17I', *fns))
        for alarm, count in counts.items():
            o.write(pilot + ALARMS + alarm * ALARM_SIZE + 1, bytes([count]))
        o.u32(CUR_ALARM, cur_alarm & 0xffffffff)
        mp_was = o.r32(MPLAYER)
        o.u32(MPLAYER, self.mplayer if net else 0)
        o.u32(self.mplayer + 0x2e8, 1 if net == 1 else 0)
        result, out = [], (I32 * 19)()
        try:
            kind, _ = self.both(what, lambda: result.append(s32(self.call(MW_CHECK_ALARMS, ecx=pilot))),
                                lambda: p.probe_abl_check_alarms(module, (U32 * 17)(*fns),
                                                                 (ctypes.c_uint8 * 17)(*[counts.get(k, 0)
                                                                                         for k in range(17)]),
                                                                 cur_alarm, net, out))
        finally:
            o.u32(MPLAYER, mp_was)
            o.u32(self.mplayer + 0x2e8, 1)
        if kind:
            return kind
        self.check_records(what)
        self.check(f'{what}: the answer', result[0], out[0])
        self.check(f'{what}: CurAlarm after', s32(o.r32(CUR_ALARM)), out[1])
        self.check(f'{what}: the counts after',
                   [o.read(pilot + ALARMS + k * ALARM_SIZE + 1, 1)[0] for k in range(17)], list(out[2:19]))
        if net != 2:
            self.alarm_functions_run += sum(1 for k in range(17) if counts.get(k, 0) and fns[k])
        self.compare(what)
        return 0

    def set_static(self, what, module, which, name, values):
        o, p = self.o, self.probe
        words = [struct.unpack('<I', struct.pack('<f', v))[0] if which in (1, 3) else v & 0xffffffff
                 for v in values]
        raw = name.encode('latin-1') + b'\0'
        oname = o.alloc(len(raw) + 0x10)
        o.write(oname, raw)
        pname = ctypes.create_string_buffer(raw, len(raw))
        result, port = [], (I32 * 1)()
        if which < 2:
            args = (oname, words[0])
        else:
            array = o.alloc(4 * len(words))
            o.write(array, struct.pack(f'<{len(words)}I', *words))
            args = (oname, len(words), array)
        kind, _ = self.both(f'{what}: setStatic {which} {name}',
                            lambda: result.append(s32(self.call(ABLMODULE_SET_STATIC[which], ecx=module, args=args))),
                            lambda: p.probe_abl_set_static(module, which, pname, len(words),
                                                           (U32 * len(words))(*words), port))
        if kind:
            raise Fail(f'{what}: setStatic {which} {name}: {STOPS[kind]}')
        self.check(f'{what}: setStatic {which} {name}', result[0], port[0])
        self.check(f'{what}: setStatic {which} {name}: the name after', o.read(oname, len(raw)),
                   pname.raw[:len(raw)])
        self.compare(f'{what}: setStatic {which} {name}')
        return result[0]


# Sources the compiler refuses (each ends at a syntax error's Fatal, the same text on both sides): ABLi_preProcess's
# recovery branches (a header with no ";" before a statement or a declaration, a statement with no ";" after it).
BAD_SOURCES = [
    ('header_no_semicolon_statement', 'module Cases : integer\nx = 1;\ncode\nendmodule.\n', '(type 20)'),
    ('header_no_semicolon_declaration', 'module Cases : integer\nvar\n    integer x;\ncode\nendmodule.\n', '(type 20)'),
    ('statement_no_semicolon', module('    x = 1\n    y = 2;\n'), '(type '),
    ('statement_then_endif', module('    x = 1\n    endif;\n'), '(type '),
    ('statement_then_paren', module('    x = 1 )\n'), '(type '),
    ('statement_no_semicolon_if', module('    x = 1\n    if (x > 0) then\n        y = 2;\n    endif;\n'), '(type '),
    ('stray_after_period', module('    x = 1;\n') + 'x\n', '(type 66)'),
]


# A function that calls itself without end, the frame's shape varying so each push (an integer, a real, a byte, an
# address) is the one that crosses the stack's 0xa000 bytes (0x00623330 and the three after it).
def deep_module(extra, order):
    locals_ = ''.join(f'        integer k{i};\n' for i in range(extra)) + ''.join(f'        {t} z{i};\n' for i, t in enumerate(order))
    decls = ('var\n    integer x;\nfunction deep (integer n) : integer;\n    var\n' + locals_ +
             '    code\n        return(deep(n + 1) + 1);\nendfunction;\n')
    return module('    x = deep(1);\n', decls=decls)


DEEP = [(f'deep {extra} {order}', deep_module(extra, order)) for extra in range(100, 112)
        for order in (('real', 'boolean'), ('boolean', 'char', 'real'))]


# A stack heap with room for everything but the module's file name, then but its list of source files (0x006246f9, 0x006247cb).
EDGE_MODULE = module('    x = f(a);\n', decls='type\n    triple = integer[3];\nvar\n    triple a;\n    integer x;\n'
                     'function f (triple t) : integer;\n    code\n        return(t[0]);\nendfunction;\n')
EDGE_HEAPS = ((33380, 'module filen'), (33398, 'sourceFiles'))

EDGE_LIBRARY_HEAPS = ((33430, 'module sizeS'), (33450, 'staticData'), (33536, 'librariesUse'))


def main():
    t = Cases()
    steps_run = static_results = brains_loaded = alarm_calls = 0
    second = 0
    t.brain_answers = set()
    t.alarm_functions_run = 0
    try:
        for number, (name, text, steps, want) in enumerate(CASES):
            if os.environ.get('ABL_VERBOSE'):
                print(name, flush=True)
            (t.folder / f'{name}.abl').write_text(text)
            t.debug_mode = 1 if name.startswith(('debug_', 'traced_')) else 0
            t.init()
            t.session(number + 1)
            for file, library in LIBS.get(name, ()):
                (t.folder / file).write_text(library)
                result, kind = t.preprocess(file, library=True)
                if kind or result != 0:
                    raise Fail(f'{name}: {file}: ABLi_loadLibrary gave {result}, {STOPS[kind]}')
            result, kind = t.preprocess(f'{name}.abl')
            if not kind:
                kind = t.start_module(name, result, 'Scenario', 0 if t.debug_mode else 1)  # (a step module stops at each statement)
            if kind:
                raise Fail(f'{name}: didn\'t compile: {STOPS[kind]} ({t.last_stop.strip()!r})')
            module = t.last_module()
            statuses = [0, 1, 2, 3, 0]
            kind = 0
            for step in steps:
                what = f'{name}: {step}'
                if step[0] == 'state':
                    _, time, limit, warriors, tick = step
                    t.state(time, limit, statuses[:warriors + 1], tick)
                elif step[0] == 'server':
                    t.server(step[1])
                elif step[0] == 'second':
                    kind = t.start_module(what, result, step[1], 0)
                    second = t.last_module()
                elif step[0] == 'alarms':
                    kind = t.check_alarms(what, module, *step[1:])
                    alarm_calls += 1
                elif step[0] == 'brain':
                    kind = t.load_brain(what[:60], module, step[1].replace('SECOND', str(second)), step[2], step[3])
                    brains_loaded += 1
                elif step[0] == 'compile':
                    copy = f'{name}_{step[1]}.abl'
                    (t.folder / copy).write_text(MODULE_SOURCE('    x = 1;\n', decls='var\n    integer x;\n',
                                                              head=f'module Copy{step[1]} : integer;\n'))
                    _, kind = t.preprocess(copy, nulls=step[1])
                    t.compare(f'{what}: compiled')
                elif step[0] == 'library':
                    result, kind = t.preprocess(step[1], library=True)
                    t.compare(f'{what}: loaded again')
                elif step[0] == 'close':
                    t.close()
                elif step[0] == 'trace':
                    for offset, value in zip((0x38, 0x40, 0x44), step[1:]):
                        t.o.u32(module + offset, value)
                    t.probe.probe_abl_trace(module, *step[1:])
                elif step[0] == 'book':
                    t.book(what, module)
                elif step[0] == 'static':
                    t.set_static(what, module, step[1], step[2], step[3])
                    static_results += 1
                elif step[0] == 'symbol':
                    function = 0
                    if step[2]:
                        kind, function = t.find_function(what, module, step[2])
                        if kind or not function:
                            raise Fail(f'{what}: no function {step[2]}')
                    t.find_symbol(what, module, step[1], function, step[3])
                elif step[0] == 'bigparams':
                    kind = t.param_list(what, [None] * step[1], fatal=True)
                elif step[0] == 'destroy':
                    kind = t.destroy(what, module if step[1] == 'first' else second)
                elif step[0] == 'find':
                    kind, _ = t.find_function(what, module, step[1], step[2])
                elif step[0] == 'run':
                    kind, _ = t.execute(what, module, params=t.param_list(what, step[1]))
                    steps_run += 1
                else:
                    _, function_name, params, function_params = step
                    kind, function = t.find_function(what, module, function_name)
                    if kind or not function:
                        raise Fail(f'{what}: no function {function_name}')
                    kind, _ = t.execute(what, module, function, params=t.param_list(what, params),
                                        function_params=t.param_list(what + ' (the function\'s)', function_params))
                    steps_run += 1
                if kind:
                    break
            got = t.last_stop if kind else None
            if (want is None) != (got is None) or (want is not None and want not in got):
                raise Fail(f'{name}: ended {STOPS[kind]} ({(got or "").strip()!r}), not {want!r}')
            if kind:
                t.after_stop()
            else:
                t.close()
        for name, source, want in BAD_SOURCES:
            t.sizes, t.debug_mode = SIZES, 0
            (t.folder / f'{name}.abl').write_text(source)
            if t.init():
                raise Fail(f'{name}: init stopped')
            result, kind = t.preprocess(f'{name}.abl')
            if not kind or want not in t.last_stop:
                raise Fail(f'{name}: ended {STOPS[kind]} ({t.last_stop.strip()!r}), not {want!r}')
            t.after_stop()
        for label, source in DEEP:
            t.sizes, t.debug_mode = starved(3, 50000), 0
            (t.folder / 'deep.abl').write_text(source)
            if t.init():
                raise Fail(f'{label}: init stopped')
            result, kind = t.preprocess('deep.abl')
            if not kind:
                kind = t.start_module(label, result, 'Scenario', 1)
            if not kind:
                kind, _ = t.execute(label, t.last_module())
            if not kind:
                raise Fail(f'{label}: ran to its end')
            t.after_stop()
        for heap, want in EDGE_HEAPS:
            t.sizes, t.debug_mode = starved(1, heap), 0
            (t.folder / 'edge.abl').write_text(EDGE_MODULE)
            if t.init():
                raise Fail(f'{heap}: init stopped')
            result, kind = t.preprocess('edge.abl')
            if not kind or want not in t.last_stop:
                raise Fail(f'stack heap {heap}: ended {STOPS[kind]} ({t.last_stop.strip()!r}), not {want!r}')
            t.after_stop()
        for heap, want in EDGE_LIBRARY_HEAPS:
            t.sizes, t.debug_mode = starved(1, heap), 0
            (t.folder / 'edge.abl').write_text(dict((n, text) for n, text, _, _ in CASES)['library_calls'])
            if t.init():
                raise Fail(f'{heap}: init stopped')
            kind = 0
            for file, library in LIBS['library_calls']:
                (t.folder / file).write_text(library)
                result, kind = t.preprocess(file, library=True)
                if kind:
                    break
            if not kind:
                result, kind = t.preprocess('edge.abl')
            if not kind or want not in t.last_stop:
                raise Fail(f'stack heap {heap}: ended {STOPS[kind]} ({t.last_stop.strip()!r}), not {want!r}')
            t.after_stop()
        stops = set()
        for label, sizes in SWEEPS:
            if os.environ.get('ABL_VERBOSE'):
                print(label, flush=True)
            t.sizes, t.debug_mode = sizes, 0
            (t.folder / 'sweep.abl').write_text(SWEEP_MODULE)
            if t.init():
                stops.add(t.last_stop.strip())
                t.after_stop()
                continue
            result, kind = t.preprocess('sweep.abl')
            if not kind:
                kind = t.start_module(label, result, 'Scenario', 1)
            if not kind:
                kind, _ = t.execute(label, t.last_module())
            if kind:
                stops.add(t.last_stop.strip())
                t.after_stop()
            else:
                t.close()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    os.chdir(t.folder.parent)
    shutil.rmtree(t.folder, ignore_errors=True)
    finish(True, f'ok: {len(CASES)} hand-written scripts, {steps_run} runs, {static_results} static sets and '
                 f'{brains_loaded} brain parameter loads (answers {sorted(hex(a & 0xffffffff) for a in t.brain_answers)}), '
                 f'{alarm_calls} checkAlarms ({t.alarm_functions_run} alarm functions run), {len(SWEEPS)} starts with a table or heap too small ({len(stops)} different stops), each '
                 f'ending as the original does, everything compared after each step ({t.calls} calls)')


if __name__ == '__main__':
    main()
