# Contributing

## The gate

Every commit passes `./osp test`. When you move the decompilation, `./osp update` runs the gate itself.

## Where a change goes

Put each change in the first of these places that can hold it.

1. **The decompilation, upstream.** A change that keeps the match goes to pso-decomp, not here:
   - a type fixed;
   - a name;
   - a size assert guarded for CodeWarrior.

   The port then picks it up with `./osp update`. A pointer stored in a 32-bit integer needs no change anywhere:
   sonarlib's `host64` pass widens it as the port builds, and its `layout` pass names a field read at a raw offset
   ([docs/architecture.md](docs/architecture.md)).
2. **sonarlib.** Behavior that any GameCube game could use goes there, never only here:
   - an SDK module;
   - middleware that other games ship;
   - a file format;
   - an enhancement.
3. **This repository**, in one of its edit forms ([docs/architecture.md](docs/architecture.md)):
   - `./osp new <address> <kind>` overrides a function;
   - `./osp shadow <header> <kind>` shadows a header;
   - a unit named in `port.toml`'s `units.replace` is replaced, with its code in `seam/`.

Every edit has one kind:

| Kind | Use it for |
|---|---|
| `seam` | Where the game meets the console. |
| `portability` | 64-bit, endianness, the compiler. |
| `interpolation` | Hooks for frame rates other than the original's. |
| `enhancement` | Something new for the player. It has a `sonar.*` setting that turns it off. |
| `change` | Anything else that alters the game. |

`./osp status` counts the edits by kind. `./osp check` proves that the decompilation is untouched.

## Commits

- One short line, in the imperative: "Shadow the SDK's types for the host".
- One change a commit.
- The gate passes at every commit.
