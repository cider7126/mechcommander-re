# Release notes for 1.0.0

(Drafted from CHANGELOG.md for the GitHub release; the lead reviews before anything is published.)

**MechCommander Gold Rebuild 1.0.0**

I rebuilt MechCommander Gold (1998, with the Desperate Measures campaign) so it runs natively on Windows, macOS and
Linux, from your own copy of the game. It is not an emulator: I ported the original program function by function and
checked many of the functions against the original, running side by side in an emulator.

What is new in the rebuild, all optional: a widescreen upgrade (`--resolution 1920x1080`, off by default) and network
games between rebuilds. The crashes and hangs I found in the original are fixed, and a few bugs that change play: `mcg --original`
plays without those. The ones a player would notice are in CHANGES.md, and every change is in docs/fixes.md.

Downloads: `MCG-Rebuild-v1.0.0-setup.exe` and `-win64.zip` (Windows), `-mac.dmg` (macOS, Intel and Apple silicon,
signed and notarized), `-x86_64.AppImage` and `-linux-x86_64.tar.gz` (Linux), each with a `.sha256`.

It needs your own copy of the game; I include none of its files. Report problems on the issues page.
