"""Build and smoke-test a redistributable package for Windows or Linux, without any of the game's files.

    build_package.py --sdl SDL_SOURCE --label LABEL [--game GAME_DIR] [--installer] [--appimage-tools DIR]
    build_package.py --smoke EXTRACTED_PACKAGE_DIR [--game GAME_DIR]

LABEL is a release's tag (mcg-v1.0.0, which must be VERSION's, and the tree at that tag) or any other name (a test
build, which holds no version stamp). The package holds the program, its libraries, setup-kit-settings.json, the
licenses and the files record (rebuild-files.sha256); never the game. The smoke test starts the extracted archive:
--help prints its usage, --status answers the launcher's ask, and with a game folder (--game, or MCG_GAME) the game
starts headless from an empty write folder and runs its first steps. docs/packaging.md.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile
import zipfile

PROGRAM = "mcg"
STEM = "MCG-Rebuild"
README = """MechCommander Gold Rebuild

The MechCommander Gold game, rebuilt to run natively. It holds none of the original game: it uses your own copy
(the disc, its image or an install), which the program asks for the first time it starts.

  mcg                  start the game (it looks for the game in the current folder; --game DIR says where)
  mcg --help           every option
  mcg --status         what the launcher asks: the game's files and the version

Licenses: the licenses folder. Source and issues: https://github.com/telltaleatheist/mechcommander-re
"""
FILES_RECORD = "rebuild-files.sha256"
FILES_MANIFEST = "extern/re-setup-kit/tools/files_manifest.py"
MSVC_RUNTIME = ("msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll")
FIRST_RUN_FRAMES = 90


def run(*args, **kwargs):
    print("+", " ".join(str(a) for a in args), flush=True)
    return subprocess.run([str(a) for a in args], check=True, **kwargs)


def platform_name():
    if os.name == "nt":
        return "win64"
    if sys.platform == "darwin":
        return "mac"
    return "linux-x86_64"


def program_version(label):
    """What the program reports: a release tag's X.Y.Z (mcg-v1.0.0 -> 1.0.0), else the label."""
    found = re.fullmatch(r"mcg-v(\d+\.\d+\.\d+)", label)
    return found.group(1) if found else label


def release_tag(label):
    return label if re.fullmatch(r"mcg-v\d+\.\d+\.\d+", label, re.ASCII) else ""


def file_stem(label):
    """MCG-Rebuild-v1.0.0 for the tag mcg-v1.0.0 (the launcher's MCG-Rebuild-{tag}-<platform>), else MCG-Rebuild-<label>."""
    version = program_version(label)
    return f"{STEM}-v{version}" if version != label else f"{STEM}-{label}"


def check_version_file(root, label):
    """A release's tag is VERSION's: a tag that names another version is refused."""
    tag = release_tag(label)
    if not tag:
        return
    version = (root / "VERSION").read_text(encoding="utf-8").strip()
    if tag != f"mcg-v{version}":
        raise RuntimeError(f"{tag} is not mcg-v{version}, the VERSION file's")


def check_release_tree(root, label):
    """A release's package is made from its tag and nothing else: the tree is at that tag with no file changed,
    added or missing (the submodules' too). Any other label packages whatever is there."""
    tag = release_tag(label)
    if not tag:
        return

    def git(*args):
        try:
            return subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True, check=True).stdout.strip()
        except (OSError, subprocess.CalledProcessError) as e:
            why = (getattr(e, "stderr", None) or str(e)).strip()
            raise RuntimeError(f"{tag} can only be packaged from its tag in a git tree: {why}") from None

    if Path(git("rev-parse", "--show-toplevel")).resolve() != Path(root).resolve():
        raise RuntimeError(f"{tag} can only be packaged from its tag in a git tree: {root} is not the top of one")
    head, tagged = git("rev-parse", "HEAD"), git("rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}")
    if head != tagged:
        raise RuntimeError(f"{tag} is {tagged[:9]}, but the tree is at {head[:9]}")
    changed = git("status", "--porcelain", "--untracked-files=normal").splitlines()
    if changed:
        raise RuntimeError(f"{tag} can't be packaged from a tree with changes: " + "; ".join(l.strip() for l in changed[:5])
                           + (" ..." if len(changed) > 5 else ""))


def check_stamp(binary, label):
    """The launcher reads a program's version from this string in its file: a release holds its tag, no other build any."""
    stamps = set(re.findall(rb"MW3-PROGRAM-VERSION:([^\0]*)\0", binary.read_bytes()))
    wanted = {release_tag(label).encode()} if release_tag(label) else set()
    if stamps != wanted:
        raise RuntimeError(f"The program's version stamp is {sorted(stamps)}, wanted {sorted(wanted)}")


