# Release notes for 1.0.0

(Drafted from CHANGELOG.md for the GitHub release; the lead reviews before anything is published.)

**MechCommander Gold Rebuild 1.0.0**

I rebuilt MechCommander Gold (1998, with the Desperate Measures campaign) so it runs natively on Windows, macOS and
Linux, from your own copy of the game. It is not an emulator: I ported the original program function by function and
checked many of the functions against the original, running side by side in an emulator.

The first time it starts, it asks for your copy: the disc, its image (`.nrg`, `.iso`, or a `.zip` holding one) or
the folder where you installed it, and sets the game up from it, the movies that stayed on the CD included.

What is new in the rebuild: widescreen, on by default at your display's shape (`--resolution off` for the original
640x480), that shows more of the battlefield at the original's scale, with the menus, the briefing, the purchasing and
mech bay screens and the lobby filling the wider shape and the rest sharply scaled; the game's own cursor moving with no
lag (`hardware_cursor = 0` in `mcg.cfg` for the original's drawn cursor); full color blends for explosions, smoke, glows,
shadows and status bars (`--full-color off` for the original look); and network games between rebuilds. Sharper
ground (`--sharp-ground on`, the zoomed-out ground drawn from the full-size art) and a pixel filter (`--pixel-filter scale2x`, `scale3x` or `scale4x`) are there too, off
by default.

The crashes and hangs I found in the original are fixed, and a few bugs that change play: `mcg --original` plays
without those. The ones a player would notice are in CHANGES.md, and every
change is in docs/fixes.md.

Downloads: `MCG-Rebuild-v1.0.0-setup.exe` and `-win64.zip` (Windows), `-mac.dmg` (macOS, Intel and Apple silicon,
signed and notarized), `-x86_64.AppImage` and `-linux-x86_64.tar.gz` (Linux), each with a `.sha256`.

It needs your own copy of the game; I include none of its files. Report problems on the issues page.
