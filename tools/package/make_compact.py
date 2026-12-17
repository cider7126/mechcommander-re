#!/usr/bin/env python3
"""The compact original (docs/compact.md): MechCommander Gold's files as the setup leaves them, made small for hosting.

    make_compact.py make --mcg build/mcg --mcgpak build/mcgpak --source MCGold-or-disc.zip --out mcg-compact-1.tar.xz
                         --game-min 1.0.1 [--work DIR] [--flac flac] [--by reverse-engineered.com]

From a disc image (the reference zip, or archive.org's MCGold.rar's ISO), through the game's own setup (`mcg --setup
--install`, as the launcher asks), less what the rebuild never reads (LEAVE_OUT), with
  - each music WAV as FLAC (only when the FLAC decodes back to the same bytes; a WAV that does not stays a WAV),
  - each packet file holding packed packets (the tile files) as its packets, unpacked by mcgpak (only when mcgpak
    packs them back to the same bytes),
  - mcg-compact.txt first (lines of plain text, tab separated, docs/compact.md): the format, the game and its version, the
    source, the encoders, then one line for every file: how it is stored, its final size and SHA-256 (the disc's, so the
    setup proves each rebuilt file), its final path and where it is stored.
The archive is a .tar.xz: entries sorted, times and owners zero, Python's lzma (preset 9e), so the same input and the same
encoders give the same bytes. It prints the catalog's source entry.

    make_compact.py check --mcg build/mcg --source ... --compact mcg-compact-1.tar.xz [--work DIR] [--disc-install DIR]

The equality check: the disc image and the compact each installed by the game's own setup, the two trees compared
(every file byte for byte; the compact's has nothing extra and lacks only LEAVE_OUT), and --status on both.
"""
import argparse
import hashlib
import io
import json
import lzma
import os
import re
import shutil
import subprocess
import sys
import tarfile

FORMAT = 'mcg-compact 1'
MANIFEST = 'mcg-compact.txt'
GAME_VERSION = '2.99.7.2601'
# the setup's own records, written again by every install
SETUP_MADE = ['mcg-install.txt', 'rebuild-files.sha256']
# What the rebuild never reads (lower-case paths relative to the install), docs/compact.md:
LEAVE_OUT = [
    r'hsbrmp\.exe',  # the original's help-browser launcher
    r'mplaynow\.exe', r'mplaynow\.ini', r'mplaynow/.*',  # the Mplayer service's launcher (the port's hook is unset)
    r'thezone/.*', r'thezone\.url', r'mplayer\.url',  # the MSN Gaming Zone installer and the services' shortcuts
]
MUSIC = re.compile(r'data/sound/music\d+\.wav', re.I)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def run(cmd, **kw):
    print('  $', ' '.join(str(c) for c in cmd), flush=True)
    r = subprocess.run([str(c) for c in cmd], **kw)
    if r.returncode != 0:
        sys.exit(f'make_compact: failed ({r.returncode}): {cmd[0]}')
    return r


def left_out(rel):
    l = rel.lower()
    return any(re.fullmatch(p, l) for p in LEAVE_OUT)


def setup_install(a, source, wd):
    """The game's own setup of `source`, as the launcher asks it; the folder it made."""
    shutil.rmtree(wd, ignore_errors=True)
    os.makedirs(wd)
    env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy')
    r = run([a.mcg, '--setup', '--install', source, '--folder', wd, '--write-dir', wd], capture_output=True, text=True, env=env)
    last = [json.loads(l) for l in r.stdout.splitlines() if l.startswith('{')]
    if not last or not last[-1].get('ok'):
        sys.exit(f'make_compact: the setup did not install {source}: {last[-1] if last else r.stdout[-400:]}')
    print(f'    {last[-1].get("words", "")} -> {last[-1].get("summary", "")}')
    return last[-1]['where']


def walk(tree):
    out = []
    for root, _, names in os.walk(tree):
        for n in names:
            p = os.path.join(root, n)
            out.append((os.path.relpath(p, tree).replace(os.sep, '/'), p))
    return sorted(out)