def configure_and_build(root, build, sdl, label):
    args = ["cmake", "-S", str(root), "-B", str(build), f"-DMCG_SDL_SOURCE_DIR={sdl}", "-DMCG_TRIM_PATHS=ON", f"-DMCG_RELEASE_TAG={release_tag(label)}"]
    if sys.platform == "darwin":
        args += ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_OSX_DEPLOYMENT_TARGET=12.0",
                 "-DCMAKE_OSX_ARCHITECTURES=" + ";".join(MAC_ARCHITECTURES)]
    elif os.name == "nt":
        args += ["-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", "-DMCG_WINDOWS_GUI=ON"]  # in a vcvars64 prompt
    else:
        args += ["-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_BUILD_RPATH=$ORIGIN", "-DCMAKE_BUILD_RPATH_USE_ORIGIN=ON"]
    run(*args)
    run("cmake", "--build", str(build), "--config", "Release", "--target", PROGRAM, "--parallel", "4")
    return build / (PROGRAM + (".exe" if os.name == "nt" else ""))


ARCHIVE_LICENCES = {"libarchive-3.7.9/COPYING": "libarchive-COPYING", "zlib-1.3.1/LICENSE": "zlib-LICENSE",
                    "xz-5.8.1/COPYING": "xz-COPYING", "xz-5.8.1/COPYING.0BSD": "xz-COPYING.0BSD"}


def archive_licences(build, notices):
    """The archive libraries' licenses into `notices`. A build without the pinned static libarchive (none, or a
    system one) is refused: the kit could not read a zip, and its licenses would be missing."""
    lib = ""
    cache = build / "CMakeCache.txt"
    if cache.is_file():
        for line in cache.read_text(encoding="utf-8", errors="replace").splitlines():
            if line.startswith("REKIT_LIBARCHIVE_LIB:"):
                lib = line.split("=", 1)[1].strip()
    if not lib or lib.endswith("-NOTFOUND"):
        raise RuntimeError("Missing libarchive: build it first (tools/deps/build_archive.sh linux, "
                           "tools\\windows\\build_deps_archive.cmd) so the kit reads a zip")
    licences = Path(lib).parent.parent / "share/licenses"
    for source, name in ARCHIVE_LICENCES.items():
        if not (licences / source).is_file():
            raise RuntimeError(f"Missing license: {licences / source} (libarchive {lib} is not the pinned static build)")
        shutil.copy2(licences / source, notices / name)


def kit_notice_files(build):
    """The files the kit lists for a package beside the program (REKIT_NOTICE_FILES in the build's CMake cache)."""
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    found = re.search(r"^REKIT_NOTICE_FILES:INTERNAL=(.*)$", cache, re.M)
    files = [Path(f) for f in found.group(1).split(";") if f] if found else []
    if not files:
        raise RuntimeError(f"The kit lists no notice files in {build / 'CMakeCache.txt'} (REKIT_NOTICE_FILES)")
    return {"re-setup-kit-" + f.name: f for f in files}


NOTICES = ("LICENSE", "SDL-LICENSE.txt", "hidapi-LICENSE-bsd.txt", "enet-LICENSE", "re-setup-kit-LICENSE", "stb-LICENSE",
           "miniz-LICENSE", "monocypher-LICENCE.md", "re-setup-kit-OFL.txt")


def check_notices(licenses):
    wanted = [*NOTICES, *ARCHIVE_LICENCES.values()]
    missing = [n for n in wanted if not (licenses / n).is_file() or not (licenses / n).stat().st_size]
    if missing:
        raise RuntimeError("Missing notices in the package: " + ", ".join(missing))


def stage_common(root, build, sdl, stage):
    """The settings, the read-me and the notices into `stage`."""
    shutil.copy2(root / "LICENSE", stage / "LICENSE")
    shutil.copy2(root / "setup-kit-settings.json", stage / "setup-kit-settings.json")
    (stage / "README.txt").write_text(README, encoding="utf-8")
    (stage / "data/setup").mkdir(parents=True)  # the setup screens' badge (tools/package/ICONS.md)
    shutil.copy2(root / "data/setup/badge.png", stage / "data/setup/badge.png")
    notices = stage / "licenses"
    notices.mkdir()
    kit = root / "extern/re-setup-kit"
    for name, source in [("LICENSE", root / "LICENSE"), ("SDL-LICENSE.txt", sdl / "LICENSE.txt"),
                         ("hidapi-LICENSE-bsd.txt", sdl / "src/hidapi/LICENSE-bsd.txt"),
                         ("enet-LICENSE", root / "third_party/enet/LICENSE"),
                         ("re-setup-kit-LICENSE", kit / "LICENSE"), ("stb-LICENSE", kit / "third_party/stb/LICENSE"),
                         ("miniz-LICENSE", kit / "third_party/miniz/LICENSE"),
                         ("monocypher-LICENCE.md", kit / "third_party/monocypher/LICENCE.md"),
                         *kit_notice_files(build).items()]:
        if not source.is_file():
            raise RuntimeError(f"Missing license: {source}")
        shutil.copy2(source, notices / name)
    archive_licences(build, notices)


def shipped_libraries(files):
    """One name for each library: a versioned one's links and copies are one file, shipped under the name the
    program loads it by (.so.0)."""
    copies = {}
    for file in sorted(files):
        if file.is_file():
            copies.setdefault(file.read_bytes(), []).append(file)
    return {found[0].resolve(): next((f.name for f in found if re.search(r"\.so\.\d+$", f.name)), found[0].name)
            for found in copies.values()}


def require_libraries(folder, sdl_name):
    if not list(folder.glob(sdl_name)):
        raise RuntimeError(f"Missing runtime dependency: {sdl_name}")


