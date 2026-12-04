# re:burst

> **Work in progress.** Pre-release code. Expect missing features and breakage.

re:burst is a planned port of Phantasy Star Online Blue Burst onto the GameCube game's engine, with a Blue Burst kit
in [sonarlib](https://github.com/zeroz41/sonarlib) covering the Blue Burst client's API.

This repository builds the first stage, **pre:burst**: a native PC port of Phantasy Star Online Episode I & II Plus
(GameCube, USA, `GPOE8P`). It compiles the game's code from [pso-decomp](https://github.com/zeroz41/pso-decomp), a
fully matched decompilation, and runs it on sonarlib, a library for native ports of GameCube games. There is no
emulator involved.

## Status

Working:

- Boot: logos, the agreement and the title screen, with sound.
- The menus and the character maker. Characters save to a memory card file.
- Offline: Pioneer 2 and every floor of both episodes load. Fights are tested in the Forest.
- The 2D and most of the 3D draw through sonarlib's renderer.

Not yet:

- Online play. The lobby's files aren't converted yet, so the game stops there and names the missing file.
- Movies. The opening movie is skipped.
- Draws that still go through GX calls no seam has replaced yet. Those calls are ignored.
- Blue Burst itself (re:burst).

## Features

Each one can be turned off in the overlay (F1). The `original` video preset gives the console's picture.

- Any frame rate: objects are interpolated between the game's 30 Hz ticks.
- Widescreen (16:9 and 21:9) with the HUD anchored to the screen edges, and an adjustable UI scale.
- Ray-traced shadows, ambient occlusion, and added lights from techniques, lamps and glows.
- Adjustable draw distance.
- Skippable logos: Start or A skips each one.

## Requirements

- CMake 3.28 or newer, Ninja, git
- Python 3.11 or newer, with clang's Python bindings (`clang-libs` on Arch, or `pip install libclang`)
- GCC or Clang with C11 and C++20 (tested with GCC 16.2 and Clang 23.1). MSVC is not supported: sonarlib's
  `sonar::legacy`, which compiles the game as CodeWarrior did, relies on GCC and Clang extensions.
- For ray-traced shadows (the default), what SDL 3.4 needs to build from source. The build fetches sonarlib's pinned
  SDL with its ray query patches. `./preburst build --no-rays` uses a plain SDL 3.4 instead, installed or fetched, and
  draws shadow maps.

## Getting started

```sh
git clone --recurse-submodules git@github.com:zeroz41/project-osp.git
cd project-osp
# copy your disc image to decomp/orig/GPOE8P/
./preburst build
./preburst import
./preburst play
```

### The disc

Put your own copy of the disc in `decomp/orig/GPOE8P/` as an ISO or GCM. A symlink to an image kept elsewhere works
too. The importer reads plain images only, so convert RVZ, WIA, GCZ or CISO to ISO first with Dolphin's Convert File.
The disc is never committed.

### Importing

`./preburst import` writes `preburst.pkg` (about 1.9 GB), the package the game reads its files from. It checks that
the disc is `GPOE8P` revision 2 and that each file it converts matches the release by SHA-1. Each file is converted,
copied as is, or left out, by a rule in `importer/rules.cpp`.

- `import-cache/` keeps the converted files, so importing again with the same importer build only converts what
  changed.
- `./preburst build` imports again on its own when the importer is newer than `preburst.pkg`.
- `./preburst import <source>` imports another image, or a directory with the disc's `sys/` and `files/`.
- A file the port can't convert yet is recorded as pending. If the game opens one, it stops and names the file.
  `./preburst status` lists them.

`preburst.pkg` and `import-cache/` are never committed.

## Playing

The keyboard is controller 1. Each gamepad takes the next free controller.

| Key | Button |
|---|---|
| W A S D | Control stick |
| I J K L | C-stick |
| Space | A |
| Left Shift | B |
| E | X |
| Q | Y |
| R | Z |
| Return | Start |
| Arrow keys | D-pad |
| 1 / 3 | L / R |

F1 opens sonarlib's overlay, with the settings and the controls. F11 or Alt+Enter switches to fullscreen.

On the first run, while the memory card is new, the game shows the trial agreement and asks for the time. Press Up
then Space to agree, and Space to accept the time.

`./preburst play` takes these options:

- `--set <key>=<value>`: a setting for this run only. It is never saved.
- `--user-dir <dir>`: keep settings, saves and caches under `<dir>` instead of your user directories.
- `--size <width>x<height>`: open the window at that size. The default is 1280x960.
- `--ticks <n>`: quit after the game's first n frames.
- `--record <file>`: record the run so `./preburst replay <file>` can play it again. A recorded run is offline.

`--virtual` and `--headless` are for the tests.

### Files

- Settings: `settings.toml`. `play` prints its path and the overlay shows it.
- Memory card: `card-a`, in your user directory.
- Logs and crash reports: `logs/` in your user directory, on Linux `~/.local/share/sonarlib/preburst/logs/`. The
  last five of each are kept. A crash report names the port's version, the stack and what the game was doing.

## Building

```sh
./preburst build    # fetch what is missing and build
./preburst test     # run the tests
./preburst gate     # what every change passes: the tests with GCC, then with Clang
```

`./preburst` alone lists every command.

- `--clang` builds with Clang, in `build-clang/` next to the default compiler's `build/`.
- `--no-rays` builds without ray tracing, as above.
- `SONARLIB_DIR=~/src/sonarlib ./preburst build` builds against your own sonarlib checkout for one command.

The build also runs rewrite passes over the decompilation's code in the build directory, so it runs on the host
without edits. The passes, the test options, the sanitizers and the other development commands are in
[docs/development.md](docs/development.md).

## Updating the decompilation

```sh
./preburst update
```

`update` moves `decomp` to the head of pso-decomp's `master`, merges the port's edits into the new code and runs the
gate. If anything fails, nothing changes. When it passes, commit `decomp`, `port.lock` and the merged files.

A change the port needs from the decompilation goes to pso-decomp first, and must keep the decompilation matching.
See [docs/development.md](docs/development.md#updating-the-decompilation) for the details.

## How it works

The game's calls to the Dolphin SDK, MusyX and its network stack land on sonarlib's kits, which implement them under
their original names. There is no GX emulation: seams on sonarlib's Ninja kit hand the game's draws to sonarlib's
renderer directly, with no GX translation and no TEV interpretation.

The decompilation is never edited. Every change the port makes is one of these:

- a function overridden by its address (`override/`)
- a header shadowed (`include/`)
- a unit replaced (`seam/`)
- a rewrite pass the build runs over a copy of the code

Each change is tagged with its kind. See [docs/architecture.md](docs/architecture.md).

## Contributing

There is no contributing guide, on purpose, for now. Fixing obvious issues, adding wanted features that fit the
game's current direction, or reporting issues all help, and are accepted case by case.

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). The game's data is never in this repository.
