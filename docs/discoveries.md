# Discoveries

Quirks, bugs and hidden mechanics of the original MechCommander Gold, in plain words for players.

## A hidden resolution setting

The game reads a `Resolution` line from `prefs.cfg` that the installer never writes and the menus never show.
`l Resolution = 1` asks for 800×600, `2` for 1024×768 and `3` for 1280×1024; without it the game runs at 640×480.
It stays at 256 colors. Found in the code (`docs/exe.md`, "Display"), not yet tried in play.

## Its working title was "Honor Bound"

The program's main source file is `honorb.cpp`, the mission-script commands start with `hb` (`hbPlayDigitalMusic`,
`hbSetMode`), and the default install folder in the code is `c:\Program Files\Honor Bound\`.

## Leftover CD-music code

The game has a routine to play music from CD-audio tracks, but nothing ever calls it. The music is the 40 WAV files
on the disc, so every copy has its full soundtrack.

## Loose files replace the packed ones

Nearly all of the game's data is packed into five `.fst` archives. Before looking in them, the game looks for the
file on disk, at the same path (`data\missions\...`): a file put there is read instead of the packed one. The
installed game has none, so it all comes from the archives, but it is a simple way to change a mission or a
setting without unpacking anything (`docs/fastfile.md`).

## A seek that loses its place

When the game reads a data file from an archive, it holds the whole file in memory. Asked to skip forward from where
it is, such a file skips from the last place any file was moved to, not from where it is. Code that reads a few
bytes and then skips on lands in the wrong place. Kept as it is, since what the game reads depends on it
(`docs/fastfile.md`).

## A description that reads past its line

Two of the pilot and unit descriptions in `desc.fit` are broken: one splits its text over two lines, one is missing
its opening quote (`ACE"`). The game reads on past the end of the line looking for the closing quote, through
whatever its memory last held. For the split one this still shows the first line's words; for the other it shows
whatever happened to be there. The rebuild stops at the end of the line (`docs/fit.md`).

## Settings written to 17 digits

When the game writes a decimal number to a settings file, it keeps only its first 17 digits and rounds those half
up, the way the compiler's library of 1999 did, and writes a negative zero without its sign. The rebuild writes
them the same way, so a file it saves is the same as the original would save (`docs/fit.md`).

## Voice files with thousands of empty slots

The packed voice, sprite and tile files (`.pak`) hold 34,672 entries, and 13,204 of them are empty: slots numbered but
never filled. The format keeps each one as an entry pointing at the next real one (`docs/packetfile.md`).

## An error report written twice

Every error, assert or crash writes `default.1st` (where it happened, written first in case the rest fails) and then
`default.err` (the whole report the error dialog shows), in the game's folder (`docs/errors.md`).

## Ties sorted the 1999 way

When the game sorts things that come out equal (movers at the same distance, results with the same score), which
one comes first is decided by the steps of the sort in the compiler's library of 1999, not by any rule. The rebuild
copies those steps exactly, so ties fall the same way as in the original (`docs/heaps.md`).

## A path-finding queue one slot short

The queue path finding uses keeps one slot for a marker, but counts it as room, so when it fills completely its last
entry is written just past its memory. The rebuild keeps this, since what follows depends on it (`docs/heaps.md`).

## Sort lists that are never given back

The game's sort lists take their memory from one pool and give it back to another, which refuses it, so that
memory stays taken until the first pool itself is destroyed (`docs/heaps.md`).

## Fades to another palette are only brightness

When the screen fades from one palette to another (to black and white, or back to normal), the game keeps how far
each color has to go, but reads it back for the wrong colors: every color moves by the distance of one of the first
third's reds, greens and blues, the same amount for its red, green and blue. So the fade is really a change of
brightness, and the last color of the 256 doesn't fade at all. The rebuild keeps this (`docs/vfx.md`).

## A fade to a new color that doesn't start

A fade to a single color (a flash, a fade to black) starts again only when the new color differs from the last one
in all three of its red, green and blue. A new color that shares one of them with the last carries on from where
the last fade was. The rebuild keeps this (`docs/vfx.md`).

## Lines drawn through a function come out mirrored

The drawing library can draw a line by calling a function for each point instead of coloring pixels. For a line
that is wider than it is tall and goes up to the right or down to the left, the points it hands over are mirrored.
The game never draws lines that way, so nothing on screen shows it (`docs/vfx.md`).

## Shapes that point at their own table

A few of the game's sprite tables have pictures whose place in the table is 0, so the game would read the table's
own heading as the picture: a "picture" millions of pixels across. The rebuild draws them the same way if the game
ever asks (`docs/vfx.md`).

## Big numbers turned into whole numbers wrap

Whenever the game turns a fractional number into a whole one, a value too large for a whole number doesn't stop at
the largest one: it wraps around, so -3 billion becomes about 1.3 billion. The rebuild does the same (`docs/vfx.md`).

## Fonts with letters missing past 140

Seven of the game's bitmap fonts (the large blue, green, red and yellow ones, and the dim ones) only hold their first
140 characters. Asked for one past that, such as an accented letter, they would draw scraps of other letters' pixels
from wherever they lie in memory. The game's English text never asks; the rebuild draws nothing for them
(`docs/fonts.md`).

## An empty line of text draws a hidden character

Drawing an empty piece of text in a bitmap font draws the font's character 0 anyway, then carries on with whatever
happens to follow the text in memory. The rebuild draws the character 0 and stops there (`docs/fonts.md`).

## Letters that are drawn past the edge still take their room

A letter cut off at the edge of a box still moves the next one along by its full width, so text that runs out of a
box stays spaced as it would have been (`docs/fonts.md`).

## Recolored units at the edge of the view broke up on newer Windows

Units drawn in a side's colors take a check that only Windows 95 and 98 passed. When such a unit was partly off the
edge of the view on Windows NT, 2000 or XP, the original stopped drawing it at its first see-through gap, so only a
sliver of it showed. The rebuild draws it whole, as the game did on the machines it was made for
(`docs/sprites.md`).

## Recolored units cut by the edge get striped

When a recolored unit is cut by the edge of the view, each solid stretch of color in it is recolored again for every
pixel drawn. A stretch that should be one color can show as stripes of several. Kept, as the original drew it
(`docs/sprites.md`).

## See-through effects lose their see-through at the bottom edge

A recolored see-through sprite (smoke, glows) that runs off the bottom of the view is drawn solid instead of blended,
because the original's drawing jumps into its plain path there. Kept (`docs/sprites.md`).

## See-through sprites sit a pixel to the right

The game draws see-through sprites one pixel to the right of where solid ones with the same position go, and one row
shorter. Kept (`docs/sprites.md`).

## Terrain overlays are drawn one row down

The roads, rubble and other overlays on the terrain are drawn a row late: their first row appears twice and their
last row never does. Kept (`docs/sprites.md`).

## The game's own sprite encoder never worked

The program holds a routine for turning a picture on screen into a sprite. It loses its place after each piece it
writes and crashes on almost any picture with a gap in it; the game never uses it. The rebuild keeps it, made safe,
for the record (`docs/sprites.md`).

## The palette editor removed the wrong palette

The program holds the remains of a tool for editing the game's palettes: saving them, and adding and removing fade
tables and extra palettes. Its remove doesn't remove the palette asked for. It keeps the first ones in the list and
fills the rest with leftover memory, so removing the first palette drops the last one instead. The game never uses
the tool; the rebuild keeps it as it was (`docs/vfx.md`).

## The heap report never finished

A debugging report that lists the game's memory pools, and names the function that made each one from the linker's
map, opens the map nowhere. Asked to look a name up, it reads the unopened file forever, so the report hangs on its
first pool. Nothing in the game calls it. The rebuild's version finishes and leaves the names out (`docs/heaps.md`).

## The palette fade remembers the last fade

The drawing library has an unused palette fade that steps each color toward its target. The counters that pace the
steps are reset for one fewer entry than the colors in use, and not at the colors' own places, so most colors start
where the last fade left them. Kept (`docs/vfx.md`).

## The library's sprite encoder worked; the game's copy broke it

The drawing library has its own routine for turning a picture into a sprite, and it works. The game's copy of it
(also unused) loses its place after every piece it writes and crashes on most pictures. The copy kept the library's
steps but not where it kept its place (`docs/sprites.md`).

## Very wide polygons lean the wrong way

The drawing library works out how far a polygon's edge moves sideways each row from a difference it keeps in 16
bits. An edge more than 32,767 pixels wide (far off the screen) wraps and slants the other way. Kept
(`docs/vfx.md`, "Polygons").

## Textures step rows in 16 bits

A textured polygon moves through its texture by whole rows and columns each pixel. The rows it skips at once are
worked out in 16 bits, so a large texture squeezed into a small polygon can wrap to the wrong rows. The game's
textures are small enough that it doesn't happen. Kept.

## The unused lighting fill bleeds

The library has an unused routine that brightens a polygon by adding to each pixel. It adds two pixels at a time as
one number, so a pixel that overflows past the brightest color adds 1 to its neighbor. Kept.

## Scrolling a pane too far breaks the caller

The drawing library's pane scroll clears the pane when asked to move it at least its own size, but it hands the
clear its color in the wrong size, and comes back with the caller's saved values shifted by two bytes. Whatever
called it would then run with them spoiled. The game's one scroll moves the script debugger's output ten rows, so it
only happens if that window is shrunk until its output is ten pixels high or less: the next line printed then
crashes the game. The game never opens the debugger. The rebuild just clears the pane (`docs/vfx.md`, "Scrolling
and rows").

## Shaded circles shade their middle lines twice

The game draws its tinted circles (a color it looks up in a shading table, like a shadow) one point at a time,
mirrored into all four quarters. The points on the circle's middle lines are their own mirror images, so they are
shaded twice, a little darker. Kept.

## Circles in a pane that starts off the screen shift

The game's own circle routine places a circle from the visible corner of its pane, not the pane's real corner. A
pane that starts left of or above the screen draws its circles shifted by the hidden part. Kept.

## Screenshots are TGA, whatever the file is called

The game's screenshot code lives in a file named for GIFs, but both of its writers save TGA pictures (`scrn0001.tga`
and on). The colors are the game's 6-bit palette shifted up, so the lowest two bits of each color are always 0.
The rebuild saves them in your own folder rather than the game's.

## The game's picture reader skips nothing before the picture

The GIF reader takes the picture to start right after the color table: a GIF89a file with an extension block
(transparency, animation timing) before its picture is misread. The game's 46 GIFs have none. A row wider than
4,864 pixels overruns into the reader's own tables and changes how the rest decodes (kept, as it stays in the
block).

## The unused IFF reader takes the wrong bytes for most widths

The drawing library's IFF reader (never used by the game) steps from row to row by the width rounded to even, but a
planar IFF row holds 8 planes rounded to 16 pixels each. Only pictures whose width is a multiple of 16 come out
right.

## Things at the same depth can swap places from frame to frame

The map draws everything back to front by depth. The sort it uses isn't stable: two things at exactly the same depth
(two sprites on the same screen row, say) come out in an order that depends on everything else in the frame, so which
one is drawn on top can change as other things come and go.

## A full draw list quietly merges what's left

The map's draw list holds a fixed number of groups (`MaxGroups` in the game's settings, doubled). Once they are all
used, everything after goes into the last group and is sorted with it, instead of in its own place; the game only
sets a flag. A full list of elements (`MaxElements`) drops the rest of the frame's sprites without a word.

## Sprites past 32,767 pixels wrap around

A sprite placed from a fractional position has its position and depth rounded down and cut to 16 bits, so one at
y 32,768 is drawn (and sorted) as if at -32,768.


## Picking a mission from the command line

The game takes `-mission N` (1 to 99) and `+ N` (1 to 50) on its command line and starts at that mission number.
`-load FILE` names a save to start from, and `-network ADDRESS` starts a network game (`docs/shell.md`).

## 32 words on the command line start a network game

The game keeps the command line's words in a list of 30 with no check. Words 31 to 33 spill into the numbers after
it, and the 32nd lands on the "start a network game" flag. So any command line of 32 words or more tries to start a
network game, with the 31st word as the address. More than that crashed the original.

## Alt+Enter switches between a window and the whole screen

Alt+Enter, or the window's maximize button, swaps the game between a window and full screen at any time, except
during a movie, when it beeps.

## The fade before a new palette depends on one color

Before a new screen's colors go up, the game fades the old ones to black. It only does so when color 10 of the old
colors has some red in it. The fade takes about a second whatever the machine, in steps as large as the machine was
slow: a fast machine fades smoothly, a slow one in a few jumps.

## Gamma level 3 isn't always level 3

The brightness curve is applied once for level 1, twice for level 2 and three times for level 3 when the level is
chosen. But each time a new palette goes up, level 3 is applied only once (level 2 still twice), so the brightest
setting looks like level 1 until it is chosen again.

## Screenshots keep the game's own colors

A screenshot (`scrn0001.tga`, …) saves the screen's pixels with the game's main palette, not the colors on screen at
that moment. A screenshot of a screen showing other colors comes out in the wrong ones.

## One slot short

The game keeps 99 slots for the routines it runs each frame, but refuses a new one once 98 are taken: the last slot
is never used.

## The cheat codes

The game has eight cheat codes, typed during a mission (no box to type them in: just type them). They work only once
cheats are switched on, which happens two ways:

- start the game on a mission from its command line (`-mission N` or `+ N`), or
- put a file named `ixtlriimceourl` (empty is fine) in the game's folder.

Each code beeps when it is recognized, and Betty answers. Upper or lower case doesn't matter. All but `framegraph`
need a mission under way, and none work in a network game.

| Code | What it does |
|---|---|
| `framegraph` | shows a graph of the frame rate at the top of the screen; type it again to hide it |
| `lorrie` | heals all units on the bar that aren't disabled: armor and structure to full, broken weapons fixed, ammo refilled |
| `deadeye` | sets every unit's gunnery skill to 120 (on the bar and not disabled) |
| `osmiu` | your units can't be hit; type it again to turn it off |
| `glennrocksthehouse` | salvage can't be destroyed; again to turn it off |
| `mineeyeshaveseentheglory` | reveals the whole map |
| `lordbunny` | "Bunny Strikes" on and off, with its own line from Betty (what it changes is still to be read) |
| `duh` | "Duh" on and off (what it changes is still to be read) |

The effects above come from the names of the routines and switches each code calls; the details (whose units,
how much) will be read from the game's code as it is rebuilt.

The codes are hidden in the program: each letter is stored shifted by 50 places, so they don't show up in a search
of its text.

