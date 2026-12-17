#!/usr/bin/env python3
"""The test ledger: a test that passed is not run again on the same code.

    tools/test_ledger.py run <test binary> [--tests a,b,...] [--programs bin,...] [--data path,...]
                             [--force] [--reason TEXT] [--mem-gb N] [--secs N]
    tools/test_ledger.py status <test binary> [--tests a,b,...] [--programs bin,...] [--data path,...]
    tools/test_ledger.py selftest

It builds nothing. The code a test ran on is its fingerprint: the content of
every source, header and library the test binary (and each program it starts,
--programs) is made from, as the Ninja build lists them (`ninja -t inputs` and
the compilers' dependency lists, `ninja -t deps`), plus the build commands and
the compiler's version. The build folder's generated files and the binaries
themselves are left out (the version define and `git describe` change them every
commit; the define is taken out of the commands too). A file CMake writes while
configuring (a table built into a program as text) is
the exception: no build step makes it, so Ninja lists nothing it is made from,
and it is hashed itself, by its path in the build folder. Windows' version
resources (.rc, .manifest) stay out: CMake stamps git's describe into them. Paths inside the source
tree are taken relative to it, so every worktree and checkout of the same code
shares a fingerprint. The data the tests read while running is part of it too:
every file under the source tree's assets/ (when there is one) and under each
--data path. The player's install (game/) is not: it does not change. So are the
scripts the tests start (the kit's files_manifest.py, a package check): every .py, .ps1 and .sh under the
source tree's tools/ and the kit's (extern/re-setup-kit/tools/, or tools/ in the kit's own tree), all of them, as
which test starts which isn't written down anywhere; the ledger itself is left out. A binary with 'diff' in its
name (the differential tests) also takes every script under tests/differential/; no other binary does. The
fingerprint is of the sources (a differential binary links the probe library, so its sources are in it), so `run`
refuses a build older than its sources (`ninja -n` has steps to run): the tests would run what was last built.

`run` skips each requested test (all of the binary's, without --tests) whose
last result on this fingerprint is a pass, runs the rest in one process through
MCG_TEST under tests/differential/run_capped.py, and adds one line to the ledger
for each `ok` or `FAIL` the binary prints. A test that failed, or never ran on
this code, runs. --force runs them all and marks its lines "forced", with the
--reason it requires. Two runs need a --reason too, logged on their lines: one
without --tests (a whole binary) and one the ledger estimates at 30 minutes or
more (the sum of each test's last recorded time, from any code; a test with
no time recorded counts as none). docs/testing.md, The test ledger.

The ledger is one JSON line a result: test, repo, fingerprint, result, time,
commit, binary, secs (the time since the line before it), "reason" when one
was given, and "forced" when forced. It is $MCG_TEST_LEDGER (one file shared by
every checkout and worktree on the machine, so a test passed in one is not run
again in another), else test-ledger.jsonl in the build folder. docs/testing.md,
The test ledger.

After each run that ran something, the command named by $MCG_TEST_LEDGER_HOOK (when set) gets the run as one
JSON object on stdin: id, started_at and ended_at (UTC, ending in Z), seconds, passed, command and whole (no
--tests). A hook that fails, hangs past a minute or isn't there never changes the run's result. The repo names no
hook: what it does (telling a tracker about the run) is the machine's own. docs/testing.md, The test ledger.

Adapted from the MechWarrior 3 rebuild's ledger (the same rules, MCG_ names).
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

try:
    import fcntl  # the lock between worktrees writing at once; Windows has none
except ImportError:
    fcntl = None

TOOL_ROOT = Path(__file__).resolve().parent.parent
# The compiler's own headers and the SDK: covered by the compiler's version line.
SYSTEM_PREFIXES = ('/Applications/Xcode.app/', '/Library/Developer/', '/usr/include/', '/usr/lib/',
                   '/System/Library/')
VERSION_DEFINE = re.compile(r'-DMCG_VERSION=(\\"[^ ]*\\"|"[^"]*"|\S+)')
# The build number is the commit count (CMakeLists.txt): every commit changes it, not the code.
BUILD_NUMBER_DEFINE = re.compile(r'-DMCG_BUILD_NUMBER=\S+')
# Written by CMake with the version in them (tools/windows/version.rc.in): left out like the version define.
VERSIONED = ('.rc', '.manifest')
RESULT_LINE = re.compile(r'^(ok|FAIL)\s+(\S+)\s*$')
TEST_MACRO = re.compile(r'^TEST\((\w+)\)', re.M)


def die(msg):
    print('test_ledger: ' + msg, file=sys.stderr)
    sys.exit(2)


def ledger_path(build):
    if os.environ.get('MCG_TEST_LEDGER'):
        return Path(os.environ['MCG_TEST_LEDGER'])
    return build / 'test-ledger.jsonl'


def build_dir_of(binary):
    for d in [binary.parent, *binary.parent.parents]:
        if (d / 'build.ninja').is_file():
            return d
    die(f'no build.ninja above {binary}: the ledger reads Ninja builds')


def source_dir_of(build):
    cache = build / 'CMakeCache.txt'
    if cache.is_file():
        for line in cache.read_text(errors='replace').splitlines():
            if line.startswith('CMAKE_HOME_DIRECTORY:'):
                return Path(line.split('=', 1)[1]).resolve()
    die(f'no CMAKE_HOME_DIRECTORY in {cache}')


def ninja(build, *args):
    r = subprocess.run(['ninja', '-C', str(build), *args], capture_output=True, text=True)
    if r.returncode != 0:
        die(f'ninja {" ".join(args)} failed: {r.stderr.strip() or r.stdout.strip()}')
    return r.stdout


def ninja_outputs(build):
    """Every file a Ninja build step makes, by absolute path."""
    out = set()
    for line in ninja(build, '-t', 'targets', 'all').splitlines():
        t = line.rsplit(': ', 1)[0].strip()
        if t:
            out.add(os.path.realpath(t if os.path.isabs(t) else str(build / t)))
    return out


def target_files(build, target):
    """Every file `target` is made from, by absolute path: the build folder's own left out, except the ones CMake wrote
    while configuring (no build step makes them)."""
    inputs = [l.strip() for l in ninja(build, '-t', 'inputs', target).splitlines() if l.strip() and l.strip() != '.']
    if not inputs:
        die(f'ninja knows no inputs of {target}')
    objects = [i for i in inputs if i.endswith('.o') or i.endswith('.obj')]
    files = set()
    for i in inputs:
        if i in objects:
            continue
        files.add(os.path.realpath(i if os.path.isabs(i) else str(build / i)))
    for chunk in range(0, len(objects), 400):
        cur = None
        for line in ninja(build, '-t', 'deps', *objects[chunk:chunk + 400]).splitlines():
            if not line.strip():
                continue
            if not line.startswith(' '):
                cur = line
                if '(VALID)' not in line:
                    die(f'{line.split(":")[0]} has stale dependency lists: build {target} first')
                continue
            p = line.strip()
            # Resolved: a build reached through a link (/var is /private/var on a Mac) is still recognized as the
            # build folder, and every worktree's paths come out alike.
            files.add(os.path.realpath(p if os.path.isabs(p) else str(build / p)))
    b = str(build.resolve()) + os.sep
    made = ninja_outputs(build)
    return sorted(f for f in files if not f.startswith(SYSTEM_PREFIXES) and
                  (not f.startswith(b) or (f not in made and not f.endswith(('.o', '.obj', '.res') + VERSIONED))))


def cache_path(build, key):
    """A path CMakeCache.txt holds, as CMake wrote it (not resolved: a checkout reached through a link keeps the
    link's path in the commands), or None."""
    cache = build / 'CMakeCache.txt'
    if cache.is_file():
        for line in cache.read_text(errors='replace').splitlines():
            if line.startswith(key + ':'):
                return line.split('=', 1)[1]
    return None


def target_commands(build, target, source, binary_dir):
    # The build and source folders as the commands spell them, resolved or not (the build's first: it is inside).
    builds = {str(binary_dir), str(build), cache_path(build, 'CMAKE_CACHEFILE_DIR')} - {None}
    sources = {str(source), cache_path(build, 'CMAKE_HOME_DIRECTORY')} - {None}
    lines = []
    for c in ninja(build, '-t', 'commands', target).splitlines():
        c = VERSION_DEFINE.sub('-DMCG_VERSION=<version>', c)
        c = BUILD_NUMBER_DEFINE.sub('-DMCG_BUILD_NUMBER=<build>', c)
        for p in sorted(builds, key=len, reverse=True):
            c = c.replace(p, '<build>')
        for p in sorted(sources, key=len, reverse=True):
            c = c.replace(p, '<source>')
        lines.append(c)
    return sorted(set(lines))


def compiler_version(build):
    cache = (build / 'CMakeCache.txt').read_text(errors='replace')
    m = re.search(r'^CMAKE_CXX_COMPILER:\w+=(.*)$', cache, re.M)
    if not m:
        return ''
    r = subprocess.run([m.group(1), '--version'], capture_output=True, text=True)
    return r.stdout.splitlines()[0] if r.stdout else ''


def data_files(source, paths):
    """Every file under the data paths (each relative to the source tree, or absolute), dotfiles left out."""
    files = set()
    for p in paths:
        root = Path(p) if os.path.isabs(p) else source / p
        if root.is_file():
            files.add(str(root.resolve()))
        elif root.is_dir():
            for d, dirs, names in os.walk(root):
                dirs[:] = [x for x in dirs if not x.startswith('.')]
                files.update(str(Path(d, n).resolve()) for n in names if not n.startswith('.'))
        else:
            die(f'no data path {root}')
    return sorted(files)


TOOL_SCRIPTS = ('.py', '.ps1', '.sh')
TOOL_DIRS = ('tools', 'tests/differential', 'extern/re-setup-kit/tools')
DIFFERENTIAL_DIR = 'tests/differential'


def tool_dirs(binary_name):
    """The tools folders a test binary's fingerprint covers: tests/differential/ only for a differential binary (its
    name has 'diff' in it), the rest for all."""
    return tuple(t for t in TOOL_DIRS if t != DIFFERENTIAL_DIR or 'diff' in binary_name)


def tool_files(source, binary_name='difftests'):
    """Every script under the tools folders the binary's tests may start (tool_dirs), this ledger and dot folders left
    out."""
    files = set()
    me = Path(__file__).resolve()
    for t in tool_dirs(binary_name):
        root = source / t
        if not root.is_dir():
            continue
        for d, dirs, names in os.walk(root):
            dirs[:] = [x for x in dirs if not x.startswith('.') and x != '__pycache__']
            for n in names:
                f = Path(d, n).resolve()
                if n.endswith(TOOL_SCRIPTS) and not n.startswith('.') and f != me and n != me.name:
                    files.add(str(f))
    return sorted(files)


def by_name(files, name):
    """(name, file) pairs sorted by the name hashed, not the file's own path: files inside the checkout and outside it
    (a library's headers) then come in one order wherever the checkout is (sorted by their own paths, /opt/... came
    after a checkout under /Volumes/ but before one under /private/tmp/)."""
    return sorted((name(f), f) for f in files)


def fingerprint(build, source, targets, data=()):
    """(fingerprint, test names found in the test binary's own sources)."""
    h = hashlib.sha256()
    names = []
    h.update(compiler_version(build).encode() + b'\n')

    def in_source(f):
        return os.path.relpath(f, source) if f.startswith(str(source) + os.sep) else f
    for rel, f in by_name(data_files(source, data), in_source):
        h.update(f'data {rel}\t{hashlib.sha256(Path(f).read_bytes()).hexdigest()}\n'.encode())
    for rel, f in by_name(tool_files(source, targets[0]), in_source):
        h.update(f'tool {rel}\t{hashlib.sha256(Path(f).read_bytes()).hexdigest()}\n'.encode())
    for t in targets:
        h.update(b'target ' + t.encode() + b'\n')
        b = str(build.resolve()) + os.sep

        def in_build(f):
            return '<build>/' + os.path.relpath(f, b) if f.startswith(b) else in_source(f)
        for rel, f in by_name(target_files(build, t), in_build):
            try:
                data = Path(f).read_bytes()
            except OSError:
                data = b'<missing>'
            h.update(f'{rel}\t{hashlib.sha256(data).hexdigest()}\n'.encode())
            if t == targets[0] and f.endswith(('.cpp', '.cc', '.c', '.mm')) and b'TEST(' in data:
                names += TEST_MACRO.findall(data.decode('utf-8', 'replace'))
        for c in target_commands(build, t, source, build.resolve()):
            h.update(c.encode() + b'\n')
    return h.hexdigest()[:20], sorted(set(names))


def git(source, *args):
    r = subprocess.run(['git', '-C', str(source), *args], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ''


def repo_name(source, given):
    """--repo, else the remote whose main HEAD's code is fewest commits past (origin, ...)."""
    if given:
        return given
    best = None
    for ref in git(source, 'for-each-ref', '--format=%(refname:short)', 'refs/remotes/*/main').split():
        base = git(source, 'merge-base', ref, 'HEAD')
        if not base:
            continue
        n = int(git(source, 'rev-list', '--count', f'{base}..HEAD') or 1 << 30)
        if best is None or n < best[0]:
            best = (n, ref.split('/')[0])
    return best[1] if best else source.name


def read_ledger(path):
    out = []
    if path.is_file():
        with open(path, encoding='utf-8') as f:
            for line in f:
                try:
                    out.append(json.loads(line))
                except ValueError:
                    pass
    return out


def append_ledger(path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, 'a', encoding='utf-8') as f:
        if fcntl:
            fcntl.flock(f, fcntl.LOCK_EX)
        for r in rows:
            f.write(json.dumps(r, sort_keys=True) + '\n')
        f.flush()
        if fcntl:
            fcntl.flock(f, fcntl.LOCK_UN)


LONG_RUN_SECS = 30 * 60


def estimate_secs(rows, binary, repo, tests):
    """The sum of each test's last recorded time in this binary and repo, on any code (none recorded: 0)."""
    last = {}
    for r in rows:
        if r.get('binary') == binary and r.get('repo') == repo and 'secs' in r:
            last[r['test']] = r['secs']
    return sum(last.get(t, 0) for t in tests)


def last_results(rows, fp):
    """test -> its last row on this fingerprint."""
    last = {}
    for r in rows:
        if r.get('fingerprint') == fp:
            last[r['test']] = r
    return last


def stale_steps(build, targets):
    """The build steps `ninja -n` would run for the targets: what a source change left unbuilt (the fingerprint hashes
    sources, the tests run what was built). Empty when everything is up to date."""
    r = subprocess.run(['ninja', '-C', str(build), '-n', *targets], capture_output=True, text=True)
    if r.returncode != 0:
        die(f'ninja -n {" ".join(targets)} failed: {r.stderr.strip() or r.stdout.strip()}')
    return [l for l in r.stdout.splitlines() if l.startswith('[')]


def prepare(args, strict=False):
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        die(f'no test binary {binary}')
    build = build_dir_of(binary)
    source = source_dir_of(build)
    programs = [Path(p).name for p in (args.programs.split(',') if args.programs else []) if p]
    targets = [binary.name] + [p for p in programs if p != binary.name]
    data = [d for d in (args.data.split(',') if args.data else []) if d]
    if (source / 'assets').is_dir() and 'assets' not in data:
        data.insert(0, 'assets')  # always, once the repo has one: the tests read it
    fp, names = fingerprint(build, source, targets, data)
    stale = stale_steps(build, targets)
    if stale and strict:
        die(f'{binary.name} (and what it links, the probe library included) is out of date: {len(stale)} build steps '
            f'would run, e.g. {stale[0]}. Build {" ".join(targets)} first: a pass is recorded for the sources, so the '
            'tests must have run what they make.')
    if stale:
        print(f'note: the build is out of date ({len(stale)} steps would run): the fingerprint is of the sources, '
              'the tests would run the old build', file=sys.stderr)
    # Only the tests built in: a TEST() inside an #if the build leaves out has no name string in it.
    if names:
        built = set(re.findall(rb'[A-Za-z0-9_]{2,}(?=\x00)', binary.read_bytes()))
        names = [n for n in names if n.encode() in built]
    requested = [t for t in (args.tests.split(',') if args.tests else names) if t]
    unknown = [t for t in requested if t not in names]
    if unknown:
        die(f'not a test of {binary.name}: {", ".join(unknown)} (the whole name, as TEST() gives it)')
    return binary, build, source, targets, fp, names, requested


def cmd_status(args):
    binary, build, source, targets, fp, names, requested = prepare(args)
    last = last_results(read_ledger(ledger_path(build)), fp)
    print(f'{binary.name} on fingerprint {fp} ({", ".join(targets)}):')
    for t in requested:
        r = last.get(t)
        if r and r['result'] == 'ok':
            print(f'  {t}: passed on this code {r["time"]}')
        elif r:
            print(f'  {t}: FAILED on this code {r["time"]}')
        else:
            print(f'  {t}: not run on this code')
    return 0


HOOK_SECS = 60


def utc_now():
    return datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0)


def run_hook(run):
    """The run given to $MCG_TEST_LEDGER_HOOK, if set; whatever it does, the run's result stands."""
    hook = os.environ.get('MCG_TEST_LEDGER_HOOK', '').strip()
    if not hook:
        return
    try:
        r = subprocess.run(hook, shell=True, input=json.dumps(run), text=True, capture_output=True,
                           timeout=HOOK_SECS)
        if r.returncode:
            print(f'test_ledger: the run hook exited {r.returncode} (the run stands): {(r.stderr or r.stdout).strip()[-300:]}')
    except (OSError, subprocess.SubprocessError) as e:
        print(f'test_ledger: the run hook failed (the run stands): {e}')


def cmd_run(args):
    reason = (args.reason or '').strip()
    if args.force and not reason:
        die('--force needs --reason "why these run again on code they passed on" (it goes in the ledger)')
    if not args.tests and not reason:
        die('no --tests: a whole binary runs only with --reason "why all of it" (it goes in the ledger); '
            'pick --tests by what changed')
    binary, build, source, targets, fp, names, requested = prepare(args, strict=True)
    path = ledger_path(build)
    rows_before = read_ledger(path)
    last = last_results(rows_before, fp)
    repo = repo_name(source, args.repo)
    to_run = []
    for t in requested:
        r = last.get(t)
        if r and r['result'] == 'ok' and not args.force:
            print(f'{t}: passed on this code {r["time"]}, not run')
        else:
            to_run.append(t)
    if not to_run:
        print(f'test_ledger: all {len(requested)} passed on this code (fingerprint {fp}); nothing run')
        return 0
    est = estimate_secs(rows_before, binary.name, repo, to_run)
    if est >= LONG_RUN_SECS and not reason:
        die(f'{len(to_run)} to run, about {est / 60:.0f} min from their last times: a run of 30 min or more needs '
            '--reason "why" (it goes in the ledger)')
    env = dict(os.environ)
    env.pop('MCG_TEST', None)
    env.pop('MCG_SKIP', None)
    env.pop('REKIT_TEST', None)
    for sanitizer in ('ASAN_OPTIONS', 'UBSAN_OPTIONS'):  # a finding exits with a code and leaves no crash report on the Mac
        env[sanitizer] = ':'.join(x for x in (env.get(sanitizer), 'abort_on_error=0') if x)
    if set(to_run) != set(names):
        env['MCG_TEST'] = ','.join(to_run)
        env['REKIT_TEST'] = env['MCG_TEST']  # the setup kit's rekit_tests read this name
    if args.force:
        print(f'test_ledger: --force: {len(to_run)} run whatever the ledger says; logged as forced: {args.reason}')
    capped = source / 'tests' / 'differential' / 'run_capped.py'
    if not capped.is_file():
        capped = TOOL_ROOT / 'tests' / 'differential' / 'run_capped.py'
    cmd = [sys.executable, str(capped), '--mem-gb', str(args.mem_gb), '--secs', str(args.secs), '--', str(binary)]
    started = utc_now()
    proc = subprocess.Popen(cmd, env=env, cwd=str(source), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, errors='replace', bufsize=1)
    seen, secs = {}, {}
    mark = time.monotonic()
    for line in proc.stdout:
        sys.stdout.write(line)
        m = RESULT_LINE.match(line.rstrip('\n'))
        if m:
            now_m = time.monotonic()
            seen[m.group(2)] = m.group(1)
            secs[m.group(2)] = round(now_m - mark, 2)  # a binary that buffers its output puts the time on its first lines
            mark = now_m
    code = proc.wait()
    ended = utc_now()
    now = datetime.datetime.now().astimezone().isoformat(timespec='seconds')
    commit = git(source, 'rev-parse', '--short=12', 'HEAD')
    rows = []
    for t, result in seen.items():
        row = {'test': t, 'repo': repo, 'fingerprint': fp, 'result': result, 'time': now, 'commit': commit,
               'binary': binary.name, 'secs': secs[t]}
        if reason:
            row['reason'] = reason
        if args.force:
            row['forced'] = True
        rows.append(row)
    append_ledger(path, rows)
    missing = [t for t in to_run if t not in seen]
    failed = [t for t, r in seen.items() if r != 'ok']
    stamp = '%Y-%m-%dT%H:%M:%SZ'
    run_hook({'id': f'{repo}-{binary.name}-{started.strftime("%Y%m%dT%H%M%SZ")}-{fp[:8]}',
              'started_at': started.strftime(stamp), 'ended_at': ended.strftime(stamp),
              'seconds': max(0, round((ended - started).total_seconds())),
              'passed': not (failed or missing or code),
              'command': f'tools/test_ledger.py run {binary.name} ' + (f'--tests {",".join(to_run)}' if args.tests
                                                                        else '(all its tests)'),
              'whole': not args.tests})
    print(f'test_ledger: {len(seen)} recorded in {path} (fingerprint {fp}); {len(failed)} failed'
          + (f'; not reported (left out, or the run stopped): {", ".join(missing)}' if missing else '')
          + (f'; run_capped exit {code}' if code else ''))
    return 1 if failed or missing or code else 0


# The self-test: a small Ninja project with two tests on the runner's MCG_TEST rules.
SELF_MAIN = r'''#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "value.h"
static bool any_in(const char* list, const char* name) {
  for (const char* p = list; *p;) {
    const char* e = std::strchr(p, ',');
    char part[128] = {};
    std::strncpy(part, p, e ? size_t(e - p) : std::strlen(p));
    if (*part && std::strcmp(name, part) == 0) return true;
    if (!e) break;
    p = e + 1;
  }
  return false;
}
static bool wanted(const char* n) {
  const char* only = std::getenv("MCG_TEST");
  const char* skip = std::getenv("MCG_SKIP");
  if (skip && any_in(skip, n)) return false;
  return !only || any_in(only, n);
}
#define TEST(name) static bool name()
TEST(alpha) { return kValue == 1; }
TEST(alpha_long) { return true; }
TEST(beta) { return true; }
int main() {
  struct { const char* n; bool (*f)(); } all[] = {{"alpha", alpha}, {"alpha_long", alpha_long}, {"beta", beta}};
  for (auto& t : all)
    if (wanted(t.n)) std::printf("%s %s\n", t.f() ? "ok  " : "FAIL", t.n);
  return 0;
}
'''


def selftest():
    tmp = Path(tempfile.mkdtemp(prefix='test-ledger-selftest-'))
    try:
        src, build, ledger = tmp / 'src', tmp / 'src' / 'build', tmp / 'ledger.jsonl'
        src.mkdir()
        (src / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(ledgerself CXX)\n'
                                            'set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS '
                                            '${CMAKE_CURRENT_SOURCE_DIR}/table.json)\n'
                                            'file(READ ${CMAKE_CURRENT_SOURCE_DIR}/table.json T)\n'
                                            'string(REPLACE "\\"" "" T "${T}")\n'
                                            'string(STRIP "${T}" T)\n'
                                            'file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/table.cpp '
                                            'CONTENT "extern const char kTable[]; const char kTable[] = \\"@T@\\";\\n" @ONLY)\n'
                                            'add_executable(selftests main.cpp ${CMAKE_BINARY_DIR}/table.cpp)\n'
                                            'target_compile_definitions(selftests PRIVATE MCG_VERSION="v0-1-gabc" '
                                            'MCG_BUILD_NUMBER=47)\n')
        (src / 'main.cpp').write_text(SELF_MAIN)
        (src / 'value.h').write_text('constexpr int kValue = 1;  // a\n')
        (src / 'table.json').write_text('{a: 1}\n')
        (src / 'assets' / 'ui').mkdir(parents=True)
        (src / 'assets' / 'ui' / 'menu.rml').write_text('<rml>a</rml>\n')
        (src / 'data').mkdir()
        (src / 'data' / 'table.json').write_text('{"a": 1}\n')
        (src / 'tools' / 'package').mkdir(parents=True)
        (src / 'tools' / 'package' / 'check.py').write_text('print("a")\n')
        (src / 'tools' / 'notes.txt').write_text('a\n')
        (src / 'tools' / 'test_ledger.py').write_text('# a\n')
        (src / 'extern' / 're-setup-kit' / 'tools').mkdir(parents=True)
        (src / 'extern' / 're-setup-kit' / 'tools' / 'manifest.ps1').write_text('# a\n')
        (src / 'tests' / 'differential').mkdir(parents=True)
        (src / 'tests' / 'differential' / 'test_dot.py').write_text('# a\n')
        quiet = dict(capture_output=True, text=True)
        if subprocess.run(['cmake', '-S', str(src), '-B', str(build), '-G', 'Ninja'], **quiet).returncode:
            die('selftest: cmake failed')
        bin_ = build / 'selftests'
        env = dict(os.environ, MCG_TEST_LEDGER=str(ledger))
        env.pop('MCG_TEST_LEDGER_HOOK', None)  # the machine's own hook never sees the self-test's runs
        me = [sys.executable, str(Path(__file__).resolve())]

        def build_it():
            r = subprocess.run(['cmake', '--build', str(build)], **quiet)
            if r.returncode:
                die('selftest: build failed: ' + r.stdout[-400:])

        def run(*extra):
            if '--tests' not in extra and '--reason' not in extra:
                extra = (*extra, '--reason', 'selftest: all three')
            r = subprocess.run(me + ['run', str(bin_), *extra], env=env, **quiet)
            return r.returncode, r.stdout + r.stderr

        def lines():
            return read_ledger(ledger)

        checks = []

        def check(name, cond, out=''):
            checks.append(bool(cond))
            print(('ok   ' if cond else 'FAIL ') + name)
            if not cond and out:
                print(out)

        build_it()
        code, out = run()
        check('a first run passes and records all three', code == 0 and
              sorted(r['test'] for r in lines()) == ['alpha', 'alpha_long', 'beta'] and
              all(r['result'] == 'ok' for r in lines()), out)
        code, out = run()
        check('a second run skips all three', code == 0 and len(lines()) == 3 and
              out.count(', not run\n') == 3 and 'nothing run' in out, out)
        fp1 = lines()[0]['fingerprint']
        (src / 'CMakeLists.txt').write_text((src / 'CMakeLists.txt').read_text().replace('v0-1-gabc', 'v0-2-gdef'))
        build_it()
        code, out = run()
        check('a new version define alone runs nothing', code == 0 and len(lines()) == 3, out)
        (src / 'CMakeLists.txt').write_text((src / 'CMakeLists.txt').read_text().replace('MCG_BUILD_NUMBER=47',
                                                                                        'MCG_BUILD_NUMBER=49'))
        build_it()
        code, out = run()
        check('a new build number (the commit count) alone runs nothing', code == 0 and len(lines()) == 3 and
              'nothing run' in out, out)
        (src / 'value.h').write_text('constexpr int kValue = 1;  // b\n')
        n_before = len(lines())
        code, out = run()
        check('a run on a build older than its sources is refused and records nothing', code != 0 and
              'out of date' in out and len(lines()) == n_before, out)
        build_it()
        code, out = run()
        check('a one-character header change reruns all three', code == 0 and len(lines()) == 6 and
              lines()[-1]['fingerprint'] != fp1, out)
        code, out = run('--tests', 'alpha')
        check('--tests alpha after that: passed, not run', code == 0 and len(lines()) == 6 and
              'alpha: passed on this code' in out, out)
        (src / 'value.h').write_text('constexpr int kValue = 2;  // b\n')
        build_it()
        code, out = run('--tests', 'alpha')
        new = lines()[6:]
        check('--tests alpha on new code runs alpha alone (alpha_long skipped), its FAIL recorded',
              code == 1 and [(r['test'], r['result']) for r in new] == [('alpha', 'FAIL')], out)
        code, out = run('--tests', 'alpha')
        check('a failed test runs again', code == 1 and len(lines()) == 8, out)
        (src / 'value.h').write_text('constexpr int kValue = 1;  // b\n')
        build_it()
        code, out = run('--tests', 'beta', '--force')
        check('--force without --reason is refused, nothing run', code == 2 and len(lines()) == 8 and
              '--reason' in out, out)
        code, out = run('--tests', 'beta', '--force', '--reason', 'selftest: the reason')
        check('--force runs a passed test and marks it forced, with its reason', code == 0 and len(lines()) == 9 and
              lines()[-1].get('forced') is True and lines()[-1].get('reason') == 'selftest: the reason', out)
        n = len(lines())
        (src / 'table.json').write_text('{a: 2}\n')
        build_it()
        code, out = run()
        check('a change in a file CMake builds in while configuring reruns all three', code == 0 and
              len(lines()) == n + 3, out)
        n = len(lines())
        (src / 'assets' / 'ui' / 'menu.rml').write_text('<rml>b</rml>\n')
        code, out = run()
        check('a one-character change in assets/ reruns all three (assets/ is always in)', code == 0 and
              len(lines()) == n + 3, out)
        code, out = run('--data', 'data')
        check('--data adds a folder: all three run on the new fingerprint', code == 0 and len(lines()) == n + 6, out)
        code, out = run('--data', 'data')
        check('the same --data again runs nothing', code == 0 and len(lines()) == n + 6, out)
        (src / 'data' / 'table.json').write_text('{"a": 2}\n')
        code, out = run('--data', 'data')
        check('a change in a --data file reruns them', code == 0 and len(lines()) == n + 9, out)
        r = subprocess.run(me + ['run', str(bin_)], env=env, **quiet)
        check('a whole binary without --reason is refused, nothing run', r.returncode == 2 and
              '--reason' in r.stderr and len(lines()) == n + 9, r.stdout + r.stderr)
        check('a run records each test\'s time and its reason', all(isinstance(x.get('secs'), (int, float))
              for x in lines()) and lines()[-1].get('reason') == 'selftest: all three', '')
        (src / 'data' / 'table.json').write_text('{"a": 3}\n')
        append_ledger(ledger, [{'test': 'alpha', 'repo': lines()[-1]['repo'], 'binary': 'selftests',
                                'fingerprint': 'old', 'result': 'ok', 'time': 't', 'secs': 1900}])
        code, out = run('--data', 'data', '--tests', 'alpha,beta')
        check('a run estimated at 30 min or more without --reason is refused', code == 2 and
              'needs --reason' in out and len(lines()) == n + 10, out)
        code, out = run('--data', 'data', '--tests', 'beta')
        check('the same code, only the short test: runs', code == 0 and len(lines()) == n + 11, out)
        code, out = run('--data', 'data', '--tests', 'alpha', '--reason', 'selftest: the long one')
        check('the long one with --reason runs, the reason on its line', code == 0 and len(lines()) == n + 12 and
              lines()[-1].get('reason') == 'selftest: the long one', out)
        r = subprocess.run(me + ['status', str(bin_)], env=env, **quiet)
        check('status names what passed on this code', 'alpha: passed on this code' in r.stdout and
              'beta: passed on this code' in r.stdout, r.stdout + r.stderr)
        n = len(lines())
        (src / 'tools' / 'package' / 'check.py').write_text('print("b")\n')
        code, out = run('--data', 'data', '--tests', 'beta')
        check('a one-character change in a tools/ script reruns a passed test', code == 0 and len(lines()) == n + 1, out)
        (src / 'extern' / 're-setup-kit' / 'tools' / 'manifest.ps1').write_text('# b\n')
        code, out = run('--data', 'data', '--tests', 'beta')
        check('so does one in the kit\'s tools/ script', code == 0 and len(lines()) == n + 2, out)
        (src / 'tests' / 'differential' / 'test_dot.py').write_text('# b\n')
        code, out = run('--data', 'data', '--tests', 'beta')
        check('but one in a tests/differential/ script does not, for a binary that is no differential one',
              code == 0 and len(lines()) == n + 2, out)
        check('the differential folder is in a differential binary\'s scripts, and not in another\'s',
              any('test_dot.py' in f for f in tool_files(src, 'mcgdifftests')) and
              not any('test_dot.py' in f for f in tool_files(src, 'mcgtests')), 'tool_files')
        (src / 'tools' / 'notes.txt').write_text('b\n')
        (src / 'tools' / 'test_ledger.py').write_text('# b\n')
        code, out = run('--data', 'data', '--tests', 'beta')
        check('a tools/ file that is no script, and the ledger itself, run nothing', code == 0 and
              len(lines()) == n + 2, out)
        r = subprocess.run(me + ['run', str(bin_), '--tests', 'gamma'], env=env, **quiet)
        check('an unknown test is refused', r.returncode == 2 and 'not a test' in r.stderr, r.stderr)
        # The run hook: the run as JSON on its stdin; a failing or missing hook leaves the result alone.
        got = tmp / 'hook.json'
        hook = f'"{sys.executable}" -c "import sys; open(sys.argv[1], \'w\').write(sys.stdin.read())" "{got}"'
        (src / 'value.h').write_text('constexpr int kValue = 1;  // c\n')
        build_it()
        r = subprocess.run(me + ['run', str(bin_), '--tests', 'beta'], env=dict(env, MCG_TEST_LEDGER_HOOK=hook),
                           **quiet)
        run_ = json.loads(got.read_text()) if got.is_file() else {}
        stamp = re.compile(r'^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ$')
        check('the hook gets the run: id, UTC times, seconds, passed, command, whole',
              r.returncode == 0 and sorted(run_) == ['command', 'ended_at', 'id', 'passed', 'seconds',
                                                     'started_at', 'whole'] and
              run_['passed'] is True and run_['whole'] is False and 'beta' in run_['command'] and
              all(stamp.match(run_[k]) for k in ('started_at', 'ended_at')) and
              run_['started_at'] <= run_['ended_at'] and isinstance(run_['seconds'], int) and run_['id'],
              r.stdout + r.stderr + repr(run_))
        got.unlink(missing_ok=True)
        (src / 'value.h').write_text('constexpr int kValue = 2;  // c\n')
        build_it()
        r = subprocess.run(me + ['run', str(bin_), '--tests', 'alpha'], env=dict(env, MCG_TEST_LEDGER_HOOK=hook),
                           **quiet)
        run_ = json.loads(got.read_text()) if got.is_file() else {}
        check('a failing run reaches the hook as passed false, whole false', r.returncode == 1 and
              run_.get('passed') is False and run_.get('whole') is False, r.stdout + r.stderr + repr(run_))
        (src / 'value.h').write_text('constexpr int kValue = 1;  // d\n')
        build_it()
        n = len(lines())
        r = subprocess.run(me + ['run', str(bin_), '--tests', 'beta'],
                           env=dict(env, MCG_TEST_LEDGER_HOOK=f'"{sys.executable}" -c "raise SystemExit(3)"'), **quiet)
        check('a hook that fails leaves the run passed and recorded', r.returncode == 0 and len(lines()) == n + 1 and
              'hook exited 3' in r.stdout, r.stdout + r.stderr)
        (src / 'value.h').write_text('constexpr int kValue = 1;  // e\n')
        build_it()
        r = subprocess.run(me + ['run', str(bin_), '--tests', 'beta'],
                           env=dict(env, MCG_TEST_LEDGER_HOOK=str(tmp / 'no-such-hook')), **quiet)
        check('a hook that isn\'t there leaves the run passed and recorded', r.returncode == 0 and
              len(lines()) == n + 2, r.stdout + r.stderr)
        # One project in two checkouts on either side of a header outside both ('A-' < 'm-' < 'z-' as paths, as
        # /Volumes/ < /opt/ < /private/): the same fingerprint.
        outside = tmp / 'm-include'
        outside.mkdir()
        (outside / 'outside.h').write_text('constexpr int kOutside = 1;\n')
        prints = []
        for name in ('A-src', 'z-src'):
            co = tmp / name
            co.mkdir()
            (co / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(ledgerpaths CXX)\n'
                                               'add_executable(paths main.cpp)\n'
                                               f'target_include_directories(paths PRIVATE "{outside.as_posix()}")\n')
            (co / 'main.cpp').write_text('#include "outside.h"\nint main() { return kOutside - 1; }\n')
            cb = co / 'build'
            if subprocess.run(['cmake', '-S', str(co), '-B', str(cb), '-G', 'Ninja'], **quiet).returncode or \
                    subprocess.run(['cmake', '--build', str(cb)], **quiet).returncode:
                die(f'selftest: {name} failed to build')
            prints.append(fingerprint(cb.resolve(), co.resolve(), ['paths'])[0])
        check('a checkout\'s place, before or after a header outside it, changes no fingerprint',
              prints[0] == prints[1], repr(prints))
        print(f'selftest: {sum(checks)} of {len(checks)} passed')
        return 0 if all(checks) else 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    for name in ('run', 'status'):
        p = sub.add_parser(name)
        p.add_argument('binary')
        p.add_argument('--tests', help='whole test names, comma-separated (default: all of the binary\'s)')
        p.add_argument('--programs', help='programs the tests start, by path or target name, comma-separated')
        p.add_argument('--data', help='files or folders the tests read, comma-separated (assets/ is always in)')
        p.add_argument('--repo', help='the repo name for the ledger (default: the remote main HEAD is nearest)')
        if name == 'run':
            p.add_argument('--force', action='store_true', help='run passed tests too (logged as forced; needs --reason)')
            p.add_argument('--reason', help='why: required with --force, without --tests, and for a run estimated at '
                                            '30 min or more; written to the ledger')
            p.add_argument('--mem-gb', type=float, default=8)
            p.add_argument('--secs', type=float, default=1800)
    sub.add_parser('selftest')
    args = ap.parse_args()
    if args.cmd == 'selftest':
        return selftest()
    return cmd_run(args) if args.cmd == 'run' else cmd_status(args)


if __name__ == '__main__':
    sys.exit(main())
