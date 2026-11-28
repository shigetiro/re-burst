# Project OSP

A native PC port of Phantasy Star Online Episode I & II Plus (GameCube, USA, `GPOE8P`). It compiles the game's own
code, from the [pso-decomp](https://github.com/zeroz41/pso-decomp) decompilation, on
[sonarlib](https://github.com/zeroz41/sonarlib), a library for native ports of GameCube games.

The game boots, but nothing is drawn yet. `./osp play` opens a window and runs the game's own `main` from the
package `./osp import` writes from your disc. The game boots through the logos to the title, with its sound. Its calls
to the Dolphin SDK, MusyX and its network stack land on sonarlib's kits. Its drawing calls land on stubs until
sonarlib's renderer takes them (step 15), so the window shows only the game's clear color. What comes next is in
[docs/architecture.md](docs/architecture.md), under Steps.

## Getting it

```sh
git clone --recurse-submodules git@github.com:zeroz41/project-osp.git
```

Put your own copy of the game's disc image in `decomp/orig/GPOE8P/`. Any format the decompilation takes works: ISO,
GCM, RVZ, WIA, GCZ or CISO. A link to an image kept elsewhere works too. The disc is never committed.

You need:

- CMake 3.28 or newer, Ninja, git;
- Python 3.11 or newer, with clang's Python bindings (`clang-libs` on Arch, or `pip install libclang`);
- GCC or Clang, for C11 and C++20 (tested: GCC 16.2 and Clang 23.1). MSVC is not supported: sonarlib's
  `sonar::legacy`, which compiles the game's units as CodeWarrior did, takes GCC's and Clang's extensions;
- SDL 3.4, or the build fetches it.

## Building

```sh
./osp build
./osp test
./osp gate
```

`build` fetches what is missing and builds:

- the decompilation, if the clone skipped it;
- sonarlib, at the commit this repository pins.

On a 64-bit host the build runs sonarlib's `host64` rewrite pass. As the build runs, it widens the decompilation's
integers that hold addresses, and their casts, to the host's pointers, in the build directory, so the port carries no
edit for them. `./osp build --no-host64` leaves it out, as a 32-bit target such as the Dreamcast would, and
`./osp build --host64` turns it back on.

On every host the build also runs sonarlib's `layout` rewrite pass. Where the decompilation reads or writes a record
at the console's raw offset, `*(u32 *)((u8 *)this + 0x10)`, it names the field there, and where it allocates a record
by the console's size, it names the record's `sizeof`, so the code still finds its fields once they move on the host.
`./osp build --no-layout` leaves it out and `--layout` turns it back on. Each choice stays until it is changed, and
`test` and `gate` take the same options.

`./osp build --clang` and `./osp test --clang` build with Clang, in `build-clang/`, beside the default compiler's
`build/`.

`test` builds and runs the tests. They check that:

- the decompilation is untouched at its pinned commit, and each edit is in place;
- each of the game's units preprocesses on the host and reaches none of the decompilation's own C library headers;
- with `host64`, no unit, as it compiles, still converts an address through a 32-bit integer;
- the game's math library, MSL's, compiles and calls none of the host's math functions;
- the whole game links, with every name it uses defined, and its static constructors run;
- the game's functions whose results depend on the CPU's byte order give the console's results;
- CRI's ADX middleware reads ADX streams and ACX tables, big-endian, as the console did: their headers, footers,
  tables and frames, written by the test, and with your disc in `decomp/orig/GPOE8P/`, its `TITLE.adx`, `bass.acx`
  and `SMPL_MEM.ACX` decoded whole, each sample checked;
- the game's math functions give the results they should, through the SDK's `math.h`;
- the layouts of the SDK's, MusyX's and the network stack's records, as the game's headers declare them, are the
  kits';
- every SDK function the game calls has a definition, and the game's SDK calls, its MusyX runtime and its own network
  code, on the loopback, work on the kits;
- the C fallbacks of the game's assembly give the assembly's results, and the drawing stubs answer as they should;
- the game's global `new` and `delete` take the game's heap or the host's, by the thread and the time, and give each
  block back to the heap it came from;
- with `osp.pkg`, the game boots to the title the same way on two runs, with its sound, and its window runs with the
  settings file left as it was. Without the package these two are skipped.

`gate` is the gate that every change passes, and the one `update` runs: `test` by the default compiler, then by Clang.

`./osp` alone lists every command.

To build against your own sonarlib checkout, set it for one command: `SONARLIB_DIR=~/src/sonarlib ./osp build`.

## Playing

```sh
./osp import
./osp play
```

`import` reads your disc in `decomp/orig/GPOE8P/` and writes `osp.pkg`, the package the game loads. `play` builds,
then runs the game in a window from it. It prints where your settings file is, `settings.toml`, which keeps what you
change in the overlay. `play` takes these options:

- `--ticks <n>`: ends the run after the game's first n frames;
- `--user-dir <dir>`: keeps the settings and the GPU's pipeline cache under `<dir>` instead of your user directories;
- `--set <key>=<value>`: a setting for this run, over the settings file. It is never saved;
- `--virtual`: a window that shows nowhere, for the tests;
- `--headless --ticks <n>`: no window, deterministic, on sonarlib's null sinks, each frame hashed, for the tests.

The keyboard is controller 1, and each gamepad takes the next free one. On the keyboard, W A S D is the control stick,
I J K L the C-stick, Space A, Left Shift B, E X, Q Y, R Z, Return Start, the arrow keys the D-pad, and 1 and 3 L and R.
F1 shows sonarlib's overlay, with the settings and the controls, and F11 or Alt+Enter switches to fullscreen.

Until step 15 the window shows only the game's clear color. The game runs behind it: the keys reach it, and its sound
plays.

## Taking the decompilation's new work

```sh
./osp update
```

`update` moves the decompilation to the head of the branch `port.toml` names. It merges each of the port's edits
into the new code and runs the gate. If anything fails, nothing changes. When it passes, commit `decomp` and
`port.lock` with the files it merged.

That branch is pso-decomp's `master`. A change the port needs from the decompilation goes to pso-decomp first,
keeping the match ([CONTRIBUTING.md](CONTRIBUTING.md)), and reaches the port with the next `update`. A 64-bit cast
does not: `host64` makes it as the port builds, however upstream's code changes, and `layout` does the same for a
raw offset at a field.

A `git pull` of this repository can bring a new pin and leaves `decomp` where it was; the next `./osp` command
moves it to the pin, unless it holds changes of its own.

`./osp update <commit>` moves to a commit of another of pso-decomp's branches, one not merged yet. Until `master` has
that commit, `./osp update` alone refuses to move back to `master`'s older head.

## How it is made

The decompilation is never edited. Every change the port makes is one of these:

- a whole function, overridden by its address;
- a whole header, shadowed;
- a whole unit, replaced;
- on a 64-bit host, the integers that hold addresses and their casts, widened by sonarlib's `host64` pass as the
  build runs;
- the raw offsets at a field and the allocations by the console's size, named by sonarlib's `layout` pass as the
  build runs.

Each change is tagged with its kind. Only the port's seam files and its adapter, the program's `main`, call
sonarlib's systems. The game's code calls the SDK and its middleware by their original names, which sonarlib's kits define. A few
of sonarlib's headers reach the game's code with no such call: the console's types, compiler, math and byte order. See
[docs/architecture.md](docs/architecture.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). The game's data is never in this repository.