def dumpbin_imports(dumpbin, file):
    lines = subprocess.run([str(dumpbin), "/nologo", "/dependents", str(file)], capture_output=True, text=True, check=True).stdout
    return re.findall(r"^\s+(\S+\.dll)\s*$", lines, re.MULTILINE)


def check_windows_imports(folder, imports, system=None):
    """Every DLL a program or DLL in `folder` loads is in it or part of Windows; the MSVC runtime only counts in
    the folder (a player may not have it)."""
    system = system or Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32"
    files = [f for f in sorted(folder.iterdir()) if f.suffix.lower() in (".exe", ".dll")]
    here = {f.name.lower() for f in files}
    missing = []
    for file in files:
        for dll in (d.lower() for d in imports(file)):
            windows = re.match(r"(api|ext)-ms-win-", dll) or (
                not re.match(r"(vcruntime|msvcp|concrt|vccorlib)\d", dll) and (system / dll).is_file())
            if dll not in here and not windows:
                missing.append(f"{file.name} needs {dll}")
    if missing:
        raise RuntimeError("Not in the package: " + ", ".join(missing))


UTF8_CODE_PAGE = re.compile(rb"<activeCodePage\b[^>]*>\s*UTF-8\s*</activeCodePage>")


def pe_manifests(data):
    """The RT_MANIFEST resources (type 24) of a PE file's bytes; [] when it has none."""
    if data[:2] != b"MZ" or len(data) < 0x40:
        raise RuntimeError("Not a Windows program (no MZ header)")
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        raise RuntimeError("Not a Windows program (no PE header)")
    sections, optional_size = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]
    optional = pe + 24
    magic = struct.unpack_from("<H", data, optional)[0]
    directories = optional + (112 if magic == 0x20B else 96)
    rva = struct.unpack_from("<I", data, directories + 2 * 8)[0]
    if not rva:
        return []
    table = optional + optional_size

    def offset(address):
        for i in range(sections):
            virtual_size, virtual, raw_size, raw = struct.unpack_from("<IIII", data, table + 40 * i + 8)
            if virtual <= address < virtual + max(virtual_size, raw_size):
                return raw + address - virtual
        raise RuntimeError("A resource outside the program's sections")

    base = offset(rva)

    def entries(at):
        named, ids = struct.unpack_from("<HH", data, base + at + 12)
        return [struct.unpack_from("<II", data, base + at + 16 + 8 * i) for i in range(named + ids)]

    found = []
    for kind, names in entries(0):
        if kind != 24 or not names & 0x80000000:
            continue
        for _, languages in entries(names & 0x7FFFFFFF):
            if not languages & 0x80000000:
                continue
            for _, leaf in entries(languages & 0x7FFFFFFF):
                if not leaf & 0x80000000:
                    address, size = struct.unpack_from("<II", data, base + leaf)
                    start = offset(address)
                    found.append(data[start:start + size])
    return found


def check_utf8_code_pages(folder):
    """Every program (.exe) in a Windows package's folder carries the UTF-8 code page in its manifest."""
    programs = sorted(f for f in Path(folder).iterdir() if f.suffix.lower() == ".exe")
    if not programs:
        raise RuntimeError(f"No program in {folder}")
    without = [p.name for p in programs if not any(UTF8_CODE_PAGE.search(m) for m in pe_manifests(p.read_bytes()))]
    if without:
        raise RuntimeError("No UTF-8 code page in the manifest of " + ", ".join(without))
    print("UTF-8 code page: " + ", ".join(p.name for p in programs))


MAC_ARCHITECTURES = ("x86_64", "arm64")


def check_architectures(files, archs=None):
    """Every one of `files` holds both architectures (`archs` gives a file's, lipo's by default)."""
    archs = archs or (lambda file: subprocess.run(["lipo", "-archs", str(file)], capture_output=True, text=True, check=True).stdout.split())
    wrong = [f"{file.name} ({' '.join(found) or 'none'})" for file in files
             if set(found := archs(file)) != set(MAC_ARCHITECTURES)]
    if wrong:
        raise RuntimeError("Not universal: " + ", ".join(wrong))


def write_files_record(root, folder):
    """FILES_RECORD at the top of `folder` by the kit's tool, on the finished folder, before anything packs or seals it."""
    subprocess.run([sys.executable, "-I", str(root / FILES_MANIFEST), str(folder)], check=True, stdout=subprocess.DEVNULL)


def check_files_record(folder):
    """`folder`'s FILES_RECORD names every file in it (but itself), each with its SHA-256, and nothing that is gone."""
    record = folder / FILES_RECORD
    if not record.is_file():
        raise RuntimeError(f"No {FILES_RECORD} in {folder}")
    named = {}
    for line in record.read_text(encoding="utf-8").splitlines():
        found = re.fullmatch(r"([0-9a-f]{64})  (.+)", line)
        if not found:
            raise RuntimeError(f"{record}: not a record line: {line!r}")
        named[found.group(2)] = found.group(1)
    there = {f.relative_to(folder).as_posix() for f in folder.rglob("*")
             if f.is_file() and not f.is_symlink() and f.name != FILES_RECORD}
    wrong = sorted(set(named) ^ there) + sorted(n for n in set(named) & there
                                               if hashlib.sha256((folder / n).read_bytes()).hexdigest() != named[n])
    if wrong:
        raise RuntimeError(f"{record} doesn't match its folder: " + ", ".join(wrong[:10]))