def flac_version(flac):
    out = subprocess.run([flac, '--version'], capture_output=True, text=True).stdout.strip()
    return out or 'unknown'


def make(a):
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    print(f'make_compact: {a.source}', flush=True)
    src_sha = sha256_file(a.source)
    tree = setup_install(a, a.source, os.path.join(work, 'disc'))
    stage = os.path.join(work, 'stage')
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(stage)
    entries, dropped = [], []  # entries: (manifest record, [(archive name, file)])
    for rel, p in walk(tree):
        if rel in SETUP_MADE:
            continue
        if left_out(rel):
            dropped.append(rel)
            continue
        size, sha = os.path.getsize(p), sha256_file(p)
        rec = {'path': rel, 'size': size, 'sha256': sha, 'form': 'file'}
        files = [(rel, p)]
        if MUSIC.fullmatch(rel):
            flac = os.path.join(stage, rel[:-4] + '.flac')
            os.makedirs(os.path.dirname(flac), exist_ok=True)
            run([a.flac, '-8', '-s', '-f', '--no-padding', '-o', flac, p], stdout=subprocess.DEVNULL)
            back = flac + '.wav'
            run([a.flac, '-d', '-s', '-f', '-o', back, flac], stdout=subprocess.DEVNULL)
            if sha256_file(back) == sha:
                rec['form'], files = 'flac', [(rel[:-4] + '.flac', flac)]
                rec['stored'] = rel[:-4] + '.flac'
            else:
                print(f'    {rel}: the FLAC does not decode back to the same bytes: kept as a WAV')
            os.remove(back)
        elif rel.lower().endswith('.pak'):
            folder = os.path.join(stage, rel + '.packets')
            run([a.mcgpak, 'unpack', p, folder], stdout=subprocess.DEVNULL)
            index = open(os.path.join(folder, 'mcgpak-index.txt')).read().splitlines()
            if not any(l.startswith('packed ') for l in index):
                shutil.rmtree(folder)
            else:
                again = os.path.join(stage, 'again.pak')
                run([a.mcgpak, 'pack', folder, again], stdout=subprocess.DEVNULL)
                if sha256_file(again) == sha:
                    rec['form'], rec['stored'] = 'packets', rel + '.packets'
                    files = [(rel + '.packets/' + os.path.relpath(os.path.join(r, n), folder).replace(os.sep, '/'),
                              os.path.join(r, n)) for r, _, ns in os.walk(folder) for n in ns]
                else:
                    print(f'    {rel}: mcgpak does not pack it back to the same bytes: kept as it is')
                    shutil.rmtree(folder)
                os.remove(again)
        entries.append((rec, sorted(files)))
    lines = [FORMAT, f'game\tmcg\t{GAME_VERSION}', f'made-by\t{a.by}',
             f'source\t{os.path.basename(a.source)}\t{src_sha}', f'encoder\t{flac_version(a.flac)}',
             f'encoder\tliblzma via Python {sys.version.split()[0]}']
    lines += [f'left-out\t{d}' for d in dropped]
    for r, _ in entries:
        lines.append('\t'.join(['file', r['form'], str(r['size']), r['sha256'], r['path'], r.get('stored', r['path'])]))
    manifest = '\n'.join(lines) + '\n'
    out = os.path.abspath(a.out)
    members = sorted(f for _, fs in entries for f in fs)
    with lzma.open(out + '.part', 'wb', format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64,
                   preset=9 | lzma.PRESET_EXTREME) as xz:
        with tarfile.open(fileobj=xz, mode='w', format=tarfile.GNU_FORMAT) as tar:
            def add(name, data=None, path=None):
                ti = tarfile.TarInfo(name)
                ti.mtime, ti.uid, ti.gid, ti.uname, ti.gname, ti.mode = 0, 0, 0, '', '', 0o644
                if data is not None:
                    ti.size = len(data)
                    tar.addfile(ti, io.BytesIO(data))
                else:
                    ti.size = os.path.getsize(path)
                    with open(path, 'rb') as f:
                        tar.addfile(ti, f)
            add(MANIFEST, data=manifest.encode())
            for name, p in members:
                add(name, path=p)
    os.replace(out + '.part', out)
    size, sha = os.path.getsize(out), sha256_file(out)
    shutil.rmtree(stage, ignore_errors=True)
    kinds = {k: sum(1 for r, _ in entries if r['form'] == k) for k in ('file', 'flac', 'packets')}
    print(f'make_compact: {out}: {size} bytes, {len(entries)} files ({kinds}), {len(dropped)} left out')
    print(json.dumps({'url': a.url_base + os.path.basename(out), 'sha256': sha, 'size': size,
                      'name': os.path.basename(out), 'game_min': a.game_min}, indent=2))


