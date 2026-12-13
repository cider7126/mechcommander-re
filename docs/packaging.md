# Packaging (MC1-306)

`tools/build_package.py` builds the game's packages for Windows and Linux and smoke-tests each one. The Mac package
is its own script. Nothing here publishes: a tag, a release and the launcher's catalog are never pushed by it.

## What it does

    python3 -I tools/build_package.py --sdl SDL_SOURCE --label LABEL [--game GAME_DIR] [--installer] [--setup-appid GUID]
    python3 -I tools/build_package.py --smoke EXTRACTED_PACKAGE_DIR [--label LABEL] [--game GAME_DIR]

1. A release label (`mcg-vX.Y.Z`) is checked first: it is VERSION's, and the tree is at that tag with no file
   changed, added or missing (the submodules too). Any other label (`test-1`) packages whatever is there and stamps
   no version.
2. Configures and builds `mcg` from the tree: SDL3 from `--sdl` (shared), the kit's libarchive (below),
   `MCG_TRIM_PATHS=ON` (source files named relative to the tree, so no local path is in a binary), `MCG_RELEASE_TAG`.
   On Windows this runs in a `vcvars64` prompt with CMake and Ninja, and links `mcg.exe` as a GUI program
   (`MCG_WINDOWS_GUI`, `/ENTRY:mainCRTStartup`, `SDL_MAIN_HANDLED` in `main.cpp` so SDL's generated `WinMain` does not
   meet the port's `WinMain`) with the UTF-8 code page in its manifest (`tools/package/mcg.manifest`).
3. Checks the version stamp: a release's program holds `MW3-PROGRAM-VERSION:mcg-vX.Y.Z` (the launcher reads it from
   the file), any other build none.
4. Stages the program, SDL3 (and on Windows the MSVC runtime and an import check), `setup-kit-settings.json`,
   `LICENSE`, `README.txt` and `licenses/` (SDL, hidapi, ENet, the kit and its libraries, libarchive, zlib, xz).
5. `tools/package/check_paths.py`: no local path, user name or file of the game in any shipped byte.
6. The files record `rebuild-files.sha256` (the kit's `tools/files_manifest.py`), written on the finished folder.
7. The archive: `MCG-Rebuild-v<X.Y.Z>-win64.zip` or `-linux-x86_64.tar.gz`, with a `.sha256` beside it.
8. The smoke, on the archive extracted to `smoke/`: the notices, the files record, the UTF-8 manifest (Windows),
   `ldd` (Linux), `--help`, `--status` (the launcher's ask: JSON only, nothing written, version as stamped), and with
   `--game` (or `MCG_GAME`) a first run from an empty write folder, headless (SDL dummy video and audio), 90 steps.
9. `--installer` on Linux: an AppImage (`--appimage-tools DIR`, filled by `tools/deps/get_appimage_tools.sh DIR`, each tool by its pinned sha256), `MCG-Rebuild-v<X.Y.Z>-x86_64.AppImage`, checked unpacked as the launcher takes it (files record, stamp, notices, smoke). On Windows: `MCG-Rebuild-v<X.Y.Z>-setup.exe` with Inno Setup (`tools/package/installer.iss`, from
   mw1-original's, without its old-installs pass: no earlier Setup of this game exists). It installs for the user
   into the family folder (`%LOCALAPPDATA%\Programs\BattleTech\MechCommander Gold Rebuild`, or where the other
   games are, `battletech-root.txt`), for everyone into `%ProgramFiles%\BattleTech` when asked. A test Setup takes
   `--setup-appid GUID` (capitals, no braces): a stand-in AppId, title, shortcuts and family record, so it never
   meets a real install. A release's tag refuses one.

Names follow the launcher's `MCG-Rebuild-{tag}-<platform>` (docs/launcher.md), with the tag as `v1.0.0`; they
change in one place (`file_stem`, `setup_stem`) when the catalog story's choice is made.

## libarchive

The kit reads a zip (the reference copy) only through libarchive. mcg links the family's static libarchive 3.7.9
with zlib and liblzma (`deps/archive`, git-ignored): `tools/deps/build_archive.sh mac|linux`, on Windows
`tools\windows\build_deps_archive.cmd` (clang-cl). `CMakeLists.txt` finds it (or Homebrew's on a development Mac)
and passes it to the kit; the package script refuses a build without the pinned static one, and ships its licenses.
The packages' smoke does not yet read a zip: mcg has no importer until MC1-303.

## Version

`VERSION` holds `1.0.0`. A release's tag is `mcg-v` plus it; `--version` and `--status` report it, a development
build reports git's describe.

## Not done here

The Mac package and its signing (MC1-307), publishing. The icon is a plain placeholder (`tools/package/mcg.png`, on Linux only): the game's own artwork is not ours to ship.
