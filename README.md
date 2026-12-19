# re:burst

***disclaimer: WORK IN PROGRESS. Pre-release, non-release-candidate code.***

re:burst is Phantasy Star Online Blue Burst, ported in full into the GameCube game's engine, with a full Blue Burst
kit in [sonarlib](https://github.com/zeroz41/sonarlib) and the Blue Burst client's API accounted for. It is planned.

This repository currently only builds its GameCube sub-build, **pre:burst**: a native PC port of Phantasy Star Online
Episode I & II Plus (GameCube, USA, `GPOE8P`), the engine re:burst builds on. It compiles the game's own code, from
the [pso-decomp](https://github.com/zeroz41/pso-decomp) decompilation, on sonarlib, a library for native ports of
GameCube games. The `./preburst` commands below build and run it. Both stages are planned within this repo with the
same codebase.

`./preburst build` compiles the same against the pinned sonarlib version and pinned pso-decomp submodule.
`./preburst play` opens a window and runs the game's own `main` from the package. `./preburst import` imports assets
from your disc into a standardized layout that will support both GC and BB asset types.


Calls to the Dolphin SDK, MusyX and its network stack land on sonarlib's kits. Its screen draws,
the 2D of the logos, the agreement, the title, the menus, the maker and the town's HUD, reach sonarlib's renderer
through seams on its Ninja kit, with no GX translation and no TEV interpretation. Any leftover GX calls from original 
codebase are either ignored or not fully converted to combined custom gpu sink.


## Getting it

```sh
git clone --recurse-submodules https://github.com/zeroz41/project-osp.git
```

Put your own copy of the game's disc image in `decomp/orig/GPOE8P/`, as an ISO or GCM, the disc's own bytes. A link
to an image kept elsewhere works too. The disc is never committed. The decompilation also takes RVZ, WIA, GCZ and
CISO, but the importer reads only the disc's own bytes: Dolphin's Convert File turns those into an ISO.

You need:

- CMake 3.28 or newer, Ninja, git;
- Python 3.11 or newer, with clang's Python bindings (`clang-libs` on Arch, or `pip install libclang`);
- GCC or Clang, for C11 and C++20 (tested: GCC 16.2 and Clang 23.1). MSVC is not supported: sonarlib's
  `sonar::legacy`, which compiles the game's units as CodeWarrior did, takes GCC's and Clang's extensions;
- for ray traced shadows (the default on Linux and Windows), what SDL3 needs to build from source: the build fetches
  sonarlib's pinned SDL and its ray query patches. `./preburst build --no-rays` (the default on macOS) takes an
  installed SDL 3.2 or newer instead, or fetches SDL from source if none is installed, and draws
  `sonar.video.shadows = rays` as shadow maps.
- SDL-GPU doesn't support ray tracing. We patch this in.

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

The following examples only exist due to still remaining decompilation debt, that is being cleaned up

-------------------------------Start ex
 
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

-----------------------------End ex

`./preburst build --clang` and `./preburst test --clang` build with Clang, in `build-clang/`, beside the default
compiler's `build/`.

`./preburst test` runs several tests at once: one for each processor the shell may use, as long as its memory holds
3 GiB for each (a headless run on lavapipe peaks near 2.6 GiB). `--jobs <n>` sets how many; `gate` takes it too.
The tests that build in the tree or write its `sl_port` folder take one lock and run one at a time.

`./preburst sanitize` builds with Clang under AddressSanitizer and UndefinedBehaviorSanitizer, in `build-asan/`, and
runs each test on it, going on past each report. It finds by class what the console let pass and the host does not:
see [docs/development.md](docs/development.md#sanitizers).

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
the release the package is about 1.9 GB.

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
./preburst build
./preburst import
./preburst play
```

## Legacy Fixed-Function Sink & Dreamcast (KallistiOS PowerVR2)

sonarlib includes a shared legacy fixed-function console sink (`SL_GPU_BACKEND_GL1` / `FixedSink`, zero FBOs, zero
shaders, native triangle strips, 16-bit & VQ texture packing, frustum culling, CPU skinning/lighting, hardware
antialiasing, and FBO-less RmlUi menus with compact console fonts) backed by native KallistiOS PowerVR2 (`PvrDriver`)
on Dreamcast and `Gl1Driver` on GameCube/Wii (`opengx`), PSP (`pspgl`), 3DS (`picaGL`), PS2 (`ps2gl`), PS Vita
(`vitaGL`), and desktop GL 1.2.

- **Test the legacy fixed-function console renderer on desktop Linux today:**
  ```sh
  ./build/preburst_port --package preburst.pkg --backend gl1
  ```
  Or build the shader-less legacy profile (`SONAR_GPU_PROFILE=legacy`, `SONAR_UI_COMPACT_FONTS=ON`):
  ```sh
  cmake --preset legacy-gl1 -DSONARLIB_DIR=../sonarlib
  cmake --build --preset legacy-gl1
  ```
- **Optional Dreamcast (KallistiOS) CMake target & CDI (stock 16 MB Dreamcast hardware):**
  1. Build the native 32-bit host importer & `sl-package` (`dreamcast-import` preset; matches SH-4's 32-bit little-endian ABI) and pack the PSO assets into a seekable LZ4-block format v2 package (`--exclude-ext .sfd` drops 331 MiB of unplayed Sofdec FMVs, shrinking `preburst.pkg` from 1.27 GiB to **942 MiB** and `preburst-dc.cdi` from 1.53 GB to **~1.1 GB**):
     ```sh
     cmake --preset dreamcast-import -DSONARLIB_DIR=../sonarlib
     cmake --build --preset dreamcast-import
     ./build-dreamcast-import/preburst-import --disc "decomp/orig/GPOE8P/Phantasy Star Online Episode I & II Plus (USA).iso" \
       --out build-dreamcast-import/preburst-raw.pkg --cache import-cache-dc --jobs $(nproc)
     ./build-dreamcast-import/_deps/sonarlib-build/tools/sl-package pack --exclude-ext .sfd \
       build-dreamcast-import/preburst-raw.pkg build-dreamcast-import/preburst.pkg
     ./build-dreamcast-import/_deps/sonarlib-build/tools/sl-package verify build-dreamcast-import/preburst.pkg
     ```
  2. Build the Dreamcast SH-4 ELF and self-booting CDI bundling `1ST_READ.BIN` + `/cd/preburst.pkg` using a local KallistiOS install (`mkdcdisc`, `python3-clang`; uses KOS's built-in PowerVR2 API directly, no GLdc required):
     ```sh
     source /opt/toolchains/dc/kos/environ.sh
     cmake --preset dreamcast-kos -DSONARLIB_DIR=../sonarlib
     cmake --build --preset dreamcast-kos --target preburst-dreamcast-cdi -j$(nproc)
     ```
     Or with zero host SDK install using [cmake/Containerfile.dreamcast](cmake/Containerfile.dreamcast) (extends
     `docker.io/kallistios/dc-kos-toolchain:latest` with `clang19` + `py3-clang19` for `sl_port.py`):
     ```sh
     podman build -f cmake/Containerfile.dreamcast -t preburst-dc-toolchain cmake
     podman run --rm --userns=keep-id -v "$PWD/..:/ws" -w /ws/pso-sonarlib preburst-dc-toolchain bash -c \
       "cmake --preset dreamcast-kos -DSONARLIB_DIR=/ws/sonarlib && \
        cmake --build --preset dreamcast-kos --target preburst-dreamcast-cdi -j\$(nproc)"
     ```
     Pass `-DPREBURST_DREAMCAST_PACKAGE=/path/to/preburst.pkg` to bundle a package from a different location.
  3. Run in Flycast on **stock 16 MB Dreamcast specs** (`Dreamcast.RamMod32MB = no`, the default).

### Dreamcast Hardware Readiness

The full `psov3` (Episode I & II Plus) Dreamcast SH-4 ELF (`build-dreamcast/preburst_port.elf`, **~5.94 MiB** static
footprint with `-Os`, `--gc-sections`, `-fno-exceptions`, 2-slot direct-present `Renderer`, native KOS PowerVR2
`PvrDriver` under the shared `FixedSink`, and `SONAR_WITH_UI=OFF`) and self-booting disc image
(`build-dreamcast/preburst-dc.cdi`, **~1.1 GB** with `--exclude-ext .sfd` for Flycast, GDEMU, or MODE) target
**stock, unmodded Dreamcast hardware (16 MB Main RAM, 8 MB PowerVR2 VRAM, 2 MB AICA Sound RAM)**:

- **Main RAM (16 MB stock)**: 2-slot direct-present `Renderer` + compact console capacities leave **~7.9 MiB free
  Main RAM** (`free_top = 8,132 KiB`) at game boot in a unified heap shared seamlessly across PSO, `PvrDriver`,
  `FixedSink`, models, and VMU saves (~815 KiB free remaining inside Principal's Office with 0 OOMs).
- **Sound RAM (2 MiB physical AICA Sound RAM vs GameCube's 16 MiB ARAM)**: Unlike GameCube's 16 MiB ARAM (which
  original MusyX assumed), Dreamcast only has **2 MiB of AICA Sound RAM** (with ~1.4–1.5 MiB free after KOS's AICA
  driver and stream buffer headroom). `kits/newsyx` (`SL_NEWSYX_USE_AUX_RAM | SL_NEWSYX_NO_AUX`, 32 voices, 1 studio)
  caches hot SFX banks directly in that 2 MiB AICA Sound RAM via `sl_mem_aux_alloc` and streams any overflow directly
  from `game:files/sound.bin` through a 32 KiB shared LRU VFS cache with **0 KiB Main RAM staging** (~0.3% SH-4 CPU).
  Separate non-audio GameCube `AR*` assets (`PlyMotionData.rlc`, `Ask_n.dic`, `TSetManager`) are mapped by
  `kits/dolphin_sdk` using zero-copy VFS file windows and lazy 16 KiB demand pages instead of allocating a 16 MiB ARAM
  buffer.
- **PowerVR2 VRAM (8 MB)**: 100% dedicated to `PvrDriver` (**5,485 KiB free texture VRAM**, zero VRAM theft), streaming
  vertices directly to PowerVR2 Store Queues via SH-4 `XMTRX`/`ftrv` with an L1 vertex cache, direct `pvr_mem_malloc`
  management, twiddled 16-bit and PowerVR2 VQ textures, and native-resolution textures up to 512×256.
- **Audio, Input & Saves**: `sonar::kit_newsyx` (full clean-room MusyX 2.0 replacement, 32 voices, 1 studio,
  `SL_NEWSYX_NO_AUX`) driving native 32,029 Hz stereo AICA audio with zero original MusyX runtime units linked, Maple
  controller input, LZ4-compressed VMU saves (`/vmu/a1`), and the RmlUi-layout server/license menu rendered via native
  PSO windows.
- **Media**: Fitting on a physical 700/800 MB CD-R would additionally require lossy downsampling of the 515 MiB of
  44.1/48 kHz `.adx`/`.afs` music archives.


## Taking the decompilation's new work

```sh
./preburst update
```

`update` moves the decompilation to the head of the branch `port.toml` names. It merges each of the port's edits
into the new code and runs the gate. If anything fails, nothing changes. When it passes, commit `decomp` and
`port.lock` with the files it merged.

That branch is pso-decomp's `master`. A change the port needs from the decompilation goes to pso-decomp first,
keeping the match, and reaches the port with the next `update`. A 64-bit cast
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
[docs/architecture.md](docs/architecture.md)

## Contributing

No contributing guide on purpose currently. Finding and fixing blatant issues, adding wanted features that align with
the game's current direction, or reporting issues all would help and will be accepted case by case.

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). The game's data is never in this repository.
