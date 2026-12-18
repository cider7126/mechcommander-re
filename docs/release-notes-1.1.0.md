# Release notes for 1.1.0

(Drafted from CHANGELOG.md for the GitHub release; the lead reviews before anything is published.)

**MechCommander Gold Rebuild 1.1.0**

Smoother pixels by default: the Scale4x filter now redraws the game's pixel edges smoothly when the picture is
enlarged. If you prefer the original's sharp pixels, start with `--pixel-filter none` or set `pixel_filter = none` in
`mcg.cfg`.

Full screen is now a borderless window the size of your desktop instead of a change of the display's mode, so
switching to another program and back is instant. In full screen the pointer stays on the game's screen while you
play, and the game opens on the screen you last played it on.

The setup recognizes more copies of the game.

Fixed: a crash when the game quits, and a crash in the logistics inventory that the original could hit. Leaving a
mission now closes its results screen and frees what the mission held in the original's order. More of the game is
checked against the original's code, with the multiplayer code, the terrain and the campaign's logistics screens done
this time.

Downloads: `MCG-Rebuild-v1.1.0-setup.exe` and `-win64.zip` (Windows), `-mac.dmg` (macOS, Intel and Apple silicon,
signed and notarized), `-x86_64.AppImage` and `-linux-x86_64.tar.gz` (Linux), each with a `.sha256`.

It needs your own copy of the game; I include none of its files. Report problems on the issues page.
