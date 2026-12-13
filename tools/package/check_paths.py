#!/usr/bin/env python3
# Fails when any file under a package folder carries a local path or the
# building user's name (docs/packaging.md): every byte of every file, as
# ASCII and as UTF-16, so a library's built-in strings count too. The public
# GitHub addresses (github.com/<user>, api.github.com/repos/<user>, and
# raw.githubusercontent.com/<user>, where the launcher's catalog has its copy)
# are the one allowed use of the name. A compiler may store such an address in
# overlapping pieces (GCC's immediate stores of a short string), so the name
# may follow the address and a first part of itself. Fails too on a file of
# the original game by its name, so no package can carry one.
# Usage: check_paths.py <folder> [extra name ...]   (tools/build_package.py)
import getpass, os, re, sys

root = sys.argv[1]
names = {n for n in [getpass.getuser(), os.environ.get('SUDO_USER', ''),
                     os.path.basename(os.path.expanduser('~'))] + sys.argv[2:] if len(n) >= 4}
words = [b'/Volumes/', b'/Users/', b'/home/', b'C:\\Users\\', b'C:/Users/'] + [n.encode() for n in sorted(names)]
pat = re.compile(b'|'.join(re.escape(w) for w in words))
pat16 = re.compile(b'|'.join(re.escape(w.decode().encode('utf-16-le')) for w in words))
allowed = re.compile(rb'(?:github\.com/(?:repos/)?|raw\.githubusercontent\.com/)([A-Za-z0-9-]{0,16})$', re.I)

# The game's files by name: its programs, and the kinds its data files come in
# (src/Setup/GameFilesTable.cpp; .def and .gam are a copy's leavings and saves).
# events.json isn't among the import's: data/ui has one of ours by that name.
game_file = re.compile(r'mcx\.exe|.+\.(cab|fst|iso|nrg|pak|smk)', re.I)

bad = []
for d, _, files in os.walk(root):
    for f in files:
        p = os.path.join(d, f)
        if game_file.fullmatch(f):
            bad.append(f"{os.path.relpath(p, root)}: a file of the original game")
            continue
        if os.path.islink(p):
            continue
        data = open(p, 'rb').read()
        for m in pat.finditer(data):
            a = allowed.search(data[max(0, m.start() - 40):m.start()])
            if a and m.group().lower().startswith(a.group(1).lower()):
                continue
            ctx = data[max(0, m.start() - 30):m.end() + 50]
            bad.append(f"{os.path.relpath(p, root)}: {ctx.decode('latin-1')!r}")
            break
        else:
            if pat16.search(data):
                bad.append(f"{os.path.relpath(p, root)}: (UTF-16)")
for b in bad:
    print('not allowed in the package:', b)
if bad:
    sys.exit(1)
print(f"check_paths: no local path, user name or game file in {root}")
