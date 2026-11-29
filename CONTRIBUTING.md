# Contributing

## The gate

Every commit passes `./preburst gate`: the tests built by the default compiler, then by Clang. Code that one of them
rejects, or that links under one only, does not go in. When you move the decompilation, `./preburst update` runs the
gate itself.

## The rules

The reasons are in [docs/architecture.md](docs/architecture.md), The rules.

- **The decompilation is never edited**, in `decomp/` or anywhere else the port builds it. What the port finds
  wrong there goes to pso-decomp and comes back with `./preburst update`.
- **The game's code never calls sonarlib.** It calls the SDK and its middleware by their original names, which
  sonarlib's kits define. Only the port's seams, `seam/`'s files and the overrides of kind `seam`, its adapter, and
  its tests call sonarlib's systems.
- **One main.** The adapter, `adapter/preburst_port.c`, is the program's only `main` and the only code that starts
  sonarlib and its kits. The game's `main` runs on the game thread as `preburst_game_main`, and a test that needs the
  game running runs `preburst_port`.
- **No GX translation and no TEV interpretation.** The game's drawing reaches sonarlib's renderer through kits such
  as `kits/ninja` and through seams, never through a layer that takes the console's GX commands. GX's stubs in
  `seam/` stand in for the GX calls no override has moved to a seam yet, until step 17, and the port never links a
  GX front end.
- **Assembly is overridden in C.** A function that the decompilation has only in assembly gets an override that
  follows it, written on sonarlib's instructions of the console (`sonar/legacy/fp.h`, `sonar/legacy/math.h`) and
  checked by `preburst_asm`.
- **Addresses and offsets are the build's.** Never widen an integer that holds an address, or name a raw offset, by
  hand: sonarlib's `host64` and `layout` passes do that as the build runs, and `--no-host64` leaves `host64` out for
  a 32-bit target.
- **Byte order by what is swapped.** A swap of a field of memory stays one between little-endian data and the CPU. A
  value the game built from bytes and then swapped, and a buffer worked on in the CPU's words, are overridden to read
  as the console does ([docs/architecture.md](docs/architecture.md), 64-bit and the host).

## Where a change goes

Put each change in the first of these places that can hold it.

1. **The decompilation, upstream.** A change that keeps the match goes to pso-decomp, not here:
   - a type fixed;
   - a name;
   - a size assert guarded for CodeWarrior.

   The port then picks it up with `./preburst update`. A pointer stored in a 32-bit integer needs no change anywhere:
   sonarlib's `host64` pass widens it as the port builds, and its `layout` pass names a field read at a raw offset
   ([docs/architecture.md](docs/architecture.md)).
2. **sonarlib.** Behavior that any GameCube game could use goes there, never only here:
   - an SDK module;
   - middleware that other games ship;
   - a file format;
   - an enhancement.
3. **This repository**, in one of its edit forms ([docs/architecture.md](docs/architecture.md)):
   - `./preburst new <address> <kind>` overrides a function;
   - `./preburst shadow <header> <kind>` shadows a header;
   - a unit named in `port.toml`'s `units.replace` is replaced, with its code in `seam/`.

Every edit has one kind:

| Kind | Use it for |
|---|---|
| `seam` | Where the game meets the console. |
| `portability` | 64-bit, endianness, the compiler. |
| `interpolation` | Hooks for frame rates other than the original's. |
| `enhancement` | Something new for the player. It has a `sonar.*` setting that turns it off. |
| `change` | Anything else that alters the game. |

`./preburst status` counts the edits by kind. `./preburst check` proves that the decompilation is untouched.

## Style

The port's own code, in `seam/`, `adapter/` and `importer/`, follows `.clang-format`, which is sonarlib's style:
`clang-format -i <file>`. An override and a shadow keep the form of the decomp's function or header they replace, so
that the two compare line for line, and the `.clang-format` in `override/` and `include/` turns formatting off.

## Commits

- One short line, in the imperative: "Shadow the SDK's types for the host".
- One change a commit.
- The gate passes at every commit.
