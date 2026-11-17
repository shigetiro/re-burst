# pso-sonarlib

A native port of Phantasy Star Online Episode I & II Plus (GameCube, USA, `GPOE8P`), built from the
[pso-decomp](https://github.com/zeroz41/pso-decomp) decompilation on [sonarlib](https://github.com/zeroz41/sonarlib).

The decompilation is the submodule `decomp/`, pinned to one commit, and the port never edits it. Every change the
port needs lives in this repository's own files, so pulling the decompilation's new work is a merge of those files
alone. sonarlib is the submodule `sonarlib/`, pinned the same way. The layout and its tools are described in
sonarlib's `docs/porting-model.md` (Where a port lives) and `docs/steps/m7-port-layout.md`.

Nothing compiles yet. The repository was started before the decompilation is matched, so that the port keeps up
with it from the start. `status` lists what stands between it and a build: the units with no source yet. Compiling
the units, with the port's kits (Ninja, Ginja's models, MusyX and CRI's ADX), is a milestone of its own.

## Getting it

```sh
git clone --recurse-submodules <this repository> pso-sonarlib
```

Put your own copy of the game's disc image in `decomp/orig/GPOE8P/` (any format the decompilation takes: ISO, GCM,
RVZ, WIA, GCZ or CISO). The decompilation's git ignores it, and it is never committed. A link to an image
kept elsewhere works too.

You need CMake 3.25 or newer, Ninja, Python 3.11 or newer, git, and clang's Python bindings with libclang
(`clang.cindex`: on Arch, `clang-libs`; elsewhere your system's clang Python package, or `pip install libclang`).

## Building

```sh
cmake --workflow --preset gate
```

This configures into `build/gate`, runs the decompilation's own configure (its `configure.py --target psov3` and
the DOL's split) when it is missing or out of date, checks the port against its lock, and runs the tests:
`pso_check` and `pso_status`.

## The files

| Path | What it is |
|---|---|
| `decomp/` | The decompilation, a submodule. Never edited. |
| `sonarlib/` | sonarlib, a submodule. |
| `port.toml` | The manifest: the decompilation's path, config, branch, configure commands and include roots, the units the port replaces or leaves out, and the gate. |
| `port.lock` | The pin: the decompilation's commit, and where each edit's original was at it. Written by `sl_port.py`, never by hand. |
| `override/` | Overridden functions, one a file, each starting with its tag: `// sonar-override: <module> <address> <kind>`. |
| `include/` | Shadowed headers, at the include path of the header they replace, each starting with `// sonar-shadow: <kind>`. |
| `seam/` | Replaced units and the port's own code: where it calls sonarlib and its kits. |

Each edit has one kind: `seam`, `portability`, `interpolation`, `enhancement` or `change`.

## The rule

The decompilation is never edited. A change the port needs is one of these:

- **an overridden function:** the whole function, in `override/`;
- **a shadowed header:** a whole header, in `include/`;
- **a replaced unit:** a whole source file, named in `port.toml`'s `units.replace`, its code in `seam/`.

An edit that would keep the matching build matching, such as a fixed type or a name, goes to the decompilation
upstream instead.

## Commands

Run from the repository's root. `sl_port.py` is `sonarlib/tools/port/sl_port.py`.

```sh
python3 sonarlib/tools/port/sl_port.py status                    # units, matched, with source, missing; the edits
python3 sonarlib/tools/port/sl_port.py show <module> <address>   # a function's symbol, unit and definition
python3 sonarlib/tools/port/sl_port.py new <module> <address> <kind> [<file>]   # override a function
python3 sonarlib/tools/port/sl_port.py shadow <include path> <kind>             # shadow a header
python3 sonarlib/tools/port/sl_port.py check                     # the pin, the decompilation untouched, the edits
python3 sonarlib/tools/port/sl_port.py update [<commit>] [--dry-run]            # move the pin
```

`<module>` is `psov3`, the game's DOL, `PsoV3.dol`, by the name in its `config.yml`; `<address>` is the
function's address, `0x...`.

`show`, `new` and `update` parse a function's source with clang, with the decompilation's own compile command. Its
code is written for CodeWarrior, so clang may report errors in it: they are printed as one warning a source and do
not stop a function being found.

## Moving the pin

```sh
python3 sonarlib/tools/port/sl_port.py update            # to the head of decomp's branch, master
```

`update` locates each edit's original again at the new commit by its address, merges each original that changed
into the port's edit three ways, and moves a shadowed header with a renamed original. Then it checks the new commit
out, writes the merged files and the new lock, and runs the gate. If anything fails, it restores everything and
changes nothing. A merge that conflicts is left in `.sl_port/update/`. Resolve it there and run
`update --resolved .sl_port/update`. When it passes, commit the changed files, `port.lock` and the submodule
together.

## License

GPL-3.0-or-later, as sonarlib. The game's data is never in this repository.
