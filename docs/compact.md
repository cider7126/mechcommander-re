# The compact original (MC1-431)

Ours, not the original's. The game's files as the setup leaves them after installing the disc, made small for hosting:
the launcher's DOWNLOAD fetches it first and archive.org's disc image second (the catalog's `"compact"` and
`"original"` lists, the hub's docs/launcher.md). The setup takes it as an installed copy, checks every file against the
sums in its manifest, and ends with the tree the disc's install gives.

## What is in it

`tools/package/make_compact.py make` builds it from a disc image with the game's own setup (`mcg --setup --install`, as
the launcher asks for it), then:

1. Leaves out what the rebuild never opens (`LEAVE_OUT` in the tool): `HSBRMP.EXE`, `MPLAYNOW.EXE`, `MPLAYNOW.INI`
   and the `MPLAYNOW` folder, the `TheZone` folder, `THEZONE.URL` and `MPLAYER.URL`. 17.5 MB. The setup never copies
   DirectX, the editor's cabinet, the installer or the autorun, so the disc install has none of them either. The
   program, its four DLLs (under 1 MB), the readme and the settings stay.
2. Stores each music file `data/sound/MUSICnn.WAV` as `data/sound/MUSICnn.flac` (`flac -8`), but only when decoding it
   gives back the same bytes. 39 of the 40 do. `MUSIC46.WAV` has 68 bytes after its data chunk that no FLAC can keep, so it
   stays a WAV.
3. Stores each packet file that holds packed packets (the four tile files and `FEET`, `BLIP`, `NOISE` and `SHADOW`:
   16,355 packets, 67.5 MB on the disc) as the folder `<name>.packets` that `mcgpak unpack` makes (docs/packetfile.md),
   but only when `mcgpak pack` packs the folder back to the same bytes. All eight do. The sprite and sound files store
   their packets raw already, so they go in as they are.
4. Writes `mcg-compact.txt` first, then every file in path order, into a `.tar.xz` (Python's lzma, preset 9e, times and
   owners zero): the same input and the same encoders give the same bytes.

The manifest is plain text, tab separated: the line `mcg-compact 1`, `game`, `made-by`, `source` (the image's name and
SHA-256), `encoder` and `left-out` lines, then one line for each file of the install:

    file <form> <size> <sha256> <path> <stored>

`form` is `file` (stored as it is), `flac` (a music file, stored as FLAC) or `packets` (a packet file, stored as the
folder `stored`). `size` and `sha256` are the finished file's, the disc install's, so the setup proves every file it
rebuilt.

## Size (2026-12-17, the reference disc)

| | |
|---|---|
| the disc install with the three movies the installer leaves on the CD | 639 MB |
| archive.org's `MCGold.rar` (the whole disc image) | 569.1 MB |
| this compact (262 files) | 508.5 MB |

The movies (105.7 MB) are Smacker and don't compress. The 53 packet files that are not packed hold 345 MB, which xz takes to
about 300; the music is 44 MB as FLAC against 72.8 MB. What unpacking the packets adds over plain xz: 12 MB.

## How the setup takes it

`sdlfe::setup::install` (`src/frontend/sdl/setup.cpp`) looks at the first entry of an archive it is given: a first entry
named `mcg-compact.txt` is read by `sdlfe::compact::parse` (`src/frontend/sdl/compact.cpp`), and the files go to the
install folder as the manifest says:

- a `file` entry is written and its SHA-256 compared with the manifest's;
- a `flac` entry is decoded (dr_flac, `extern/dr_flac`) to the WAV a PCM file is (the 44-byte header and the samples), and
  the WAV's SHA-256 compared;
- the entries of a `packets` folder are written to a work folder and packed with `mcgpak::pack`, and the packet file's
  SHA-256 compared.

A file whose sum is wrong, an entry the manifest does not list and a listed file that is missing each end the install with
nothing changed. The setup's own records (`mcg-install.txt`, `rebuild-files.sha256`) are written as for any install.

## The disc image of archive.org

`MCGold.rar` (569,148,929 bytes, SHA-1 18ffefb9d7bfca91cac151724f0f18ae0a824396) holds `MCGold.iso` and `MCGold.mds`. Its
files equal the reference disc's but `MCX.EXE`: 6 bytes at 0x158f45 differ (the disc's `75 xx E8 04 FE FF FF` is
`EB xx EB 0E 90 90 90` there, the usual no-CD patch), same size and version resources. The rebuild reads `MCX.EXE` for its
string resources and never runs it, so the setup counts that exe (SHA-256
`aa0695039dad430544b5653262ab5516a0f87117d7fbd65c43b477c7a3c4bafe`) as 2.99.7.2601, as the reference disc's.

## Checked

`make_compact.py check` installs the disc image and the compact each through the game's own setup, then compares: every file
of the disc install except `LEAVE_OUT`'s equal byte for byte, nothing extra in the compact's, and `--status` of both
reads `ready` with the same data version.