def check_paths(root, folder, *extra):
    """No local path, user name or file of the game in anything shipped, nor the folders the build ran in (`extra`)."""
    run(sys.executable, "-I", str(root / "tools/package/check_paths.py"), str(folder), *[str(Path(p).resolve()) for p in extra])


def headless_env(scratch):
    home = str(scratch / "home")
    return dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy", HOME=home, APPDATA=home,
                XDG_DATA_HOME=os.path.join(home, "share"))


def check_usage(executable):
    result = subprocess.run([str(executable), "--help"], cwd=executable.parent, capture_output=True, text=True, timeout=30)
    if result.returncode != 0 or "--status" not in result.stdout:
        raise RuntimeError(f"Packaged program failed to load: {result.returncode}\n{result.stdout}\n{result.stderr}")


def check_status(executable, label, game=None):
    """--status answers the launcher: one JSON line, exit 0, the game's name, its version, nothing written."""
    with tempfile.TemporaryDirectory(prefix="mcg-status-") as scratch:
        env = headless_env(Path(scratch))
        folder = str(Path(game).resolve()) if game else str(Path(scratch) / "no-game")
        result = subprocess.run([str(executable), "--status", "--game", folder], cwd=executable.parent, env=env,
                                capture_output=True, text=True, timeout=60)
        lines = result.stdout.strip().splitlines()
        if result.returncode != 0 or len(lines) != 1:
            raise RuntimeError(f"--status: exit {result.returncode}, {len(lines)} lines\n{result.stdout}\n{result.stderr}")
        status = json.loads(lines[0])
        wanted = program_version(label) if release_tag(label) else None
        if status.get("game") != PROGRAM or (wanted and status.get("version") != wanted):
            raise RuntimeError(f"--status says {status.get('game')} {status.get('version')}, wanted {PROGRAM} {wanted}")
        state = status["files"]["state"]
        if game and state != "ready":
            raise RuntimeError(f"--status finds the game's files {state} in {game}")
        if not game and state != "missing":
            raise RuntimeError(f"--status finds a game's files {state} in an empty folder")
        if any(Path(scratch).glob("home/**/*")):
            raise RuntimeError("--status wrote files")
    print(f"--status: {status['game']} {status['version']}, files {state}")


def check_first_run(executable, game):
    """The game starts on `game` from an empty write folder, headless, runs its first steps and ends by itself."""
    with tempfile.TemporaryDirectory(prefix="mcg-first-run-") as scratch:
        scratch = Path(scratch)
        write = scratch / "write"
        write.mkdir()
        result = subprocess.run([str(executable), "--game", str(Path(game).resolve()), "--write-dir", str(write),
                                 "--frames", str(FIRST_RUN_FRAMES)], cwd=executable.parent, env=headless_env(scratch),
                                capture_output=True, text=True, timeout=300)
        if result.returncode != 0:
            raise RuntimeError(f"First run from the package: exit {result.returncode}\n{result.stdout[-600:]}\n{result.stderr[-600:]}")
    print(f"First run from the package: {FIRST_RUN_FRAMES} steps from an empty write folder, exit 0")


def check_setup_from_zip(executable, game):
    """The first-start setup (MC1-303) from a zip of the game's files the smoke makes in a scratch folder (never kept),
    then a plain start (no --game) from another folder to the main menu, the movies skipped."""
    with tempfile.TemporaryDirectory(prefix="mcg-setup-zip-") as scratch:
        scratch = Path(scratch)
        source, write, here = scratch / "MechCommander Gold.zip", scratch / "write", scratch / "here"
        here.mkdir()
        root = Path(game).resolve()
        with zipfile.ZipFile(source, "w", zipfile.ZIP_STORED) as z:
            for f in sorted(root.rglob("*")):
                if f.is_file():
                    z.write(f, "MechCommander Gold/" + f.relative_to(root).as_posix())
        env = headless_env(scratch)
        result = subprocess.run([str(executable), "--setup", "--install", str(source), "--write-dir", str(write)],
                                cwd=here, env=env, capture_output=True, text=True, timeout=600)
        lines = result.stdout.strip().splitlines()
        if result.returncode != 0 or not lines or not json.loads(lines[-1]).get("ok"):
            raise RuntimeError(f"Setup from a zip: exit {result.returncode}\n{result.stdout[-600:]}\n{result.stderr[-600:]}")
        script = scratch / "menu.txt"
        script.write_text("0 skipmovies\n0 wait mission 3\n30 quit\n")
        result = subprocess.run([str(executable), "--write-dir", str(write), "--script", str(script)], cwd=here, env=env,
                                capture_output=True, text=True, timeout=600)
        if result.returncode != 0 or ": mission 3, screen" not in result.stderr:
            raise RuntimeError(f"A plain start after the setup: exit {result.returncode}\n{result.stderr[-600:]}")
    print("Setup from a zip of the game's files, then a plain start to the main menu: exit 0")


