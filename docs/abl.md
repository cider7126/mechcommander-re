# ABL, the mission and AI scripts

ABL is the small Pascal-like language the game's missions and AI are written in: each mission has a script, each
warrior (every unit's pilot) a "brain", and two libraries hold shared functions. The game compiles every script it
needs when a mission loads, into a compact code its interpreter then runs. The compiler is MC1-49; running the
code (Ablexec's run half, Ablxexpr, Ablxstmt, Ablxstd) MC1-50, "Running a module" below.

The original's sources were `L:\mcx\abl\` (the exe's debug names): Ablscan (the scanner), Ablsymt (the symbol
tables), Abldecl (declarations), Ablexpr and Ablstmt (expressions and statements), Ablrtn (the interface and the
routines), Ablenv (modules and registries), Ablerr (errors), Ablexec (its compile half: the code buffer) and Ablstd
(the built-in functions' argument checks). Their ports are `src/abl/`, every function with its address.
MechCommander 2's source (2006) has a later ABL; it was a cross-check only, never copied.

## What the game does

`Mission::init`, for a mission:

1. `ABLi_init` with `system.cfg`'s sizes: a symbol table heap of 1,023,999 bytes, a stack heap of 511,999, a code
   heap of 307,199, a run-time stack of 20,479, a code buffer of 51,199, 200 modules and 1,000 static variables; no
   debug information, no debugger, no profile.
2. Each library in the mission file's `[ABLibraries]` (`Library0="orders"`, `Library1="miscfunc"` in 103 of
   the 108 missions) through `ABLi_loadLibrary`: `data\missions\<name>.abx`.
3. The mission's `[Script] ScenarioScript` (`data\missions\<name>.abl`) through `ABLi_preProcess`, and a module
   instance of it named "Scenario", with `step` (+0x3c) set to 1.
4. For each warrior (`[Warriors] NumWarriors`, `[WarriorN] Brain`), in `MechWarrior::setBrain` (0x006a2ec0):
   `data\missions\warriors\<brain>.abl` through `ABLi_preProcess` (a brain used by several warriors is compiled
   once; the later ones find it registered) and an instance named "Pilot <brain>".

Each instance is made the same way: `ABLModule::operator_new(0x48)` from `systemHeap`, the constructor written
out inline (id -1, an empty name, handle -1, no static data, +0x2c..+0x44 zero; `returnVal` left as the heap had
it), `init(handle)`, then `setName`. When the mission ends, `ABLi_close` frees everything.

## Memory

FIX (A). The compiler builds everything in three heaps of its own (`AblSymTableHeap`, `AblStackHeap`,
`AblCodeHeap`, the game's `UserHeap`s) and the module instances in `systemHeap`, and in the original links them
with pointers. The port keeps every record exactly as laid out (`src/abl/ablgen.h` has the layouts and offsets),
with each link a 32-bit address, and puts each heap at the address the original's had (`docs/heaps.md`), so a
compiled script's heaps are the same bytes in both. `ablAt` turns an address into memory; an address in none of
the heaps stops the program, where the original would read whatever was there. The static objects a heap points
to keep their original addresses: `DummyType` (the type of anything undefined, 0x007d6b28), and the two exit segments
below.

A type of 0 is read in the original at addresses 0..0x1b (a crash). That happens only after an error or with a
function of no type used as a value; here it reads as an empty type (`typNone`). The other places the original
reads or writes past its own memory are guarded the same way and listed in `docs/fixes.md`.

## Starting ABL

`ABLi_init` (0x00623f40) sets every ABL global to its start (the flags: assert and print off, the string
functions on, debug information on until a compile sets it, a loop limit of 100,001), makes the three heaps, the
code buffer (in the code heap), the static variables' size table and the run-time stack (in the stack heap), fills
the scanner's character table, enters the built-in types, constants and functions in the module level's symbol
table, and makes the module registry (`maxModules` entries) and the library registry (10). Asked for the debugger
(the game never is), it makes it ("The debugger" below).

## Reading the source

The scanner reads a line at a time into a 2,048-byte buffer (`sourceBuffer`), through the game's `File` (so loose
files and the FastFiles both work, `docs/fastfile.md`). At most six files are open at once (the script and its
includes) and 256 read in all; the end of a file is the character 0x7f. `//` comments run to the end of the line,
`/* */` to the closing `*/`. Names are lowercased (A to Z only, the VC6 runtime's `_strlwr` in the "C" locale) before they are looked up, so `Order1Status` and
`order1status` are one name, and so are `T` and `t`.

## Tokens

The reserved words are looked up by length (`reservedWordTable`, 0x0078c0f8). Some tokens have no word: "orders",
"of", "div", "endvar", "endcode", "elsif" and "return" scan as identifiers. `return` is a built-in function;
`elsif` ends a statement but nothing parses it, so it is always an error. A word, a '.' and another word are one
name ("orders.attack": a library's function), except after `endmodule` or `endlibrary`. Anything after the module's
closing '.' is error 66, whose message comes from the run-time table ("Value out of range"): the syntax messages
stop at 61 and the run-time ones follow them in memory.

## Numbers

Digits are added up as a float, one at a time (`value * 10 + digit`, rounded to a float each step); past 20 digits
they are only counted. An integer is that float through `_ftol`, which wraps past 2^31, so 99999999999 compiles as
some other integer; only 0x80000000 itself is "out of range". The exponent never parses: after the 'e' the code
looks at the 'e' itself again, so `1.5e3` is error 7, "Invalid exponent". A number at the very end of a file (no
newline after it) is error 7 too: the end-of-file character is read as an exponent. A fraction's digits scale by
`__CIpow(10.0, n)`, exact for 10^-1 to 10^-20 (the differential test checks each against the original's).

## Directives

`#` and a word, anywhere a token can be:

- `#include "file"` opens the file as named; `#include_ "file"` opens it beside the module's first source file
  (how the disc's scripts include `UBInit.abi`, `OConst.abi`, `MiscFunc.ABI`). A missing file is error 3; no
  string after it is error 60. The include's text takes the rest of the line's place: whatever followed the
  directive on its line is dropped.
- `#assert_on`, `#assert_off`, `#print_on`, `#print_off`, `#stringfuncs_on`, `#stringfuncs_off`: while one is off,
  a call to `assert`, `print` or `concat` is checked but leaves no code. `assert` and `print` start off (the game
  has no debugger) and `concat` on.
- Any other word is error 61.

## Symbol tables

Binary trees by name, one per scope, in a display of three levels: 0 the built-ins (and eternal variables), 1 the
module, 2 a function. A deeper scope is error 17 and ends the program. Each node (0x4c bytes) is
a name, its kind (constant, type, variable, value or `@` reference parameter, function), its type, and the kind's
details (a constant's value, a variable's offset, a function's parameters, locals, table and code). A name looked
up and not found is error 13, and is then entered as an undefined name of `DummyType`. A name entered into an empty
local table is lost to the caller's root. Removing a node with two children (never called) takes the left subtree's
leftmost node; the successor branch, whose test sits inside the "both children" one, is dead.

Numbers and strings in the code are entered in the module's table too, once per spelling (the text itself as the
name). A library's names are
reached as `library.name`; every module records the libraries it used (25 at most in the original, see
`docs/fixes.md`).

## Built-in functions

`initSymTable` enters 195 names, in the order they enter the tree: ABL's own (`return`, `print`, `concat`, `abs`,
`random`, `round`, `sqrt`, `trunc`, the module and loop functions, `fatal`, `assert`) and the game's (the unit, group,
order and mission functions the scripts call). 21 of them are orders (a fourth argument of 1 that isn't kept). Two
names share a key: `getpilotwounds` and `setpilotwounds` are both 0x94.

## Declarations

A module or function's declarations come in a fixed order: `const`, `type`, `var`, then (at the module level only)
the functions. A function inside a function is error 45.

- A constant is a number (with a sign, which wraps: the negated minimum stays the minimum), another constant's name,
  or a string: one character is a char, longer an array of chars (element count one more, for the 0).
- Types are `integer`, `real`, `char`, `boolean`, a type's name, a type with dimensions (`real[2,3]`), or an
  enumeration (`(red, green, blue)`). A dimension is an integer or an integer constant's name. A number, string or
  sign where a type should be ends the program (`_exit(666)`).
- A variable is plain (the next slot of the routine's stack frame, which starts at 4 after the frame's header),
  `static` (one of the module's static variables, kept between runs), or `eternal` (a slot from the bottom of the
  run-time stack, shared by every module in the session: in the game, by the mission's script and all its
  brains). More than 1,000 static variables is error 56.

## Expressions

Pascal's precedence: `not` first, then `*`, `/`, `div`, `mod`, `and`, then signs and `+`, `-`, `or`, then the
comparisons. The types:

- `*`, `/`, `+`, `-`: two integers give an integer, either a real a real, anything else error 16. So `7 / 2` is 3.
- `and`, `or`, `div`, `mod`: both of one type, any type, else error 16. `and` binds as `*`, `or` as `+`, so
  `a or b and c` is `a or (b and c)` and `x == 1 and y == 2` needs its parentheses.
- `not` checks nothing: `not 3` is an integer.
- Assignment takes the same type, an integer into a real, or a string into one at least as long; else error 31.
  A one-character string is a char, so `s = "a"` into a `char[10]` is error 31.
- A variable followed by `(` is error 15; followed by `.` (a record field: ABL has no records) it ends the program.
- A value parameter takes any expression its type takes; an `@` parameter takes only a variable, of its type
  exactly (else error 41; a variable followed by more of an expression is error 15). Too many or too few arguments
  is error 42.

## Statements

`x = e;`, a call, `if ... then ... [else ...] endif`, `while ... do ... endwhile`, `repeat ... until (...)`,
`for i = a to b do ... endfor`, and `switch (e) case a, b: ... endcase; ... endswitch`. A `for` takes an integer or
enumeration variable (a real is error 16, anything but a variable error 34). A case label is a number, a
constant's name or a string of the switch's type; a real or string constant's name gives no error of its own, then
error 16 as not the switch's type. Each statement is followed by any number of `;`.

Whenever Fatal ends the compile at the first error (always, in the game), some messages can't be reached: a missing
`endmodule`, `endlibrary` or `endfunction` is found as the end of the file (error 4) or as an unexpected token (15)
first, and a statement with no `;` as an unexpected token.

## Standard routines

Ablstd: 188 functions, one per built-in (`stdAbs`, `hbGetId`, ...), each parsing its own arguments, checking each
type, and giving its result's type, then `standardRoutineCall` switching on the built-in's key. They are written
out one by one in the original, with no shared helper, and the port keeps them so (generated from the decompile).
A few differ from the rest: `openfire`, `startvehiclescan`, `getmoveorder`, `getattackorder` and `objwithdraw`
take no arguments and give error 42 on anything before the `;`; `ordermovetocontact` reports a missing `)` as a
missing comma (55); `return` checks its argument against the current function's type.

## The compiled code

The parser writes the code into one buffer (`codeBuffer`) as it goes ("crunching"): each token as a byte, a name
as its node's 4-byte address, a number or string as its literal's node. A statement marker (the byte 'C') goes in
before each statement's first token, and with debug information the file number and line after it. An address
marker ('D') holds 4 bytes for a jump (an `if`'s else, a loop's end), later replaced with the offset to where it
lands. A `switch` ends in a table of its labels' values and branches' offsets. At a routine's end
`createCodeSegment` copies the buffer to a segment of its own in the code heap. Within 100 bytes of the buffer's
end the code is too big: error 18, and the program ends. The two segments a `return` jumps to
(`ExitRoutineCodeSegment`, `ExitOrderCodeSegment`, two tokens each: 0x27, then 0x0e) are static objects at their original addresses, like `DummyType`.

## Compiling a module

`ABLi_preProcess` (0x00624390): if the file's name (lowercased in place) is registered already, its index is
returned and nothing is compiled. Otherwise it opens the file (a failure is returned: -1 no name, -2 six files
open, -3 too many files read or not there), parses `module name;` (or `library name;`), the declarations, `code`,
the statements to `endmodule`, and the `.`, makes the code segment, and registers the module: its file name, its
node, its source files' names, the libraries it used, and its static variables' sizes. `ABLi_loadLibrary`
compiles a library the same way and makes its one instance; a library compiled before gives -1.

## Modules

The registry (`ModuleRegistry`, 0x28 bytes an entry) holds every compiled module; `ModuleInstanceRegistry` the
instances. An instance (`ABLModule`, 0x48 bytes in `systemHeap`) has its number, a name of up to 25 characters,
its module's index, and its static variables (a word each; an array's word points to its memory, made in the
stack heap when the instance is made). `findFunction` finds a name in the module's table as given, then in each
library's lowercased; `findSymbol` (the debugger's and the static setters') lowercases it first, in place.
`setStaticInteger`, `setStaticReal` and their array forms set a static variable from outside (a brain's
parameters): 1 for no such name, 2 for the wrong type, 3 for not static; an array's count is trusted.

## Closing

`ABLi_close` (0x00624ab0) destroys the registries, then the code buffer, the stack and the three heaps whole.
`destroyModuleRegistry` frees the source files' names along a diagonal: entry k's name k, for k = 0, 1, ... while
entry k has more than k files. The rest are never freed one by one; they go with the stack heap.

## Errors

Every error is a Fatal: "SYNTAX ERROR <file> [line n] - (type n) <message>", which in the game stops it. The
numbers are the table in `src/abl/ablerr.cpp`. If a Fatal were ignored (only a test does that), the second error
says "Way too many syntax errors" and ends ABL.

## Running a module

MC1-50 ports the run side: Ablexec's run half (the stack and the code stream), Ablxexpr (expressions), Ablxstmt
(statements and calls) and Ablxstd's dispatcher with the 31 built-ins that need none of the game's objects. The
130 game built-ins (units, groups, orders, the map) are in `src/abl/ablxgame.cpp`, in three stories (below, "The
game's built-ins"), all ported with MC1-67; a null entry in `ablGameRoutines` (only a test sets one) stops with a
Fatal if a script reaches it. The debugger's calls are wired where the original makes them ("The debugger"
below); with none, as in the game, they are skipped.

The game runs its modules each frame: `Scenario::run` executes the mission's script, `MechWarrior::runBrain` each
pilot's brain, and `checkAlarms` finds a brain's handler for an alarm (`findFunction` with the alarm's name, one of
17 at 0x007931e8) and runs it as a child (the second `ABLModule::execute`).

`ABLModule::execute(params)` (0x006224d0): the module becomes the current one (its static data, its file number
-1), the run-time stack starts above the eternal variables, and a frame header goes on (a return value of 0, then
three addresses). The parameters go on next (below), then the module's `init` function the first time
(`initCalled`, +0x24), then the module's code, from its first statement to its end. The result is the module's
return value (also kept in `returnVal`, +0x28). The child form (0x006226f0) does the same for one function, with
its own parameters.

A parameter list (`ABLi_createParamList`, 12 bytes a parameter in the stack heap: its type byte, an integer, a
real) is pushed parameter by parameter against the routine's formal list: an integer parameter given a real stops
it (the execute returns at once); a real one takes either; a reference parameter gets the address of the list's
integer or real. An array value parameter is copied from what the stack's top points to, which the original
crashes on: guarded, FIX (A) (`docs/fixes.md`). The game passes none.

## The interpreter

The code stream is read a token at a time (`getCodeToken`, 0x00623310, a byte into `codeToken`); a name's node,
a statement's line and a jump's offset are read after their tokens as 4-byte words. Every value on the run-time
stack is a 4-byte word (an integer, a real's bits, a boolean 0 or 1, a char in its low byte, an address).

The stack: each push checks for 0xa000 bytes, but the game's stack is `system.cfg`'s 20,479 bytes (20,476 used), so
a deeper stack runs on into what the heap holds after it. Past 0xa000 a push is runtime error 0, after writing its
item. MC1-395 measured where the stack sits in the test's heaps (`system.cfg`'s sizes): 0x20577048 in a stack heap
that ends at 0x2057d000, so 0xa000 bytes on is past the heap's end. The port stops at the first write past the heap
("address ... is in none of its heaps", an abort); what the original does there was not run (a differential case
can't compare it: the run ends at the port's abort).

Expressions work on the stack's top two items as the compiler typed them:

- Integer `/` by 0 gives 0, as `mod` by 0 does (the interpreter's `div` too, which no script reaches: `div` scans
  as a name); a real divided by 0 (or by NaN) gives 0, not infinity. A real operation that makes a NaN makes the
  x87's: infinity minus infinity is the "indefinite" (0xffc00000), a NaN operand comes back quieted
  (`src/crt/x87.h`).
  `INT_MIN / -1` traps the original's processor: here it wraps, FIX (A).
- Reals compare as the x87 compares them: with a NaN, `<`, `<=` and `==` are true, `>`, `>=` and `<>` false.
  Chars compare as unsigned bytes. A comparison whose left side is a string (an array of chars) is always true.
- `not` is `1 - x` (so `not 3` is -2); `and` and `or` give 1 or 0 by whether the words are 0.

Statements: an `if` runs its `then` only when the condition is exactly 1. A `for` counts up (its interpreter would
count down for a token other than `to`, but the compiler takes only `to`). Its control is an integer or an enum; an
enum's is read and written as its low byte only (the upper three are always 0, so it changes nothing). `for`, `while` and `repeat` stop with
runtime error 1 ("Infinite Loop") on the pass that reaches the loop limit (`setmaxloops(n)` allows n passes;
`ABLi_init` sets 100,001, for every module after). A `switch` searches its table of labels and jumps; no match runs
nothing. A function call builds a frame (its return value, the caller's frame, the static link, the return address),
pushes the arguments, runs the function's code and pops the frame. An orders block runs to its end token. With a
profile log (`ABLi_init`'s flag, never set in the game) a call longer than 5 ms (`ProfileLogFunctionTimeLimit`,
0x0078b1a8) is written to it.

## Built-ins at run time

`execStandardRoutineCall` (0x00636900) switches on the built-in's key. Most of ABL's own read their arguments as
the compiler checked them:

- `return(x)` stores the value in the function's frame (an integer converted for a real function) and jumps to
  the routine's end. An array is copied whole into the frame's one-word return slot, over the frame's header
  (the caller's frame and code addresses), so the function returns to garbage: the original crashes, and the port
  stops at the first address outside ABL's memory.
- `concat(s, x)` appends an integer, a char, a real (to four places, as VC6's printf writes it: infinity is
  "1.#INF", the indefinite NaN "-1.#IND", another NaN "1.#QNAN" cut and rounded as digits) or a string to `s`'s
  memory, unchecked (it runs on over what follows in the heap, as in the original); it gives 0.
- `abs` and `round` take only reals (the compiler's check); their interpreters also handle an integer (`abs` keeping
  the lowest as itself, `round` reading its bits as a real), which no script can reach. `abs` flips the sign of a
  real below 0 or a NaN; `round` rounds halves away from 0. `trunc` changes only a real. `sqrt` of a negative number
  or a NaN is runtime error 6. `random(n)` is the C runtime's `rand() % n`.
- `fatal(code, message)` stops the game with the message; `assert(condition, code, message)` with "ABL ASSERT:
  [code] message" when the condition is 0 (both compiled only after `#assert_on`, `print` after `#print_on`, or
  with the debugger). With the debugger each reports to it first and stops there ("The debugger" below).
- `print(x)` writes an integer, a char, a real (to four places, VC6's text as `concat`'s) or a string: to the
  debugger with its module, file and line, or, with none (the game's case), as a line in the tactical map's chat
  window (`aChatWindow::processChatString`, through `ablGameState.chatPrint`). It is a case of the dispatcher's
  own, not a game built-in.
- `getmodulename` and `setmodulename` are compiled but have no case in the dispatcher: a script that calls one
  stops the game ("Undefined ABL RoutineKey"). Their functions are ported, never called.
- `selectunit` has no case in the compiler's built-in calls, so it compiles with no arguments and no type; its
  interpreter reads one argument anyway, from the code that follows. `playwavefile` compiles with two arguments
  (an integer and a real) and its interpreter reads one: the real is left in the code and read as a statement,
  runtime error 3. No script on the disc calls either.
- `ordertraversepath`, `orderpatrolpath`, `attackclosesttarget`, `attackperorders`, `retreat` (0x57, 0x58, 0x5e,
  0x5f, 0x62) and key 0x64 do nothing at all and give 0, without reading their arguments.

The game's state the ported built-ins read goes through `ablGameState` (the mission's clock and time limit, the
pilots and their statuses, the timers, the tick count, whether this is a network server): the game fills it from
its objects as their classes are ported. `gettimeleft` is the seconds left (not below 0), or -1 with no limit; `checktimer` the seconds left on a timer as an unsigned
difference (a timer run out reads as about 4.29 million; 0 for none); `getwarriorstatus` a pilot's status by the mission's pilot number (1 up), -1 for no such pilot;
`getrelativepositiontopoint` gives the point (x, y) at an angle and distance from another, both read as reals whatever
their type; `getglobalvalue` /
`setglobalvalue` share 50 words among a mission's scripts, typed as integers, reals kept as their bits (another index
gives 0 or changes nothing);
`sendmessage` keeps its code and parameter for `getmessage` (which puts the last code and parameter into the
variables), and on a network server sends and logs it (the
1,000th stops the game with the log written to `scriptmsg.dbg`).

## Runtime errors

`runtimeError` (0x00622de0): a Fatal with "ABL RUNTIME ERROR <file> [line n] - (type n) <message>". The game
compiles without debug information, so the file is "unavailable" and the line the last one counted. The numbers: 0
stack overflow (and a bad free in the stack heap), 1 infinite loop, 2 a call to a routine more than one level deeper
than the caller (its frame has no static link to give; ABL routines don't nest, so no script makes one), 3 an
unknown statement token ("Unimplemented feature"), 4 an array index out of range, 6 invalid function argument; 5 and
7 on aren't raised. With the debugger the error is printed to it first ("RUNTIME ERROR:  [type] message", the
module, file and line) and the script stops there until it is told to go on; then the Fatal.

## The debugger

`abl\Abldbug` (`src/abl/abldbug.cpp`, MC1-55) is the tool the designers stepped through mission scripts and pilot
brains with. The game never makes it: `Mission::init` passes `ABLi_init` a debug mode of 0. Everything is ported
and wired as the original has it, so with a debugger (a test makes one) it works as it did, and without one (the
game) every hook is skipped.

Asked for one, `ABLi_init` turns debug information on (each compiled statement keeps its file number and line)
and makes the `Debugger` (0x30 bytes, the stack heap) with the game's print callback (`ABLDebuggerPrintCallback`,
the debugger window's output). Every module instance then gets a `WatchManager` and a `BreakPointManager` of 20
entries each (`MaxWatchesPerModule`, `MaxBreakPointsPerModule`), freed with it. When a module starts, and around
each call into a library, the debugger takes that module's watches, breakpoints and step and trace modes.

The debugger window's command line (`processCommand`; its help text, as the original prints it):

```
b{+|-} <line#>         set/remove breakpt
m [0 thru warrior #]   set current module (or list them)
w[f|s]{+|-}{.} <variable> set/remove variable watch (fetch & store)
p <variable>           display current value of variable
s{+|-}                 start/stop step mode
t{+|-}                 start/stop trace mode
??                     current module info
?                      help
```

and "continue". `m` with no number lists every module instance two to a line, "(id) name". `w` watches a
variable's stores (`s`), reads (`f`) or both, the `.` making it stop the script there. `p` prints a variable, an
array element (`p a[2,3]`) or a whole array, in the module's current frame. `??` prints the module's static
variables: how many, their bytes, the largest.

While a script runs:

- Before each statement, a breakpoint on its line prints "HIT BP: (id) Module [line]" and stops; in step mode every
  statement stops.
- A watched store prints "STORE: (id) Module [line] -> x = 5", a watched read "FETCH: (id) Module [line] - y = 6";
  a watch with a stop stops there. Reals are printed to four places, chars in quotes, an array element with its
  "[#]".
- Trace mode prints "ENTER (id) Module:routine" and "EXIT ..." around each call.
- `print`, `fatal`, `assert` and runtime errors print their report ("PRINT:", "FATAL:", "ASSERT:", "RUNTIME
  ERROR:"), then the module, file and line.

A stop (`debugMode`) prints the statement, read back from the compiled code (" y = x + 1 ;"), and runs the game's
frames (the screen, the mouse, the network) without the game's logic until "continue", or until the program is
closed, which turns every mode off.

The original's quirks, kept:

- Removing a watch doesn't close the gap properly: the shift never moves on, so the watch after the removed one
  fills every place after it, the last watch is lost (its variable still points at its old place, past the count)
  and the list holds one watch twice.
- Adding a breakpoint copies the line at its place forward over the rest: adding 15 to 10, 20, 30 gives 10, 15, 20,
  20. Removing a line that isn't there still takes the count down, below 0 even; removing a watch not in the list
  likewise.
- Listing the watches or the breakpoints prints the heading and nothing else (both lists' `print` are empty).
  "Assign" reads a token and does nothing. `showValue` compiles an expression and runs whatever code was current,
  not it. The debugger's `enabled` and `halt` are never read or set.
- A module's own trace sets the debugger's entry and exit tracing; the module's flags for those aren't read.

Where the original reads or writes outside its memory the port guards it, FIX (A) (`docs/fixes.md`): `p` on a
local when its routine isn't running (the original walks a frame long gone, address 0x10 after a module's run)
prints nothing; a watch added while the count is below 0 isn't written before the list; texts stop at their
buffers. The print callback's 32-bit field holds a number for the callback, not a pointer.

`Debugger::sprintArrayValue` gives an array element by its subscripts ("[i,j]", each checked against its dimension), a
char array as a quoted string and another array as "Could you be more specific?"; `showValue` prints "SHOW ARRAY" for
an array. With the debugger on, the game's `userInit` makes the debugger window ("ABL Developer Studio (tm)") and a
"Game System" window, to which the attack orders print the pilot's weapon ranges; each frame in debug mode the game
also runs `MultiPlayer::processReceiveList`, when there is an `MPlayer`.

The window: `ScrollingTextWindow` (the output pane: a line printed at its foot scrolls everything up 10 pixels, in
the system font) is ported. `DebuggerWindow` (its three functions: the pane, a title bar and the command line) is
ported too (`src/abl/abldbug.cpp`), on the ported bases `aTitleWindow` and `aTextObject`. The port's `userInit`
(`src/gui/debugstart.cpp`) does not make it yet: it makes its own debug screen and a plain window, not the ABL developer
window.

### The window's commands (MC1-219)

`ABLDebuggerEventRoutine` (`src/HonorB.cpp`, 0x00759b40, `HonorB.cpp:857`) is the input line's event routine, set in
`userInit`. It does nothing unless the event is a character (type 10) with the Enter key (0xd) and there is a debugger
(`ABLi_getDebugger`, 0x00620d90). First, `DAT_007a5514` (`ABLDebuggerPending`; the asm has no other reference to it: only
0x00759b58 and 0x00759b7f) when set runs command 0 on the scenario's module (+0x1b4) and clears. Then the line's first
letter picks the command and every path ends by clearing the line (`aTextObject::setText(0)`, 0x00616b80). A line of no
letter the routine knows does only that.

| Line | Does |
|---|---|
| `?`, `??` | `processCommand` 9 and 10 (the help) |
| `b+ n`, `b- n` | commands 3 and 4 on line n (`atoi` of the text from the fourth character) |
| `c` | command 8 (continue) |
| `f n` | the debug flag (+0x1e44) of the pilot the debugger's module stands for, set to `atoi` of the rest |
| `m`, `m n` | command 0 on no module, or on `ABLi_getModule(n)` |
| `p x` | command 7 (print a value) on the text from the third character |
| `p o` | `MechWarrior::debugOrders` of that pilot: its current order and its last target, printed |
| `s+`, `s-`, `t+`, `t-` | commands 2 (step) and 1 (trace), on and off |
| `w+ x`, `w+. x` | command 5 (add a watch) with 10, or with 0x1a; `w-` alone is command 6 (remove them all); `w- x` command 5 with 5 |
| `wf+ x`, `wf+. x`, `wf- x`, `ws+ x`, `ws+. x`, `ws- x` | command 5 with 8, 0x18, 4 and 2, 0x12, 1 |
| `z` | `Debugger::debugMode` |
| `nd` | `MPlayer` destroyed (its destroy 0x00609400 and delete) and none |
| `ng` | `StartGame` of the session manager, when it has a connection type (+0xb0) and is the server (+0x130) |
| `nh` | a session named "Trooper" for 6 players hosted as "Host": "Successfully hosted session." |
| `ni` | `MPlayer` made when none (`init`, then `init(0x7d000, 0x100, 100)`), `connectIPX`: "Connection Established" or "Connection Failed" |
| `nj` | the first session of `GetSessions` joined as "Client": "Successfully joined." |
| `no` | `ConnectTCP("")`: "Successfully connected." |
| `np` | `ProcessSystemMessages` |
| `ns` | a session manager made when there is none (`InitLinkUpHeap`, 0xba0 bytes, the game's GUID): "Created SessionManager." |
| `nt text` | `sendChat` of the text from the fourth character to everyone, or "Not Connected" |

`p o` and `f` take the debugger's module's number (its `id`, the first word of the `ABLModule`) as the pilot's place in the
scenario's table (`numWarriors` at +0x214, the table at +0x218, from 1). `p o` checks the place is from 1 to
`numWarriors` and the pilot is there. `f` doesn't: out of the table the original stores through address 0 (0x00759fa7).

`debugOrders` (0x006a8200) prints "CURRENT ORDERS: " and the order's name by its code (the jump table at 0x006a8494: 0 None,
1 Wait, 2 and 4 "Move to" and "Jump to" with the first way point, 3, 5 and 0x10 "Move To Object", "Jump To Object" and
"Attack Object" with the target's part id, 6 Traverse Path, 7 Patrol Path, 8 Escort, 9 Follow, 10 Guard, 11 Stop,
12 Power Up, 13 Power Down, 14 Formation, 15 Eject, 0x12 Hold Fire, 0x13 Withdraw, anything else "Unknown Tac Order Type"),
then "     CURRENT TARGET: Object n" for the pilot's last target. Its one direct call in `mcx.asm` is `p o`'s (0x00759f39); a pointer to it in the exe's data isn't checked.

Tests: `diff_abl_debug_callback` runs the routine against the original in Unicorn (each command, every order code, 3000
random worlds), the calls into the debugger and the network logged on both sides; `ablcb_bounds_*` check the guards under
ASan.

## The disc's scripts

The test compiles every one: the 108 missions in `MISSION.FST` as the game loads them (their libraries, script and
brains; 289 sessions with the scripts no mission names), 783 compiles in all, 1,663 more finding theirs compiled
already. 120 stop with an error, the same in both. Five are mission files, none of them played: the campaign
(`mechcmdr1.fit`, `LastScenario` 29) plays only `mis0101`..`mis0507`, which all compile. The three demo missions
(E3_0101, E3_0203, MISE303: `pbrain.abl` includes `UBInit.abi`, which uses names it doesn't have) are listed past
its end; MIS0801 (`MiscFunc.ABI` included without the libraries, so `Position` is undefined) is named by nothing;
the multiplayer MP0304 includes a file not on the disc. The other 115 are scripts no mission uses.

## The game's built-ins

The 130 `execHb` built-ins that reach the game's objects come in three stories: MC1-54 the object queries and the
mission's own built-ins (47), MC1-66 the units' properties (37), MC1-67 the pilots' orders, targets and radio (46).
They share `src/abl/ablxgame.cpp`, `src/abl/ablgame.h` and the test harness (`tests/differential/test_abl_game.py`,
`tests/probe_ablgame.cpp`).

A built-in's first argument is nearly always an id, which the original reads the same way each time:

- 1 to 511 is a unit. 1 to 32: one of the Inner Sphere commander's 32 groups (lances); 165 to 196 the Clans'
  (commander 1), 329 to 360 the allies' (commander 2): the group's movers (`getGroup`, then `getMovers` into
  `moverList`). 500, 501, 502: the Inner Sphere's, the Clans' and the allies' teams (their rosters). Any other
  id in the range is a unit with no movers.
- -1: the selected object (`selectobject`, the pilot's own mover while its brain runs), for most of them.
- Anything else: an object by part id (`ObjectQueue::findObjectFromPart`, ported, MC1-53): 512 to 4095 the movers
  (`MoverRoster`), 4096 and up the terrain objects and buildings, then the first list's objects.

What each answers for a unit differs: most count or test its movers that exist and are awake, a few every mover.

MC1-54's 47: `getid`, `selectobject`, `getenemycount`, `setpotentialcontact`, `getobjectposition`,
`getunitmates`, `objectchangesides`, `distancetoobject`, `distancetoposition`, `objectsuicide`, `objectcreate`,
`objectexists`, `objectstatus`, `objectstatuscount`, `objectvisible`, `objectside`, `objectcommander`,
`objectclass`, `objecttypeid`, `inarea`, `settimer`, `endtimer`, the seven objective built-ins
(`setobjectivetimer` to `setobjectivepos`), `playdigitalmusic`, `stopmusic`, `playsoundeffect`, `playvideo`,
`playbetty`, `setobjectactive`, `getobjectactive`, `objectinwithdrawal`, `getrelativepositiontoobject`,
`getfireranges`, `setrevealed`, `setstrikes`, `getstrikes`, `addstrikes`, `callstrike`, `callstrikeex`,
`isteamtargeting`, `gethometeam`.

MC1-66's 37, the units' properties: `getcurrentbrvalue`, `getarmorpts`, `getpilotid`, `getpilotwounds`,
`getobjectdamage`, `getobjectmaxdmg`, `setobjectdamage`, `damageobject`, `settonnage`, `setsensorrange`,
`setexplosiondamage`, `setexplosionradius`, `setsalvage`, `setsalvagestatus`, `getsalvage`, `setanimation`,
`setcaptured`, `ordercapture`, `setcaptureable`, `iscaptured`, `iscapturable`, `wasevercapturable`,
`setbuildingname`, `addprisoner`, `settrainspeed`, `lockgateopen`, `lockgateclosed`, `releasegatelock`,
`isgateopen`, `getunitstatus`, `repair`, `getrepairstate`, `getfixed`; `SetPilotWounds` (key 0x95, which no
name compiles to: `setpilotwounds` is 0x94, `getpilotwounds`'s); and three no key reaches, ported and never
called ("preserved", `ablPreservedGameRoutines`): `SetBRValue` (0x006333d0, for `setcurrentbrvalue`, which is 0x90,
a key with no built-in), `GetMaxArmor` (0x006334e0, `getmaxarmor`'s 0x92 likewise) and `GetMaxDmg` (0x006339e0:
`getobjectmaxdmg` is 0x98, which runs `GetObjDmgPts`).

MC1-67's 46, the pilots' orders, targets and radio. Most work on the selected pilot (`CurWarrior`: the brain's own
pilot while it runs, or `selectwarrior`'s), or in a unit's orders (`IsUnitOrder`) on the selected group
(`CurGroup`): `selectwarrior`; the contacts `getcontacts`, `selectcontact`, `getcontactid`, `iscontact`,
`getcontactstatus`, `getcontactrelativeposition`; the targets `gettarget`, `settarget`, `getchallenger`,
`setchallenger`, `getattackers`, `getattackerinfo`; the weapons `getweaponsready`, `getweaponslocked` and
`getweaponsinrange` (one function, `GetWeapons`, telling them apart by the key it was called by), `getweaponshots`,
`getweaponranges`, `sortweapons`, `getweaponammo`, `getsensorsworking`, `getvisualrange`; the memory cells
`getintegermemory`, `getrealmemory`, `setintegermemory`, `setrealmemory`, and `setattackradius`; the orders' state
`gettimewithoutorders`, `getalarmtriggers`, `setmovegoal`, `hasmovegoal`, `hasmovepath`, `gettacorder`,
`getlasttacorder`; the orders `orderwait`, `ordermoveto`, `ordermovetoobject`, `ordermovetocontact`,
`orderpowerup`, `orderpowerdown`, `orderattackobject`, `orderattackcontact`, `orderwithdraw`, `orderrefit`,
`orderloadelementals`, `orderdeployelementals`; and the radio `setradio`, `playspeech`.

### What each built-in answers

What each of these answers (a unit's form is the ids above; "none" is no such object):

- `fatal(code, message)`: the game stops with the message. (The original also formats "ABL FATAL: [code] message" into
  a 512-byte buffer it never uses; left out.) With the debugger, the code, message, module, file and line are printed
  to it and the script stops in its debug mode instead.
- `gettime`: the mission's clock, in seconds.
- `setordermode`: the argument is not used: whether the orders were the unit's (then cleared).
- `getterrainobjectpartid`: a terrain object's id from its map row and column.
- `getid`: the selected object's part id; 0 with none.
- `selectobject`: selects an object by part id: the one selected before's id (0 for none), or -1 when there is no such
  object (the selection then stays).
- `setpotentialcontact(unit, level)`: each of a unit's movers, or one object, made a potential contact. Gives back the
  level.
- `getobjectposition(object, position)`: an object's position into the variable; a unit's is (0, 0, 0). Gives 0.
- `objectsuicide(object)`: a procedure (0). An object, or each of a unit's movers, taken out of the mission and
  deleted.
- `objectvisible(unit, target)`: whether an object, or any mover of a unit's, can see the target. 0 with no target.
- `objectside`: an object's side; 0 with none or one without a type.
- `objectcommander`: an object's commander; -1 with none, or for a unit.
- `objectclass`: an object's class; -1 with none.
- `endtimer(id)`: a procedure (0). Stops one of the mission's timers (7 to 14).
- `setobjectivetimer(objective, seconds)`: the scenario's answer.
- `playdigitalmusic`, `playsoundeffect` and `playvideo`: each plays only with a sound system, and gives 0.
- `playbetty`: betty's sample: what the sound system answers.
- `objecttypeid`: an object's type's number in the object file; -1 with none.
- `getrelativepositiontoobject(object, angle, distance, flags, result)`: a procedure (0). The point at an angle and distance from an
  object, as the object works it out. The angle and distance are read as reals whatever their type.
- `setobjectivepos(objective, x, y, z)`: a procedure (0). The coordinates are read as reals whatever their type.
- `getstrikes(commander, kind)`: the strikes a commander has left; 0 for one that doesn't exist.
- `setstrikes(commander, kind, count)`: a procedure (0).
- `addstrikes(commander, kind, count)`: a procedure (0).
- `gethometeam`: the player's team as a unit id (500 to 502).
- `getcurrentbrvalue(object)`: its battle rating (getCurCV); -1 with no object.
- `getarmorpts(part)`: a mover's armor left, every location's added (truncated at each step); 0 for the rest.
- `getpilotid(part)`: a mover's pilot's id; -1 for the rest.
- `settonnage(object, tons)`: not for a unit.
- `setsensorrange(object, range)`: a mech's, vehicle's or elemental's sensors (not a plain mover's), artillery's, or a
  building's (its stack slot -1 when it has none).
- `setexplosiondamage(object, damage)`: not for a unit.
- `setexplosionradius(object, radius)`: not for a unit.
- `setsalvage(object, a, b)`: an item (the two numbers' low bytes) put at the end of an object's salvage; true once
  made (not for a unit).
- `setsalvagestatus(object, on)`: a mover's or building's salvage shown on the tactical map (on 1) or taken off; what
  the map answers, 0 for the rest.
- `setanimation(object, state, sub)`: a building's animation state (-1, none, past its type's states); a tree
  building's appearance's state and sub-state (setTypeId).
- `getsalvage(part, count, firsts, seconds)`: count entries of both arrays made -1, then an object's salvage items'
  two numbers put in (as many as it has, up to count).
- `setcaptureable(part, on)`: whether it can be captured (on 1). In a network game it is first let go.
- `iscaptured(id)`: how many of a unit's movers are captured, or 1 for a captured object (0).
- `iscapturable(part)`: whether it can be captured now (isCaptureable).
- `wasevercapturable(part)`: its flag (setcaptureable's), whatever it is now.
- `setbuildingname(part, text id)`: a building's, tree building's or turret's name, from the string table, a copy of
  its own in systemHeap (the old one let go).
- `settrainspeed(car, speed)`: its train's speed, held to its top speed either way (past it backward, or NaN, the top
  speed backward).
- `repair(part, points)`: a mech's body, then its armor, mended in order with the points until they run out (a
  destroyed location's left as it is).
- `getfixed(mover, repair bay, how)`: the mover's pilot ordered to the bay: 0 given (-1 refused), or why not: 1 the
  bay has no refit points, 2 the wrong bay (a mech's or a vehicle's), 3 already there, 4 the bay is busy, 5 the mover
  is already being refit, 6 it needs none, 7 not a mech or vehicle, 8 not a repair bay, 9 not its side's.
- `selectwarrior(n)`: the mission's pilot n selected (none past their count); the one selected before's id, 0 for
  none.
- `getcontactid`: the selected contact's part id, 0 for none.
- `getcontactstatus(tagged)`: the selected contact's contact type for the selected object's team, and whether it's
  tagged into the variable; 0 with no contact.
- `getcontactrelativeposition(distance, facing)`: from the selected object to the selected contact: 0, or 1 with
  either missing (distance -1, facing 0).
- `getweaponshots(weapon)`: the selected mover's shots left for it; -1 when not a mover.
- `getchallenger(mover)`: its challenger's part id, 0 for none (and for a unit's id).
- `getattackers(list, seconds)`: who attacked the selected pilot in that time into the list, how many; 0 with no
  pilot.
- `setchallenger(mover, challenger)`: the mover's challenger set (none when no such part): 0; -1 for a unit's id as
  the challenger, -2 when the first isn't a mover.
- `setintegermemory(cell, value)`: the selected pilot's memory cell.
- `setrealmemory(cell, value)`: the same cells as reals.
- `sortweapons(list, a, b)`: the selected mover's weapons in the list sorted (Mover::sortWeapons, with 50 words of its
  own to work in).
- `getintegermemory(cell)`: the selected pilot's memory cell.
- `getrealmemory(cell)`: the selected pilot's memory cell as a real.
- `orderrefit(bay, how)`: the selected mover's pilot ordered to refit from a part of class 2 (a refit vehicle's bay).
- `orderloadelementals(carrier)`: the selected elemental (class 4) ordered into a carrier (a vehicle, class 3, that
  carries them).

### The hooks

The calls into classes not ported yet go through `ablGameHooks` (`src/abl/ablgame.h`); unset, each answers as a
world without that class (none, 0). The objects' own virtual functions (`GameObject`, MC1-53) are real calls
already. Those into classes already ported (the sound system, the timers, the terrain) are the real calls when
unset; the tests set them to record.

| Hook | The original's | Made real by |
|---|---|---|
| `networkGame` | `MPlayer` (0x007a9e2c) not null | multiplayer (MC1-19, not cut yet) |
| `groupMovers`, `groupStatusCount` | `CommanderTable` (0x007dd090) and `Commander::getGroup`, `MoverGroup::getMovers`, `MoverGroup::statusCount` (0x00667980) | the commanders' groups (not cut yet); `NumCommanders` and the strikes are the real commanders' (MC1-85) |
| `moverGroupMovers`, `pilotStatus` | a mover's group (+0x188) and its `getMovers`; `MechWarrior`'s status (+0x34) | the movers (not cut yet); the pilots (not cut yet) |
| `fireRangeWord`, `createScenarioObject`, the seven objective hooks | `Scenario`'s +0x280, `createScenarioObject` (0x007379d0), `setObjectiveTimer` to `setObjectivePos` (0x00737dc0 to 0x00737fb0) | the scenario (the objective functions are `Scenario`'s, `docs/scenario.md`; the built-ins still call the hooks) |
| `activateMech` | `InterfaceObject::ActivateMech` (0x006d05a0) | the in-mission interface (`CallStrike` is real since MC1-215) |
| `playABLDigitalMusic`, `stopABLMusic`, `playABLSFX`, `playABLVideo`, `playBettySample` | `soundSystem`'s (0x0073af60 to 0x0073b000, 0x0073a5d0) | real already |
| `addTimer`, `removeTimer` | `aSystem::AddTimer` (0x00615530), `RemoveTimer` (0x006155f0) | real already |
| `terrainElevation`, `markRadiusSeen` | `Terrain::getTerrainElevation` (0x0073c340), `markRadiusSeen` (0x0073c600) | real already |
| `classField` | the fields of the object classes not ported yet that MC1-66's built-ins read and write, by their offset in the original's object: a mech's and a vehicle's armor (+0x10c, its count +0x110) and body (+0xf8, +0xfc), speeds (+0x144, +0x148) and sensor (+0x128), a vehicle's capture flag (+0x8c4), a building's appearance (+0x88), sensor, flags, prisoners and name, a gate's locks (+0xd8, +0xdc), a train's car (+0xd0), a terrain piece's kind (+0x4c); MC1-67's: a mover's inventory (+0x114, 0x1c bytes an item, its master component first) and current weapon (+0x141) | each class's story (not cut yet) |
| `pilotField` | where `MechWarrior`'s field at the original's offset is: its id (+0x18), wounds (+0x2c); MC1-67's: its vehicle (+0x64), last orders' time (+0x124), attack radius (+0x2bc), memory cells (+0x2c0 on), move goal (+0xda4, +0xdc8), radio (+0x1e4c). The pilot is real since MC1-106, but the port's layout is not the original's (its pointers are wider), so the memory cells' offsets need this map; the test's is `probe_mw_field` (`tests/probe_warrior.cpp`, from its layout runs) | the game's own map of the pilot, when a mission loader makes pilots (MC1-137) |
| `attackerInfo`, `attackers` | `MechWarrior::getAttackerInfo` (0x006a30c0) and `getAttackers` (0x006a3100) | `MechWarrior::getAttackerInfo`/`getAttackers`, installed by `installGameHooks` (MC1-225); `diff_attackers` |
| `pointPilot`, `groupMoveToPoint`, `groupMoveToObject`, `groupPowerDown`, `groupPowerUp`, `groupAttackObject`, `groupWithdraw` | `MoverGroup::getPointPilot` (0x00667960) and its orders (0x006686f0 to 0x00668a70) | the commanders and their groups (not cut yet) |
| `visualRange`, `challenger`, `setChallenger`, `weaponsReady`, `weaponsLocked`, `weaponsInRange`, `weaponShots`, `calcOptimalRange`, `fireRange`, `sortWeapons` | `Mover::getVisualRange` (0x00688040), `getChallenger` (0x00688060), `setChallenger` (0x00688050); the movers' vtable +0x298, +0x29c, +0x2a0, +0x2a4, +0x2b8, +0x2c0, +0x2fc | the movers (not cut yet) |
| `needsRefit` | `Mover::needsRefit` (slot 0x2f8) | the movers (not cut yet) |
| `addSalvage`, `removeSalvage` | `TacticalMap::AddSalvage` (0x00745b00), `RemoveSalvage` (0x00745be0) | the tactical map (not cut yet) |

The five orders `orderRefit`, `orderGetFixed`, `orderLoadIntoCarrier`, `orderDeployElementals` and `orderCapture` are
real (`MechWarrior`, MC1-116, `docs/pilots.md`); `execHbRefit`, `execHbGetFixed`, `execHbLoadElementals`,
`execHbDeployElementals` and `execHbCaptureObject` call them as the original does (MC1-143), and read a vehicle's
+0x8e8 as `GroundVehicle::canCarry` and a tree building's +0x12c, +0x130 and +0x134 as `canRefit`, `mechBay` and
`refitting`, a mover's +0x7cc as `refitPartner`. With no pilot they do nothing (FIX (A), `docs/fixes.md`).

### The teams and sensors (MC1-89)

Nine of the hooks were the teams' and the sensors' calls; they are the real ones now (`Team`, `SensorSystem`,
`docs/teams.md`), each called as the original calls it:

| Built-in | The call |
|---|---|
| `getunitmates` (0x00630e40), ids 500, 501, 502 | `Team::getRoster` (vtable +0xc) into `moverList`: 500 the Inner Sphere's team, 501 the Clans', 502 the allies' |
| `getenemycount` (0x0062fe10) | the team's +0x410, which is its sight list's count (`numLOSContacts`); not its enemy counter at +0x800; -1 for anything else (a commander's group included) |
| `objectcreate` (0x00631f20; the part's id, or 0 when it isn't one or is made already), `setrevealed` (0x00634700; a procedure, 0) | `Team::scanBattlefield` (vtable +0x2c, 0x00697710): `objectcreate` scans the Inner Sphere's team, `setrevealed` that of the side it revealed for (the Inner Sphere's for side 1, else the Clans'); each then the allies' team if there is one |
| `objectstatuscount` (0x00632250; gives 0, and one more in the array at each mover's status) | `Team::statusCount` (0x00698180) |
| `isteamtargeting` (0x006360c0) | `Team::isTargeting` (0x00697b60): for a team (500 to 502), false for another id |
| `getcontacts` (0x0062fd60) | `Team::getContacts` (vtable +0x24, 0x00697400) with the selected mover, the list, the flags and the sort (the answer is how many; -1 when the selection isn't a mover) |
| `selectcontact` (0x0062ff40) | `Team::getContactType` (vtable +0x28): 0, or 1 when not (the contact stays); -1 when the selection isn't a mover |
| `iscontact` (0x0062fff0) | `Team::isContact` (0x00697670): the object's id when a contact (selected as the contact when select isn't 0), else 0; -1 when the selection isn't a mover |
| `getsensorsworking` (0x006332e0) | `SensorSystem::enabled` (0x00658fa0) on the mover's sensor (+0x128); -1 when not a mover or with no sensor |

The two calls that write into ABL's memory take the original's pointer as an ABL address: `ablTeamStatusCount` adds to
nine counts (the original's `long*`) and `ablTeamContacts` puts the ids in the list, each only where it is ABL's
memory (FIX (A)): a script's array shorter than the counts or the contacts is written over into whatever follows it,
as in the original.

What the teams and sensors reach in the movers and pilots, which aren't all ported, is still the teams' and sensors'
own hooks (`teamHooks`, `contactHooks`): the mover for a part id, the challenger, a pilot's last target and state, the
sensor's and ECM's slots in a mover's inventory. `test_abl_game` sets them from its stand-in movers and pilots; nothing
in the game sets them yet.

### The pilots' state and orders (MC1-106, MC1-138)

Seven of the hooks were the pilot's own functions; they are the real `MechWarrior` and `TacticalOrder` now, each called
as the original's built-in calls it:

| Built-in | The call |
|---|---|
| `gettarget` (0x0062f950), and the weapon lists that take the target (0x006303f0) | `MechWarrior::getLastTarget` (0x006a3180) |
| `settarget` (0x0062fa30) | `MechWarrior::setCurrentTarget` (0x006a32e0): `setLastTarget(target, 0, 0)`, for the pilot of an object (any class) or of each of a unit's movers (the target -1 the selected object; none when no such part) |
| `setmovegoal` (0x00630680) | `MechWarrior::setMoveGoal` (0x006a3410) with the position in a copy of the script's three words, written back; answers 0 |
| `hasmovepath` (0x00630b20) | `MechWarrior::getMovePath` (0x006a3700) |
| `getalarmtriggers` (0x00630df0) | `MechWarrior::getAlarmTriggers` (0x006a7410) on the pilot's alarm `CurAlarm`, the answer how many |
| `playspeech` (0x00632e00) | `MechWarrior::radioMessage` (0x006a2280) with send 1, answering 0 |
| `gettacorder` (0x00630ff0), `getlasttacorder` (0x006310d0) | `TacticalOrder::getParamData` (0x006c5830) on the pilot's order at +0x94c, or +0x814 |
| `orderwait` (0x006311f0) | `MechWarrior::orderWait` (0x006a8630): unit order 0, origin 1, the seconds rounded, the flag |
| `ordermoveto` (0x006312d0) | `orderMoveToPoint` (0x006a8830): 0, now 1, origin 1, the goal, selection index -1, the flag (in a unit's orders, the group) |
| `ordermovetoobject` (0x006313a0), `ordermovetocontact` (0x00631480) | `orderMoveToObject` (0x006a8ab0): the same arguments |
| `orderpowerdown` (0x00631510), `orderpowerup` (0x00631570) | `orderPowerDown` (0x006a97f0), `orderPowerUp` (0x006a9610): 0 and `TacOrderOrigin` |
| `orderattackobject` (0x006315d0), `orderattackcontact` (0x00631700) | `orderAttackObject` (0x006a9a10): 0, origin 1, the target, the three numbers, -1, the flag (0x10 when set); with no contact, -2 |
| `orderwithdraw` (0x00632fd0) | `orderWithdraw` (0x006aa100): 0, origin 1, the point 0, 0, 0 |

With no pilot selected an order answers 0 (the contact orders and `orderwithdraw` keep their own answers; FIX (A): the
original calls through 0).
Two of them write numbers into the script's arrays (`getalarmtriggers`' causes, the order's time and up to 14 numbers)
through `ablAlarmTriggers` and `ablTacOrderParams`, each number only where it is ABL's memory (FIX (A): the original
writes past a short array); a pilot or an alarm that isn't there answers 0 (FIX (A)). What the pilot's functions reach
in the world (its target's `isDestroyed`, `isDisabled`, `getAlignment`, `incrementAttackers`, `decrementAttackers`, its
vehicle's `localMoverId`) is the stand-in objects' own. Still hooks: `getAttackerInfo` and `getAttackers` (not ported),
and the group's orders and its
point pilot (`MoverGroup` is not ported).

The mission's pilots (`Scenario`'s +0x218, their count +0x214) come from `scenarioHooks.warriors`
(`mission/scenario.h`), which the buildings' marines share (MC1-91).

The globals those classes own sit in `ablgame.h` until their stories: `moverList` (Mover.obj's, 0x007d82b8),
`WeaponRange` (0x00791888), `alliedTeam` (0x007e493c), `createdPartRoster` and `currentCreatorPart` (Scenario.obj's,
0x00808ca8, 0x00809438), and `CurAlarm` (0x007d86b8, the alarm a pilot's brain runs for). The strike counts are
the real commanders' (`CommanderTable`, MC1-85). The weapons' ranges come from `MasterComponentList` (MC1-62).
`TacOrderOrigin` (ABL's, 0x0078d324) says who gives the power orders.

### What the original does that a script might not expect

The quirks are kept (players' missions rely on what the original did); those that would leave ABL's memory are
guarded, FIX (A) in `docs/fixes.md`. In plain words in `docs/discoveries.md`.

- `setobjectactive` on a unit stops at the first mover already in the wanted state: those after it are left. The answer
  is how many changed (active 1 wakes, anything else sleeps).
- `inarea`: a NaN distance counts as inside. For a unit a count of 0 never matches; for one object a count of 0 always
  gives 1, whatever the object (another count asks whether it is in the fight and inside; for a unit, that many movers in
  the fight inside, so 0 never). An object is in when it exists, is awake, and is neither disabled nor destroyed. A unit
  with count -1 is in when every mover not disabled that exists and is awake is inside, and one is not disabled.
- `distancetoobject` and `distancetoposition` give meters, flat, from an object (or, for a unit, its nearest mover that
  exists and is awake); -1 with no such object. A unit with none of those gives about 1.018e38 (the starting "nearest").
- `getunitmates` leaves the unit's id on the stack under its result, and writes as many ids as the unit has (a unit's
  movers', or a mover's group's, part ids), past the array if it is short (guarded at ABL's memory's end); the answer is
  how many, 0 for anything else.
- `objectstatus`: an object's status (0 fine, 1 disabled, 2 destroyed), -1 with no object. A unit's is 1 when it is out
  of the fight (each mover disabled, destroyed, without a pilot or with its pilot gone), else 0; one with no movers is out too.
- `stopmusic` can't be compiled: the compiler's check wants the current token to be `(`, then wants it to be
  `)` without reading on, so `stopmusic` is "wrong number of parameters" and `stopmusic()` "missing right
  parenthesis". Its interpreter, ported and never reachable, writes its 0 over
  the stack's top without pushing it.
- `getfireranges` returns no type (0) and pushes nothing; it writes four words into its array (the fourth the
  scenario's, as bits), past a three-element array.
- `objectchangesides` (a procedure, 0) on a unit or team stops the game ("Cannot ABL:ObjectChangeSides for Mover Units");
  movers can't change sides.
- `settimer`'s id is 16 bits (65543 is timer 7); it starts one of the timers 7 to 14 and answers its id, or 0 for another.
- `callstrike` and `callstrikeex` (procedures, 0) stop the game in a network game. `callstrike` strikes an object or the
  ground at (x, y) (z from the terrain); `callstrikeex` adds a time (below 0 or NaN: 0) and passes its flag for an object too.

MC1-66's:

- `setpilotwounds` compiles to `getpilotwounds` (both 0x94): it reads a pilot's wounds. `SetPilotWounds` sits on
  key 0x95, which no name reaches. `getobjectmaxdmg` runs `GetObjDmgPts` (the object's damage points); the
  built-ins for `setcurrentbrvalue`, `getmaxarmor` and a true max damage are in the exe but no key reaches them.
- `getsalvage` can't be used: its compiler skips the token after the second comma (any token, so only
  `getsalvage(id, n, , a, g)` or `getsalvage(id, n, x a, g)` compiles; the plain `getsalvage(id, n, a, g)` is
  "Invalid expression"). The skipped token stays in the code, so at run time the built-in reads it where the first
  array's name should be and takes that name's token and three bytes of its symbol pointer as the pointer: the
  original crashes reading through it, in `execVariable` (0x0062e630). The port reads the same bytes, then stops
  the script with ABL's runtime error "Invalid function argument" (type 6), `FIX (A)` (MC1-68). It writes `count`
  words into each array, past them if short (guarded at ABL's memory).
- `addprisoner` puts the pilot in every empty cell of the building (four), not the first; with no pilot of that id
  in the scenario, it puts -1 in each. It answers 0, or -1 (no such building or pilot, or a class with no cells).
- `getunitstatus`: how whole an object is, a percentage (0 with no object, and 0 once a mech or vehicle is disabled or
  destroyed): a mech's or vehicle's from its armor, speed and pilot; a building's, terrain piece's, turret's or gate's from
  its damage, as what's left of it; a train car's is its damage share, the one exception (the quirk below). A mech's centre
  torso
  is whichever of its front and rear armor has less left; for a pilot wounded 7 to 10 times the original reads past
  its 7-entry wounds table into the words its frame holds next: a mech's head share, its armor's share, its speed
  share and its body armor's most (an integer read as a float); a vehicle's last location's most (likewise), the
  same two shares, and a word it never set (FIX (A): 0). A wall with no damage level gives NaN (0 divided by 0).
- An armor location past the body (the rear armor) is read against body location j - n + 1, so a destroyed arm or
  leg can mark the rear armor as gone.
- `setobjectdamage` only adds damage: lower than the object has does nothing; it is hit until its damage is that percent
  of what destroys it (at most 100), and on a network game's client nothing (the server's hit comes to it).
  `getobjectdamage` asks the object's type twice; it is that percentage (rounded down), the damage times 100 with no
  level for its class, and 0 for the rest.
- `getrepairstate` (destroyed locations left out) with no object gives -2147483648; `ordercapture` (the selected mover's pilot ordered to capture
  it) with no mover selected goes on with whatever the stack held (FIX (A): nothing).
- `damageobject` on an attacker that isn't there gives -1; on a network game's client it does nothing but answer. It answers
  how many were hit (1 for an object), -2 with no target.

MC1-67's:

- `orderwithdraw` pushes two words and uses one: each call leaves a word on ABL's stack. `gettacorder` and
  `getlasttacorder` never pop the object's id: a word each call, under their answer.
- `gettarget` answers its pilot's target's part id, 0 for none (and for a unit's id); in a unit's orders it answers the group's point pilot's target, whatever the argument; `orderwait` stops
  the game (" Team orderwait needs support "); `ordermovetoobject` and `ordermovetocontact` give the group 1 for
  the flag, whatever the script passed; `ordermovetoobject` answers 1 for a unit's id or no such object, and
  `ordermovetocontact` -1 with no contact.
- `gettarget` on a mover with no pilot stops the game with an assert the release build keeps
  (" execHbGetTarget:No pilot in mover! ").
- `orderwait` rounds the seconds to nearest with ties to even (2.5 is 2, 3.5 is 4): the original adds 1.5 * 2^52
  and keeps the double's low word, so past 2^31 it wraps.
- `getweaponsready`, `getweaponslocked` and `getweaponsinrange` all ask the pilot for its last target first; only
  `getweaponsinrange` uses it (its distance; -1 with none). They answer how many are in the list, -1 when the selected
  object isn't a mover (or, in range, with no target).
- `getweaponranges` (three reals: the current weapon's short range, -1 with none; its fire range; its other; 0 for anything else) works the fire range out again (`calcOptimalRange`) when it is -1, and when it is NaN: the
  x87's compare sets the "equal" flag for an unordered pair.
- `getweaponammo` passes the count through a real: past 16,777,216 it rounds.
- The memory cells take any index, from the pilot's +0x2c0: integer and real cells are the same words, and cell -1
  is the attack radius (`setattackradius`'s); others land on the rest of the pilot (its vehicle at -151, its radio
  at 1763). Past the pilot's 0x1e5c bytes the port reads 0 and writes nothing, `FIX (A)`.
- `selectcontact` never reads its first argument (it runs it).
- `getvisualrange` on anything not a mover answers the argument's own bits as a real (4097 is about 5.7e-42); a unit's id
  gives -1.
- `getattackerinfo` gives a million seconds for an attacker that never attacked (and for a unit's id, or with no pilot); `gettimewithoutorders` gives 0
  when the pilot's orders time is below 0 or NaN.
- `hasmovepath` is true only with a path and no goal set.

### Tests

`tests/differential/test_abl_game.py` (`diff_abl_game`): 40 hand-written scripts, each compiled in a session of
its own with a world of stand-ins on both sides: 13 objects (movers, buildings, a turret), the object lists,
`MoverRoster`, three commanders with groups, three teams with rosters, the pilots, the scenario, the interface, the
terrain, the sound system and the timers. On the original's side they are vtables of Python stubs and stubs over
the exe's own functions; on the port's, `tests/probe_ablgame.cpp`'s objects and `ablGameHooks`. The built-ins
being tested run for real on both sides (`AblRun(real=...)` leaves them unpatched); the others stay
`diff_abl_run`'s stand-ins. After each run: every call into the world in order with its arguments (each virtual
call by its vtable slot and the object's part id), the selected object, `moverList`, the strikes,
`createdPartRoster`, each object's awake and side, every ABL global and the three heaps byte for byte. It reaches
46 of the 47 (all but `stopmusic`, which no script can call).

MC1-66 added 39 scripts and more world: the movers' armor, body, speeds and sensors, the pilots' ids and wounds, a
second building, a turret, a gate, train cars, terrain pieces of each kind, repair bays, the scenario's pilots, the
tactical map, the strings (`cLoadString` through `LoadStringA`, `test_cloadstring.py`'s), network client and server.
After each run also the fields its built-ins write (the gates' locks, the capture flags, the prisoners, the names,
the armor and body, the trains' speeds, the appearances' frames, the salvage, the artillery's sensor range) and the
pilots' words. The built-ins no script reaches (the three preserved, `SetPilotWounds`, `getsalvage`'s) run in
place of a reachable one of the same shape: on the original's side a jump written over that one's first bytes
(Unicorn's translated copy dropped), on the port's `probe_ag_redirect`. `getsalvage` rides on `orderattackcontact`
with two scalar variables, one call a script. Three scripts call `getsalvage` by its name (the two spellings that
compile, and one for an object with none): each compiles and runs on both sides, the original until it faults
(checked to be in `execVariable`, reading memory that isn't mapped), the port until its stop (checked to be the
runtime error); the stand-ins' calls, every ABL global and the heaps compared at that point. The unit test
`abl_getsalvage_by_name_stops_the_script` (`tests/test_abl_getsalvage.cpp`) runs the port's side under the
address sanitizer. Not compared: what the original does with no mover selected for
`ordercapture`, and `getunitstatus` for a class it doesn't know (both read the stack's leftovers, FIX (A)).

MC1-67 added 52 scripts (`pilot_world`) and more world: the pilots' vehicles, radios, targets, attackers, memory
cells, move goals and orders' times; the movers' fire ranges, current weapons and inventories, contact types,
facings, visual ranges and challengers; the groups' point pilots; the master components; the scenario's clock; and
the stand-ins for the pilots' and groups' orders, the teams' contacts and the sensors. Each built-in runs through
each of its paths: a pilot's and a unit's orders, each kind of object, nothing selected where the original doesn't
crash, and the stop where it stops the game. After each run also each pilot's block whole (but its vehicle and
radio pointers), each radio's on or off, `CurWarrior` and `CurContact`. A code hook on each of the original's
built-ins checks that every one ran (all 127 with keys but `stopmusic`). The NaNs in the pilots' fields are quiet:
the x87's `fld` makes a signaling one quiet, as the port's `x87Copy` does, but the emulator passes it through
`fld`/`fstp` unchanged. What the original would crash on runs in the unit tests `abl_pilots_*`
(`tests/test_abl_pilots.cpp`), under the address sanitizer too: nothing selected for the contacts, the weapons, the
memory cells and the attack radius; no scenario for the radio; a unit's `gettarget` with no point pilot's target;
memory cells past the pilot's block; a pilot with no vehicle; a weapon past `MasterComponentList`.

MC1-89 made the nine team and sensor calls real, and the test's teams with them: `Team`'s own
vtable (0x007841fc) and functions run in the original on three 0x818-byte blocks (id, alignment, roster of part ids, the sight
and sensor lists, and each team's sensors, which are real `SensorSystem` blocks owned by the world's objects), the port's on
three `Team`s the probe fills the same way. What the lists name are records of a stand-in contact manager (one for
each object of the world; the original's global is 0x007dd0b0), of which `getContacts` reads only the owner (a record's +2); and `getContacts`' sort list is made before its first sort (the original makes it from a heap the test
has none of). The roster's movers are found through the real `getMoverFromPartId` (0x00684880) on both sides. 28
scripts were added (`sides_world`): rosters with part ids no mover has, every team's status counts, targeting through
the pilots' last targets, `getcontacts` by each filter and sort, `selectcontact` and `iscontact` by each flag and
contact type, `getsensorsworking` for each slot, state and owner, and the teams' scans with sensors that are asleep,
gone or working. What the scripts write into ABL's memory and every call the real code makes into the movers and
pilots (their virtual functions, `getLastTarget`, `getChallenger`) are compared in order. Not compared: the
teams' and sensors' own bytes after a run (their scan times, multipliers and contacts). `iscontact` on an id no object has was in `contacts`; the original reads the missing
object's vtable there, so it runs in `abl_teams_*` (`tests/test_abl_pilots.cpp`, under the address sanitizer too)
with the other cases the original crashes on: no team made, a selected mover with no team, a roster of more than
256 movers, and a team's counts and contacts written at an address that isn't ABL's memory.

MC1-106 made the pilots real: sixteen `MechWarrior`s made in systemHeap on both sides, one at a time as the
original makes them (`new`, `init`; the last world's let go with `destroy` and `delete`), the test's movers of classes
2, 3, 4 and 8 on the port's side `Mover`s (`GObjT<Mover>`) so that what a pilot reads of its vehicle (`localMoverId`)
is a real field, and in the original's the block's +0x1d8. The port's pilot is read and written in the original's
layout through `probe_warrior.cpp`'s runs; after each run every pilot's plain data is compared whole and each pointer
by what it names. The calls the pilot makes into the stand-in world (the target's `isDestroyed` and the others above) are
compared in order, as every virtual call is. New scripts: the target let go (destroyed, disabled with it kept or not,
on the pilot's side with it kept or not), kept and flagged (+0x1e38), `settarget` with a unit this machine runs and one
it doesn't, the move goal's kinds, the alarms' causes (a record, the last alarm, one past the end and one before the
start), each kind of order through `gettacorder` and `getlasttacorder`, and the radio's throttled messages. Not
compared: `radioMessage`'s send flag (a network game's server: the hook that sends is unset), the move goal's height
under -10 (the land's elevation: `test_move`), and what the original reads through a missing pilot
(`weapons_no_warrior` and `alarm_none` moved to `abl_pilots_nothing_selected`, and an alarm off the pilot's ends, with the order's numbers, to `abl_pilots_alarms_and_orders_off_the_ends`, both in `tests/test_abl_pilots.cpp`, under the address sanitizer too).

MC1-138 made the pilots' orders real. A mover-class stand-in is a `Mover` on the port's side (`GMover`, in
`tests/probe_ablgame.cpp`) and a 0x900-byte block on the original's; what an order asks of the unit goes through the
stand-in vtable and is logged and compared in order, the answers varying per unit: `getFireRange` (+0x2c0),
`distanceFrom` (+0xd8), `relViewFacingTo` (+0xec), `shutDown` (+0x310), `startUp` (+0x314), `canPowerUp` (+0x334),
`getFireArc` (+0x348), each slot read from the decompilation of the orders and of `TacticalOrder::status`
(0x006c6b80). The members they read and write are compared after each run: status (+0x30), `checkMapEdge` (+0x79c),
`numWeapons` (+0x119), `localMoverId` (+0x1d8). The path manager is real on both sides (`MovePathManager`, block in
systemHeap before the pilots'), its first sixteen requests compared. The bytes of a pilot's orders that
`TacticalOrder::init` (0x006c5510) never writes (+0x30 to +0xd7, +0xd9 to +0xe7, +0x12a, +0x12b, +0x130 to +0x137) are
the original's stack residue and are left out of the comparison. New scripts: each unit's status and `canPowerUp`
through `orderpowerup` and `orderpowerdown` (the player's origin and an alarm's), moves with the unit's distance
near, at the goal's margin, past it and NaN, attacks on live, destroyed and disabled targets by units with and
without weapons (and ramming), the contact orders with their flag set and not, waits that clear the target and
waits that keep it, and `orderwithdraw` where no unit is near. The facing check of a move to an object (`fielde8`, which
`init` sets to 1 for every order; an attack's pursuit gets it from bit 4 of the flags `orderAttackObject` hands its
`orderMoveToObject` at 0x006a9b13) is driven by a pursuing attack with the unit's `getFireArc` and
`relViewFacingTo` stubs in and out of the arc (`order_attack_facing`). Not driven: a delayed move or a queued move after it (the
margin of 8; a queued order record), `orderMoveToObject`'s no-object answer (the built-ins answer 1 before it, and an attack's pursuit has returned on a missing target before it),
and `calcWithdrawGoal`'s walk over the map (this world has none; `test_mover_paths`). No pilot, and a pilot with no
unit, are `abl_pilots_orders_with_no_pilot` and `abl_pilots_orders_with_no_vehicle` (the original faults on both).

## Tests

- `tests/differential/test_abl.py` (`diff_abl`): six missions and six other scripts. `test_abl_all.py`
  (`diff_abl_all`, about 9 minutes): everything. Each session compiles on the original x86 (Unicorn) and on the
  port, and after every step compares the result and counts, how it stopped (Fatal, `_exit`, or not), every ABL
  global, the scanner's buffers and tables, the open files, the module instances, and the three heaps byte for
  byte.
- `tests/differential/test_abl_errors.py` (`diff_abl_errors`): 73 small broken or odd scripts, each written to
  reach one error path (or a clean compile with the quirks above), and a missing file, compared the same way.
  A script with no function name (`function ;`) isn't among them: the original crashes on it (`docs/fixes.md`).
- `tests/differential/test_abl_run.py` (`diff_abl_run`): the twelve sessions of `diff_abl`, compiled, then run
  for 20 ticks as the game runs them (each mission's script and its pilots' brains, the alarm handlers), and
  `test_abl_run_all.py` (`diff_abl_run_all`): every session, 60 ticks. The 133 game built-ins are recording
  stand-ins on both sides (hand-written x86 on the original's side, the probe's on the port's): each records its
  key and arguments and gives a value from its call count, so a run that reads a different argument, or calls in
  a different order, shows. After every run: the result, the return value, the records, every ABL global and the
  three heaps byte for byte. The game's state (the clock, the time limit, the pilots' statuses, the tick count)
  changes from tick to tick.
- `tests/differential/test_abl_run_cases.py` (`diff_abl_run_cases`): 64 hand-written scripts for what the disc's
  don't reach: every one of ABL's own built-ins, the comparisons (each kept as a bit in a string, since only the
  end of a run is compared), the NaN and infinity texts, statics set from outside, module and function
  arguments, a network server's messages, the loop limit, the runtime errors, `fatal`, `assert` and the clashing
  one-letter string. `print`'s lines in the chat window are compared too: an integer, a char, a string and reals
  (infinity and the NaN in VC6's text). MC1-395 added, for the branches the disc's scripts and these left
  one-way (`tools/branch_coverage.py`, `docs/recheck.tsv`'s MC1-377 rows): a return from inside every loop and
  branch, a switch on a char and on an enumeration, empty bodies, `;;`, arrays in every place (a local, a value or
  reference parameter, one or two subscripts, an index out of range at each end), every operator on every pair
  of operand types, a library and calls into it (and a library loaded twice), a module and a function run with
  parameters unset, of the wrong kind or of the other types, a child run before the module's `init`, the
  bookkeeping calls on no list, `ABLi_close` twice and `ABLi_preProcess` with no counts, each script again with
  the debugger made (`debugMode`: every statement, call, store and fetch asks it first, and what it prints is
  compared) and with the module's trace, entry and exit on, and 362 starts with a heap or table too small for what
  `ABLi_init`, the registries and a compile ask of it (14 different Fatals). MC1-402 settled the last 75 of those
  branches (each row in `docs/recheck.tsv` now has a case or its reason): a module with no statics, `findFunction`
  without the library search, `ABLModule::destroy` on several instances, an `if` with an empty or a true branch and
  an `else`, sources the compiler refuses (a header or a statement missing its `;`), a function that calls itself
  without end under a 50,000-byte stack so each kind of push crosses the 0xa000 limit, an array parameter and a
  parameter list too big to allocate, and stack heaps sized to fail just at a module's file name, its source file
  list, its library list, its statics and a library's.
- `tests/differential/test_abl_debugger.py` (`diff_abl_debugger`): the debugger's watch and breakpoint lists, eight
  sessions of 300 random operations on each side (adding, removing, the stores and reads turned on and off, lines
  -1 to 9 on lists of a few entries, so they fill), the result and the lists and their variables compared after
  each, every ABL global and the three heaps every 25. It fails unless the watch list's shift and a count below 0
  came up. The guarded add (a count below 0) is left out there and tested in `test_abl_debugger.cpp`.
- `tests/test_abl_debugger.cpp`: the debugger made in debug mode and driven while a script runs: a breakpoint, a
  watched store and a watched read that stops, `p x` at a stop and after the run, `print`'s report, the statements
  read back at each stop; and the guarded add. `tests/test_gui.cpp`'s
  `abl_debugger_text_window_scrolls_a_line_each_print`: the output pane's scrolling, drawn with a made-up font.

### The real hooks (MC1-223)

`installGameHooks` (`src/abl/ablgamereal.cpp`, called by `installHonorB`) installs the hooks the ported classes answer
(see docs/fixes.md); a mover's, building's, gate's and bridge's fields are read through `moverField` and
`buildingField` before `classField` is asked. The tests still install their own hooks over these.

## General orders (MC1-293)

`GeneralOrder` (`0x006b8d20` to `0x006b8e80`, 0x10 bytes: object, class, pilot, module) is an object's own order script. Nothing in the
exe makes one: it is ported for preservation, never called. `init(object, brain)` takes the object's pilot for a mech, vehicle,
elemental or helicopter (classes 2, 3, 4, 8), makes a module and loads the brain; `execute` sets `CurObject`, `CurObjectClass`,
`CurWarrior` and `CurGroup`, runs the module with the order parameter list (3 parameters, made by the first `init()`), and
clears them; `destroy` frees the module. Guards: no object, no memory for the module, no pilot (`docs/fixes.md`, GeneralOrder).
