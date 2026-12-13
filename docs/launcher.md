# The launcher contract (MC1-304)

`mcg --status` and `mcg --update --to <tag>` answer the launcher before anything else starts: no window, no sound.
The code is `src/frontend/sdl/launcher.{h,cpp}`; `main.cpp` hands the arguments over first. The contract itself is the
setup kit's (`extern/re-setup-kit/DESIGN.md`, The launcher contract); this page says what mcg supplies.

## Names

| What | Value |
|---|---|
| catalog entry and `--status` game id | `mcg` |
| releases' repo | `mechcommander-re` |
| tag prefix | `mcg-v` (a tag is `mcg-v1.0.0`; `mcg --version` is `git describe --match "mcg-v[0-9]*"`) |
| folder name in the family's folder | `MechCommander Gold Rebuild` |
| release files | `MCG-Rebuild-{tag}-setup.exe` (Windows Setup), `-win64.zip` (Windows folder), `-mac.dmg`, `-x86_64.AppImage`, `-linux-x86_64.tar.gz` |

These are the lead's choice until the catalog story fixes them (the catalog question); each is one constant or one line
of `releaseFile` in `launcher.cpp`.

## --status

One JSON line, exit 0, nothing written (the user folder is not made). `version` is the tag without its prefix, or the
commit for a development build. `files` is read from the game folder: `ready` when `MCX.EXE` and the `data` folder are
there (any case), `incomplete` (saying which is not) with one of them, `missing` with neither; `data` is `2.99.7.2601`
when `MCX.EXE` is the disc's (sha256 in `launcher.cpp`). `update` is 1 for a release build, which can update; a
development build has no update source and says nothing of one.

`launcher::gameFolder` is the one place that says which folder holds the game: `--game`, else the current folder, as
the game itself plays from. MC1-303 replaces it with the kit's saved game folder.

## --update

`--update --to <tag>` is the kit's `serve_update` (`rekit/sdl/update_serve.h`) with mcg's `UpdateSource`: the family's
signed catalog (the two addresses and the public key the siblings use), this game's repo and tag prefix, and what a
backup keeps first (`mcg.cfg` and `data/savegame` in the write folder). A development build refuses. No count of any
kind is sent (`counts_on` is false): the game has no switch for it yet.

## The files record

A package carries `rebuild-files.sha256` at the top of its files (`extern/re-setup-kit/tools/files_manifest.py`, run
before sealing: the packaging story, MC1-306); CHECK MY FILES (`rekit::check_files`) compares a copy with it.