def smoke(executable, label, game=None):
    check_usage(executable)
    check_status(executable, label, game)
    if game:
        check_first_run(executable, game)
        check_setup_from_zip(executable, game)
    else:
        print("No game folder given (--game or MCG_GAME): the first run was not checked")


def write_digest(file):
    digest = hashlib.sha256(file.read_bytes()).hexdigest()
    (file.parent / (file.name + ".sha256")).write_bytes(f"{digest}  {file.name}\n".encode("utf-8"))


def setup_stem(label):
    """MCG-Rebuild-v1.0.0-setup for the tag mcg-v1.0.0 (the launcher's MCG-Rebuild-{tag}-setup.exe)."""
    return f"{file_stem(label)}-setup"


def check_setup_appid(label, appid):
    """A stand-in AppId (a GUID in capitals, no braces) only for a build that is no release's."""
    if appid is None:
        return
    if not re.fullmatch(r"[0-9A-F]{8}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{4}-[0-9A-F]{12}", appid, re.ASCII):
        raise ValueError(f"--setup-appid is a GUID in capitals, without braces: {appid}")
    if release_tag(label):
        raise ValueError(f"{label} is a release's: it has the release's own AppId, never a stand-in")


def setup_stand_ins(appid):
    """The Setup's defines for a stand-in AppId (tools/package/installer.iss): the AppId and, from it, the title its
    Apps entry, shortcuts and folder take and its family record's file name, so its install leaves the real ones alone."""
    if not appid:
        return []
    short = appid[:8]
    return [f"/DAppGuid={appid}", f"/DAppTitle=MechCommander Gold Rebuild stand-in {short}",
            f"/DRootRecordName=battletech-root-stand-in-{short}.txt"]


def find_iscc():
    found = shutil.which("iscc")
    if found:
        return found
    programs = [os.environ.get("ProgramFiles(x86)"), os.environ.get("ProgramFiles"), os.environ.get("LOCALAPPDATA") and
                str(Path(os.environ["LOCALAPPDATA"]) / "Programs")]
    folders = [Path(base) / f"Inno Setup {version}" for version in (7, 6) for base in programs if base]
    folders.insert(2, Path(os.path.expandvars(r"%USERPROFILE%\scoop\apps\inno-setup\current")))
    for folder in folders:
        if (folder / "ISCC.exe").is_file():
            return str(folder / "ISCC.exe")
    raise RuntimeError("Inno Setup's ISCC.exe not found (scoop install inno-setup, or jrsoftware.org)")


def windows_installer(root, stage, output, label, appid=None):
    """MCG-Rebuild-v<X.Y.Z>-setup.exe from the staged folder (tools/package/installer.iss)."""
    stem = setup_stem(label)
    run(find_iscc(), "/Qp", f"/DAppVersion={program_version(label)}", f"/DDist={stage.resolve()}", f"/DStem={stem}",
        *setup_stand_ins(appid), f"/O{output.resolve()}", str(root / "tools/package/installer.iss"))
    setup = output / f"{stem}.exe"
    if not setup.is_file():
        raise RuntimeError(f"Inno Setup made no {setup.name}")
    write_digest(setup)
    print(f"Installer {setup}")


def appimage_tools():
    """The AppImage's tools and runtime with the SHA-256 tools/deps/get_appimage_tools.sh pins for each."""
    script = (Path(__file__).resolve().parent / "deps/get_appimage_tools.sh").read_text(encoding="utf-8")
    pins = dict(re.findall(r"^get (\S+) https://\S+ ([0-9a-f]{64})$", script, re.M))
    if set(pins) != {"linuxdeploy-x86_64.AppImage", "appimagetool-x86_64.AppImage", "runtime-x86_64"}:
        raise RuntimeError(f"tools/deps/get_appimage_tools.sh pins {sorted(pins)}, not the three tools")
    return pins


def check_appimage_tools(tools):
    for name, wanted in appimage_tools().items():
        file = tools / name
        if not file.is_file():
            raise RuntimeError(f"Missing AppImage tool: {file} (wanted sha256 {wanted}; tools/deps/get_appimage_tools.sh DIR)")
        found = hashlib.sha256(file.read_bytes()).hexdigest()
        if found != wanted:
            raise RuntimeError(f"AppImage tool {file} hashes {found}, wanted {wanted}")


