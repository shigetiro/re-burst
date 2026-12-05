# Development

Building, testing and keeping up with the decompilation. For how the port is put together, see
[architecture.md](architecture.md). `./preburst` alone lists every command.

## Hosts

`preburst` is a Python script and runs the same on Linux, macOS and Windows, with what the
[README](../README.md#getting-it) lists on the PATH. On Windows, run it as `.\preburst` from the checkout: that is
`preburst.cmd`, which runs the script with `py -3`, or `python` without the launcher. Paths given to it, such as
`SONARLIB_DIR`, a disc image or a recording, are read from where it is run.

On Windows, build with `--clang` and LLVM's `clang` on the PATH, or with MinGW's GCC. MSVC and clang-cl stop at
configure: the game's units need `sonar::legacy`'s GCC and Clang flags. Only Linux is tested so far; the build on
Windows and macOS is not.

Linux only:

- `sanitize`, and `soak --sanitize` and `replay --sanitize`: the sanitizers' build links with ELF's flags.
- `record-forest`, which plays under gdb.
- `measure`, which reads `perf stat` and a Vulkan layer.
- The picture tests, which need Mesa's lavapipe in `/usr/share/vulkan/icd.d`. Elsewhere they are skipped.

## Build options

| Option | Effect |
|---|---|
| `--clang` | Build with Clang, in `build-clang/`. |
| `--no-rays` / `--rays` | Build on a plain SDL 3.4 with shadow maps, or on sonarlib's patched SDL with rays (the default). |
| `--no-host64` / `--host64` | Leave out or run the `host64` pass. |
| `--no-layout` / `--layout` | Leave out or run the `layout` pass. |
| `--no-convert` / `--convert` | Leave out or run the `convert` pass. |

Each choice stays until it is changed. `test` and `gate` take the same options.

`SONARLIB_DIR=<checkout>` builds against that sonarlib checkout instead of the pinned commit. `gate` requires that
checkout to be at the pinned commit, with no changes.

`./preburst pgo` makes the profile-guided build in `build-pgo/` (`--clang`: `build-pgo-clang/`), with sonarlib's
`SONAR_PROFILE`, as Animal Crossing's port does. It builds a port that counts its branches and calls, trains it with
`ctest -L profile_training` (the forest's presses replayed in a virtual window at 2560x1440 and 120 fps on your GPU,
about seven minutes), then builds it again from the counts. `play` runs that build until the code changes, then the
default one, and says so. Training on a player's run, not the tests, keeps the counts on the code play runs.

## Rewrite passes

The build runs sonarlib's rewrite passes over the decompilation's code in the build directory. The port carries no
edit for what they change. `layout` and `convert` exist only because of decompilation debt that is still being
cleaned up.

**`host64`** runs on 64-bit hosts. It widens integers that hold addresses, and their casts, to the host's pointer
size. A 32-bit target, such as a later Dreamcast port, leaves it out.

**`layout`** runs on every host. The host lays records out differently from the console, so it:

- replaces a raw console offset with the field at that offset: `*(u32 *)((u8 *)this + 0x10)` becomes a named field;
- replaces an allocation by the console's size with the record's `sizeof`;
- rewrites byte counts passed to `memcpy`, `memset` or one of the game's equivalents in terms of `sizeof`, such as the
  item registry's `(item_registry_count - lo) * 4`, so a clear or a move still covers every object;
- states the console's record size before each of the game's pool allocations (`sonar/mem.h`), so a pool fills where
  the console's did.

**`convert`** runs on every host. The host's conversion of a float that is out of the target type's range is
undefined, so the pass makes each conversion behave as the console's did:

- float to unsigned 32-bit calls `__cvt_fp2unsigned`, CodeWarrior's runtime conversion;
- float to signed or narrower integer calls `sl_fp_fctiwz_i32`, which gives the result of the console's `fctiwz`.

The overrides are converted too, in a copy the build compiles. The files in `override/` stay as written.

## Tests

`./preburst test` runs several tests at once: one per processor the shell may use, as long as there is 3 GiB of
memory for each. A headless run on Mesa's lavapipe peaks near 2.6 GiB. `--jobs <n>` sets the count, and `gate` takes
it too. Tests that build in the tree or write its `sl_port` folder take a lock and run one at a time.

Tests that need your disc or `preburst.pkg` are skipped without them. The picture tests are skipped without lavapipe.
The tests are listed under `tests/` in [architecture.md](architecture.md#files).

`test` does not import again. If `preburst.pkg` is older than the importer, `preburst_forest` and the other tests
whose headless run fails say so in the failure. Import again before treating it as a build failure.

`./preburst gate` is what every change passes, and what `update` runs: `test` with the default compiler, then with
Clang.

## Sanitizers

`./preburst sanitize` builds with Clang under AddressSanitizer and UndefinedBehaviorSanitizer, in `build-asan/`, and
runs each test on it, continuing past each report. It finds what the console let pass and the host does not:

- reads or writes past a block, such as a buffer sized in console bytes for records the host lays out larger.
  sonarlib's SDK kit poisons heap bytes no block asked for, and `THeap`'s overrides do the same for the game's pools.
  A read of a freed object, or past one into the next, reports at its line. A free of something that is not a live
  block reports at `seam/pool_marks.c`, under its caller.
- reads of scene bytes the scene's root does not reach. The import keeps them in place as gaps, and this build
  poisons them ([architecture.md](architecture.md#the-scenes-gaps)).
- a float converted to an integer it does not fit, a division by zero, and a shift by the type's width or more.
- an index past the end of an array.
- a member call or downcast on an object of a different class.

`build-asan/sanitize.txt` has one line per site and check, with the tests that reached it. Each test's logs are in
`build-asan/sanitize/`.

Left out are the checks the game breaks by design: unaligned reads, which both CPUs allow; calls through a cast
function pointer, which both ABIs allow; and signed overflow, which the game's units define with `sonar::legacy`'s
`-fno-strict-overflow`, as CodeWarrior wrapped. `sanitize` is not part of the gate.

## Soak, replays and recordings

None of these are part of `test` or the gate.

- `./preburst soak` plays every floor of both episodes headless, walking and through its rooms' fights, with a
  watchdog for hangs. It lists what failed by class in `soak.txt` in the build tree, and keeps the runs in `soak/`.
  `--clang` and `--sanitize` pick the build; `--floors`, `--ticks`, `--jobs` and `--watchdog` narrow the run.
- `./preburst replay <recording>` runs a `play --record` recording again, headless, up to where it ended. A crash,
  hang or kill leaves a recording up to the tick it stopped in. `--sanitize` runs it on the sanitizer build, and
  `--window` after the recording shows it. Only the game's run is recorded: failures on the GPU, in presenting or
  online are not in it.
- `./preburst record-forest` records `tests/forest_fight_input.txt` again, the presses `preburst_forest` replays
  through a fight. Run it when a change moves a frame or a position and the test's fixed presses miss. It needs gdb.

## Measures

A change that touches a frame is measured before and after, on the same host, idle. `./preburst measure` runs
`tests/measure.py` over two scenes of the tests' presses: the town, `city_input.txt`'s walk in Pioneer 2 from tick
7500 to 9000, and Forest 1, `forest_input.txt`'s, from tick 9400 to 10400. `--runs <n>` takes n rounds and prints each
figure's median and its spread; a difference inside the spread is no difference. It is Linux only: it reads `perf stat`
and sonarlib's `gpu_timestamps` layer.

- `measure cpu [--cpus <list>]`: the player's headless run on the null sinks under `perf stat`, to the scene's start
  and to its end. The difference is the scene's: instructions in user mode a tick, a hybrid CPU's two kinds summed, and
  task-clock a tick. The null sink records, checks and hashes each frame, but prepares and draws none. The run's
  `--models-report` counts give the kits' work a tick: the screen's draws, the chunk and Ginja calls, sections and
  nodes, vertices posed on the CPU, draws of models no load bound and GX calls left. The counts are deterministic;
  the instructions vary by a few tenths of a percent, the task-clock more. `--cpus` pins the runs.
- `measure gpu [--scale <n>]`: the measured run on your GPU at 640x480 times n, from the scene's start. Each frame is
  presented once with the GPU idle, so its time is the frame's alone. It gives the GPU's time a frame from the layer's
  rows, and the measure line's medians a frame of the game's thread, the prepare and the present, which are the CPU's
  side.
- `measure window [--size <w>x<h>] [--limit <hz>] [--sets <file>] [--set <key>=<value>] [--pack <dir>]
  [--pipelines <dir>]`: the forest's presses recorded headless, then replayed in a virtual window in real time, by
  default at 2560x1440 with the 120 Hz limiter. `--sets` is a file of `key=value` lines, such as your settings; the
  limit wins over it. `--pack` links a texture pack folder in as the run's `textures/GPOE8P`, and `--pipelines` copies
  a folder's `pipelines.slpc` and `.slpd` into its cache, so the run starts warm like yours. For each scene it gives
  the presents a second, the CPU's share of a core and instructions a tick, and the GPU's share and time a present.
  It takes the replay's length, about six minutes a round.

`./preburst measure` measures `build/`. `tests/measure.py` takes the tree, so `python3 tests/measure.py cpu build-pgo`
measures the profile-guided build.

The test `preburst_measure` checks the measured runs on lavapipe: a pipeline list written and read back, every draw
specialized, the frames presented at 144 Hz and 360 Hz with nothing held or backward, and the same run line and state
trace as the headless run.

sonarlib's `gpu_timestamps.py` (in the build tree's `_deps/sonarlib-build/tools/gpu_timestamps/`) also takes the port
directly. `scales -- build/preburst_port --package preburst.pkg --headless --ticks 9000 --input-script
tests/city_input.txt --measure --measure-from 7500 --render-scale {scale}` runs it at render scales 1, 3 and 5, three
times each, and counts every row of the run, the frames before `--measure-from` that still draw among them.
`grid -- build/preburst_port --package preburst.pkg --replay <recording> --virtual --size {size} --user-dir {user}
--fps --set sonar.video.frame_limit={cap} --set sonar.video.pacing={pacing}` runs a recording at three sizes and six
caps: eighteen runs of its length, so keep the recording short.

## Play options

`./preburst play` passes these to `preburst_port`. The comment at the top of `adapter/preburst_port.c` covers every
option.

- `--set <key>=<value>`: a setting for this run, over the settings file. It is never saved.
- `--user-dir <dir>`: keeps the settings, saves and caches under `<dir>` instead of your user directories.
- `--size <width>x<height>`: opens the window at that size instead of 1280x960.
- `--ticks <n>`: ends the run after the game's first n frames.
- `--record <recording>`: records the run so `./preburst replay <recording>` can run it again. A recorded run is
  offline.

Online play uses ONLINE GAME on the title, with a server of your choice. The details are in
[Online play](architecture.md#online-play).

- **Choose the server.** After the license agreement, the game lists your servers. Pick one with A, or pick "Add a
  server" and type its address, `host[:port]`, with the game's keyboard. The address is saved to `servers.toml`, which
  sits in your config folder next to `settings.toml`. The server you pick is kept in `port.online.server`, which you
  can also set yourself, for example `--set port.online.server=127.0.0.1:9103`.
- **The license.** The port makes a Hunter's License for each server on its first connect. It keeps the license in
  your data folder, at `servers/<entry>/license.toml`, readable by you alone. Back that file up: the server knows your
  account by it.
- **A console's character.** Import your card with
  `sl-card --app preburst --org sonarlib import card-a <card image or GCI>`, quitting the game first. Give the server's
  entry `license = "save"` to log in with that character's own license.

The rest are for the tests and for debugging.

- `--headless --ticks <n>`: no window, deterministic, on sonarlib's null sinks, with each frame hashed.
- `--goldens <scenes> <dir>`, with `--headless --ticks <n>`: the same run on the GPU with no window, writing the frames
  the scenes file names as pictures into `<dir>`, as `tests/goldens.scenes` does for the boot.
- `--display <width>x<height>`, with `--goldens`: the frames as a window of that size shows them, the game's 4:3
  picture in the middle. `--set` takes the video settings.
- `--virtual`: a window that shows nowhere.
- `--replay <recording>`: runs a recording again, in a window or with `--headless`, on the recorded saves in memory,
  never yours.
- `--check-texels`: hashes each texture's texels again at each bind, and counts a bind whose texels changed without
  the port knowing as stale.
- `--check-models`: hashes each bound model's bytes at its draws, and exits 1 when they changed without a seam
  reporting it, naming the first models' files.
- `--state-hashes <file>`: a hash per tick of the game's pools and `rand()`'s state, to compare two runs tick by tick,
  such as one with a setting on and one with it off. The host's pointers are left out. On a 64-bit host main memory
  lies where its addresses, cut to 32 bits, are the console's, so the game's own uses of an address, such as an
  item's amount kept xor its address (`TItemObject::set_amount`), hash alike in every run. The test
  `preburst_state_hashes` checks a run, its replay and a second run.
- `--state-trace <file>`: the game's state each tick as a table: the floor, the pad, `rand()`'s state, the player, the
  first entities and the story flags. sonarlib's `sl-capture trace` plays it into the original in Dolphin, so the two
  can be compared tick by tick.
- `--start-floor <episode>:<floor>`, with `--headless`: once Pioneer 2 of that episode is open, loads floor 0 to 17
  the way the quest opcode `go_floor` does.
- `--rooms`, after `--start-floor`: puts the player at each object row, room and enemy row in turn, and makes the
  waves no event made. No enemy is killed. The run ends with a `preburst_rooms:` line. Not with `--record` or
  `--goldens`.
- `--fights`, after `--start-floor`: puts the player at each room and wave of enemies until each is gone or 5,400
  updates pass, keeping the player alive. The run ends with a `preburst_fights:` line. `--fights-level <1-200>` sets
  the player's level first, `--fights-limit <updates>` replaces the 5,400, and `--fights-exit` goes on through the
  floor's exit warp to the next floor or an ending. Not with `--rooms`, `--record` or `--goldens`.
- `--measure`, with `--headless --ticks <n>`: the same run on the GPU with no window, each frame from
  `--measure-from <tick>` presented and timed, ending with `preburst_measure:`, `preburst_presents:` and
  `preburst_pipelines:` lines. `--present-hz <hz>` presents at a display's rate, `--pipeline-list <file>` keeps the
  pipeline list in that file, `--render-scale <n>` draws at that scale, and `--fps` prints the frames a second.
- `--watchdog <seconds>`, with `--headless`: when no tick happens for that long, prints `preburst_watchdog:` and
  aborts on the game thread, so the crash report shows where it was.
- `--network`, with `--headless`: the network is on for a test against a server of your own. Choose the server with
  `--set port.online.server=<host[:port]>`. The run is paced and keeps a made license in memory. It ends with a
  `preburst_online:` line: the connects, the licenses made and given, the last connect's result and the lobby. Not with
  `--record`, `--replay`, `--goldens` or `--measure`. `PREBURST_NEWSERV=<newserv>` at configure time registers
  `preburst_online`, which runs it against that newserv on 127.0.0.1 (tests/online_test.py).

## Edits

Every edit has a kind: `seam`, `portability`, `interpolation`, `enhancement` or `change`.

| Command | Effect |
|---|---|
| `./preburst new <address> <kind> [<file>]` | Override a function in `override/`. |
| `./preburst shadow <header> <kind>` | Shadow a header in `include/`. |
| `./preburst show <address>` | A function's symbol, unit and source. |
| `./preburst check` | The decompilation untouched at its pinned commit, and every edit in place. |
| `./preburst status` | The units, the edits by kind, and the disc's files by what the package holds of each. |

`<address>` is the function's address in the game's DOL, as `0x...`.

## Importing

- `--clang` builds `preburst-import` with Clang.
- A converter that waits for a later step fails the import and names its files.
  `--leave-out-unconverted` leaves those files out of the package instead. No converter waits at the moment.

## Updating the decompilation

`./preburst update` moves `decomp` to the head of the branch `port.toml` names, pso-decomp's `master`. It merges each
of the port's edits into the new code and runs the gate. If anything fails, nothing changes. When it passes, commit
`decomp` and `port.lock` with the files it merged. `--dry-run` merges the edits and reports any conflicts, then
stops without changing anything.

A change the port needs from the decompilation goes to pso-decomp first, keeping the match, and reaches the port with
the next `update`. A 64-bit cast does not: `host64` makes it as the port builds. `layout` does the same for a raw
offset.

A `git pull` of this repository can bring a new pin and leaves `decomp` where it was. The next `./preburst` command
moves it to the pin, unless it has changes of its own.

`./preburst update <commit>` moves to a commit on another pso-decomp branch, one not merged yet. Until `master` has
that commit, `./preburst update` alone refuses to move back to `master`'s older head.
