# Building

You need CMake 3.21 or newer, a C++20 compiler, Ninja (or Visual Studio on Windows), and SDL 3.

```
git clone --recurse-submodules https://github.com/telltaleatheist/mechcommander-re.git
cd mechcommander-re
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

The setup kit is a submodule (`extern/re-kit`): in a clone made without `--recurse-submodules`, run
`git submodule update --init` first.

## SDL 3

- **macOS:** `brew install sdl3` (and `brew install libarchive` for the setup kit to read archives).
- **Linux:** your distribution's SDL 3 development package, if it has one; otherwise build it from source (below).
- **Windows:** SDL's `-devel-VC.zip` release, found through `-DSDL3_DIR=<its cmake folder>`, or from source (below).

Or build SDL with the program from its source, as CI does:

```
git clone https://github.com/libsdl-org/SDL.git build-deps/SDL
git -C build-deps/SDL checkout f87239e71e42da91ca317a12eefb82cfbf3393eb   # 3.4.12
cmake -S . -B build -G Ninja -DMCG_SDL_SOURCE_DIR=build-deps/SDL
```

On Windows the build copies `SDL3.dll` beside each program.

## The program

`build/mcg` opens the game's window. For now that is all it does: the original's main loop takes its place as it is
ported. `mcg --help` lists its options.

## The differential tests

They run functions of your own `MCX.EXE` in an x86 emulator beside the port, so they need your game files and
Python with Unicorn (`python3 -m venv .venv && .venv/bin/pip install unicorn capstone`). See
[testing.md](testing.md), Differential tests.

## Game files

The program and the tests that need them read your own copy of MechCommander Gold from the git-ignored `game/`
folder (`-DMCG_GAME_DIR=...` for another place). No game files are in this repo.