def appimage(root, stage, output, label, tools, game, sdl):
    """MCG-Rebuild-v<X.Y.Z>-x86_64.AppImage: usr/bin/mcg with setup-kit-settings.json beside it (SDL_GetBasePath), the
    notices in usr/share/doc, the libraries by linuxdeploy, the files record after it."""
    if not tools:
        raise RuntimeError("--appimage-tools DIR (linuxdeploy, appimagetool and the runtime) is needed for the AppImage")
    tools = Path(tools).resolve()
    check_appimage_tools(tools)
    appdir = output / "AppDir"
    if appdir.exists():
        shutil.rmtree(appdir)
    bin_dir, doc = appdir / "usr/bin", appdir / f"usr/share/doc/{PROGRAM}"
    bin_dir.mkdir(parents=True)
    doc.mkdir(parents=True)
    shutil.copy2(stage / PROGRAM, bin_dir / PROGRAM)
    shutil.copy2(stage / "setup-kit-settings.json", bin_dir / "setup-kit-settings.json")
    for name in ("LICENSE", "README.txt"):
        shutil.copy2(stage / name, doc / name)
    shutil.copytree(stage / "licenses", doc / "licenses")
    shutil.copytree(root / "tools/package/appimage-runtime", doc / "licenses/appimage-runtime")
    env = dict(os.environ, APPIMAGE_EXTRACT_AND_RUN="1", ARCH="x86_64",
               LD_LIBRARY_PATH=str(stage.resolve()) + os.pathsep + os.environ.get("LD_LIBRARY_PATH", ""))
    run(str(tools / "linuxdeploy-x86_64.AppImage"), "--appdir", str(appdir), "-e", str(bin_dir / PROGRAM),
        "-d", str(root / "tools/package/mcg.desktop"),
        "--icon-filename", PROGRAM,
        *[a for n in (16, 24, 32, 48, 64, 128, 256, 512) for a in ("-i", str(root / f"tools/package/icon/mcg-{n}.png"))], env=env)
    check_paths(root, appdir, root, sdl)
    write_files_record(root, bin_dir)
    smoke(bin_dir / PROGRAM, label, game)
    image = output / f"{file_stem(label)}-x86_64.AppImage"
    run(str(tools / "appimagetool-x86_64.AppImage"), "--runtime-file", str(tools / "runtime-x86_64"), str(appdir), str(image), env=env)
    result = subprocess.run([str(image.resolve()), "--help"], capture_output=True, text=True, timeout=60, env=env)
    if result.returncode != 0 or "--status" not in result.stdout:
        raise RuntimeError(f"The AppImage did not start: {result.returncode}\n{result.stderr}")
    unpacked = output / "appimage-unpacked"
    if unpacked.exists():
        shutil.rmtree(unpacked)
    unpacked.mkdir()
    subprocess.run([str(image.resolve()), "--appimage-extract"], cwd=unpacked, stdout=subprocess.DEVNULL, check=True, timeout=600)
    program = unpacked / "squashfs-root/usr/bin" / PROGRAM
    check_files_record(program.parent)
    check_stamp(program, label)
    check_notices(unpacked / f"squashfs-root/usr/share/doc/{PROGRAM}/licenses")
    smoke(program, label, game)
    write_digest(image)
    print(f"AppImage {image}")


APP_NAME = "MechCommander Gold Rebuild"
BUNDLE_ID = "io.github.mechcommanderre.mcg"
SIGNER = "extern/re-setup-kit/tools/macos/sign_notarize.sh"


def developer_id():
    """Whether a Developer ID signs this package: RE_SIGN_IDENTITY names one (the environment alone says who signs)."""
    return bool(os.environ.get("RE_SIGN_IDENTITY"))


def mac_plist(label, minos):
    """The app's Info.plist; its version is the program's (program_version)."""
    version = program_version(label)
    return {"CFBundleName": APP_NAME, "CFBundleDisplayName": APP_NAME, "CFBundleIdentifier": BUNDLE_ID,
            "CFBundleExecutable": PROGRAM, "CFBundleIconFile": PROGRAM, "CFBundlePackageType": "APPL",
            "CFBundleShortVersionString": version, "CFBundleVersion": version, "CFBundleDevelopmentRegion": "en",
            "CFBundleInfoDictionaryVersion": "6.0", "LSMinimumSystemVersion": minos,
            "LSApplicationCategoryType": "public.app-category.games", "NSHighResolutionCapable": True,
            "NSHumanReadableCopyright": "A fan rebuild; MechCommander is a trademark of its owners. Needs your own copy of MechCommander Gold."}


def build_rpaths(otool_lines):
    """The LC_RPATH paths in `otool -l`'s lines, each once, in order (a folder name with a space stays whole)."""
    found = (re.match(r"\s*path (.*) \(offset \d+\)$", otool_lines[i + 2])
             for i, line in enumerate(otool_lines) if "cmd LC_RPATH" in line and i + 2 < len(otool_lines))
    return list(dict.fromkeys(m.group(1) for m in found if m))


def cdhash(bundle):
    said = subprocess.run(["codesign", "-dvvv", str(bundle)], capture_output=True, text=True).stderr
    found = re.search(r"(?m)^CDHash=([0-9a-f]+)$", said)
    return found.group(1) if found else None


def sign_app(root, app, frameworks, exe, entitlements):
    """With a Developer ID, the kit's `app`; without one, ad hoc. Then checked either way."""
    if developer_id():
        run(str(root / SIGNER), "app", str(app), "--entitlements", entitlements)
    else:
        for lib in sorted(frameworks.iterdir()):
            run("codesign", "--force", "--sign", "-", str(lib))
        run("codesign", "--force", "--sign", "-", "--entitlements", entitlements, str(exe))
        run("codesign", "--force", "--sign", "-", "--entitlements", entitlements, str(app))
    run("codesign", "--verify", "--deep", "--strict", str(app))


