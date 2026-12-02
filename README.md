# re:burst

re:burst is Phantasy Star Online Blue Burst, ported in full into the GameCube game's engine, with a full Blue Burst
kit in [sonarlib](https://github.com/zeroz41/sonarlib) and the Blue Burst client's API accounted for. It is planned.

This repository builds its GameCube sub-build, **pre:burst**: a native PC port of Phantasy Star Online Episode I & II
Plus (GameCube, USA, `GPOE8P`), the engine re:burst builds on. It compiles the game's own code, from the
[pso-decomp](https://github.com/zeroz41/pso-decomp) decompilation, on sonarlib, a library for native ports of
GameCube games. The `./preburst` commands below build and run it.

The game boots to its title, and past it through the menus and the character maker to a character saved on the card,
then into Pioneer 2 offline, where the character walks. Asked for by a test's `--start-floor`, 35 of the two episodes'
36 floors load and stand for 4,500 ticks. The online lobby stops at its scene, a file the package does not hold yet,
which the run names. A model a shape motion moves, the jellyfish, a slime and Vol Opt's door, is loaded and not drawn
yet, and the Seabed's lower floor draws a terminal's screen the load did not bind. The water, the Jungle's rivers and
the Seabed's floors, draws warped by the game's indirect stages, and the floor reflections and the refraction rings
sample the copies of the frame the game takes for them.
`./preburst play` opens a window and runs the game's own `main` from the package `./preburst import` writes from your
disc. The game boots through the logos, the trial agreement and the time set to the title, with its sound, and the
window shows them. Its calls to the Dolphin SDK, MusyX and its network stack land on sonarlib's kits. Its screen draws,
the 2D of the logos, the agreement, the title, the menus, the maker and the town's HUD, reach sonarlib's renderer
through seams on its Ninja kit, with no GX translation and no TEV interpretation. Step 17 moves the game's 3D onto
the kit: the chunk models draw there now, and the maps (Ginja models), the lights and fog, and the models the game
writes, the player among them, follow in its next parts. The port's goals and what comes next are in
[docs/architecture.md](docs/architecture.md), under Goals and Steps.

## Getting it

```sh
git clone --recurse-submodules git@github.com:zeroz41/project-osp.git
```

Put your own copy of the game's disc image in `decomp/orig/GPOE8P/`, as an ISO or GCM, the disc's own bytes. A link
to an image kept elsewhere works too. The disc is never committed. The decompilation also takes RVZ, WIA, GCZ and
CISO, but the importer reads only the disc's own bytes: Dolphin's Convert File turns those into an ISO.

You need:

- CMake 3.28 or newer, Ninja, git;
- Python 3.11 or newer, with clang's Python bindings (`clang-libs` on Arch, or `pip install libclang`);
- GCC or Clang, for C11 and C++20 (tested: GCC 16.2 and Clang 23.1). MSVC is not supported: sonarlib's
  `sonar::legacy`, which compiles the game's units as CodeWarrior did, takes GCC's and Clang's extensions;
- for ray traced shadows (the default), what SDL 3.4 needs to build from source: the build fetches sonarlib's
  pinned SDL and its ray query patches. `./preburst build --no-rays` takes an installed SDL 3.4 instead, or fetches
  it, and draws `sonar.video.shadows = rays` as shadow maps.

## Building

```sh
./preburst build
./preburst test
./preburst gate
```

`build` fetches what is missing and builds:

- the decompilation, if the clone skipped it;
- sonarlib, at the commit this repository pins.

On a 64-bit host the build runs sonarlib's `host64` rewrite pass. As the build runs, it widens the decompilation's
integers that hold addresses, and their casts, to the host's pointers, in the build directory, so the port carries no
edit for them. `./preburst build --no-host64` leaves it out, as a 32-bit target such as the Dreamcast would, and
`./preburst build --host64` turns it back on.

On every host the build also runs sonarlib's `layout` rewrite pass. Where the decompilation reads or writes a record
at the console's raw offset, `*(u32 *)((u8 *)this + 0x10)`, it names the field there, and where it allocates a record
by the console's size, it names the record's `sizeof`, so the code still finds its fields once they move on the host.
Where it gives `memcpy`, `memset` or one of the game's own such functions a count of the console's bytes over
pointers or records the host sizes otherwise, as the item registry's `(item_registry_count - lo) * 4`, it names the
count by `sizeof` too, so a clear or a move reaches every object it reached on the console.
`./preburst build --no-layout` leaves it out and `--layout` turns it back on.

On every host the build runs sonarlib's `convert` rewrite pass as well. Where the decompilation converts a float to an
unsigned 32-bit integer, it calls `__cvt_fp2unsigned`, CodeWarrior's runtime conversion, and where it converts one to
a signed or narrow integer, `sl_fp_fctiwz_i32`, the integer of the console's `fctiwz`, as the console's code did: the
host's own conversion of a value out of the type's range is undefined. The port's overrides are converted the same
way, in a copy of each the build compiles; the file in `override/` stays as written. `./preburst build --no-convert`
leaves it out and `--convert` turns it back on. Each choice stays until it is changed, and `test` and `gate` take the
same options.

`./preburst build --clang` and `./preburst test --clang` build with Clang, in `build-clang/`, beside the default
compiler's `build/`.

`./preburst test` runs several tests at once: one for each processor the shell may use, as long as its memory holds
3 GiB for each (a headless run on lavapipe peaks near 2.6 GiB). `--jobs <n>` sets how many; `gate` takes it too.
The tests that build in the tree or write its `sl_port` folder take one lock and run one at a time.

`./preburst sanitize` builds with Clang under AddressSanitizer and UndefinedBehaviorSanitizer, in `build-asan/`, and
runs each test on it, going on past each report. It finds by class what the console let pass and the host does not:

- a read or write past a block, as where the game sizes a buffer in the console's bytes for records the host lays out
  larger (sonarlib's SDK kit poisons the bytes of its heaps that no block was asked for, and `THeap`'s overrides
  those of the game's pools, so a read of a freed object or past one into the next is a use-after-poison at its
  line, and a free of what is no live block one at `seam/pool_marks.c` under its caller);
- a read of bytes of a scene that its root does not reach, which the import keeps in place as gaps and the load
  poisons in this build ([docs/architecture.md](docs/architecture.md), The scenes' gaps);
- a float converted to an integer it does not fit, a division by zero and a shift by the width or more, which the
  console's CPU gave values for and the host's gives others or stops at;
- an index past the end of an array;
- a member call or downcast on an object of another class than the one named.

`build-asan/sanitize.txt` lists one line per site and check, with the tests that reached it, and each test's logs are in
`build-asan/sanitize/`, with the functions its programs reached, which the soak's `--coverage` counts. Left out are the
checks the game breaks by design: unaligned reads, which both CPUs allow; calls through a cast function pointer, which
both ABIs allow; and signed overflow, which the game's units define with `sonar::legacy`'s `-fno-strict-overflow`, as
CodeWarrior wrapped. `sanitize` is not part of the gate.

`./preburst record-forest` records `tests/forest_fight_input.txt` again, the presses the test `preburst_forest`
replays through a fight. A change that moves a frame or a position, in the game, in sonarlib or in what the importer
writes, can make fixed presses miss. The command builds, plays the fight again under gdb with no window and no
sound, writes the presses down and prints the ticks the test's entry in `CMakeLists.txt` takes
(`tests/record_forest.py`). It needs gdb, and it is not part of `test` or the gate.

`./preburst soak [--clang | --sanitize] [--floors <e:f>,...] [--ticks <n>] [--jobs <n>] [--watchdog <s>]` is the
soak: it plays every floor of both episodes, 1:0 to 1:17 and 2:0 to 2:17 with Pioneer 2, the lobby and the boss arenas
among them, for a few minutes of the game's time each, with no window and no sound, and lists what failed by class
(`tests/soak.py`). It builds the release of GCC (`build/`), of Clang (`--clang`, `build-clang/`) or the sanitizers'
build of `./preburst sanitize` (`--sanitize`, `build-asan/`), and runs each floor twice from the floor tests'
`--start-floor`: a walk, the stick held one way and buttons pressed from a seed of the floor's (attacks, techniques,
the menu and its items), recorded with `--record`; and `--rooms`, which puts the player at each room and wave in turn,
with the same buttons. Each run has `--watchdog`, so a hang ends with a crash report of where the game thread was.
`<tree>/soak.txt` has a line a run and then the classes, each with the floors it breaks, the most first: a crash, a
hang, a sanitizer's site, a file the package does not hold yet, a floor never reached, an exit that was not 0, and
draws, views, lights, strips or models the end lines count as missed or refused; the runs are in `<tree>/soak/`.
`python3 tests/soak.py --coverage build-asan build-asan/sanitize build-asan/soak` counts the functions the sanitized
runs reached (SanitizerCoverage, `-fsanitize-coverage=func` in the asan preset), by kind and the game's by system.
The soak is not part of `test` or the gate.

`test` builds and runs the tests. They check that:

- the decompilation is untouched at its pinned commit, and each edit is in place;
- each of the game's units preprocesses on the host and reaches none of the decompilation's own C library headers;
- with `host64`, no unit, as it compiles, still converts an address through a 32-bit integer;
- the game's math library, MSL's, compiles and calls none of the host's math functions;
- the whole game links, with every name it uses defined, and its static constructors run;
- by GCC, the game's units agree on each name they declare, as its LTO link reads them, but for the
  disagreements `tests/declarations.toml` lists, each with its reason and the overrides that fix it when it changes a
  value;
- no unit the build compiles, the game's, the overrides or the port's seams, adapter and importer, reads a value's
  bytes at another width than it wrote them, which gives the host another value than the console's, but for the puns
  `tests/puns.toml` lists, each with its reason;
- the game's system file holds the memory card's serial number as the console laid it, and each slot's check takes
  only its own card's serial, on two cards the test makes in memory;
- the game's functions whose results depend on the CPU's byte order give the console's results;
- CRI's ADX middleware reads ADX streams and ACX tables, big-endian, as the console did: their headers, footers,
  tables and frames, written by the test, and with your disc in `decomp/orig/GPOE8P/`, its `TITLE.adx`, `bass.acx`
  and `SMPL_MEM.ACX` decoded whole, each sample checked;
- the game's PRS decoder reads what sonarlib's `formats/prs` reads and writes: streams written by the test, and with
  your disc, all 53 of its PRS files;
- the game's math functions give the results they should, through the SDK's `math.h`;
- the layouts of the SDK's, MusyX's and the network stack's records, as the game's headers declare them, are the
  kits';
- every SDK function the game calls has a definition, and the game's SDK calls, its MusyX runtime and its own network
  code, on the loopback, work on the kits;
- the C fallbacks of the game's assembly give the assembly's results, and the drawing stubs answer as they should;
- the game's global `new` and `delete` take the game's heap or the host's, by the thread and the time, and give each
  block back to the heap it came from;
- with `preburst.pkg`, the game boots through its agreement and time set to the title and its opening movie the same way
  on two runs, with its sound and its draws, none dropped, none left untextured and no texture stale, and no function
  the screen's seam takes reaching GX's stubs; six of its frames, the logos, the agreement, the time set and the
  title, are drawn on the GPU with no window, on Mesa's lavapipe, the same on two runs and none a single color; and
  its window runs with the settings file left as it was. Without the package, or without lavapipe for the pictures,
  these three are skipped;
- the importer's rules decide every file of the release and its cipher is the game's, its converters give the
  console's layouts back, its relocatable trees are laid out again at the host's sizes, and it imports the disc in
  `decomp/orig/GPOE8P`, when one is there;
- with your disc, sonarlib's Ninja kit compiles the game's own models from it, relocated as the game relocates them:
  the chunk trees of 34 files and the Ginja models of 101;
- with your disc, the character maker's BMLs, shape samples and AFS archive, as the importer converts them, read by
  the game's own relocators and types as the console's bytes read, and each AFS archive of the disc written again to
  its bytes;
- with `preburst.pkg`, the game goes through the menus and the character maker to a character saved on the card in
  memory, never yours, the same way on two runs, with the save changing only the character's file; and twelve frames
  of the menus and the maker are drawn on lavapipe, the same on two runs;
- with `preburst.pkg`, the game goes on from the maker into Pioneer 2 offline and walks there, the same way on two
  runs, the character standing elsewhere after the walk than before it, and one frame of the town is drawn on
  lavapipe, the same on two runs;
- the boot's and the menus' frames drawn as a 16:9 or a 21:9 window shows them, the game's picture in the middle the
  4:3 run's within a small threshold and the added columns one color; the menus with the UI scale at 150 the 4:3 run's
  byte for byte, as the centered menus are held at 100, and with smooth text on the same on two runs and differing from
  the 4:3 run; and in the forest at a 21:9 window, the status window at its left edge and the radar and the action
  palette at its right, the flash of a pressed palette entry on that entry, and then the main menu's windows at the
  same edges, each the 4:3 run's within a small threshold; and at the UI scale at 69, the status window's HP bar
  with the main menu open where the 4:3 run draws it with the menu closed, and the main menu's help window and status
  display at the console's size, the 4:3 run's at the game's UI scale;
- the scene's views, from the game's own camera, viewport and split screen functions: the clear and the 3D stretched
  across a wide window, the 3D before the 2D drawn after it, the HUD's windows anchored to their corners, and the
  radar's map in its window's corner;
- with your disc, Pioneer 2's scene, collision and visibility files, its set rows, dialogue scripts, motions,
  players' parts, items, tables and word select, as the importer converts them, read back through the game's own
  types as the console's bytes read, and each converted file checked against the release on the importer's record;
- the port's own code, its adapter, seams, importer and tests, is as `clang-format` writes it.

`gate` is the gate that every change passes, and the one `update` runs: `test` by the default compiler, then by Clang.

`./preburst` alone lists every command.

To build against your own sonarlib checkout, set it for one command: `SONARLIB_DIR=~/src/sonarlib ./preburst build`.

## Importing the disc

```sh
./preburst import
```

The game reads its files from a package, `preburst.pkg`, which `import` writes from your disc. It checks that the disc
is Phantasy Star Online Episode I & II Plus for the USA (`GPOE8P`), revision 2, and that each file it converts is the
release's own, by SHA-1. Then it converts the files whose formats the port changes, copies the files the game reads
as they are, and leaves out the rest, each by a rule of `importer/rules.cpp`. `import-cache/` keeps the last
import's converted files, so the next import by the same build of `preburst-import` converts only what changed; one
built again converts every file again. `preburst.pkg` and `import-cache/` are never committed. From
the release the package is 1,927,463,712 bytes in 4,659 entries.

The package also records each file it leaves out, with the reason. A file the port does not convert yet is pending:
when the game opens one, the run stops and names the file and the step that converts it, in place of a crash
somewhere else. `./preburst status` ends with the ledger: the disc's files counted by what the package holds of each,
and the pending ones by rule.

`./preburst import <source>` imports another image, or a directory with the disc's `sys/` and `files/`. After an import,
`./preburst build` imports again, as that import did, whenever the importer it builds is newer than `preburst.pkg`.
`./preburst test` does not, so `preburst_forest`, and the other tests where their headless run fails, say in the
failure when the package is older than the importer: import again before reading it as the build's failure.

No converter of the importer waits for a later step now. A converter that does fails the import on its files and
names it; `./preburst import --leave-out-unconverted` leaves them out of the package instead.

## Playing

```sh
./preburst import
./preburst play
```

`import` writes `preburst.pkg` from your disc in `decomp/orig/GPOE8P/`, as above. `play` builds, then runs the game in
a window from it. It prints where your settings file is, `settings.toml`, which keeps what you change in the overlay.
`play` takes these options:

- `--ticks <n>`: ends the run after the game's first n frames;
- `--user-dir <dir>`: keeps the settings and the GPU's pipeline cache under `<dir>` instead of your user directories;
- `--set <key>=<value>`: a setting for this run, over the settings file. It is never saved;
- `--virtual`: a window that shows nowhere, for the tests;
- `--record <recording>`: writes the pads the game reads, with your saves and the time as the run found them, into
  the file as the run goes, so that a run that goes wrong can be run again (below). A recorded window runs on the
  game's own clock, paced by the host's, and offline: the game finds no network adapter;
- `--replay <recording>`: runs a recording again, in a window or with `--headless`, on the recorded saves in memory,
  never yours;
- `--headless --ticks <n>`: no window, deterministic, on sonarlib's null sinks, each frame hashed, for the tests;
- `--headless --ticks <n> --goldens <scenes> <dir>`: the same run on the GPU with no window, writing the frames the
  scenes file names as pictures into `<dir>`, as `tests/goldens.scenes` names the boot's;
- `--display <width>x<height>`, with `--goldens`: the run's frames as a window of that size shows them, the game's 4:3
  picture in its middle, with `--set` taking the video settings, as the wide tests run it;
- `--check-texels`: each texture the game draws has its texels hashed again at each bind, and the run's line counts a
  bind whose texels changed without the port hearing of it as stale;
- `--state-hashes <file>`: writes a hash a tick of the game's pools and of `rand()`'s state, so that two runs of the
  same presses can be compared tick by tick, as one with the overlay's Draw distance at Far plane and one without,
  or one with widescreen and one without (docs/architecture.md, The draw distance, which says what differs between
  two runs of one setting too); the host's pointers are left out of it; run both under `setarch -R`;
- `--state-trace <file>`: writes the game's state each tick as a table (the floor, the pad it read, `rand()`'s state,
  the player's, the first entities' and the story flags), which sonarlib's `sl-capture trace` plays into the original
  in Dolphin and reads there too, so that the two can be compared tick by tick (docs/architecture.md, The console's
  state);
- `--headless --ticks <n> --start-floor <episode>:<floor>`, for the tests: once the menus have opened Pioneer 2 of
  episode 1 or 2, the game is asked for floor 0 to 17 of it as its quests' `go_floor` asks, and loads it as its
  teleporter does, as `tests/episode1_input.txt` and `tests/episode2_input.txt` reach Pioneer 2.
- `--rooms` after `--start-floor`, for a run under the sanitizers: once the floor has settled, the player is put at
  each of its object rows, rooms and enemy rows in turn as a quest's `p_setpos` puts it, the waves no event made are
  made as a quest's unhide opcodes make them, and the run ends with a `preburst_rooms:` line of what was reached. No
  enemy is killed, so what follows a wave's end is not run. Not with `--record` or `--goldens`. Run on Forest 1 so
  far (16 of 16 rooms); no test runs it yet.
- `--fights` after `--start-floor`, for a run whose presses fight (`tests/record_forest_gdb.py`'s `fights` plan):
  once the floor has settled, the player is put at each room and wave of its enemy rows in turn and stays until each
  row of it is gone for good or 5,400 updates pass; a wave no event made is made as `unhide_ene` makes it, the player
  is restored as `restore_hp` restores it before a blow seen so far could kill it and revived as a mag's Reverser
  revives it, and a player held behind a wall is put at the group's nearest enemy as `p_setpos` puts it, one the
  game's own searches target (a boss's forms, not its controller), never while the game holds the player still. The
  run ends with a `preburst_fights:` line of the groups and enemies reached and defeated. `--fights-level <level>` (1
  to 200) first sets the player to that level as a battle's `char_level` rule sets it (`apply_battle_level_reset`),
  so a new character can clear a deep floor, and `--fights-limit <updates>` stays at a group up to that many updates
  instead of 5,400, so a boss can be fought down. `--fights-exit` then goes on past the last group: the pass waits
  for an area warp the game makes on the floor (a boss arena's, after the boss's death), puts the player at it as
  `p_setpos` puts it and ends once the warp's load has taken the player to another floor, or the game to an ending
  (Dark Falz's and Olga Flow's warps), with a `preburst_fights_exit:` line of the warp, its floor and the floor or
  ending reached. Not with `--rooms`, `--record` or `--goldens`; no test runs it yet.
- `--watchdog <seconds>` with `--headless`, not with `--goldens`, for the soak: when the game makes no tick for that
  many seconds of the host's time, the run prints `preburst_watchdog: no tick in <s> s after tick <t>` and ends by an
  abort on the game thread, whose crash report names the code it was in, with the phase and the floor.

`./preburst replay <recording>` builds and runs a recording again with no window, to the tick where the recorded run
ended or stopped: a crash, a hang or a kill leaves a recording up to the tick it stopped in, and the game's own code
does there what it did. `./preburst replay --sanitize <recording>` runs it on the build of `./preburst sanitize`, whose
reports name the memory error behind a crash; `--window` after the recording shows the run. A replay is of the game's
own run: what failed in the window's presents, on the GPU or online is not in a recording.

The keyboard is controller 1, and each gamepad takes the next free one. On the keyboard, W A S D is the control stick,
I J K L the C-stick, Space A, Left Shift B, E X, Q Y, R Z, Return Start, the arrow keys the D-pad, and 1 and 3 L and R.
F1 shows sonarlib's overlay, with the settings and the controls, and F11 or Alt+Enter switches to fullscreen. Its
Added lights let a technique, a lamp or a glow of the map light the characters near it, the ground, the walls and the
ceilings, with a highlight on each, as pso-rewritten's lights do: a Foie or a photon blast its full color out to 5
meters, a technique's charge or an armor's glow its color on the one charging it alone, moving with it at any frame
rate, a map's lamp 0.6 of its color out to 11, added in linear light; with it off, nothing changes.

The game draws one frame a tick, 30 a second at its usual interval. A display faster than that shows frames between two
ticks, each of the game's objects blended between where it was at the two, with its own draws, whatever order the game
drew in and whether its shadow was drawn in either ([docs/architecture.md](docs/architecture.md), The game's objects).
The particles' sprites, the title's sparkles and the load's tunnel among them, show as the tick drew them, since the game
draws them in an order of its own each tick (The screen there).

The window shows the SEGA and Sonic Team logos, the middleware's logos (Sofdec, ADX and Dolby), and on the first run,
while the card in slot A is new, the trial's agreement and the time set. Start or A ends the logo showing at once, even
while it fades in: it fades out from where it is, and the next comes; the setting `port.skip_logos`, on the overlay's
page for the game, turns that off, so each logo shows its full time, as on the console. At the agreement, press the Up
arrow, then Space, to agree, and Space takes the time set's first entry. The game then formats the card, keeps it with
your saves as `card-a`, and goes on to the title, its background, rings, logo and PRESS START, the rings with no white
flash, as on the console. Left to wait, the title plays its opening movie, which ends at once until step 19 reads the
game's movies, and goes back to the logos. Its WEBSITE starts the disc's web browser on the console, a program the port
does not have: the port says so in its log and starts again at the logos, as the console did when the browser ended.
`tests/boot_input.txt` times each press as the boot test makes them. Past the title, Start, OFFLINE GAME and SINGLE MODE
lead to the character select, and an empty slot to the character maker, whose classes, pages and soft keyboard show, and
whose confirmation saves the character to the card and opens the episode select; `tests/menus_input.txt` times each
press as the maker's test makes them. The episode select leads to the principal's opening message and then Pioneer 2,
where the status window shows at the top left; `tests/city_input.txt` times each press, and the walk, as the town's test
makes them. The characters and the town themselves, and the game's other GX calls no seam takes, wait for step 17.

When the game stops or crashes, the window's log and a crash report are in `logs/` under your user directory, which
the overlay's page names (on Linux `~/.local/share/sonarlib/preburst/logs/`), the last five of each kept:
`log-<time>-<process>.log`, and `crash-<time>-<process>.txt` beside it. The report names the port's version, which is
its commit, and the importer's, the functions on the crashed thread's stack, the log's last lines, your settings, and
what the game was doing: the ticks it ran, its main loop's phase and the floor. A headless run writes both to stderr.

## Taking the decompilation's new work

```sh
./preburst update
```

`update` moves the decompilation to the head of the branch `port.toml` names. It merges each of the port's edits
into the new code and runs the gate. If anything fails, nothing changes. When it passes, commit `decomp` and
`port.lock` with the files it merged.

That branch is pso-decomp's `master`. A change the port needs from the decompilation goes to pso-decomp first,
keeping the match ([CONTRIBUTING.md](CONTRIBUTING.md)), and reaches the port with the next `update`. A 64-bit cast
does not: `host64` makes it as the port builds, however upstream's code changes, and `layout` does the same for a
raw offset at a field.

A `git pull` of this repository can bring a new pin and leaves `decomp` where it was; the next `./preburst` command
moves it to the pin, unless it holds changes of its own.

`./preburst update <commit>` moves to a commit of another of pso-decomp's branches, one not merged yet. Until `master`
has that commit, `./preburst update` alone refuses to move back to `master`'s older head.

## How it is made

The decompilation is never edited. Every change the port makes is one of these:

- a whole function, overridden by its address;
- a whole header, shadowed;
- a whole unit, replaced;
- on a 64-bit host, the integers that hold addresses and their casts, widened by sonarlib's `host64` pass as the
  build runs;
- the raw offsets at a field, and the allocations and counts of bytes by the console's size, named by sonarlib's
  `layout` pass as the build runs, which also says the console's size of each record the game's pools take, so a
  pool fills where the console's did.

Each change is tagged with its kind. Only the port's seam files and its adapter, the program's `main`, call sonarlib's
systems. The game's code calls the SDK and its middleware by their original names, which sonarlib's kits define. A few
of sonarlib's headers reach the game's code with no such call: the console's types, compiler, math and byte order;
the `layout` pass's one call, the console's size said before a pool's allocation, is its own edit (`sonar/mem.h`). See
[docs/architecture.md](docs/architecture.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). The game's data is never in this repository.