def status(mcg, folder, scratch):
    env = dict(os.environ, SDL_VIDEO_DRIVER='dummy', SDL_AUDIO_DRIVER='dummy')
    r = subprocess.run([mcg, '--status', '--game', folder, '--write-dir', scratch], capture_output=True, text=True, env=env)
    lines = [l for l in r.stdout.splitlines() if l.startswith('{')]
    return json.loads(lines[-1]) if lines else {'error': r.stderr.strip()}


def check(a):
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    disc = a.disc_install or setup_install(a, a.source, os.path.join(work, 'disc'))
    comp = setup_install(a, a.compact, os.path.join(work, 'compact'))
    with tarfile.open(a.compact, 'r:xz') as tar:
        manifest = tar.extractfile(tar.next()).read().decode().splitlines()
    bad = []
    have = {rel for rel, _ in walk(comp) if rel not in SETUP_MADE}
    want = {rel for rel, _ in walk(disc) if rel not in SETUP_MADE and not left_out(rel)}
    listed = {l.split('\t')[4] for l in manifest if l.startswith('file\t')}
    for rel in sorted(want - have):
        bad.append(f'missing from the compact install: {rel}')
    for rel in sorted(have - want):
        bad.append(f'extra in the compact install: {rel}')
    for rel in sorted(want & have):
        if sha256_file(os.path.join(disc, rel)) != sha256_file(os.path.join(comp, rel)):
            bad.append(f'differs: {rel}')
    if listed != want:
        bad.append('the manifest lists other files than the disc install less LEAVE_OUT')
    same = [status(a.mcg, disc, os.path.join(work, 'st1')), status(a.mcg, comp, os.path.join(work, 'st2'))]
    for name, st in zip(('disc', 'compact'), same):
        print(f'check: --status {name}: files {st.get("files", st)}')
    if same[0].get('files', {}).get('state') != 'ready' or [x.get('files', {}).get('state') for x in same] != ['ready', 'ready'] \
            or same[0]['files'].get('data') != same[1]['files'].get('data'):
        bad.append('--status differs or is not ready')
    print(f'check: {len(want & have)} files compared, {len(bad)} problems')
    for b in bad:
        print('  ' + b)
    sys.exit(1 if bad else 0)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='cmd', required=True)
    m = sub.add_parser('make')
    m.add_argument('--mcg', required=True)
    m.add_argument('--mcgpak', required=True)
    m.add_argument('--source', required=True)
    m.add_argument('--out', required=True)
    m.add_argument('--game-min', required=True)
    m.add_argument('--work', default='make-compact-work')
    m.add_argument('--flac', default='flac')
    m.add_argument('--by', default='reverse-engineered.com')
    m.add_argument('--url-base', default='https://reverse-engineered.com/launcher/originals/')
    c = sub.add_parser('check')
    c.add_argument('--mcg', required=True)
    c.add_argument('--source', required=True)
    c.add_argument('--compact', required=True)
    c.add_argument('--work', default='make-compact-work')
    c.add_argument('--disc-install')
    a = p.parse_args()
    make(a) if a.cmd == 'make' else check(a)


if __name__ == '__main__':
    main()