def smoke_mac(app, label, game):
    """The smoke on an unlaunched ditto copy of the signed app (the built app itself is never started: a launched,
    notarized bundle can't be stapled), the program run headless (SDL's dummy video: no app comes to the front)."""
    with tempfile.TemporaryDirectory(prefix="mcg-mac-smoke-") as scratch:
        copy = Path(scratch) / "app" / app.name
        copy.parent.mkdir()
        run("ditto", str(app), str(copy))
        if cdhash(copy) is None or cdhash(copy) != cdhash(app):
            raise RuntimeError(f"The app's copy isn't signed as the app is: {cdhash(copy)} vs {cdhash(app)}")
        smoke(copy / "Contents/MacOS" / PROGRAM, label, game)
        plist = plistlib.loads((copy / "Contents/Info.plist").read_bytes())
        if plist["CFBundleShortVersionString"] != program_version(label):
            raise RuntimeError(f"The bundle says {plist['CFBundleShortVersionString']}, not {program_version(label)}")


def package_mac(root, build, sdl, output, label, game):
    """MechCommander Gold Rebuild.app and MCG-Rebuild-v<X.Y.Z>-mac.dmg: the program in Contents/MacOS, the settings
    and notices in Contents/Resources (SDL_GetBasePath), SDL3 in Contents/Frameworks named @rpath, every binary
    universal, signed ad hoc or with a Developer ID (RE_SIGN_IDENTITY, RE_NOTARY_PROFILE) and notarized then."""
    if developer_id():
        run(str(root / SIGNER), "check")
    binary = configure_and_build(root, build, sdl, label)
    check_stamp(binary, label)
    app = output / f"{APP_NAME}.app"
    if app.exists():
        shutil.rmtree(app)
    macos, frameworks, resources = (app / "Contents" / d for d in ("MacOS", "Frameworks", "Resources"))
    for d in (macos, frameworks, resources):
        d.mkdir(parents=True)
    exe = macos / PROGRAM
    shutil.copy2(binary, exe)

    def dependencies(file):
        lines = subprocess.run(["otool", "-L", str(file)], capture_output=True, text=True, check=True).stdout.splitlines()
        return sorted({l.strip().split(" (")[0] for l in lines[1:] if l.startswith(("\t", " "))})

    def system(path):
        return path.startswith(("/System/", "/usr/lib/"))

    copied, todo = {}, [exe]
    while todo:
        file = todo.pop()
        for dep in dependencies(file):
            leaf = Path(dep).name
            if system(dep) or dep in copied or dep.startswith(("@executable_path", "@loader_path")) or leaf == file.name:
                continue
            if not dep.startswith("@rpath/"):
                raise RuntimeError(f"{file.name} loads {dep} from outside the build: build its own copy")
            found = [p for p in build.rglob(leaf) if p.is_file() or p.is_symlink()]
            if not found:
                raise RuntimeError(f"{dep}: not in {build}")
            target = frameworks / leaf
            if not target.exists():
                shutil.copy2(found[0].resolve(), target)
                target.chmod(0o644)
                run("install_name_tool", "-id", f"@rpath/{leaf}", str(target), stderr=subprocess.DEVNULL)
                todo.append(target)
            copied[dep] = leaf
    for rpath in build_rpaths(subprocess.run(["otool", "-l", str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()):
        run("install_name_tool", "-delete_rpath", rpath, str(exe))
    run("install_name_tool", "-add_rpath", "@executable_path/../Frameworks", str(exe))
    left = [d for f in [exe, *frameworks.iterdir()] for d in dependencies(f) if not (system(d) or d.startswith("@"))]
    if left:
        raise RuntimeError("still outside the app: " + ", ".join(sorted(set(left))))
    require_libraries(frameworks, "libSDL3*")
    check_architectures([exe, *sorted(frameworks.iterdir())])
    stage_common(root, build, sdl, resources)
    iconset = output / "mcg.iconset"
    if iconset.exists():
        shutil.rmtree(iconset)
    iconset.mkdir()
    png = root / "tools/package/mcg.png"
    for n in (16, 32, 128, 256, 512):
        for scale, suffix in ((1, ""), (2, "@2x")):
            if n * scale > 1024:
                continue
            run("sips", "-z", str(n * scale), str(n * scale), str(png), "--out",
                str(iconset / f"icon_{n}x{n}{suffix}.png"), stdout=subprocess.DEVNULL)
    run("iconutil", "-c", "icns", str(iconset), "-o", str(resources / f"{PROGRAM}.icns"))
    shutil.rmtree(iconset)
    minos = re.search(r"minos (\S+)", subprocess.run(["otool", "-l", str(exe)], capture_output=True, text=True, check=True).stdout)
    with open(app / "Contents/Info.plist", "wb") as f:
        plistlib.dump(mac_plist(label, minos.group(1) if minos else "12.0"), f)
    check_paths(root, app, root, sdl)
    write_files_record(root, resources)
    sign_app(root, app, frameworks, exe, str(root / "tools/package/mcg.entitlements"))
    check_notices(resources / "licenses")
    check_files_record(resources)
    smoke_mac(app, label, game)
    if developer_id():
        run(str(root / SIGNER), "notarize", str(app))
    dmg = output / f"{file_stem(label)}-mac.dmg"
    stage = output / "dmg"
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    run("ditto", str(app), str(stage / app.name))
    (stage / "Applications").symlink_to("/Applications")
    shutil.copy2(resources / "README.txt", stage / "Read me.txt")
    check_paths(root, stage, root, sdl)
    if dmg.exists():
        dmg.unlink()
    run("hdiutil", "create", "-volname", APP_NAME, "-srcfolder", str(stage), "-ov", "-format", "UDZO", str(dmg), stdout=subprocess.DEVNULL)
    shutil.rmtree(stage)
    if developer_id():
        run(str(root / SIGNER), "dmg", str(dmg), str(app))
    write_digest(dmg)
    print(f"App: {app}\nDMG: {dmg}")
    return dmg


def package(root, build, sdl, output, label, game=None, installer=False, appid=None, tools=None):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*", label):
        raise ValueError("Invalid package label")
    check_setup_appid(label, appid)
    check_version_file(root, label)
    check_release_tree(root, label)
    if platform_name() == "mac":
        return package_mac(root, build, sdl, output, label, game)
    windows = platform_name() == "win64"
    name = f"{file_stem(label)}-{platform_name()}"
    stage = output / name
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    binary = configure_and_build(root, build, sdl, label)
    check_stamp(binary, label)
    program = PROGRAM + (".exe" if windows else "")
    shutil.copy2(binary, stage / program)
    for lib, library_name in shipped_libraries(build.rglob("*.dll" if windows else "*.so*")).items():
        destination = stage / library_name
        if destination.exists() and destination.read_bytes() != lib.read_bytes():
            raise RuntimeError(f"Conflicting runtime libraries: {library_name}")
        shutil.copy2(lib, destination)
    if windows:
        vswhere = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
        vs = Path(subprocess.check_output([str(vswhere), "-latest", "-products", "*", "-requires",
                  "Microsoft.VisualStudio.Component.VC.Tools.x86.x64", "-property", "installationPath"], text=True).strip())
        crt_dirs = sorted((vs / "VC/Redist/MSVC").glob("*/x64/Microsoft.VC*.CRT"))
        if not crt_dirs:
            raise RuntimeError("Cannot locate redistributable MSVC runtime")
        for dll in MSVC_RUNTIME:
            shutil.copy2(crt_dirs[-1] / dll, stage / dll)
        dumpbins = sorted((vs / "VC/Tools/MSVC").glob("*/bin/Hostx64/x64/dumpbin.exe"))
        if not dumpbins:
            raise RuntimeError("Cannot locate dumpbin")
        check_windows_imports(stage, lambda file: dumpbin_imports(dumpbins[-1], file))
    require_libraries(stage, "SDL3.dll" if windows else "libSDL3.so*")
    stage_common(root, build, sdl, stage)
    check_paths(root, stage, root, sdl)
    write_files_record(root, stage)
    archive = output / (name + (".zip" if windows else ".tar.gz"))
    if windows:
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as target:
            for file in sorted(stage.rglob("*")):
                if file.is_file():
                    target.write(file, file.relative_to(output))
    else:
        with tarfile.open(archive, "w:gz") as target:
            target.add(stage, arcname=name)
    extracted = output / "smoke"
    if extracted.exists():
        shutil.rmtree(extracted)
    extracted.mkdir()
    if windows:
        with zipfile.ZipFile(archive) as source:
            source.extractall(extracted)
    else:
        with tarfile.open(archive) as source:
            source.extractall(extracted, filter="data")
    folder = extracted / name
    check_notices(folder / "licenses")
    check_files_record(folder)
    if windows:
        check_utf8_code_pages(folder)
    else:
        run("ldd", str(folder / program))
    smoke(folder / program, label, game)
    write_digest(archive)
    print(f"Packaged and startup-checked {archive}")
    if installer:
        if windows:
            windows_installer(root, stage, output, label, appid)
        else:
            appimage(root, stage, output, label, tools, game, sdl)
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sdl", help="SDL3's source folder")
    parser.add_argument("--label", help="mcg-vX.Y.Z (a release) or any other name")
    parser.add_argument("--game", default=os.environ.get("MCG_GAME"), help="the game's install folder, for the first-run check")
    parser.add_argument("--installer", action="store_true", help="also the Windows Setup (Inno Setup) or the Linux AppImage")
    parser.add_argument("--appimage-tools", help="Linux --installer: the folder tools/deps/get_appimage_tools.sh filled")
    parser.add_argument("--setup-appid", help="a stand-in AppId (a GUID in capitals): a test Setup beside a real install, never a release's")
    parser.add_argument("--output", default="build-package", help="where the package and its smoke folder go")
    parser.add_argument("--build", default="build-release", help="the build folder")
    parser.add_argument("--smoke", help="smoke-test this extracted package folder instead of building")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    if args.smoke:
        folder = Path(args.smoke).resolve()
        program = folder / (PROGRAM + (".exe" if os.name == "nt" else ""))
        check_notices(folder / "licenses")
        check_files_record(folder)
        smoke(program, args.label or "", args.game)
        return
    if not args.sdl or not args.label:
        parser.error("--sdl and --label are needed to build")
    package(root, Path(args.build).resolve(), Path(args.sdl).resolve(), Path(args.output).resolve(), args.label, args.game, args.installer, args.setup_appid, args.appimage_tools)


if __name__ == "__main__":
    main()
