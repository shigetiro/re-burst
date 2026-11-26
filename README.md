# Project OSP

A native PC port of Phantasy Star Online Episode I & II Plus (GameCube, USA, `GPOE8P`). It compiles the game's own
code, from the [pso-decomp](https://github.com/zeroz41/pso-decomp) decompilation, on
[sonarlib](https://github.com/zeroz41/sonarlib), a library for native ports of GameCube games.

Nothing runs yet. The build compiles the game's math library and checks the port's layout, and that each of the
game's units finds its headers on the host. What comes next is in [docs/architecture.md](docs/architecture.md), under
Steps.

## Getting it

```sh
git clone --recurse-submodules git@github.com:zeroz41/project-osp.git
```

Put your own copy of the game's disc image in `decomp/orig/GPOE8P/`. Any format the decompilation takes works: ISO,
GCM, RVZ, WIA, GCZ or CISO. A link to an image kept elsewhere works too. The disc is never committed.

You need:

- CMake 3.28 or newer, Ninja, git;
- Python 3.11 or newer, with clang's Python bindings (`clang-libs` on Arch, or `pip install libclang`);
- a C and C++ compiler;
- SDL 3.4, or the build fetches it.

## Building

```sh
./osp build
./osp test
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
`test` takes the same options.

`test` builds and runs the gate that every change passes. It checks that:

- the decompilation is untouched at its pinned commit, and each edit is in place;
- each of the game's units preprocesses on the host and reaches none of the decompilation's own C library headers;
- with `host64`, no unit, as it compiles, still converts an address through a 32-bit integer;
- the game's math library, MSL's, compiles and calls none of the host's math functions;
- the game's math functions give the results they should, through the SDK's `math.h`.

`./osp` alone lists every command.

To build against your own sonarlib checkout, set it for one command: `SONARLIB_DIR=~/src/sonarlib ./osp build`.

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

Each change is tagged with its kind. Only the port's seam files call sonarlib. See
[docs/architecture.md](docs/architecture.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). The game's data is never in this repository.
