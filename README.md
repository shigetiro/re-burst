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

`test` builds and runs the gate that every change passes. It checks that:

- the decompilation is untouched at its pinned commit, and each edit is in place;
- each of the game's units preprocesses on the host and reaches none of the decompilation's own C library headers;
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

Until pso-decomp takes the changes this port needs from it, that branch is `osp` in `decomp/`: upstream's `master`
and those changes, each keeping the match. When pso-decomp has them, `port.toml` names `origin` and `master` again.

## How it is made

The decompilation is never edited. Every change the port makes is one of these:

- a whole function, overridden by its address;
- a whole header, shadowed;
- a whole unit, replaced.

Each change is tagged with its kind. Only the port's seam files call sonarlib. See
[docs/architecture.md](docs/architecture.md) and [CONTRIBUTING.md](CONTRIBUTING.md).

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). The game's data is never in this repository.
