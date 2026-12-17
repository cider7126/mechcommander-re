# The game files

What the rebuild is developed against: the retail MechCommander Gold disc (English, Windows), and how the git-ignored
`game/` folder is rebuilt from it. `docs/game-files/SHA256SUMS` lists every file in `game/` with its checksum.

## The reference copy

The copy most players will have: a ZIP holding one Nero image of the retail Gold disc.

| | |
|---|---|
| ZIP | `Mech-Commander-Gold_Win_EN_ISO-Version.zip`, 620,806,761 bytes, sha256 `8f870d1855bab0276fbc7c25db874eb4b5b702222a8f4341737a9344f488bce5` |
| Image inside | `Mechcom_gold.nrg`, 664,758,428 bytes, dated 2007-11-17, sha256 `a6edee295bc894990841544616adc22f1f7015ffcd5c89aebb0f8c30fb2f8215` |
| Image layout | Nero 5.5 format (`NER5` footer; `CUEX`, `DAOX`, `SINF`, `MTYP` chunks). One track: Mode 1 data, 2048-byte sectors, 324,439 sectors, starting at byte 307,200 (Nero's 150-sector pregap). No CD-audio tracks. |
| Disc | ISO 9660 with Joliet names, created 1999-08-13. 571 files in 19 folders. |

**Cross-check:** a second copy of the retail disc, kept independently as a Nero image since 2007, has the same size and
the same sha256 as the image in the ZIP. The two are the same disc, byte for byte, so every file on them matches; no
version, patch or file differs.

## The exe

| | |
|---|---|
| File | `MCX.EXE` (in the disc's root; the installer copies it unchanged) |
| Version | 2.99.7.2601 (FileVersion "2, 99, 7, 2601"), "MechCmdr Expansion", InternalName `MechCmdrX`, FASA Interactive, "Copyright © 1999 Microsoft" |
| sha256 | `5bf1fece0044874c9ec79dedafda889bf7e9f776ce54be66ea9dd386527044bb` |
| Size | 3,607,856 bytes |
| Linked | 1999-07-26 21:02:55 UTC, linker 6.00 (Visual C++ 6), image base `0x00600000`, entry `0x00762c24` |
| Sections | `.text` 0x1784a8, `.rdata` 0xe75e, `.data` 0x84678 (0x21000 in the file), `.rsrc` 0x99f0 |
| Imports | DirectDraw, DirectSound, DirectPlay (by ordinal), WINMM (timers, `mciSendCommandA`, `waveOutGetNumDevs`), `smackw32.dll` (Smacker movies), VERSION, ADVAPI32 (registry), comdlg32 (`GetSaveFileNameA`), ole32, plus KERNEL32, USER32, GDI32 |

The installer writes the version as `02.99.04.1501` into the registry (below): an older build number left in the
install script. The exe itself says 2.99.7.2601.

**The official patch.** Fan download pages list one later Gold exe, "MechCommander Gold Patch (02.99.10.0602)", a
1.6 MB ZIP holding a replacement `mcx.exe`, described as having one fix: a notice in multiplayer when a player uses
the jump cheat. It isn't on the disc and hasn't been checked. (The original 1998 MechCommander's last patch, v1.8,
is for the original game, not Gold.) The rebuild targets 2.99.7.2601, the disc's exe, unless the lead decides
otherwise.

## What's on the disc

- **The game:** `MCX.EXE`, `SMACKW32.DLL` (Smacker), `MCCONFIG.DLL` (a config page for the Mplayer service),
  `MSVCRT20.DLL`, `RPCRT4.DLL`, `IMAGEHLP.DLL`, the five fast files (`ART.FST`, `MISSION.FST`, `MISC.FST`,
  `TERRAIN.FST`, `SHAPES.FST`), `SYSTEM.CFG`, `PREFS.CFG`, `WINDOWS.FIT`.
- **`DATA/`:** `ART/ART.PAK`; `MOVIES/` (102 Smacker v2 `.SMK` files: the opening, closing and logos movies, operation
  videos `OPVIDn`, the Desperate Measures videos `MCXVIDn`, and 90 pilot portraits `PILOTnnA/C/D`); `OBJECTS/OBJECT2.PAK`;
  `SAVEGAME/` (campaign starts `START0.PKK`, `XSTART0.PKK`, 37 `.MPK` and 3 `.SOL` mission packs); `SOUND/` (voice and
  effects `.PAK`s, `RADIO.CSV`, and the music); `SPRITES/` (mech parts, shapes and effects, each at two zooms, `90`
  being the zoomed-in set); `TILES/` (`TILES`, `GTILES`, at both zooms).
- **Music** is 40 WAV files, `DATA/SOUND/MUSICnn.WAV` (nn from 00 to 47 with gaps), PCM 16-bit mono 22,050 Hz
  (`MUSIC21.WAV` is 11,025 Hz). Not CD audio: the disc has no audio tracks, so every copy has its music.
- **Installers:** `SETUP/` (InstallShield 3, the game's installer; its script is `SETUP.INS`), `MCEDSETP/DISK1/`
  (InstallShield 5, the Mission Editor), `DIRECTX/` (DirectX 6 redistributable), `MPLAYNOW/` and `THEZONE/`
  (online services, long gone), `HSBRMP.EXE` (Hasbro's registration program), `AUTORUN.EXE`, `MCXTRACT.EXE`
  ("DPK Extractor", an MFC tool, shortcut made by the installer).
- `SETUP/SETUP.LST` and `SETUP.PKG` list the 1998 game's files (`mechcmdr.exe`, named music WAVs); they are left over
  from the original MechCommander's installer and don't describe this disc.

## What the installer does

Read from `SETUP/SETUP.INS` (its strings and write calls; the installer hasn't been run).

- Refuses Windows NT 4 and earlier (accepts 95, 98, 2000); wants 32 MB of RAM and a sound card.
- Install options: required files (always), zoomed-in sprites, pilot and operation videos, sound files, the Mission
  Editor. Default folder `\Program Files\MicroProse\MCX`.
- **A full install copies** (from the disc, names as on the disc): the root's `*.fst`, `*.dll`, `windows.fit`, the
  three `.url` files, `mcx.exe`, `mcxtract.exe`, `mplaynow.*`, `readme.txt`, `hsbrmp.exe`; `THEZONE/zonea502.exe`;
  `data/art/art.pak`; `data/savegame/*.pkk, *.mpk, *.sol`; `data/movies/opvid*, mcxvid*, pilot*`;
  `data/objects/object2.pak`; `data/sound/*.wav, *.pak`; the 16 sprite `.pak`s; the 4 tile `.pak`s. It makes
  `data/terrain/` and `data/savegame/temp/` empty.
- **Left on the CD:** `OPENING.SMK`, `CLOSING.SMK` and `LOGOS1.SMK`. The game reads them through `CDmoviepath`.
- **It writes its own `system.cfg`** (not the disc's): five fast files (the disc's names a sixth, `network.fst`, that
  doesn't exist), bigger heaps, and for each optional part a local path when installed or the CD's path when not
  (`CDspritePath` always points to the CD). **And `prefs.cfg`** by the machine's RAM: under 20,000K, 45-pixel sprites
  and 16 MB mode; under 60,000K, 90-pixel sprites and 16 MB mode; above, 90-pixel sprites.
- **Registry:** `Software\FASA Interactive\MechCommander Expansion` with `Path`, `Version` = `02.99.04.1501`,
  `Language` = `English`; DirectPlay registration `MechCommander Expansion 1.0`, GUID
  `{09608800-4815-11d2-92D2-0060973CFB2C}`. It also looks for the original game's key
  (`...\MechCommander`) and offers to uninstall it.
- It checks for the CD by looking on each drive letter for `data\tiles\gtiles90.pak` (and, for the original game's CD,
  `data\movies\opening.smk`).

## Setup: the rebuild's own install (ours, MC1-303)

The program sets itself up from the player's copy with the setup kit (`extern/re-setup-kit`, its DESIGN.md "The
recipe"), in `src/frontend/sdl/setup.cpp`. Nothing of it is the original's.

- **Finding the copy:** `MCX.EXE` is the clue for an installed copy and for the disc alike, judged a Windows program
  and, when its SHA-256 is the disc's, version 2.99.7.2601 (any other `MCX.EXE` is asked about first). The search
  looks at the installer's registry key (`Software\FASA Interactive\MechCommander Expansion`, `Path`), its default
  folder (`MicroProse\MCX` under Program Files), a few common folders, and Wine and Proton prefixes. With no installed copy it also looks at the disc drives and, in the
  home folder's Downloads, Desktop and Documents (the top level and one folder down), at a file named
  `Mech-Commander-Gold_Win_EN_ISO-Version.zip` (620,806,761 bytes) or `Mechcom_gold.nrg` (664,758,428 bytes), or of
  either size: named from the directory entry alone, so no other file there is opened. The Mac's search leaves those folders and the disc volumes alone (macOS asks the player for each one), and its Choose picker opens in Downloads instead.
- **Disc or installed copy:** a disc's folder has `MCX.EXE` and `SYSTEM.CFG` at its top as an install does, so the kit
  takes either as an install. The disc alone has `REZ.BIN`, `AUTORUN.INF` and `HIDDEN.TXT`: a folder with any of them is
  installed from; one without them is an installed copy, played where it is and never written to.
- **The install** lays out the disc as `SETUP.INS`'s full install does (the list above, the same rules as
  `tools/game/make_game_dir.py`): the same files under the same folders in the disc's own names, `data/terrain/`,
  `data/savegame/temp/` and `MPLAYNOW/MPLAYER/` made, and `system.cfg` and `prefs.cfg` written as the installer
  writes them for a machine with more than 60 MB (CRLF). It also copies the three movies the installer leaves on the
  CD (`OPENING.SMK`, `CLOSING.SMK`, `LOGOS1.SMK`) into `data/movies/`: the rebuild reads the CD's paths in the game's
  own folder (`checkForCDInDrive` drops the drive letter), so with them there the opening plays and ORIGINAL CINEMA
  is on. Installing from `game/disc` gives `game/install` file for file, plus those three movies, the setup's mark
  (`mcg-install.txt`) and the kit's record of the files (`rebuild-files.sha256`).
- **Sources:** a folder of the disc's files, a disc image (`.nrg`, `.iso`, `.cue`/`.bin`), or an archive holding
  either (the reference `.zip` holds the `.nrg`). An image inside an archive is unpacked to the temporary folder, read
  and deleted. The files read from an image have its ISO 9660 names (`README.TXT` where the folder has `Readme.txt`);
  the game finds files in any case. Two more sources (MC1-431, docs/compact.md): archive.org's `MCGold.rar` (a `.rar`
  holding `MCGold.iso`; its `MCX.EXE`, SHA-256 `aa0695039dad...bafe`, has the no-CD patch's 6 bytes at 0x158f45 and counts
  as 2.99.7.2601), and our compact original (a `.tar.xz` that begins with `mcg-compact.txt`).
- **Where:** the install goes into `install/` in the player's folder (the one saves and settings use, or `--write-dir`),
  put together beside it and swapped in whole; a folder that isn't the setup's own is never written over. The folder
  in use is kept in `setup.txt` there. A start without `--game` plays that folder, else the current folder or the
  program's own when either holds a whole copy, else opens the setup (a run no player is at ends with a message).
  `--setup` opens it again; `--setup --search`, `--look` and `--install` answer a launcher without a window, and
  `--status` says so (`"setup": 1`) along with the player's folder, which it names without making it (the path
  SDL's `SDL_GetPrefPath` gives, worked out from the environment: `SDL_GetPrefPath` creates the folder).
- **Whole:** a copy is ready when it has `MCX.EXE`, the five fast files, `system.cfg`, `data/art/art.pak`,
  `data/sprites/sprites.pak` and `data/tiles/gtiles90.pak`; with some of them it is incomplete (`--status` lists what
  is missing), with none it is missing.

## game/ and how to rebuild it

```
python3 -I tools/game/make_game_dir.py <the ZIP, the .nrg or an .iso> [--force]
```

Needs 7-Zip (`7zz`) and `unshield` (both in Homebrew). It never changes its input. It fills `game/` with:

- `reference-disc/Mechcom_gold.nrg`: the image, unzipped.
- `disc/`: every file on the disc, as the game sees the CD.
- `install/`: a full install (every option), laid out as `SETUP.INS` does it, with its `system.cfg` and `prefs.cfg`
  written line for line as the script writes them for a machine with more than 60 MB, the CD as `D:\`. Built from
  the script, not from running the installer: to confirm against a real install on Windows when the reference
  runtime is set up.
- `editor/`: the Mission Editor's cabinet, by file group (a Visual Basic 6 program, `MCEditor.exe`, with its runtime).
- `SHA256SUMS`: every file above. The script compares it with `docs/game-files/SHA256SUMS` and says whether the
  build matches the reference one.

Open questions: whether the CD-drive variable in the installer's paths is `D:\` or written another way (it is built
at run time); whether the game reads `Path` from the registry or only its working folder (for MC1-3 and the port).