## The developers' keys

With cheats on (above), a few key combinations do more:

- **Ctrl+Alt+W** wins the mission at once, **Ctrl+Alt+Q** ends it.
- **Ctrl+Alt+K** and **Ctrl+Alt+D** run the game's "kill home team targets" and "disable home team targets" (which
  units those reach is still to be read from the game's code), and **Ctrl+Alt+G** forces the gates shut, then does
  what K does. A forced-shut gate crushes any unit standing in it, yours too (below, "A shut gate crushes the unit
  standing in it").
- **Ctrl+L** shows the terrain grid.
- **Ctrl+Alt+V** shows a box with the release version.

And at any time:

- **Ctrl+Alt+P** steps through two profiling displays and back off.
- **Ctrl+Alt+S** locks the game at 15 frames a second, and again unlocks it.
- **Ctrl+Z** steps to the next brightness (gamma) level.
- **F12** switches queued orders on and off.
- **Alt+Pause** was the developers' "user break": it writes an error report and stops in the debugger.

Escape pauses a mission (in a network game it asks the other players), but not while the screen shows static and not
during a mission's first turns. While paused, Enter ends the mission.

## A click shorter than a frame still counts

The game doesn't take the mouse's clicks as Windows reports them: once a frame it asks whether each button is down,
or was pressed since it last asked. So a click that is over before the next frame still counts as a press, and its
release comes a frame later. Double clicks are the exception: those it takes from Windows.

## Typed characters pretend Ctrl and Shift are held

When the game gets a typed character, it takes "Ctrl held" and "Shift held" from two bits of the character's own
code, the way mouse messages carry them. So Backspace and Tab arrive "with Ctrl", `d` "with Shift" and `l` with
both. Every key and character also arrives "with a mouse button down" when its code has the matching bit:
`A` comes "with the left button".

## A timer that cancels another goes off twice

The interface's timers are checked once a frame. When a timer goes
off and what it does cancels exactly one other timer, the game forgets to restart its own countdown, so it goes off
again on the very next frame. Timers set to run on the mission's clock have another slip: they start counting in
seconds but are checked in thousandths, so they go off at once.

## Pieces on a grid step aside

Some interface pieces sit on a grid of 40-pixel squares, and their sizes round to it. When one of them is brought to
the front, any other grid piece on the same square is nudged 5 pixels into its square, out from under it.

## Every sound comes from the middle

The game works out where each sound effect is around you, left or right, and then throws it away: the sound code
only moves a sound to one side when asked for all the way, and the game never asks for more than halfway. So every
explosion and laser plays from the center, in both speakers alike. The rebuild fixes it: each sound plays from its
side (off with the bug-fix switch, `docs/fixes.md`).

## Turned all the way down is still on

Sound volumes in the game run from full down to 20 decibels below full, never to silence: a volume of zero, for the
effects, the radio or the music, still plays quietly.

## Sounds straight behind you

A sound exactly behind where the camera faces should sit dead center, but a rounding hair puts the math just past
its limit. The game has its own error handler for that case, which answers with pi typed to twelve places, and the
sound ends up one small step to the left (inaudible in the original, where nothing is panned; in the rebuild, with
sounds panned, a shade under 1 dB softer on the right).

## Two tunes that aren't there

The music list has 49 entries. Number 24 is `opvid1`, the opening movie's name, marked "NOT USED -- DO NOT REMOVE!!!"
in the game's files. Number 32 is Desperate Measures's third "contact" tune, `music32`, which isn't on the disc: when
the expansion's campaign picks it on first contact with the enemy, no music plays until something else starts.

## Desperate Measures restarts a tune you're already hearing

The game won't restart the tune that's already playing, but it checks before adding the 25 that turns a tune number
into Desperate Measures's own. In the expansion's campaign the check never matches, so a tune asked for again starts
over with a fresh fade in. The rebuild fixes it: the tune keeps playing (off with the bug-fix switch).

## The music's loop settings are ignored

Each tune in the game's sound file has a "loop" setting, read and never used: whether a tune loops is decided in the
code (combat and the ambient tune loop; contact, kill and mission tunes play once).

## A busy radio drops messages, and can crash

The radio holds up to eight messages in order of importance. When a more important one comes in ahead of others, two
of the waiting ones are dropped, not one. When all eight places were full, the game also loses count by one; once
the radio has played the rest, it tries to play a message that isn't there and the original game crashes. The
rebuild skips the missing message instead.

## Missions open with fading static

As a mission loads, the game starts a crackle of radio static that loops forever, and in the same breath marks it
to fade out: it dies away a sixty-fourth of its volume each frame, so all you hear is a short burst as the mission
begins.

## The opening's last frame never shows

When a movie the screen shows alone (the opening, the closing, the logos) reaches its end, the game decodes the last
frame and then lets the movie go before putting that frame on the screen. Every such movie ends one frame early
(`movies.md`).

## In a window, the opening's colors changed a frame early

The opening changes its colors 110 times. Played full screen, each frame came out in its own colors. With the game
in a window, the new colors went up while the frame before them was still showing, so each change came a frame
early. The rebuild shows every frame in its own colors, as full screen did.

## A bridge's deck is level with its highest end

The ground's height under a unit comes from the triangle of map squares it stands on, so slopes are smooth. A
bridge is the exception: on a bridge's square the height is that of its highest corner, so the deck runs level
instead of following the riverbed, and on flat ground a bridge stands one height step above it (`terrain.md`).

## The fog of war clears by the height of the ground

The code that marks the map as seen round a unit takes how far from a table of heights in the mission's settings:
the higher the ground under the unit (the highest corner of its square), the wider the circle. The unit's own range
passed to it isn't used, and only an all-round look marks anything. Which units the game asks it for is still to
be ported (`terrain.md`).

## On medium maps, the explored map wraps a little

What each side has explored is kept as one bit per map square, eight squares to a byte. The medium maps are 180
squares wide, which isn't a whole number of bytes, so each row is cut to 176 squares' worth: the last four squares
of a row (about half a kilometer at the east edge) share their bits with the first four of the row below
(`terrain.md`).

## Every map loads one block more than it has

The game reads one more block of terrain than the map file holds, from a packet that isn't there, and keeps it as
an empty, flat block at height zero. Anything that asks for a block off the map is given that one.

## The ground is only drawn where the view uncovered it

The game never clears the screen under the battlefield. Each frame it works out how far the view moved and redraws
only the squares of ground at the edges that came into view, plus any square whose fog changed. Everything else on
the screen is the previous frame's pixels, moved along. A jump of a screen or more redraws everything
(`terrain.md`, "Drawing").

## The view stays farther from the map's corners than from its edges

The camera can't go closer than about 1.3 kilometers to the map's edge. Near the middle of an edge it is allowed
closer, so the view can reach the edge without showing past it. The allowance is bigger when zoomed out. Past an
edge the camera is put back onto it, and past a corner onto the corner (`camera.md`, "Keeping to the map").

## A missing scroll speed changes something else

A camera file without MinScrollSpeed was meant to get a default scroll speed. The code sets the distance threshold
to 90 instead, and leaves the scroll speed as it was (`camera.md`). Whether any of the game's camera files lacks
the line is still to be checked, when the game's cameras are loaded.

## Fog over the ground comes in steps by corners

A square of ground is shaded by how many of its four corners your side can see: none is black, four is clear, and
one to three are darker or lighter shades from the palette's fade tables. That is why the edge of the explored area
looks stepped (`terrain.md`, "Drawing").

## A few animations run one frame past their pictures

Some explosions and effects (and possibly a few vehicles and a building) are told to play more frames than their
picture sets hold real pictures. The last frame then shows the picture set's own index read as a picture: a thin
one-row line, sometimes wider than the screen, for as long as the animation stays on that frame (some loop, some
hold their last). The rebuild draws it the same way inside the screen (`appearance.md`, "Shapes whose offset is 0").

## Beams were never used

The game has a kind of look for beams drawn as colored lines, with its own loader. No unit in the game uses one, and
the loader is never reached: the game's table of functions for that kind points at the plain one instead. Had a
mod added one, it would load with no colors (`appearance.md`, "Line types").

## Memory for unit pictures is handed back unevenly

When the game lets go of how a kind of thing looks, it hands back only part of the memory it used: an effect keeps
all but the first entry of its list of who uses it, and a building keeps its animation steps. Over a long campaign
this memory stays taken until the game clears its picture memory. The rebuild keeps this, so the game runs out of
picture memory at the same moments (`appearance.md`, "Quirks kept").

## Trees that could crash the end of a mission

The palm and four of the trees have, in one of their states, two facings whose picture is empty. Shown that way, the
empty picture is stored without saying which kind of object it belongs to: it keeps the label of whatever picture
used that memory before. When memory runs short and the game throws the picture away, it tells the wrong object, so
the tree keeps pointing at the thrown-away memory. When the tree's kind is unloaded at the end of the mission, the
game writes into that memory, and if something else now lives there the game's memory check stops it with "Heap
check failed". The stored label can also be no object at all, and then the game crashes as soon as it throws the
picture away. Trees are shown in that state: it is a tree's "hit" pictures, shown from the first shot that hits it.
So this can happen in real play: shoot the palm or one of those trees while it faces the wrong way, and on a busy
map the original can stop with "Heap check failed" at the end of the mission, or crash mid-mission. The rebuild
never crashes there, and its bug-fix switch keeps the heap from being damaged too (`appearance.md`, "Tables naming a
frame let go").

## An effect can stop the game when no time passes

Effects, trees and the other simple animations count how many pictures they have stepped and check it against the
time that has passed. The time is kept a little less precisely than the step was worked out, so right after a step
that just reached a new picture, a frame in which no time passes can make the check think it has stepped too many,
and the game stops with "Frame Count wrong". The rebuild does the same (`appearance.md`, "VFX appearances").

## A sub-animation plays at its parent's speed

When an effect plays one of its sub-animations, the picture shown is the sub-animation's, but the pace it advances
at is the main animation's speed, not the sub-animation's own (`appearance.md`, "VFX appearances").

## Health bars are drawn only for one kind of unit

Of all the simple animated objects, only one class gets a health bar over it when selected or under attack. A unit
with almost no health left still shows one pixel of bar, unless it has less than a thousandth of its health
(`appearance.md`, "VFX appearances").

## When picture memory runs out mid-frame, the screen is drawn twice

If the game runs out of memory for unit pictures in the middle of drawing a frame, it throws all of them away and
draws the frame again from the start. If even the second try runs out, it draws from the memory it just threw
away; the rebuild draws nothing there instead (`appearance.md`, "Frames let go mid-frame").

## The camera drone turns the wrong way at one angle

The camera drone is drawn facing the way it flies, in whole degrees, except that two angles are swapped: facing 45
degrees it is drawn facing -135 (the opposite way), and at -134 it is drawn at 45 (`appearance.md`, "GV
appearances").

## A train car's bar fills as it is hit

Every other unit's bar shows the health it has left. A train car's shows the damage it has taken: empty when new,
full when wrecked, and green when it is nearly destroyed (`appearance.md`, "GV appearances").

## A vehicle's selection box only grows

The box drawn around a selected vehicle is worked out from its pictures, but the game only ever widens it: once a
vehicle has shown a larger picture (a turn, an animation), its box stays that large (`appearance.md`, "GV
appearances").

## A turret lags the body by one frame when an animation loops

A vehicle's turret takes the body's animation frame each time the body steps, except on the step where the body's
animation starts over: then the turret keeps the frame it had (`appearance.md`, "GV appearances").


## A gate's or pop-up turret's tint can depend on what used that memory before

Gates and pop-up turrets can be drawn through one of the palette's shading tables, picked by a number the game
never sets: it is whatever that memory held before. Each mission starts with its memory freshly marked "unused",
which reads as "no table", so normally gates and turrets are drawn in their own colors. If something had used that
memory earlier in the mission, a gate could be drawn shaded, or (with a large leftover number) through memory past
the tables, which the rebuild draws plainly instead (`appearance.md`, "A pop-up's tint").

## A gate reopened while closing can jump

A gate that is told to open while it is still closing picks its opening frame from how far it had closed. But
closing doesn't start from its first frame: it starts from the frame the open gate was showing. And told to open
again just as it began closing, the gate can jump to a frame before the start of its animation, or one past its
end, for a moment (`appearance.md`, "PU appearances").

## A shut gate crushes the unit standing in it, and breaks

A gate opens for its own side's units when they come within its opening distance, and shuts for everyone else. A
mech, vehicle or elemental standing in a shut gate (close to its middle, not jumping) takes ten hits of 250 damage
each, spread over its body, and the gate takes enough damage to destroy itself: it is left open for good. Normally
only an enemy is ever caught, since the gate opens for its own side; but a gate locked shut by the mission, or every
gate shut by the Ctrl+Alt+G cheat, crushes friend and foe alike. A jumping mech is never caught (`gates.md`).

## A destroyed gate explodes again with every hit

Once a gate's damage reaches its limit it is destroyed, and every further hit destroys it again: its explosion goes
off (with its damage to anything near) each time. A gate that bursts into flames when destroyed is spared this, as
the burning stops the repeats (`gates.md`, "Damage and fire").

## A gate with no side changes sides on the map when it shuts

A gate can belong to no side, and then it stands open for anyone. The map marks each gate's tile with whose gate it
is, which the units' path finding reads. A no-side gate is marked as one side's while it is open, but as the other
side's when the mission locks it shut (or the Ctrl+Alt+G cheat shuts it) and after it is destroyed (`gates.md`, the
overlay table).

## A bullet's selection box only grows

Like a vehicle's, the box around a bullet, laser, jet or piece of debris is worked out from its pictures and only
ever widens: it ends up the size of the largest picture it has shown (`appearance.md`, "Arm appearances").

## A building's ground tile comes from the map

A building draws two pictures: itself, and a tile under it. The tile's number is the map's: each building on a map
carries a number from 0 to 15 with it, and the building sets its tile from it every frame. Tiles 10 to 15 draw no
tile, and a building given 10 also ignores its type's base offset and stands where the map puts it (`buildings.md`,
`appearance.md`, "A building's tile").

## Buildings

- A building's picture shows its damage in 16 steps: each sixteenth of the damage it can take moves it one picture on.
- A building whose data gives no side (-1) belongs to the player's side. The game reads a building's side from a
  list of the three sides, and -1 lands on the word just before the list, which is the player's side. -2, -3 and -4
  land on the Inner Sphere, the allies and the Clans the same way. (`buildings.md`)
- A unit that runs into a building damages it (10 points) only while the unit is still in its short spell free of
  collisions; once that has passed, running into a building does nothing. The test is the wrong way round. Artillery
  never damages a building this way.
- A building stops taking damage at the hit that destroys it, and its damage is cut back to exactly what it could
  take. A building drawn as a tree (towers, repair bays, small buildings) keeps the whole of that last hit, so its
  damage can end above what it could take.
- When a building drawn as a tree falls, it always plays its "hit" fall, never the plain one: it is marked hit on
  every shot, before the game asks which fall to play.
- A tree-like building counts as on screen when its shadow is, even if the building itself is off the edge.
- A sensor contact's blinking blip runs one picture past its last before it starts over.

## Stray lines on some wrecks and damaged buildings

Some pictures name a frame that isn't there, so the game draws a stray line or a scrap of noise instead: a building
type's last damage frame (from its ninth point of damage), three facings of four vehicles' wrecks, and one facing of
another vehicle's wreck at the end of its animation. The rebuild draws the same thing within the screen
(`appearance.md`, "Shapes whose offset is 0").

## A mech that gets up from a fall is a hair off straight

When some mechs get up from a fall the game turns them half round. It does the turn with its own value of pi,
3.141592653582, a little short of the real one, so the mech ends up turned by a tiny fraction of a degree less than
half round (its sine is 0.0000000000078 instead of zero). Nobody could see it, but it is carried into everything
worked out from the mech's facing afterward, and the rebuild uses the same value so mechs end up exactly where they
did (`appearance.md`, "Mech appearances").

## A mech's animation loses a little time after a slow frame

When a frame takes long enough for a mech's animation to move several steps, the game keeps the time left over
wrongly: it divides the time by the steps instead of taking the steps away, so most of what was left over is lost.
After a slow frame a mech's animation runs a little behind the time that passed. The rebuild keeps this
(`appearance.md`, "Mech appearances").

## Mission scripts divide whole numbers as whole numbers

In the language the missions and the AI are written in (ABL, `docs/abl.md`), `7 / 2` is 3, not 3.5: dividing one
whole number by another drops the fraction, as multiplying them gives a whole number. Only a real number on either
side gives a real result.

## Mission scripts can't write numbers with an exponent

`1.5e3` is an error ("Invalid exponent") however it is written: after the `e` the compiler looks at the `e` again
instead of the digits. The same error comes from a number at the very end of a script with no line break after it.
A whole number too big to hold, such as 99999999999, isn't an error at all: it quietly becomes another number.

## An include swallows the rest of its line

`#include_ "file.abi" x = 5;` reads the file and drops the `x = 5;`: whatever follows an include on its line is
lost.

## `assert` and `print` do nothing in the game

The scripts' `assert` and `print` calls are checked and then left out of the compiled script: they are only kept
with the developers' debugger, which the game never starts (or after `#assert_on` / `#print_on`, which no script
on the disc uses). A modded script that turns `print` on gets a working message line: without the debugger,
whatever it prints shows up in the mission's chat window, like a message from another player.

## The script debugger is still in the game

The game carries the tool the designers used to step through mission scripts and pilots' brains: breakpoints on a
script's lines, watches that print every time a variable is set or read (and can stop there), a step mode that stops
at every statement, a trace of every function entered and left, and a command to print any variable, even one
element of an array. When a script stopped, the game kept drawing and taking the mouse but the battle stood still
until the designer typed "continue". The game never turns it on: the mission always starts the script engine with
its debug mode off. The rebuild keeps all of it, working, switched off as in the game.

Two slips in it show it was a working tool rather than a polished one: taking a watch off the middle of the list
loses the last watch and lists another twice, and adding a breakpoint between two others copies a line over the
rest of the list.

## Eternal variables are shared by every script in a mission

A variable declared `eternal` lives in one place for the whole mission: the mission's own script and every pilot's
brain see the same one. Two scripts declaring the same eternal name can't be loaded together ("Redefined
identifier").

## `not` works on numbers

`not` checks nothing: `not 3` compiles and is a whole number. And `and` binds tighter than a comparison, so
`a == 1 and b == 2` is an error without parentheses; the disc's scripts always write `(a == 1) and (b == 2)`.

## A few missions whose scripts don't compile

Five of the 108 mission files on the disc stop with a script error when loaded, the same in the original and here,
and players never reach any of them. The campaign (`mechcmdr1.fit`) lists 71 missions but plays only its first 30,
`mis0101` to `mis0507` (its `LastScenario` is 29); every one of those compiles.

- The three demo missions, E3_0101, E3_0203 and MISE303, sit in the list past the campaign's end: their pilots'
  brain includes `UBInit.abi`, which uses names the brain doesn't have. The campaign's chain of steps even runs on
  into them after `mis0507`, but winning that last mission ends the game first (`Mission::EndScenario`). Only
  `-mission 31`, `32` or `33` on the command line starts one, and the original then stops with the script error
  ("SYNTAX ERROR ... UBInit.abi [line 2] - (type 13) Undefined identifier").
- MIS0801, "Power Plant Attack" (dated June 1997), is named by nothing: not the campaign, not another mission, not
  the program. Its script includes the shared `MiscFunc.ABI` without loading the libraries that file needs, so
  the `Position` type it uses is undefined. A leftover.
- The multiplayer MP0304 includes `MP3_4VAR.ABI`, a file not on the disc.

181 more scripts on the disc are named by no mission at all, and 115 of those don't compile either: leftovers too.

## Dividing by zero in a mission script gives 0

A script that divides by zero (whole numbers or real ones, `/` or `mod`) gets 0 and carries on; the game
never stops for it. Only a square root of a negative number stops the game ("Invalid function argument").

## A script's loop may run 100,000 times

Every `for`, `while` and `repeat` counts its passes, and the 100,001st stops the game with "Infinite Loop". A
script can change the limit with `setmaxloops`, and the new limit then holds for every script in the mission.

## A timer that has run out reads as 49 days left

`checktimer` gives the seconds left on one of the mission's timers, counted without a sign: once the timer has
run out, the count wraps round to about 4.29 million seconds instead of going below 0. A script that waits for
"less than 1 second left" waits until it is checked in the very last second; one that checks "the time left is
over" never sees it.

## Some script commands do nothing

`selectunit`, `getvehiclepartid` and `playsmacker` are left from earlier versions and give a fixed answer
(-1, -1, 0). `playwavefile` would play nothing, but as the compiler writes it (with its volume) it
stops the game with "Unimplemented feature": no script on the disc uses it. The orders `ordertraversepath`, `orderpatrolpath`,
`attackclosesttarget`, `attackperorders` and `retreat` do nothing either, and give 0. `getmodulename` and
`setmodulename` compile, but the interpreter has no entry for them: a script that calls one stops the game.

## An unclosed comment hangs the compiler

A `/*` with no `*/` after it never ends: the compiler is looking for a character the end of the file never has,
and reads on forever.

## A one-letter string in a script can wipe out a variable of the same name

A mission script keeps each string it uses under its own text in the same table as its variables. A string of one
letter, such as `"g"`, finds a variable named `g` there, if the script has one, and turns it into the letter: the
variable then has no room of its own when the script runs, so it shares another variable's, and setting one changes
both. With an array beside it the game can crash. A script with one-letter variable names (a mod's, say) can hit it.

## A mech's "yield time" in a traffic jam is a whole number, not the file's value

When mechs block each other, each waits a while before giving way. The mech's file can set that wait
(`CrashYieldTime`, 2 seconds by default), but the game throws the file's number away and uses the last whole number
it read just before it (the `CrashBlockPath` setting, 0 or 1) instead. No mech on the disc sets it, so all of them
wait the default 2 seconds; a modded mech that sets it gets 0 or 1 second.

## A vehicle's acceleration is always five times its top speed

Vehicle files give a top speed and an acceleration, but the game ignores the acceleration and sets it to five times
the top speed: every vehicle reaches full speed in a fifth of a second of game time.

## Asking for a unit type that's already loaded gives nothing

The game's type loader returns nothing for a type it has already read, rather than the type itself. Everything that
needs a type asks through a second routine that looks in the list first, so the game never trips on it.

## Bridges without a light wall damage level get half of nothing

A bridge's walls have three strengths. The medium wall, when the file leaves it out, gets half the heavy wall's; the
light wall, left out, gets half of its own unset value, which is 0. A light bridge wall with no level in its file
falls at the first hit.

## The camera drone has no size

The camera drone (the floating spotter some missions give you) has an extent of -1 meters, where every other type's
is 0 or more.

## Pop-up turrets never set their damage effects

A pop-up turret's file can name effects for being blown up, normal and damaged. The game sets all three back to
"none" whenever the turret has no closed damage level, which looks like the wrong check (it should test the effects
themselves). No turret on the disc has a closed damage level, so every turret's three effects are "none" (and the
disc's turrets give "none" for them anyway).

## Difficulty changes the damage of mechs, vehicles and turrets, not of anything else

Every shot's damage goes through the difficulty setting as it lands, outside network games: the player's side's
shots by the player's percentage, and the shots of enemy mechs, vehicles, Elementals and turrets (object classes
2, 3, 4 and 30) by the enemy's. A shot from anything else on the enemy's side (another class of object, or no
attacker at all) does its full damage at any difficulty.

## Network games send damage in quarter points

In a network game the server rounds every shot's damage down to a quarter point (a shot does at most 255.75) and
the direction it came from to the nearest of front, back, left or right, then sends each shot packed into one
32-bit number. A missile hit carries its own cause, so the far side can show it as a missile.

## The shot debugger prints the first shot's column twice

When two network shot records disagree, the game writes both to `wfchunk.dbg` for its developers. The second
record's map cell is printed with the first record's column, and for a terrain target the second's list of objects
in the tile starts at its own target rather than at the tile's first object.

## Clicking picks your own mechs first, then live units, then anything

When you click, the game looks first through your own side's mechs, then through the first object list, both times
passing over disabled and destroyed units; only then through everything, wrecks included. So a live mech standing
in front of a wreck is the one picked. Zoomed out, the area a click must land in is halved along with the picture.

## Only the first eight objects at a map point have their own ids

Every building, tree and wall gets an id from the map point it stands on and how many objects stood there before
it, counted up to 7. A ninth object at the same point gets the eighth's id, so looking an object up by its id finds
the first of them.

## Buildings and trees are never updated

The switch that lets the game update the objects on the map's blocks (buildings, trees, walls) is off, so only
units and the other lists update each frame. Turrets and gates are kept on the general list rather than their
block's, which is why they keep working.

## A unit can be steered from the keyboard

The game has a "player control" for a single unit, left from testing: the last key pressed becomes that unit's
order, from the third turn on. A mech turns its torso (% and '), its body (- and .) and its arms (U, I, O, P),
changes speed in tenths (" and !, never below half), plays its animations (1 to 7, R), jumps (J), raises or lowers its guns (G, F), shakes as
if hit (8, Y, T), fires (C) and blows itself up (Z). A ground vehicle turns its turret (u, v) and body (- and .)
and goes back, stops or forward (y, z, {). An elemental turns (% and '), runs or stops (" and !) and jumps (J).

## An elemental only runs or stands

An elemental's speed order is either full or nothing. Any other value is put back to nothing on its next move. On
the keyboard control above, slowing down from a stop goes round to 56 (the order is one byte) and so ends as a stop.

## A pilot with an unreadable state still fights

A unit lets its pilot think only while one of the pilot's numbers is below 6 (most likely its wounds: six is
dead, not yet confirmed). A corrupt (not-a-number) value passes that test too, because of how the processor
compares, so such a pilot goes on thinking. The rebuild keeps this.

## The parts table skips empty columns

The table of every part (compbas.csv) is read a column at a time in a way that skips empty columns: a part with a
blank column has the next column's value moved into its place, and everything after shifts by one. Every line on
the disc is filled in, so nothing in the game is shifted. A part's name has room for 30 letters and no end mark, so
a 30-letter name would run on into its abbreviation. A part whose side isn't "Both", "Clan" or "IS" keeps whatever
was in memory as its side.

## Weapon heat and ranges are whole numbers

A weapon's heat is cut to a whole number when the table is read (2.9 becomes 2). Its ranges come in as written,
times the game's range factor, but each time they are scaled again later they are cut to whole numbers too, and a
range over 32,767 would wrap around to a negative one.
## Artillery sets off mines

An artillery strike sets off any minefield on the 3x3 map cells round the point it lands: each mine explodes with
its own blast and is marked used up, so a strike can clear part of a minefield (`objects.md`, "Artillery and the
camera drone").

## The camera drone flies a square spiral

A sensor strike with no watch time of its own launches a camera drone where it lands. The drone flies a square
spiral outward from there: north, east, south, west, each second leg one map cell longer than the last. It shows
the land for half the mission's sight range all round it, and it stops for good when it reaches the map's edge.

## The enemy's strike countdown shows only at the end

Every incoming strike shows a countdown on the map, yellow before it lands and blue after. You see your own side's
strikes from the moment they are called, but the enemy's only in their last 4 seconds.

## Waking a lance stops at the first mech already awake

When a mission script wakes a whole lance (or puts one to sleep), the game goes down the lance's list and stops at
the first mech that is already in that state: any after it are left as they were. So if the lance's first mech
is already awake, waking the lance wakes none of the others (`abl.md`, "The game's built-ins").

## A unit with no one left is "far away", and "everyone is inside" can be true with no one there

A script asking how far a lance is from something, when none of its mechs is still around and awake, gets about
10^38 meters. A script asking whether a lance is inside an area counts only the mechs still in the fight; a mech
whose distance can't be worked out at all counts as inside.

## Mission scripts can't stop the music

The script command to stop the music exists, and the game knows how to run it, but the script compiler rejects every
way of writing it, so no mission can use it.

## Script timers wrap at 65,536

A mission script's timers are numbered with 16 bits: timer 65,543 is the same as timer 7.

## Artillery can't be called by script in multiplayer

A mission script that calls an artillery strike in a network game stops the game with an error, so multiplayer maps
can't script strikes.

## Mission scripts can't set a pilot's wounds

The script command to set a pilot's wounds compiles to the one that reads them, so it changes nothing. The game has
the code that would set them (capped at 6), but no script can reach it. Likewise "the most damage this building
takes" gives the damage it has taken, and the commands for a unit's battle value and its full armor have code no
script reaches (`abl.md`, "The game's built-ins").

## Mission scripts can't read a building's salvage

The command that lists what a destroyed object leaves as salvage is misread by the script compiler (it skips a word),
so any mission that used it would crash. No mission on the disc uses it. A mod's script that does won't crash the
rebuild: the script stops there with the game's own script error ("Invalid function argument"), the error a mod
maker sees for a bad argument, instead of the original's crash.

## A captured pilot fills the whole cell block

When a script puts a captured pilot in a building, the game puts that pilot in every empty one of its four cells. A
pilot the mission doesn't have fills them with "nobody there" markers instead.

## A train's status counts up

A script asking for a unit's status gets how much is left for mechs, vehicles, buildings, turrets and gates, but
how much damage a train car has taken. A wall that can't be damaged comes back as "not a number".

## A badly wounded pilot's mech status reads the wrong numbers

A mech's status (what a script sees) is its armor, its speed and its pilot's health multiplied. The pilot's health
comes from a 7-entry table by wounds; a pilot with 7 to 10 wounds gets numbers from past the table instead (the
mech's own head, armor and speed shares and its armor total), so the status can jump up.

## A destroyed limb can mark the rear armor as gone

When a script repairs a mech or asks whether it needs repair, each rear armor piece is checked against a body part
further down the list than its own, so a destroyed arm or leg can count the rear armor as destroyed too.

## Scripts can only add damage

A script setting a building's damage to a percentage only ever adds damage: asking for less than it has does
nothing.

## Some script commands leave a number behind

Each time a script orders a pilot to withdraw, or asks what a pilot's current or last order is, the script engine
leaves one number on its working stack and never takes it off. The rebuild does the same (`abl.md`, "The game's
built-ins").

## A lance's move order ignores one of the script's settings

When a script orders a whole lance to move to an object or to its contact, the lance always gets the last setting
switched on, whatever the script asked for. A single pilot gets what the script asked.

## Scripted waits round halves to even

A script telling a pilot to wait 2.5 seconds gets 2, and 3.5 seconds gets 4: the game rounds to the nearest whole
second, and halves to the even one.

## A pilot's memory has no edges

Every pilot has a block of memory cells that its AI script can write and read back. Nothing stops a script going
past the first cell: cell -1 is the pilot's attack radius, and cells further out land on the rest of the pilot.
The rebuild keeps that, but a cell past the pilot's own data reads 0 and can't be written.

## Asking for a lance's wait order stops the game

A script that tells a whole lance to wait, instead of one pilot, stops the game with "Team orderwait needs
support": that is all the game's code does for a lance there.

## The scroll bar's tab slides out from under the mouse

Dragging a scroll bar's tab, the game works out the list's place from the whole bar's height, but places the tab on
a track 34 pixels shorter. So the further you drag, the more the tab lags behind the mouse. When you press on the
tab, the game first jumps the mouse pointer to the tab's middle.

## Window and menu pieces the game never uses

The interface's code has a spinner (an up and down arrow pair), a tool bar of buttons in rows, and a bar of
buttons with an insert, none of which any screen makes. The drop-down menu has slips that never show because no
menu exercises them: taking an item out moves the items below it up but leaves their shortcut letters where they
were, and a separator line has no action, so giving it one would crash. Taking a button out of a tool bar leaves the
last one listed twice. A window title over 127 characters would have overwritten the title bar's buttons; the
rebuild cuts it there.

## Slips in the text boxes, lists and help tips

- Backspace in a one-line typing box doesn't really erase: the cursor steps back over the last letter, which stays
  in the box until the next key is typed over it.
- Dragging the scroll tab of a scrolling text box that sits inside a window, the tab drifts away from the mouse by
  the box's place in the window (the drag is measured there, not on the screen).
- A list with fewer lines than it has room for, sent to its end (End or Page Down), shows its lines lower down,
  with junk from the game's memory written in the empty rows above them; the rebuild leaves those rows blank.
  Adding a line longer than 39 characters to a list cuts the caller's own copy of the text too.
- The drop-down list box (a list under a text box, which no screen makes) closed with nothing picked put junk from
  memory in its text box; the rebuild leaves it empty.
- The chat line can't take '%' (it would start a color code). A message whose line passes 2 KB ran over the game's
  memory, and a line taller than the chat window crashed the game; the rebuild cuts the one and shows the other
  without scrolling.
- A help tip that floats under a unit is resized every time its text is set: the check for "same size as before"
  counts 6 pixels a line, which the line font never is. A tip of 64 characters or more broke the tip's link to its
  unit (it followed another object, or crashed); the rebuild cuts the text at 63.
- The camera window that holds one or two views: taking out the first view while a second is there leaves the
  second in both places, and side by side or stacked, the second view is a pixel bigger when the window's size is
  odd.

## The logistics screens' scrolling panes

- Pressing a scroll arrow and dragging off the scroll bar before letting go leaves the arrow stuck down: it keeps its
  pressed look, and the scroll tab can't be dragged until an arrow is pressed and let go on the bar again.
- Holding a scroll arrow down, each repeat going up moves one row further than a single click does, and a step down
  from partway through a row skips to the row after the next one.
- The arrows' pressed look doesn't show when you click them: it appears with the next scroll.
- Closing a logistics panel that holds two or more items leaves the first of them in memory, never freed.
- The logistics screens' pictures have no planet-1 versions (the "x_" files the other screens look for first), and a
  picture of no height left its file's memory in use.
- A scrolling pane less than about 35 pixels high draws its scroll tab below the bar, over other memory (as does one
  made taller after it was set up); the rebuild leaves out what falls outside the bar.

## The newest path request of a priority goes first

Units ask for their paths through one queue, and the game works out at most five a frame, highest priority first.
Among requests of the same priority, the newest is answered first, so a unit that asks again and again can keep
going ahead of one that asked once. The queue holds 300 requests; a 301st stops the game.

## A unit can be sent from the wrong square in multiplayer

Each machine sends the others its units' next few steps. When a unit has drifted away from the step its path says
it is on, the message starts from that step instead of from where the unit stands, and the other machines move it
from there.

## A bad step garbles a multiplayer move

A move message packs each step as one of 8 directions from the one before. A step that isn't next to the one before
gets an odd value that the game packs in whole, which spills over the other steps and the "run" flag.

## Big objects make the map slow to mark

When the game marks the squares an object stands on as blocked, it spreads out from the middle along every possible
route, visiting the same squares again and again. Each square further out multiplies the work by 8. The result is
right, only slow, and the game's own objects are small enough that it doesn't show.

## A position worked out along a line stops a step short

When the game finds the point a distance away at an angle (where a unit backs off to, for one), it walks back
toward the start while the ground can't be crossed, and answers the last point before the ground changes, not the
first good one after it.

## Object counts always come from the main map

Asking how many objects stand on a square reads the mission's own object map, whichever map the question was asked
of. The game has only the one, so it never shows.

## Map overlays past 75 cost what the next table says

What it costs each weight class to cross an overlay (a road, a bridge, a gate) is read from a table of 75 overlays.
A map with a higher overlay number reads its cost from the memory after the table. The rebuild keeps the 75 and
answers 0 past them. The game's own maps stay inside.

## Scrolling the map in a mission

- Moving the cursor to the screen's edge scrolls the view one step at once, then stops for half a second before it
  goes on scrolling.
- The edges that scroll aren't the same size: on the left and at the top only the very last pixel scrolls, on the
  right and at the bottom the last three do. The fourth pixel from the right or the bottom scrolls nothing, but it
  starts the half-second wait, so going on to the edge from there misses the first quick step.
- At full size the view scrolls at half the speed it has zoomed out.
- An unused helper in the game for reading the command line word by word gives the second word for any word asked
  for past the first.

## A start-up animation the game never shows

The game holds a short scene it never plays: a bunker uplinking to one of 12 satellites ("Forward Command Bunker",
"Uplinking...", "CommSat CSM-43a", "Establishing Protocols", "Establishing Downlink", "Field Site Linking...",
"GO"), typed out two letters at a time with a click for each, lines drawn between the bunker, the satellite and the
field site, then static with a hiss, forever. Its pictures are still in art.pak (packets 0x2d to 0x2f). The rebuild
keeps it, unused, as the game does. In the static, rows are copied from the top left of the whole screen, so the
scene only looks right full-screen; and one piece of "CommSat" is measured as "Ms" rather than "mS", which in the
game's line font comes to the same width.

## How the game finds what touches

Each frame the game sorts the units into a grid of squares and checks each one only against those in its own square
and the squares beside it (`docs/collision.md`). Some of what the mission files say about it does nothing:

- The grid is always square: its height is read and then its width used both ways.
- Each mission names the grid's memory and how many objects it holds; the game reads both and then uses its own
  numbers (64 KB and 1200).
- The limit on collisions a frame is never reached, since nothing counts them. Only a limit of 0 would matter: then
  nothing would ever touch anything.
- Only the first three object lists go into the grid: the general one and the two sides' mechs. The buildings and
  trees on the map's blocks never do.
- From each square the game looks right, down-right and down, but never down-left. Two units close together across
  that corner are never checked against each other.
- Two units meet only when they stand in the same small movement cell, not when their outlines overlap.
- Nothing is ever destroyed by a collision: the things that take one (buildings, trees, turrets, gates) never say it
  destroyed them.
- The game holds an early-warning system for two units about to run into each other: how long until they are
  closest, and whether they will overlap by then. Nothing ever calls it, and its "how long to stop" for each unit is
  empty, so it would have read whatever was left in memory.

## Footprints drawn from past the end of their memory

The game keeps a list of the footprint pictures with room for 11, but the footprint file has 22. The other 11 are
written on past the list: over the marker that closes that memory, and past its end. It works only because Windows
hands out memory a whole page at a time, so the bytes past the end are there and nothing else uses them. The
zoomed-out footprints are read back from there (`docs/effects.md`, "Craters"). The rebuild keeps those bytes too.

## Effects: what the files say and what the game does

- The mission's smoke settings name a memory size for the puffs; the game reads it and works out its own.
- The mission's crater shape size is never used: the crater file's memory is its packets and 100 bytes each.
- A smoke trail that asks for puffs when their memory is full gets none, but they are counted as handed out, and
  never come back.
- A falling piece of a mech flies across the ground at the height it started at, then slows to a stop.
- A smoke puff that comes down to the ground drifts sideways and slowly rises again.

## Shots: how they fly and hit

- A bullet or bolt has arrived once it is no nearer its target across the ground than the moment before: how high it
  flies is never counted.
- A shot's damage is set by difficulty when it is fired (on your side, or fired by a mech, vehicle, elemental or
  turret), not when it hits.
- A bullet carries up to 5 shots and hits with every one of them when it arrives.
- A laser beam's width is turned by its angle as if that angle were in degrees, when it is in radians, so beams seen
  at an angle look thinner or wider than meant.
- A laser beam grows out from the shooter over its first stage by the enemy's stage time, even for your own lasers.
- A projectile laser's head is drawn in its friendly color for anyone on a side; its other corners always take the
  enemy colors.
- The game can draw PPC bolts from a picture file, frame by frame, but no weapon on the disc has one.

## Trains

- A train car hit for more than 10 points can be wrecked at random each moment, and the less damaged it is, the
  likelier: a car that has lost a quarter of its health is wrecked three times in four. Once it has lost half, it
  is wrecked for sure.
- A derailing car often takes a neighbor with it: the car ahead when the train runs forward, the one behind when it
  backs, and either one when the train is going fast.
- A car that derails in water sinks, and its train is left with no cars it can find: the cars still on the rails
  stay where they are.
- A car derailing on a bridge hits the bridge with a tenth of its whole train's weight.
- A train on the rails stops dead when it runs into a unit of 20 tons or more, or a building or turret; the unit
  takes a fifth of the train's weight in damage.
- Train cars can set off the other side's mines, and a car on a mined road blows up.
- Train cars have a slot for a sound when they're seen, but every one is silent.
- Explosion Chance and Velocity Multiplier in a train car's file are read and never used.

## Trees, terrain objects and fire

- **Fire only spreads in the map's top-left corner.** A fire whose flames have burned out reaches for things nearby
  to set alight, but it has no map block of its own, so it always looks round block 0: the first two blocks of the
  top row. Anywhere else a fire never spreads to the trees, buildings and walls beside it. (Its look round a block is
  also wrong: it checks the row above twice and its own row, never the row below.)
- A fire that reaches a tree, building, wall or tree building sets it burning only one time in ten.
- Any hit on a tree counts as 1 point of damage, whatever the weapon: the first hit marks it destroyed and sets it
  burning, and later hits only add 2 seconds to its fire.
- Running into a terrain object (a mech, vehicle, elemental, explosion or fire) hits it for 10, and sets it burning
  when it can burn.
- Mechs, vehicles, elementals and explosions knock trees over; the tree falls away from what hit it.
- A flame's time to burn is capped at 5 seconds: more time given to a fire is added to each flame only when that
  keeps the flame under 5 (otherwise none is added to it). While it has time left a flame's loop count is reset every
  frame, so it burns for its time, not its count of loops.
- The mission's fire limit (MaxFiresBurning) is kept by putting out the fire in the next slot: each new fire takes
  the next slot round, and the very first fire takes slot 1, not 0.
- A tree type's collision size is set by the last tree of that type placed (from the size of its picture): every tree
  of the type shares it. A terrain object's is only measured when its file gives none, at twice the size.
- A tree counts as on screen when its shadow is, even with the tree itself off the edge.
- A terrain object's recorded ground height is the map cell's height plus the map's base height read as a whole
  number that can't be negative: a cell below the base would come out over 4 billion levels up. Nothing reads it.
- Once one of its flames burns out, a fire on ground the player hasn't uncovered goes at once; on uncovered ground it
  waits for its last flame to finish.

## The news ticker

- The ticker along the logistics screens moves 2 pixels at a time, and only at a timer the logistics screens set (every
  250 ms on the purchase screen); its own timer, every 75 ms, only puts the background back under it.
- News longer than the strip starts half the strip in, and leaves that much gap before it comes round again.
- The ticker measures its text in its own font but draws it in the medium white font; the game gives it the medium
  white font, so the two agree.
- Only the first 254 characters of the news are kept and measured, but all of it is drawn (up to the edge of its
  strip).

## A calendar nobody uses

The game has a calendar for dates in its own century, counting minutes from the start of the year 3000, but nothing
calls it. Had it been used:

- 3000 would be a leap year (its rule is every thousandth century year, not every four hundredth), and 3200 and 3600
  would not.
- A date turned into minutes and back comes out a day early: one way counts days from 0, the other from 1.
- The months before a date are counted as its own month's length that many times: a date in March counts two 31-day
  months before it, not January and February.
- A time on the last day of a leap year turns into 1 January of the next year, at 0 hours and a garbled minute.
- Taking minutes off a date resets it to the start of the year 3000.

## Near the map's bottom and right edges, a unit can path over the void

A unit finds its way around nearby obstacles in a square of 21 by 21 map squares around it (10 each way, from the
game's data file; 15 by 15 by the program's own default). The game keeps that square on the map at the top and left,
but not at the bottom and right, so near those edges part of it lies off the map. The game never sets what the
squares out there cost, and they keep what they cost in an earlier search. A unit can plan a path through them.
Right at a mission's start the leftover memory makes them cost less than nothing, and two of them side by side would
send the search round in circles until the game stops.

## A cheaper way found makes a square dearer

When the short-range search finds a cheaper way to a square it has already passed, it carries the saving on to
the squares beyond. Along the way each square's own cost becomes what the last step onto it cost, half again as
much for a diagonal step, so squares can grow dearer for the rest of that search.

## A standing Inner Sphere mech on a bridge barely blocks it

The short-range search steers around mechs standing still: each makes its square cost 20000 more, as good as a
wall. On a bridge an Inner Sphere mech adds only 3333 and a Clan mech nothing, so units can still path through
the squares mechs stand on there.

## Sight, sensors and ECM

- A side sees a unit when the unit's map tile, or one of the three tiles below and to its right, is in the side's
  sight. Units the side can't see but its sensors find show as sensor contacts.
- Sensors look again every 4 seconds. Between looks, each side checks at most three of its sensors' lists each frame.
- A sensor has a full range and two shorter ones, set by its pilot's sensor skill (the game's table is named for
  moving): the better the pilot, the less range is lost. When the range in use changes, the sensor eases to the new
  one over six turns.
- Only ECM weakens enemy sensors. The game keeps jammers too, but their jamming figure is their range, which is never
  below 1, so they change nothing.
- An enemy ECM weakens a sensor when the sensor's unit is within the ECM's range. Only the first working ECM in range
  counts, not the strongest.
- A Clan sensor is weakened by whichever of the Inner Sphere and the allies jams harder. An Inner Sphere or allied
  sensor is weakened only by the Clans.
- A unit carrying a working ECM keeps destroyed enemies on its sensors.
- A side keeps at most 500 units in sight, but checks its sensor list's count instead of its sight list's. A side
  that sees more than 500 units at once loses track of its sight list.
- When a unit looks for a way to back off from its side's units, it scales each one's push by the last unit in range,
  not the farthest, because it compares distances with list positions.
- With cheats on, two keys shut down or destroy whatever the player's pilots last targeted.
- The sensor manager never frees its sensors at the end of a mission: their memory stays and their count keeps
  rising from mission to mission.

## Walls, bridges and forests (MC1-79)

- Any shot that hits a forest sets it burning, whatever its damage, and every later hit keeps the fire going a
  second longer. Fire reaching a forest lights it one time in ten.
- A mech or vehicle that walks into a light wall knocks it down: the wall takes 250 damage from the unit. Medium and
  full walls are never hurt by running into them, only by shots and fire.
- A bridge falls closed: once destroyed, nothing can cross its square, and path finding shuts off the stretch of map
  it joined.
- A forest or wall whose square can already be walked across when the mission starts counts as destroyed from the
  start, and a bridge whose square has any cell that can't be crossed starts fallen. Every wall strength that starts
  this way is given the full wall's damage level, not its own.
- A wall, bridge or forest shows its damage bar only while selected, and never once destroyed.

## Units (MC1-87)

- A unit that changes sides keeps jamming for its old side as well as its new one, for as long as it lives: its ECM
  and jammer are added to the new side's lists and never taken off the old one's. In the original, once it was
  destroyed, its jamming could linger on the old side for a while, until the game reused its memory. The rebuild
  takes it off every side when the unit is destroyed.
- Unselecting a unit another player's machine runs doesn't unselect it at once: it stays selected for one more second.
- Salvage: in a single-player mission a disabled enemy mech rolls once whether it's left whole. The chance is 100
  percent unless the mission lowers it, so every mech is left whole unless a mission says otherwise.
- A unit sent past the map's edge is pulled back onto it. The map is drawn as a diamond inside its square: a unit
  that ends up outside that diamond (or was pulled back), if it's one that checks the map's edge, is handed to its
  type's destruction.

## Units, part 2 (MC1-88)

- Units claim the ground ahead. As a unit walks, it locks the few cells in front of it on its path (up to ten), and
  others treat those cells as taken; a unit standing still locks where it stands. A unit stuck in a locked spot is
  bounced to the first free cell around it.
- Picking where to stand to attack: a unit scores every cell around the target. It likes a ring at its pilot's
  attack distance and cells close to where it already is, avoids its squadmates' goals and ground it can't cross,
  and takes the best of its top 20 that can see the target. If none can, it takes the 20th, which is often a cell in
  the top row of the area it looked at, so a unit with no line of fire can wander off to an odd spot.
- A goal on ground a unit can't stand on is moved back toward the unit, but one step too far: it lands half a cell
  past the first good cell.
- A short move (a few tiles) is planned on a small 21 by 21 tile map around the unit (15 by 15 by the program's own
  default); a long one goes through the map's areas. A unit with no top speed gets no path at all.

## Pilots (MC1-96)

- A unit finishing one path moves on to the next when its pilot is asked for the path it is on. One of the askers
  is the unit's lock on the ground ahead, which asks and throws the answer away: the asking alone turns the page to
  the next path.
- A unit told to withdraw walks away from the enemy, half a cell at a time, until it has gone far enough or reaches
  ground it can't cross or the map's edge. If an enemy unit stands exactly where it does, the direction away comes
  out as "not a number", and the game reads that as "no way to go": the unit withdraws to where it already stands.
- A move order is taken as done when the unit is within a set distance of the goal, and a distance that comes out
  as "not a number" also counts as there. The game's data file sets the distance to 4 units (the program's own
  default, which the file replaces, is 10).
- A unit with no long routes for its side, sent further than the short-path range (10 tiles in the game's data
  file, 7 by the program's own default), is given a path only that far, straight toward the goal. Its goal stays
  the far one.
- When a long route's next door has shut, the unit drops the whole route and asks for a new one.
- A move goal with a height below -10 is set to the ground's height there, and so is one whose height comes out as
  "not a number".

## The map view's windows (MC1-97)

- The game's camera file turns swooping (the smooth camera moves) off, so the shipped game never swoops. A modded
  camera file that turns it on gets a size rule: the view must be at least 250 by 250 pixels, checked each time
  it's resized. A second, 150 by 150 rule sits in a setup the game never calls.
- With the game paused, waiting on a question, in a network game, or on a machine that only draws at 45 degrees,
  the zoom key can only zoom out: it sets the view zoomed out every time instead of toggling.
- The game has one map view, and its clicks go to the battle interface. A modded camera file with a second view
  outside the main screen would get a hidden swap: clicking that view swaps the cameras' jobs, the active view
  taking this one's unit to follow (or, if it follows none, its place) and this view taking what the active one had.
- The mission clock in the corner counts down the minutes and seconds left, and once the time is up shows "00:00"
  in a different color.
- The view windows are title windows that never get their title bars or edges: their code skips that part of the
  setup.
- In a network game, the first camera's view can print the session's statistics at a fixed spot near its top
  left, when the game's profile display is set to its second mode.

## Pilots' orders, alarms and radio (MC1-98)

- A pilot keeps three standing orders: a general one, the player's, and one its alarms give it. When the order it is
  carrying out is dropped, it falls back to the next one down: the alarm's to the player's, the player's to the
  general one. Falling back from the general order itself carries out an empty order.
- An order to an alarm's standing place is only taken if it is at least as urgent as the one already there.
- Orders sent over the network are squeezed into two numbers. A target is sent as its map cell, its place in the
  unit roster, or its part number split into the map's blocks.
- A pilot's rank comes from the average of its four skills: under 60 is the first rank, under 75 the second, under
  85 the third, under 999 the fourth. A pilot whose average is 999 or more keeps whatever rank it had.
- Pilots don't chatter: "contact" is said at most every 15 seconds and another common report at most every 20, two
  messages only ever once, and many others not twice within 10 seconds. Only the player's own units speak; in a
  network game the server passes the other players' units' messages on to them.
- A pilot whose unit is crippled ejects only for some causes (three of them; which events they are is still to be
  traced). Either way it drops its orders and lets go of its target.
- A target is let go once it is destroyed, disabled (unless the order said to keep at it) or turns out to be on the
  pilot's own side; letting go ends the attack order.

## Pilots' orders (MC1-99)

- Every order a pilot is given is first checked by its order system, which can refuse it; a refused order changes
  nothing. A player's order that goes through becomes the pilot's standing order, so the pilot goes back to it when an
  alarm's order is done. A wait order is kept even when it is refused.
- A unit can only be ordered to jump within its jump range, and a mech only onto ground it can stand on. It can't jump
  onto a unit or building of its own side. A jump order always answers as a refused order would, even when the
  unit jumps.
- A unit with no weapons can't be ordered to attack, except to ram. A ramming unit closes to range zero. An attack
  order can tell the unit to chase its target, and to keep at it even once the target is disabled.
- Fire odds come in five steps: 20, 35, 50, 65 and 80 percent.
- A withdraw order ignores the place it is given: the unit runs about 1000 meters away from the enemy (or to the map's
  edge) and is then allowed to leave the map. Ejecting reports a problem as if it were a withdraw order (a copied
  message in the original).
- There are orders to circle a point or a unit, but they were never written: each does nothing.

## Carrying out orders (MC1-100)

- Any new order ends a refit or repair under way: the unit and the vehicle or repair bay working on it let go of
  each other.
- A move counts as arrived within a set margin of its goal, but within 8 meters when another move is queued after it,
  so a chain of queued moves keeps the unit close to each point.
- A move to a unit can also require the mover to face its target within its weapons' fire arc before it counts as
  done.
- An attack on an elemental riding in a carrier is an attack on the carrier.
- When a pilot takes an order itself, it radios how: ramming, chasing, at a set range, and so on. Orders from the
  player or an alarm are carried out silently by this step.
- Taking up any order but a withdrawal takes back a unit's permission to leave by the map's edge.
- A power-down, an attack on a point, a patrol and a withdrawal never count as done on their own; something else
  ends them.

## What pilots do when an alarm goes off (MC1-104)

- Each moment, a pilot goes through the alarms raised since the last one, in order, and reacts: under fire, it
  tells the interface; hit, it radios; its morale broken, it gives itself an order to withdraw; shut down when the
  player gives an order, it powers up; with no way to the repair bay it was sent to, it drops that order and says
  so. Its mission
  script's own handler for the alarm then runs too, except on a network game's other players' machines.
- Several alarms do nothing on the pilot's side at all (damage taken, a friendly unit crippled or destroyed, a unit
  mate firing, a gate closing): only the mission script can react to them. A collision looks up what it hit and
  then ignores it, and the collision warning alarm is never handled.
- A kill counts by what was killed: a mech by its weight class, a vehicle, an elemental. An odd quirk: the game also
  counts objects of one unrelated kind (class 30) as vehicle kills.
- A kill earns gunnery skill: a set amount for each kind of kill (10 for anything that isn't a mech, vehicle or
  elemental). Killing a unit on your own side, or on a side next to yours in the game's numbering of sides, earns only
  a tenth.
- In a network game the server keeps each pilot's kill tally by kind.
- A pilot's mission script can be given settings from a file before the mission starts: numbers in its memory cells
  and values for its script's fixed variables. No mission on the disc uses this. The memory cells run on past the
  script's 50 into the pilot's own records (cell 50 is the script itself), so such a file could have rewired a
  pilot's script or alarms.
- The game has a mission log for pilots that was never finished: it writes the pilot's name and then loops forever,
  making a line it never writes. Its line has a typo (`%04d/04%d`, missing a `%`), so it would have printed the
  second number after a literal "04". Nothing calls it.

## How units plan a route across the whole map

For a long move the game doesn't search square by square. Each mission ships a long-range map (its `.gmm` file)
that cuts the map into blocks of 10 by 10 squares, each block into areas a unit can walk across, and lists the
doors between areas: the runs of edge where one area meets the next, with what crossing each area from door to door
costs. A long move is a search over those doors. The unit then walks from door to door with the short-range search.
Every bridge is an area of its own, so a destroyed bridge shuts its area and the routes through it. Gates open and
close their doors.

## The long-range route can miss a cheaper way

When the long-range search finds a cheaper way to a door it is still weighing, it means to move that door up its
list. It updates the list's entry at the door's number instead of the door's own entry, so another door gets the
new cost and the door keeps its old one. The search can then settle on a dearer route than the one it found, or
look at doors in an odd order. It changes which route a unit takes, never whether it gets there.

## A mission on the disc the campaign never plays

The disc holds a mission 0506 (`mis0506`, with its own map `m0506`, briefing and enemy scripts) that the campaign
never plays: its list goes from mission 0503 to 0507, and 0507, "Mid 0506", plays on a newer copy of the same map
(`m0506m`). The old map's route data is from before the game's format got a version number, so loading mission
0506 would stop the game at once with "Bad version number in Global Map".

## Elementals (MC1-109)

- A building's marines are elementals: the "Hicks" type with its own profile. A marine can't jump, so its combat
  value is always 50000, whatever its weapons and health.
- A marine killed by a hit is marked destroyed at once and taken off the interface's unit list. An elemental that
  can jump is left to its type to destroy.
- An elemental's combat value counts the last four bytes of its name field as a number. The icon name is read into
  the start of that field, so the number is whatever the field's end holds (usually 0). It also counts its speed's
  target-movement modifier ten times. Nothing in the game is fast enough to go past the modifier table's last row.
- How well a unit's weapons work depends on its pilot's gunnery: each weapon counts for gunnery × 2 percent of its
  rating, so a pilot with gunnery 50 gets exactly the weapons' ratings. The pilot radios when the working weapons
  fall to none, or to under half of their best.
- A weapon with no missiles never runs out: it always has 9999 shots.
- One of the three elemental profiles on the disc (`PE000001.FIT`) is a ground vehicle's profile, which an elemental
  turns down.
- An elemental with more than 31 anti-missile systems writes their item numbers over its own other fields (its speed,
  its group), and past 127 over the ones before the list (its weapon and pilot pointers), which would break it. Only a
  hand-made profile could carry that many.

## Ground vehicles (MC1-118)

- A vehicle's combat value is its profile's BattleRating when it has one; only without it is the value added up from
  its weapons, its structure and armor, its speed and its parts, as the elementals' (the last four bytes of its name
  field counted as a number, ten times the target-movement modifier for its speed).
- How well a vehicle works, for its effectiveness, is its armor and its weapons' share times its pilot's wounds: 1,
  0.95, 0.85, 0.75, 0.5, 0.3, and 0 for the sixth wound. Each side's armor counts for 40 to 100 percent by what is
  left, the turret's only if it has armor at all. A destroyed or disabled vehicle is worth 0.
- A disabled vehicle smokes: a smoke object is made for it, at its position.
- A vehicle's marine (the crew that gets out) is the same "Hicks" elemental a building's marines are, from the same
  profile, on the vehicle's side and with the vehicle's pilot, which stops thinking and is told to run to the
  point (0, 0, 0).

## Ground vehicles' movement (MC1-119)

- A vehicle turns on the spot before it drives: toward the next point of its path when it lies more than 45 degrees
  off, away from it when it lies more than 135 degrees off and the vehicle is reversing, and toward its target when it
  is outside the fire arc. Aimed at a target, it turns whichever way round the target lay when the turn began, so it
  doesn't change its mind halfway.
- It asks to drive the other way round (throttle -100, or -50 when the turn is cut short) when the next point is behind
  it by more than its turret's yaw limit and nearer the opposite bearing; it asks once, until it has finished turning.
- A vehicle escorting another in a group move holds its path while it is nearer its goal than the one it follows: with
  its appearance in state 1 it sets a five-second wait, otherwise it pauses its path until the wait is up; when it is
  not nearer it releases the wait.
- A mine sweeper limits its throttle for a time after it sweeps, and a mine layer while it lays.

## Ground vehicles' collisions, mines and network play (MC1-120)

- A moving vehicle only bumps into the things standing in its own block of the map (trees, walls, buildings and
  other fixed objects, by their class) and only those in its own square of the block. A vehicle that isn't moving
  bumps into nothing.
- A vehicle brakes when the next cells of its path are locked, blocked or hold a closed gate, or when a diagonal step
  has both cells beside it locked: it pauses its path (for a set time, or it works the path out again when the block
  reaches the path's end) and holds there until the way is clear. A pilot that is waiting out the mission is left
  alone.
- A vehicle sets its own side's mine on the tile it stands on the first time it is on one without it, and tells the
  other players. A vehicle standing in an enemy mine's cell raises the mine level of the nine tiles about it, and
  the mine goes off: a mine sweeper spends one armor point and is done when it has none; any other vehicle that isn't
  laying mines takes the mine's damage, its pilot says so over the radio and its path pauses.
- In a network game the host moves a vehicle, and the other players' copies are told by two small messages: one for
  what the vehicle does (its body state, its target) and one for where it is going (up to four path cells). A copy
  that gets a message it can't use ignores it. The vehicle's own copy also checks, as it builds each message, that
  unpacking it gives the same thing, and writes a report file if it doesn't.
- The original asks twice how far a vehicle is from its path's step in the network movement, and throws the second
  answer away. It also asks for the body state at the end of a path and throws that away, which changes nothing.
- A block-list object that has no type stops a moving vehicle's collision loop for good: the game hangs. This is
  fixed (with the bug fixes on).

## Marines (MC1-91)

- A destroyed building's marines need pilots: each takes one of the mission's pilots who isn't on your side and has no
  unit, or one disabled or destroyed. Enemy pilots who lost their units come back as marines; when there are none, a
  building with marines sends none out. In a network game no building sends marines.
- The last pilot in the mission's list is never taken: the search stops one short.
- A building type with a negative marine count sends out a marine for every pilot it can take.
- The marines run for the middle of the map the moment they appear: each one's pilot (its own thinking switched off)
  is told to run to the point (0, 0, 0).
- A building's marines appear anywhere in a square around it as wide as twice its size, then step to a free spot
  beside where they landed. A tree-drawn building's (towers, repair bays) appear on a ring one and a half times its
  size out, and stay where they land.
- Marines take the building's side, and their colors and the unit list they join follow it, not the pilot's side.

## How Elementals move (MC1-110)

- A marine (an elemental that can't jump) with nowhere to go wanders: each frame its path is empty it picks a point up
  to 200 units away on each axis and walks there.
- A marine that leaves the screen dies on the spot. The game only keeps marines alive where you can see them; one
  that walks out of view is gone, and its pilot hears it as a death (alarm 7).
- Elementals always run flat out or stand still. Their orders only ever hold a throttle of 0 or 100; a walk
  backward is -100, cut back to 0 by the dynamics.
- An elemental moves along its frame's heading turned 45 degrees.
- Turning to face the way they came (move mode 4), an elemental clears the wrong byte of its orders: the jump flag's
  second byte, not the throttle. Its throttle stays as it was while it turns, where its other turns set it to 0.
- A dead elemental smolders for a moment, then leaves one explosion and a small crater (crater 7) where it fell.

## How a mission script counts enemies (MC1-89)

- A script's enemy count (`getenemycount`) for a side is the number of units that side can see right now. It reads
  the length of the side's sight list, the list `getcontacts` hands out without its sensor flag: a unit that is only
  on sensors isn't in it, and a unit the side saw and lost from sight leaves it. It is not how many enemies are left
  in the mission. The game keeps another enemy counter on each side too (the player's side's "in contact" state
  follows it), which no script reads.

## Capture, refit and carrying (MC1-108)

- Ordering a capture (MC1-116): the order is refused when the target can be captured now, the opposite of what its
  status asks for later; one on the pilot's own side, or one something else blocks, is refused too.
- A refit vehicle's repair points are its fifth armor location's number: it spends them as it mends, and when they run
  out it can't refit. A repair bay has its own.
- A refit mends a third of its amount each round, shared among the locations that are short: armor first, then
  structure, then ammo, each at its own cost. A mech's destroyed arms (locations 4 and 5) are left alone, and they
  don't make a mech ask for a refit. What a round uses is rounded to the nearest quarter point, and a round that used
  anything uses at least a quarter.
- A mech with only its left leg destroyed has its pilot radio "leg gone" on every check; with the right leg gone it
  says so once.
- A refit in a repair bay: a mech goes to a mech bay and a vehicle to the other kind; a bay mends one at a time.
- A mech is captured by a ground vehicle's seated pilot: the first seat with a pilot gives it, and the mech wakes under
  that pilot. A mech or vehicle standing on a bridge can't be captured.
- A captured prison hands its prisoners to the seats, and each seat takes the last prisoner left in the cells; a seat
  that already held one loses it.
- Capturing something with salvage lists it in the tactical map. The list holds 99: a full list takes nothing more. A
  destroyed mech leaves none. In a game with no network, every building newly listed has Betty say so.
- Unloading sets the riders down five seconds after the order, on two diagonals around the carrier: the original's
  positions are 50 times (cos plus sin) and (cos minus sin) of a step of 72 degrees, so the ring comes out turned a
  quarter and about 40 percent wider than meant (70 meters out).
- An elemental riding a carrier can't be attacked itself: an attack on it goes to its carrier.

## BattleMechs built from their files (MC1-126)

- A mech's profile makes the same slip as its type's file ("A mech's yield time in a traffic jam is a whole number"
  above): a `MovementSystem` block's `CrashYieldTime` is thrown away and the mech's yield time becomes the last
  whole number read before it (`CrashBlockPath`, or an earlier one when that key is missing). No profile on the disc
  has the block, so every mech keeps its type's numbers; only a modded profile would see it. Kept as the original
  has it (a fix is listed as a candidate in `docs/fixes.md`).
- When a mech is saved, its items are written in three groups (its other equipment, its weapons, its ammo), but
  each group starts again from the first item: where the weapons' and the ammo's records belong, the save holds the
  first items' records again, as many as the mech has weapons and ammo.
- A mech's combat value is its chassis rating (100 when the profile gives none) plus every item's own value, broken
  items left out of the current value.
- A mech can jump when it has at least one jump jet among its items.

## How BattleMechs move (MC1-127)

- A mech turns on the spot before it walks when its next point lies more than 15 degrees off. Aimed at a target, it
  keeps turning the way it chose when the turn began, even when that is the long way round. Told to back up, it
  turns until the point is behind it (within 15 degrees of straight back).
- A mech with a target walks backward when its target lies further from the way it is heading than its torso can
  twist, but within that twist of the opposite way: going backward, it can keep firing. It switches once, and back
  when the angles change.
- A walking mech eases into its pace: each frame its throttle moves 10 points toward the walk's pace (straight to it
  when it is within 10), and never below 35. Running or limping it goes at full throttle; a hard turn keeps the
  throttle it had.
- A mech that has lost a leg limps at full throttle whatever its orders say.
- A mech escorting another in a group move waits for it the way the ground vehicles do (above): a five-second wait
  when its legs are running, otherwise its path holds until the wait is up.
- Shutting down plays one sound and starting up another. A mech powering down falls forward or backward at random,
  unless it already has a way to fall set.
- The torso turns toward the target by itself, a little each frame, and stops once it is within 2 degrees; with no
  target it turns back to face forward.

## How BattleMechs jump, run into things and set off mines (MC1-128)

- A jumping mech steers in the air toward where it means to land. When it is already pointed within 2 degrees of
  the spot it still turns by a set amount (the game's mech pivot angle) rather than stopping the turn.
- When a jump starts the mech leaves a scorch mark where it took off, and two jet flames follow its legs through
  the jump; landing ends the jump with a piloting check.
- A mech's jump range is two thirds of a map vertex's width for each jump jet.
- A mech that steps on a mine sets it off: it takes the mine's damage, stops on its path, calls out on the radio,
  and the mine count of the tiles about that spot goes up by one (to at most 3). A mech can't set off a mine while it
  is in the air.
- A mech checks what it runs into while it walks, and also while its jump jets are out and it isn't mid-jump.
- Crash avoidance never stops for a closed gate on the first step of a path. A ground vehicle's also lets one on
  the second step go by; a mech's stops for it.

## How BattleMechs stay in step in network games (MC1-129)

- A mech another player commands walks the path that player's machine sends, a few steps at a time. When a new
  piece of path arrives it picks up from the furthest step it is already close to (within one map cell's diagonal).
- At the end of that path it takes the stance the other machine reports: standing, shut down, or one of two ways of
  being knocked down.
- A mech that is still in the middle of starting up is reported to the other machines as shut down.
- While a mech is in the air, it sends where it will land instead of what it is shooting at.
- Critical hits a mech takes on one machine are passed on to the others and applied there; a pilot that ejects on
  one machine ejects on the others too.

## What a BattleMech does each turn (MC1-130)

- A mech looks about only after it has walked about one map vertex since it last looked; standing still, it doesn't
  refresh what it sees.
- An arm blown off flies away to the side it was on, turned with the torso, and keeps the mech's paint.
- Walking mechs leave footprints on screen only where the player can see them; the print is turned to the mech's
  facing in 40-degree steps.
- A destroyed mech slides on with its last step, explodes a little before it stops burning, then leaves a crater.

## How a BattleMech is drawn, and its debug status window (MC1-131)

- An enemy mech your side only holds on sensors shows as a blip sized by its weight: over 50 tons, over 35, or
  lighter. The blip animates at about 15 frames a second and plays the sensor sound each time it starts over.
- A sleeping mech of your own side is drawn only where the map is revealed, and then without its smoke or jets.
- A jumping mech is drawn 150 units "deeper", so it sorts over what it passes.
- The developers' mech status window prints garbage: its text formats don't
  match the numbers it hands them. The armor shows as the two halves of a floating-point number, the structure
  slot shows the most armor, and the "AMMO" and "RDY" readings belong to the next ammo type. Several of its words
  are read as text addresses, which crashes the original unless they happen to be 0.

## How a BattleMech fires (MC1-132)

- A mech's shots make no heat: firing never reads the weapon's heat.
- A pilot learns from shooting at clan units (alignment -1): each shot is worth the full "Skill Attempt" points
  and each hit the full "Skill Success" points; a shot at anyone else earns a tenth.
- An aimed shot from a moving mech never hits.
- Where a hit lands on a mech depends on the side it comes from and the kind of attack: each of four sides has its
  own odds for each of 11 locations.
- Hit locations 8 to 10 are past a mech's 8 body locations, so the effect of such a hit is aimed at a "hot spot"
  number read from whatever memory follows the mech's body list in the original.
- A shot whose effect can't be made (no effect object, or, for a shot another machine sent, 200 effects already in
  flight) still sets off a mine on the tile where it lands.

## How a BattleMech takes damage (MC1-133)

- A hit from straight in front or behind marks the mech hit from that side; a hit from within a degree of square on
  the side (between 90 and 91 degrees off the torso) marks neither.
- Two or more points of damage on the head wound the pilot.
- CASE keeps exploding ammunition from spreading: what's left of an internal blast goes out the location's rear
  armor instead of on into the next location.
- A head, arm or leg that rolls the worst critical (97 or more of 100) is blown off at once; a torso takes three
  critical hits instead.
- A center torso destroyed by its very first hit destroys the mech outright. Otherwise a lost center torso only
  disables the mech (it can be salvaged), unless the engine was knocked out less than 5 seconds before: then the
  mech is destroyed.
- A cockpit hit wounds the pilot by 6 (out of the fight) with no chance to eject; an exploding ammunition bin wounds
  the pilot by 2 and the pilot may eject.
- An ammunition explosion does at most 254 points.
- The disc's gyroscopes are whole at 1 point, so a gyroscope is either fine or destroyed: the "damaged gyroscope"
  penalty to piloting (30) never applies.
- The game's parts list has no jammer, so the jammer code never runs.
- An ejecting pilot's parachute flies off 1000 meters one way, 1000 the other and 300 up from the mech.

## Cluster sizes that can't be changed

`gamesys.fit` has `ClusterSizeSRM` and `ClusterSizeLRM` (the shipped file says 1 and 5). The game reads them and then
sets the two to 2 and 5 itself, right after each read, and nothing else writes them: changing the numbers in the file
changes nothing (`docs/movers.md`, "gamesys.fit's mover settings"). The same loader also reads `GroupMoveTrailLength`
twice, which changes nothing.

A mission part's object is not forgotten when the part is destroyed: the mission keeps the pointer to an object that has
been deleted. The game never looks at it again, since the part is marked destroyed. Making an elemental with a control
of the third kind and no commander (-1) crashes the original.

## How a computer-run unit decides (MC1-153)

- The AI's "brain" script runs every 2 seconds of game time. Its next run is counted from when it was due, not from
  when it ran, so a unit whose brain fell behind runs it every frame until it has caught up.
- Whenever its brain, combat or movement thinking is due, the unit works out, weapon by weapon, which are worth firing at its target: ready, with shots
  left, in range, inside the fire arc, and with a chance to hit that stays above 0 after the pilot's aggressiveness
  and the ammo left are counted (-10 below 20% ammo, -5 below 50%). An aggressive pilot (above 50) fires at worse
  odds; a cautious one holds fire sooner, and more so as ammo runs low. Being on an attack order makes any pilot more
  aggressive (halfway to 100).
- When the player gives an order to a unit busy with an alarm (under fire, a target killed), the unit takes the
  player's order but still counts itself as following the alarm.

## How a computer-run unit fights and moves (MC1-193)

- A unit's "fight" thinking runs four times a second of game time (by default). It fires every weapon judged worth
  firing that moment. It says once when one of its ammo types has run out.
- Without an attack order, a unit lets go of a target that has moved out of its attack radius. It won't keep shooting
  a destroyed target, nor a disabled one unless it was told to finish it off.
- Under the "fire only what never runs dry" attack type, only weapons with endless shots fire; when the unit has no
  working weapon of that kind, it reports it can't fire, drops the target and gives up the order.
- Its "move" thinking runs every 5 seconds (by default). A unit chasing a target moves when the target is more than
  about two tiles' slack outside the range it fights at, or closer than that much inside it. Inside that band it
  stays put while it has a shot; with every weapon ready and still no shot it moves to find one, but it waits when
  its weapons are only unlocked or too hot. A ram order heads straight at the target. A withdrawal heads about
  1000 m away.
- A unit told to follow another only sets off again after the other has moved more than 50 from where it was.
- A unit stuck on a move order for 30 seconds gives the order up and says so. A unit waiting for another to pass
  re-plans its path three times in four every 1.5 seconds, and always when it stands on a bridge that has been blown.
- Elementals that can't jump stop and forget their path when it would take them through a closed gate within the
  next two steps.

## The game's rules file (MC1-186)

- No mech is ever a heavy mech. The rules file gives light up to 35 tons, medium up to 55 and heavy up to 75, but the
  game reads the heavy limit in place of the medium one, so every mech from 35 up to 75 tons counts as medium and
  every mech of 75 tons or more as assault. The weight class sets how a pilot's rank changes the odds of hitting
  in the mech they drive, and the class a kill counts as (and the skill it earns).
- In a single-player game the difficulty changes the damage of every shot from the player's side and from the
  computer's mechs, vehicles, elementals and turrets: on easy the player's shots do 125% and the enemy's 50%; on hard
  the player's 100% and the enemy's 110%. Normal leaves them be.
- Each of those shots' damage is then cut down to a quarter point (10.3 becomes 10.25) and kept between 0 and 255.
- The mech salvage chance comes from the difficulty too: 50% on easy, 40% on hard, and the rules file's 40% on normal.

## A mission's file (MC1-195)

- The enemy's commander is given 999 of every artillery strike, sensor probe and camera drone in a single-player
  mission; the player gets the counts the mission's file names. In a network game neither side is given any here.
- On Desperate Measures' planet (Garrote) the route planner's costs for map overlay kinds 1 to 15 (of 75) are
  cleared for every weight class, so units plan their routes as if crossing them cost nothing extra.
- A mission's file can leave out its planet, its strike counts and its single-step setting without any warning; the
  game even skips the warning when the planet block is there but its setting isn't.

## A mission's script and pilots (MC1-197)

- The chance of capturing an enemy pilot is set per mission (0 to 4; anything past 4 counts as 2). Most of the
  disc's missions (65 of 71 that set it) set it to 0.
- Ten multiplayer maps (Achilles, Bakwoods, caldera and others) name a picture of the map to show as already
  explored, but no such picture is on the disc, so the game never shows one.
- Five missions on the disc can't be loaded by the game itself: three left over from a trade-show demo (e3_0101,
  e3_0203, mise303), mis0801 and the multiplayer map mp0304. Their scripts need files that aren't loaded or aren't on
  the disc, and the game stops with a script error.
- A pilot that a mission's file lists without a brain or a profile takes the one of the pilot listed before.
- Two vehicles were meant to carry pilots: the HBAPC (4 seats) and the Light Transport (2). Their files write the
  seat count in a form the game doesn't read, so every vehicle has no seats, and no mission on the disc puts a
  pilot aboard one anyway.
- Only two missions have a train (mis0205 and mis0401), and a train must start on a diagonal (45, -45, 135 or -135
  degrees) or the game stops. Its starting speed is its engine's, cut to the train's top speed.
- Elementals can ride in an Elemental Carrier from the start of a mission, but only the test mission testmis1 sets
  one up, and that mission doesn't load in the game. Nor does e3_0101a, a trade-show demo mission: two of its units
  are object types that aren't on the disc.

## A mission's objectives and lances (MC1-199)

- A mission can have nine objectives, though the mission files' own notes say eight. More than nine is reported as an error.
- A unit in a lance gets a number from its commander, lance and place in the lance, and the first unit named in a
  lance leads it; the commander's side is the leader's.
- A lance with no list of units in the mission file gets the units of the lance read before it, so those units
  end up in two lances.

## Between the missions (MC1-187)

- How a mission ended is a number: above 3 is a win, below 3 a loss, and exactly 3 is neither. A campaign treats
  "neither" as a loss: the same mission comes up again.
- A single mission loaded from its own save (a .sol file) behaves differently: won, it goes to the logistics
  screens; lost, the campaign starts over from its first mission (start1) and the opening movie.
- Winning the campaign's last mission ends the game with the closing movie; in the demo it goes to the features
  screen instead.
- The game times how long you spend in logistics before each mission, but only the hours, minutes and seconds count:
  a whole day spent there counts as nothing.
- The game saves whether the main view was zoomed, whether the tactical map was hidden and whether the palette was
  showing (windows.fit), but only the palette is put back at the next mission.

## The unit buttons and orders (MC1-214)

- A lance button can be clicked into the selection for all four lances, but an order only reaches three of them:
  the list the order goes to holds 12 single units and 3 lances, and turns a fourth lance away.
- A unit button's damage picture colors each part by the armor left on it, in four steps: 76% or more, 51%, 26%,
  and below that; a destroyed part has a color of its own. For a mech's three torso parts the worse of the front and
  the back armor counts.
- The buttons redraw their damage at most twice a second.
- A pilot's picture on the button changes once at 6 wounds, and once more for three of the pilot's states.
- Orders given to several chosen units (attacks among them) number the units by how far each stands from the goal,
  the nearest first, and the number goes with each unit's order.

## The mouse and the cursor (MC1-215)

- Pointing at one of your units on the map lights up its button on the control bar.
- The name tag's color tells whose a unit is: one color for yours, another (on a colored background) for allied
  or captured units, a third for enemies. Enemies known only on sensors get no tag.
- With a repair bay under the mouse and one damaged unit chosen, the cursor offers "get fixed" only for a mech at a
  mech bay or a vehicle at a vehicle bay, and only within 100 of it.
- The jump cursor checks every chosen unit's jump range from where it will be after its queued orders; a whole
  lance chosen is always checked from its queue's end. A unit with 15 or more queued orders can't be given a jump.
- The move cursor's arrow points from the middle of your chosen units toward the mouse, in 32 directions.
- An unused cheat, "Test3", is left in the game: it would swap every weapon of each unit on the bar for one kind
  (with 333 shots of its ammo for units that carry ammo, an ammo-free weapon for the others). Nothing calls it.
- The logistics screens' cheat codes have an eighth effect that no code can reach: it would give a pilot called
  "rooster" (or named Scott) the best skills, full health and a top rank. The game checks the keys typed against only
  seven codes, so this one never fires (0x6ffdc3; `recheck.tsv`, MC1-439).
- A "mission jump" in the logistics cheat code (typing a number to start a later mission) can't be used either: it waits
  on a flag the game never sets (0x808654).

## Keys and clicks (MC1-216)

- Dragging a box on the map chooses every unit of yours whose middle on the screen is inside it; holding shift adds
  them to the units already chosen.
- In jump mode the jump is given the moment the mouse button goes down, not when it comes back up, and it goes
  into each chosen unit's order queue.
- The zoom keys play their sound and flip the map's zoom button even when the zoom itself doesn't change: while
  paused, in a network game, or with the game's only45Pixel setting on.
- Clicking a disabled enemy with none of your units chosen marks it and shows it on the tactical map; with units
  chosen, they move to it.
- Clicking one of your units with a lance order makes a lance of all your chosen units, led by the one clicked.

## The Game System window (MC1-191)

With `[DebugGameSystem]` in `system.cfg`, `userInit` adds a `Game System` window (`GameSystemWindow`) to the screen's
children and `userDestroy` never takes it off: when `aSystem::stop` destroys the screen, `aObject::destroy` asserts
"Number of Children NOT Zero" (twice: the destroy and the delete). The ABL debugger window doesn't: `userDestroy`
destroys and deletes it. Kept as the original (a debug-only path); `mcg_starts_with_the_game_system_window` expects it.

## What a won mission carries to the next (MC1-229)

When a mission ends the game writes the next mission's starting force from what stood at the end:

- Your pilots and your mechs on this machine are carried. A pilot or mech marked `NotMineYet` is carried only
  when the mission was won (a result of 4 or more).
- A mech left standing for salvage joins the force as a mech of yours (it is marked won as it is written; the
  profile says it was salvaged, not assigned) whatever the result.
- The components the salvage holds are counted for each of the 50 weapons and equipment the game knows, so the
  next mission's purchase screen can offer them. A vehicle's profile writer is in the game and nothing calls it:
  vehicles are never carried (the file says 0 vehicles).

- In the logistics text boxes, backspace after the box's buffer was made smaller (`initBuffer` keeps the old length) writes past the new buffer, over the next block in the logistics heap; the port stops at the buffer's size. A backspace with the caret at the start reads the byte before the buffer (the heap's block header): kept, it stays in the heap. Dragging the scroll tab of a logistics text box uses the field at +0x4c8, which the original's drag handler takes for the tab (it is the second highlighted line there).

- In the purchase dialog (buying mechs, pilots, components and vehicles), the arrows move the amount only for the types 0, 2, 4, 5 and 6; for 1, 3 and 7 they do nothing. Holding an arrow repeats every fifth of a second. The amount stops at the unit's limit and at what the resource points pay for; the arrow's click sound is a different one (0x33) when it cannot move.
- The refit dialog's list of items is drawn once: after it, setting the text again is what makes it draw again.

- In the load and save lists the games are sorted by their names exactly as typed (capital letters first: "Zulu" comes before "alpha"). The list is rebuilt when the screen is shown, and the game you had selected stays selected under its name.
- On the save screen the first line is "<empty>" (a new save game) whenever a mission is under way; every other line is a save with the mission it was made in.
- Which master mission file a save's mission is read from depends on the planet the save was made on; a save made before the planet was written (no planet in it) is read from the first file.

- On the logistics chat strip (and anywhere the game prints text through `%c`), a centered line that is wider than the
  area is cut where it stops fitting, and the letter it was cut at is printed twice, at the start of the next line.

- Reordering the mechs on the logistics screens can scramble the lists when two mechs that move are next to each other
  (one deployed beside another, or two that come back together): the second is taken out as if it followed the first.
- A vehicle's body picture leaks a little memory each time it is drawn for a location the vehicle has no armor for.

- On the mech lab, when an item of the kind that goes in the legs is added to a mech, it fills every free space of the leg it picks, not one.
- Putting the pilots in order on the mech lab can lose a pilot from the list when the pilots are not already in rank order
  and none is assigned: one is swapped with a pilot that is not the next, and the ones between drop out.
- A vehicle bought at the lab always gets its repair, inventory and briefing screens, whatever the caller asked.
- When the force is written for the next mission, as many temporary profile files as there are assigned pilots, mechs and
  vehicles (the last numbers) are left behind in the temp folder: only the first (vehicles + mechs + pilots) are deleted.
- A mech whose pilot number is -8 is written with -1 once it is yours; one still to be won keeps -8.
- On the briefing, a mech cannot be dragged out of the pile when one of its eight locations has a part byte of zero (a
  dialog says so), nor when its first item of the fourth kind has been hit.
- The briefing's pilot health bar shows only when the pilot's health is below 6, and runs three pixels per point.
- On the briefing, the Ctrl+Alt+= cheat that should give 1000 resource points never works: the game compares the key with the wrong number.
- On the briefing's launch button, a force of 0x33 or more mechs and vehicles gets a dialog asking to sell back the extra ones
  instead of starting the mission.

## Moving between the logistics screens (MC1-240)

- In a multiplayer game, going to the mech lab's purchase page while the chat is quiet stops the purchase page's lobby timer
  but clears the mech lab's flag, not the purchase page's: the purchase page still thinks its timer runs.
- Leaving a multiplayer game for the main screen stops the lobby timers of the purchase and mech lab pages without clearing
  their flags.
- A mission file that gives a drop zone more than four slots turns on the slots of the next zone too (the slot numbers run on
  from zone to zone, four to a zone).
- A mission file that cannot be opened is skipped quietly: the old briefing text and map name stay, and the file's reader is
  never freed.
- The slide between two logistics screens runs for a quarter second by the clock, drawing as many frames as the machine
  manages; the new page moves in at 1708 pixels a second.

## Loading a campaign (MC1-241)

- The counts in a campaign file (warriors, mechs, vehicles, components, and the assigned ones) are read as unsigned numbers; a
  count written with a sign is not found and stops the load.
- The assigned warriors, mechs and vehicles are numbered on from whatever number the loop before them ended on. A campaign
  file without a block of mechs, or of vehicles, numbers its assigned ones from a leftover value and may not find them.
- A previous mission's results are read only when the campaign file names no mission number, and they are stored in the
  save's `.pkk` under the scenario's name, not the campaign's.
- A pilot lost in the last mission is taken off the roster and then marked as such in the purchase list by the freed record's
  description index; it works in the original only because freed memory is left as it was.
- With no player on the home team of a multiplayer game the resource points are the whole number, not a share.

## The mech lab's vehicle and component blocks (MC1-249)

- Five components cannot be put on a 'Mech in the lab: the ones with ids 15, 37, 38, 42 and 43 (a sixth, 242, is in the table
  but never checked). The three chassis with name index 5, 0xe and 0x10 are not held to it. A part like that is shown dimmed
  and cannot be picked up.
- The lab holds at most 16 'Mechs and vehicles together: the 17th vehicle dropped on the pane brings up the full-lab message
  and goes back. A right-click drop is tested against 'less than 16' and a left-click drop against 'more than 15': the same limit.
- Putting a part on a 'Mech is checked against the 'Mech's free tonnage with 'at most': a part exactly as heavy as the free
  tonnage still fits. A two-part weapon (forms 8 and 9) weighs both parts, and both are added.
- A vehicle dropped on the lab takes the second number of every deployed slot up by one; a 'Mech takes the first.
- A 'Mech's repair block takes its engine from the first part in the 'Mech's list whose type is 4; the "hurt" test for the refit
  button looks at that part's first mark. Refitting skips a hurt part's mark check on the item after it: when the last copy of a
  part is taken off, the next part is walked from its first mark without checking it is a weapon or ammunition type.
- The damage diagram shades each of a 'Mech's eight armor and eight structure locations by the share left: over 75 percent,
  over 50, over 25, any, none. The battle value bar tops out at 18010 and the pilot's skill adds to or takes from it in the same scale.
- Armor and structure are repaired one point at a time on whichever part has the lowest share left, so a repair of many points
  evens the parts out; the head counts for less (as if it had 20 percent less left), the arms for 40 percent less and the legs
  for 30 percent less, so they are mended first. A first part that is missing points is topped up before the rest.
- A weapon is listed by its long range: under 76 is small, under 151 medium, anything farther long. A weapon with two parts counts
  both. A part picked up in the lab leaves the mech's list and its weight at once, and goes back if it is dropped again.
- Picking up a two-part weapon (the gun and its ammunition) in the mech lab takes both off the mech; if the mech has no copy of the
  ammunition the take-off still happens and its count goes below zero, which later corrupts the lab's weapon lists in the original.
  A gun and its ammunition are added to a mech together, so a mech in play should always have both.
- The refit button names every hurt part the shop is out of in one dialog; the parts the shop does have are refitted
  from its stock at once, one copy each, whether or not the dialog follows.
- The purchase screen warns you as your force fills: from 40 units (mechs and vehicles together) every purchase tells you how many
  of the 50 you have, and at 50 it says you are full. Buying a mech or vehicle while at 50 is refused.
- A part's info line in the purchase screen reads "0.0 m" for most parts that are not weapons, in the
  original too.

## Sending a mission to a player who lacks it (MC1-274)

- The network code can announce a file to the other players and write it on their side as its pieces arrive, and the
  game announces a mission this way when a joining player lacks it. But the part that cuts the file into pieces and
  sends them (`UpdateFilesToSend`) is never called anywhere in the game, so the announced file is never sent: the
  joiner gets an empty file and nothing more.
- Messages that must arrive are resent after 1.5 seconds, then 3, then 4.5 and so on. A player who falls 127 such
  messages behind is dropped from the game, so on a link losing about one packet in ten a busy game can drop a player.

## Games started from a lobby (MC1-272)

- MechCommander could be launched by a DirectPlay lobby (a matchmaking program such as the Zone). When it was, the
  host numbered the players 6, 7, 8 and on instead of 0 to 5: the count that should have started at 0 was left at 6
  by the loop before it. The list of player ids it sent everyone was left all zeroes, apart from one byte that wrote
  over the "which one is you" slot, and the rest was written past the end of the message. The rebuild is never
  launched by a lobby, so this path only runs in its tests.
- The game could also list modems, dial a phone number, use a serial cable or IPX (Novell's network), turn off a
  modem's caller id while hosting (and back on after), and switch Windows' automatic dial-up off. All of it is kept;
  the rebuild answers that none of these is there, and TCP/IP always is.
- A small "connect" dialog (pick a connection, host or join) is in the code but nothing opens it.

## The messages before a multiplayer mission (MC1-276)

- When the host asks whether everyone has a mission file, each player answers with the file's "checksum", which is
  just the file's first four bytes read as a number. Two different missions that start with the same four bytes pass
  the check.
- A chat line longer than about 250 characters (with the sender's name) overflowed the buffer the game builds the
  debugger's copy of it in. That copy is only printed when the ABL debugger is running.
- The code has a "check-in receipt" message, a "send this file" call and a player update for the server, but the game
  never sends any of them. There is also a network test loop that sends two test messages every 50 ms until Escape is
  pressed; it is only reached from a debug start-up path.

## Orders and unit states in a multiplayer mission (MC1-277)

- In a multiplayer game every order goes to the host, which carries it out for everyone. The order carries a "sort"
  flag (line the units up by distance to the goal), but the host checks a different bit from the one the sender sets:
  the bit it checks is the one that says the fourth unit group is part of the order. So on the host, orders are sorted
  only when the fourth group is among the units ordered, whatever the player asked.
- The host sends every unit's movement and state every third of a second (a fifth over a modem or cable), and the
  turrets' targets every second, without asking for them to arrive; a machine ignores one older than the newest it
  has. `prefs.cfg`'s Multiplayer block can set these times, up to 5 seconds.
- Each turret's target goes out as one byte. For a unit it is the unit's place on the roster; for anything else
  (a building, say) it is a number made from the target's part id, which the other machines read as a roster place
  too. So on the other machines a turret shooting at something that isn't a unit can show as aiming at some other
  unit or turret, or at nothing.

## Units of a seventh commander in a multiplayer game (MC1-282)

- The multiplayer code keeps a list of 12 units for each of six players, and the list of every turret right after
  them. A mission part that belongs to a commander numbered 6 or more (in a network game) is put into the turret list
  instead, in its first empty place among the first 60, after the turrets already there. A turret added later goes in
  at the turrets' count and writes over it; until then the turrets' updates would treat that unit as a turret if the
  count reached its place. Whether any multiplayer map has such a commander is not checked.

## Hits and the world's changes in a multiplayer mission (MC1-278)

- The host sends the other machines every hit, and the world's changes (mines laid or set off, buildings and trees
  set burning, artillery strikes, mission script messages, kills), each packed into 32 bits, every update. Two of the
  packings are too small for what they carry: a mine's team gets one bit (teams 0 to 2), and a fire's burning time six
  bits (up to 63 seconds, though up to 255 are allowed). The host checks each packing as it adds it, and a mismatch
  stops the game with "WorldState Chunks don't match". Whether any mission lays a team 2 mine or burns something that
  long in a network game is not checked.
- All the world's changes since the last update go in one message whose count is a single byte. More than 125 make the
  message too long (an assert, with the counts of each kind); more than 255 and the other machines read the count
  less 256, losing the rest.
- A refit sent to the other machines can't say "ammunition only" (that is a damage of -6, which the packing can't
  hold: docs/multiplayer-port.md, N11), so on the other machines every refit is a full one. What the host does for its own units is not checked here.
- A kill counts on the killer's pilot on every machine, and the pilot radios it only on the machines whose home team
  is the pilot's.

## Setting up a multiplayer mission's forces (MC1-284)

- The lists of mech, pilot and vehicle names a network game offers (`netmechs.rsp`, `netwars.rsp`, `netvhcls.rsp` in
  the profiles folder) each lose their last line: the game stops reading when the file has ended after a line, and
  drops the line it just read.
- The drop slots are shared out by players: each player on a team gets 12 divided by the team's players (six players
  get two each, five get two with two slots left over, four three each). A team's paint schemes follow the same split
  (the first player's slots the first color). On the second team the colors start at the fourth: with five or six
  players on it, the last ones' units read past the six colors, getting color 0 (the sixth and seventh) or the
  player's resource points as their paint scheme number. Whether any color past six draws differently is not checked.
- The second team's mech lists start at the first team's fourth place, so with four or more players on the first team
  theirs are written over; with four or more on the second, its mech lists run on into the first team's vehicle lists.
  The first team's third player's lists are never freed when the network game ends.
- Every vehicle in a network mission gets a new crew (`PCREWB`, `pbrain`) of its own; a mech keeps its own pilot.

## Units, chat and players coming and going in a network game's logistics (MC1-285)

- When a player deploys a mech the game can't file under that player (no list of theirs), it writes `nomechlist.log`
  (the player, their id and the owners of the six mech lists) and asks for the file to be saved: a leftover debugging
  aid from the network tests.
- A teammate's deployed unit shows on your briefing screen in its slot, and the team's tonnage is counted again; when
  they take it back, the slot is drawn empty again. The other team's units are kept out of sight.
- A chat line arriving in logistics plays the chat sound and starts the current screen's chat timer (the briefing, the
  purchase or the mech lab screen), except on the briefing screen in its second state, where the line appears silently.
- When a player leaves, a dialog names them and closes itself after five seconds. If a dialog whose OK leaves the game
  is already up, the lost player's waits until that one is closed (its OK still leaves).
- The players' lights in the session screen: a waiting player's light has a mark over it; once the first player is
  ready, the ready players' lights blink green twice a second. With six players, a status sent for someone not among
  them (a player who has left) is written over the lights' width, so the ready lights then blink in the wrong places;
  with a status of 0 the width is 0, and pointing at the lights crashes the original (a division by zero; the rebuild
  ignores it).
- Elementals bounce off what they walk into: running into a building or a tree turns an elemental aside (a big
  building by 135 degrees, a small one by 45), and a building costs it a tenth of the building's tonnage in damage.
  A mech or vehicle that rams an enemy elemental (a ram order) turns it 90 degrees and does 5 damage; otherwise only a
  building's marines (elementals that can't jump) are hurt by a mech or vehicle walking into them. Until the rebuild
  ported this (MC1-343), nothing happened when its elementals met another object.
- Mechs bump: two mechs of different sides that walk into each other do nothing unless one is ramming the other or
  one has just jumped (or landed within half a second). A ram turns both 90 degrees, and each takes a tenth of the
  other's tonnage in damage. A mech that lands on another (friend or foe) hurts both, each by a tenth of the
  landed-on mech's tonnage (a hundredth between friends), with an explosion: landing a light mech on a heavy one hurts
  the light one as much as the heavy one. A mech that walks into a building takes, and deals it, a tenth of the
  building's tonnage, and a slow one bounces off; a mech lighter than the rules' threshold walking through trees is
  turned aside, more the lighter it is. A mech that rams an enemy elemental takes the elemental's impact damage.
- Vehicles bump too. A vehicle and an enemy mech, vehicle or jump-capable elemental that meet do nothing unless one
  is ramming the other; then the vehicle takes a single point of damage, and if it can move it turns a quarter turn
  and steps aside. A vehicle that drives into a building turns 45 degrees (135 for a big one), steps aside and takes
  a hundredth of the building's tonnage plus half a point; a light vehicle in trees is turned aside, more the lighter
  it is. Until the rebuild ported this (MC1-352), vehicles drove through buildings, trees and each other untouched.
- A turret finds its targets through the collision system: its "extent" is its attack radius, so every unit that
  comes within range counts as bumping into it, and the turret takes the nearest live enemy mech, vehicle or
  elemental (or a building of class 0x1c) as its target, keeping its current one when that is nearer. Units of sides
  only one apart are left alone. Until the rebuild ported this (MC1-353), turrets never chose a target, so they never
  turned or fired.
- A mech's end is its type's work. When its center torso is destroyed on the hit that first reaches its structure,
  or within 5 seconds of losing its engine, the type marks it destroyed (not only shut down), destroys every body
  location, radios its pilot and cues the music and voice for a friendly or enemy loss. A mech ordered to withdraw
  that walks off the map is marked withdrawn (its pilot's status) and taken off the interface; the
  mission scripts count withdrawn units as fled ("NumWithdrawn", "isDeadOrFled"). Until the rebuild ported both
  (MC1-351), mechs passed through each other, buildings and trees untouched; a mech killed that way was only shut
  down (its engine, in the center torso, goes first), so it still counted as dead for the objectives; but a mech
  that withdrew off the map stayed "alive" forever. In mission 4-5, where the Clan's mechs withdraw once their path
  is done and the objective fails if any escape, an escape left the objective neither won nor lost.

## The last hit in a network battle (MC1-357)

In a two-player game the joining player's screen can end the battle a step behind the host's: the mech that lost has taken
a little less damage on the joiner's results screen (and may not yet show as disabled). Both players get the same result
(won or lost). This is how the original works. The host decides the battle is over and sends the result at once, but
sends the units' damage only every three-quarters of a second and their states a third of a second (what the game reads
from the player's `prefs.cfg`, `WorldStateUpdateFrequency`, `MoverUpdateFrequency`). The joiner stops playing the moment
the result arrives, so what the host would have sent next never reaches the screen.


## Drawing the battlefield changes the battle (MC1-415)

Drawing the battlefield does more than draw. Some drawing code also plays sounds, makes the craters and smoke of
laser hits, and moves units' flashes along. The game advances in steps of 1/30 of a second by the real
clock, and draws the battlefield between them. A slower PC fits fewer drawings between steps, so the same mission
with the same orders can play out a little differently on a slower PC than on a faster one. Nothing is wrong when
this happens: it is how the original works. (docs/sharp-terrain.md has the list.)

## A quarter-second hiccup now and then (MC1-387)

The original timed each frame with the PC's high-resolution counter, but added up the counter's two halves the wrong
way. Each time the counter's lower half rolled over during a frame, the game took that frame to have lasted many
minutes. It then capped it to its longest frame, a quarter of a second, and the battle jumped ahead by that much at
once. On the PCs of 1999 this happened once every 20 to 60 minutes. The rebuild times frames correctly, because
today's counters roll over far more often (every 7 minutes on Windows, every 4 seconds on a Mac) (docs/fixes.md, aSystem::run).

## Turrets fire thanks to memory nobody set

A turret checks one of its own settings before every shot, and no part of the game sets it that we found. What makes turrets fire at
all is that the game fills its object memory with 255s when a mission starts, so the unset value reads "yes". A
turret placed in memory another object had used earlier in the mission would read whatever that object left there.
The rebuild reads the same memory, so its turrets fire as they did in 1999 (docs/turrets.md).

## Elementals are worth nothing to the AI

Every unit has a combat value, and the pilots' scripts sort the enemies they can see by it when picking a target
(56 of their contact lists are sorted that way). An Elemental's sum includes four bytes of memory that nothing ever
sets. At a mission's start that memory holds the 255s the game fills it with, which as a number is "not a number",
and the whole sum comes out 0. So in 1999 every jumping Elemental counted as worth nothing in those lists, however
healthy and well armed. The rebuild reads the same memory, so its Elementals rate the same (docs/elementals.md).
