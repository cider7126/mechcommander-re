"""ABL's compiler on broken and odd scripts, against the original x86: each error path (the game's Fatal at the first
syntax error, or its _exit), and the quirks of scripts that compile. docs/abl.md.

    .venv/bin/python tests/differential/test_abl_errors.py

Each script is written to the scratch folder and compiled in a session of its own (ABLi_init, ABLi_preProcess or
ABLi_loadLibrary, ABLi_close when it compiled), as test_abl.py does, with everything compared byte for byte after
each step. Each case also names what it is there to reach: the error number in Fatal's line ("(type N)"), _exit's
code, or a clean compile, so a script that misses its path fails too.
"""
import os
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from original import finish  # noqa: E402
from test_abl import STOPS, Abl, Fail  # noqa: E402

HEAD = 'module Test : integer;\n'
VARS = 'var\n    integer x;\n    real r;\n    boolean b;\n    char[10] s;\n    integer[3] a;\n'


def module(body, decls=VARS, head=HEAD, end='endmodule.\n'):
    return head + decls + 'code\n' + body + end


# (name, source, what it reaches: an error number, ('exit', code), or None for a clean compile).
CASES = [
    # The scanner and its directives.
    ('include_missing', module('    #include_ "nothere.abi"\n    x = 1;\n'), 3),
    ('directive_unknown', module('    #frobnicate\n    x = 1;\n'), 61),
    ('directive_bad_parameter', module('    #include_ nothere\n    x = 1;\n'), 60),
    ('include_drops_line', None, None),  # written below: an include and a statement on one line
    ('number_wraps', module('    x = 99999999999;\n    r = 0.000001;\n    r = 123456789.123456789;\n'), None),
    ('exponent', module('    r = 1.5e3;\n'), 7),
    ('after_period', module('    x = 1;\n') + 'x = 2;\n', 0x42),
    # The module and its declarations.
    ('missing_module', 'integer x;\n' + VARS + 'code\n    x = 1;\nendmodule.\n', 38),
    ('missing_code', HEAD + ';\nendmodule.\n', 46),
    ('declarations_unexpected', HEAD + VARS + 'endmodule.\n', 15),
    # (no "endmodule": the statements' loop finds the end of the file first, error 4; 51 needs Fatal ignored)
    ('missing_endmodule', HEAD + VARS + 'code\n    x = 1;\n', 4),
    ('missing_period', module('    x = 1;\n', end='endmodule\n'), 37),
    ('const_missing_equal', module('    x = 1;\n', decls='const\n    K 1;\n' + VARS), 19),
    ('const_invalid', module('    x = 1;\n', decls='const\n    K = ;\n' + VARS), 21),
    ('const_not_constant', module('    x = 1;\n', decls=VARS + 'function f;\n    const\n        A = x;\n'
                                                            '    code\n        x = 1;\nendfunction;\n'), 22),
    ('type_not_a_type', module('    x = 1;\n', decls=VARS + '    x y;\n'), 25),
    ('type_number_exits', module('    x = 1;\n', decls='type\n    T = 5;\n' + VARS), ('exit', 666)),
    ('type_invalid', module('    x = 1;\n', decls='type\n    T = ;\n' + VARS), 26),
    ('type_enumeration', module('    x = 1;\n', decls='type\n    T = (red, green, blue);\n    P = real[3];\n'
                                                     '    M = P[2];\n' + VARS + '    T tv;\n    M mv;\n'), None),
    ('var_missing_identifier', module('    x = 1;\n', decls='var\n    static ;\n'), 35),
    ('var_redefined', module('    x = 1;\n', decls=VARS + '    integer x;\n'), 14),
    ('array_missing_bracket', HEAD + 'var\n    integer[3\n', 30),  # (only at the end: else error 15 first)
    ('number_at_end', HEAD + 'var\n    integer[3', 7),
    ('array_dimension_unexpected', module('    x = 1;\n', decls='var\n    integer[3 y;\n'), 15),
    ('array_index_type', module('    x = 1;\n', decls='var\n    integer[1.5] y;\n'), 54),
    ('too_many_statics', module('    x = 1;\n', decls='var\n' + ''.join(f'    static integer v{k};\n'
                                                                         for k in range(1001))), 56),
    # Functions.
    # (no "function ;": the original writes through the missing name's null node and crashes, the port's FIX (A))
    ('function_nested', module('    x = 1;\n', decls=VARS + 'function f;\n    function g;\n    code\n'
                                                            '        x = 1;\n    endfunction;\n    code\n'
                                                            '        x = 1;\nendfunction;\n'), 45),
    # (50 likewise: the module's "code" is an unexpected token in the function's statements first)
    ('function_missing_end', module('    x = 1;\n', decls=VARS + 'function f;\n    code\n        x = 1;\n'), 15),
    ('function_forwarded_twice', module('    x = 1;\n', decls=VARS + 'function f (integer i) : integer;\n'
                                                                      'forward;\nfunction f (integer i) : integer;\n'
                                                                      '    code\n        return(i);\nendfunction;\n'),
     40),
    ('function_forward', module('    f;\n    x = 2;\n', decls=VARS + 'function f;\nforward;\nfunction f;\n    code\n'
                                                                 '        x = 1;\nendfunction;\n'), None),
    ('function_forward_params', module('    x = f(2);\n', decls=VARS + 'function f (integer i) : integer;\nforward;\n'
                                                              'function f;\n    code\n        return(i + 1);\n'
                                                              'endfunction;\n'), 13),  # its parameters unseen
    ('function_wrong_count', module('    x = f(1, 2);\n', decls=VARS + 'function f (integer i) : integer;\n'
                                                                       '    code\n        return(i);\n'
                                                                       'endfunction;\n'), 42),
    ('function_ref_param', module('    f(5);\n', decls=VARS + 'function f (@integer i);\n    code\n'
                                                                  '        i = 1;\nendfunction;\n'), 41),
    ('ref_param_expression', module('    f(x + 1);\n', decls=VARS + 'function f (@integer i);\n    code\n'
                                                                    '        i = 1;\nendfunction;\n'), 15),
    # Standard routines (Ablstd): a missing comma, a wrong type, a wrong count, and the outliers.
    ('std_missing_comma', module('    x = concat(s 1);\n'), 55),
    ('std_wrong_type', module('    x = abs(TRUE);\n'), 16),
    ('std_wrong_count', module('    x = abs;\n'), 42),
    ('std_semicolon_outlier', module('    openfire(1);\n'), 42),
    ('std_rparen_as_comma', module('    x = ordermovetocontact(TRUE;\n'), 55),
    ('std_calls', module('    r = abs(r);\n    r = sqrt(r);\n    x = round(r);\n    x = trunc(r);\n'
                         '    x = random(9);\n    openfire;\n    x = ordermovetocontact(b);\n'
                         '    x = concat(s, r);\n    x = getid;\n'), None),
    ('variable_called', module('    x(1);\n'), 15),
    ('variable_field_exits', module('    a[1] .y = 1;\n'), ('exit', 666)),
    # Statements and expressions.
    ('undefined', module('    x = nothere;\n'), 13),
    ('missing_semicolon', module('    x = 1;\n', head='module Test : integer\n'), 20),
    ('case_missing_semicolon', module('    switch (x)\n        case 1:\n            x = 1;\n        endcase\n'
                                      '    endswitch;\n'), 20),
    ('statement_missing_semicolon', module('    x = 1\n    x = 2;\n'), 15),  # (error 20 needs Fatal ignored)
    ('incompatible_types', module('    x = 1 + TRUE;\n'), 16),
    ('incompatible_assignment', module('    x = 1.5;\n'), 31),
    ('invalid_expression', module('    x = );\n'), 12),
    ('missing_rparen', module('    x = (1 + 2;\n'), 11),
    ('const_assigned', module('    K = 1;\n', decls='const\n    K = 1;\n' + VARS), 28),
    ('too_many_subscripts', module('    x[1] = 2;\n'), 29),
    ('missing_then', module('    if (x == 1)\n        x = 2;\n    endif;\n'), 33),
    ('missing_endif', module('    if (x == 1) then\n        x = 2;\n'), 47),
    ('missing_do', module('    while (x < 3)\n        x = x + 1;\n    endwhile;\n'), 53),
    ('missing_endwhile', module('    while (x < 3) do\n        x = x + 1;\n'), 48),
    ('missing_until', module('    repeat\n        x = x + 1;\n'), 32),
    ('for_control', module('    for K = 1 to 3 do\n        x = 1;\n    endfor;\n', decls='const\n    K = 1;\n' + VARS),
     34),
    ('for_real', module('    for r = 1 to 3 do\n        x = 1;\n    endfor;\n'), 16),
    ('for_missing_to', module('    for x = 1 3 do\n        x = 1;\n    endfor;\n'), 36),
    ('missing_endfor', module('    for x = 1 to 3 do\n        b = TRUE;\n'), 49),
    ('case_missing_constant', module('    switch (x)\n        case 1, :\n            x = 1;\n        endcase;\n'
                                     '    endswitch;\n'), 59),
    ('case_not_constant', module('    switch (x)\n        case y:\n            x = 1;\n        endcase;\n'
                                 '    endswitch;\n', decls=VARS + '    integer y;\n'), 22),
    ('case_missing_colon', module('    switch (x)\n        case 1\n            x = 1;\n        endcase;\n'
                                  '    endswitch;\n'), 24),
    ('case_missing_endcase', module('    switch (x)\n        case 1:\n            x = 1;\n    endswitch;\n'), 57),
    ('switch_missing_end', module('    switch (x)\n        case 1:\n            x = 1;\n        endcase;\n'), 58),
    ('code_overflow', module('    x = 1;\n' * 6000), 18),
    # Scripts that compile, with the quirks (docs/discoveries.md).
    ('string_one_char', module('    s = "a";\n'), 31),  # a one-character string is a char
    ('quirks', module('    x = 7 / 2;\n    x = not 3;\n    s = "abc";\n    x = -x;\n'
                      '    print(x);\n    assert(x == 1, 0, "ab");\n    x = concat(s, "b");\n',
                      decls=VARS), None),
    ('case_real_label', module('    switch (x)\n        case R1:\n            x = 2;\n        endcase;\n    endswitch;\n',
                               decls='const\n    R1 = 1.5;\n' + VARS), 16),  # no error of its own: 16 after
    ('statements', module('    for x = 1 to 3 do\n        a[x - 1] = x;\n    endfor;\n'
                          '    while (x < 9) do\n        x = x * 2;\n    endwhile;\n'
                          '    repeat\n        x = x - 1;\n    until (x <= 0);\n'
                          '    if (b and (x <> 2)) then\n        r = r / 2.0;\n    else\n        r = 1;\n    endif;\n',
                          decls=VARS + '    eternal integer e;\n    static real[2,3] m;\n'), None),
]


def main():
    t = Abl()
    texts = {name: text for name, text, _ in CASES if text}
    texts['include_drops_line'] = module('    #include_ "inc.abi" x = 5;\n    x = 1;\n')
    (t.folder / 'inc.abi').write_text('    x = 2;\n', newline='\n')
    (t.folder / 'lib_as_module.abx').write_text(module('    x = 1;\n'), newline='\n')
    (t.folder / 'lib_missing_end.abx').write_text('library L;\n' + VARS + 'code\n    x = 1;\n', newline='\n')
    cases = [(name, texts[name], want) for name, _, want in CASES]
    cases += [('lib_as_module', None, 39), ('lib_missing_end', None, 4)]  # (52 likewise needs Fatal ignored)
    reached = 0
    try:
        for name, text, want in cases:
            library = text is None
            if os.environ.get('ABL_VERBOSE'):
                print(name, flush=True)
            file = f'{name}.abx' if library else f'{name}.abl'
            if not library:
                (t.folder / file).write_text(text, newline='\n')
            t.init()
            result, kind = t.preprocess(file, library=library)
            t.compare(f'{name}: after compiling')
            got = (None if kind == 0 else ('exit', int(t.last_stop)) if kind == 2 else
                   int(t.last_stop.split('(type ')[1].split(')')[0]) if '(type ' in t.last_stop else t.last_stop)
            if got != want:
                raise Fail(f'{name}: reached {got!r} ({STOPS[kind]}: {t.last_stop.strip()!r}), not {want!r}')
            if kind:
                t.after_stop()
            else:
                if result is None or result < 0:
                    raise Fail(f'{name}: gave {result}')
                t.close()
            reached += 1
        # A file that isn't there: openSourceFile's error, returned (no Fatal).
        t.init()
        result, kind = t.preprocess('nothere.abl')
        t.compare('nothere.abl: after ABLi_preProcess')
        if kind or result == 0:
            raise Fail(f'nothere.abl: gave {result}, {STOPS[kind]}')
        t.close()
    except Fail as e:
        finish(False, f'FAIL: {e}')
    os.chdir(t.folder.parent)
    shutil.rmtree(t.folder, ignore_errors=True)
    finish(True, f'ok: {reached} broken and odd scripts and a missing file, each reaching its path as the original '
                 f'does, everything byte for byte after ({t.calls} calls)')


if __name__ == '__main__':
    main()
