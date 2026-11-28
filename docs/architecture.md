# Architecture

Project OSP compiles Phantasy Star Online Episode I & II Plus's own code for PC and runs it on sonarlib. The code
comes from the decompilation, which the port never edits. sonarlib replaces the console under it. The rules come
from [sonarlib's porting guide](https://github.com/zeroz41/sonarlib/blob/master/docs/porting.md). This page says how
they apply here.

## The layers

```
decomp/          the game's code, as pso-decomp has it; never edited
include/         headers the port shadows, each at the include path of the one it replaces
override/        functions the port overrides, one a file, found by their address
seam/            the port's own units: the few names of MSL's that the game uses, in place of MSL's units, and
                 until steps 15 and 17, GX's stubs (osp_seam); the frame, the heap and the boot (osp_boot)
adapter/         the program's main (osp_port): it starts sonarlib and the kits and runs the game's main
importer/        osp-import, which reads the player's disc and writes the package the game reads its files from
sonarlib         fetched by the build: core (drawing, audio, input, saves, settings, frame pacing),
                 kits (one for each SDK module or middleware, for any game that uses it)
```

The game's code calls the SDK and its middleware by their original names, as it did on the GameCube. sonarlib's
kits define those names on its core, and the seam files the few that no kit has. The game's own code never calls
sonarlib, and nothing in sonarlib knows about this game.

The game's `main` returns nothing, and C++ on the host would take it for the program's. The build compiles every game
unit with `main=osp_game_main`, so the game's `main` has a name of its own, which the adapter calls.

## The adapter

`adapter/osp_port.c` is the program's `main`, and the only file of the port that is not the game's, a seam's or an
override's. Its options are in [README.md](../README.md), Playing. It starts sonarlib in the order Animal Crossing's
port does:

1. sonarlib; in a window, the file system with the player's directories, the settings from `settings.toml` with each
   `--set` over them for the run, and the window system;
2. the renderer, on the GPU in a window and on the null sink headless; the package mounted as `game:`, from the
   importer `osp` at its version, which refuses a package from another; input; os, deterministic headless;
3. audio, on the main thread, with MusyX's frame of 160 samples at 32,029 Hz, so the kit's `hwInit` finds it started;
4. in a window, the window, the window's, audio's and input's settings, and sonarlib's overlay with a page of the
   game's controls and files;
5. the SDK kit with the console's main memory and the disc on `game:`, and the MusyX kit on the SDK's ARAM;
6. in a window, the network kit, `kits/avetcp`, and the broadband adapter's type at EXI channel 0, device 2. Headless,
   and on a host without sockets, the game finds no adapter;
7. the game thread `main`, which starts the runtime at fixed ticks and runs the game's `main` (`seam/boot.cpp`,
   `osp_game_run`). The main thread presents the frames the game submits until the window closes.

The run ends at `--ticks`'s limit or when the window closes, and prints one line: the ticks, the frames, the audio
frames mixed and those loud, the phases the game's main loop entered, and the last frame's hash headless.

The seams the adapter's run reaches, through overrides:

- **The frame**, `seam/frame.c`. The game's frame begin (`begin_gx_frame`), its copy to the display
  (`copy_efb_to_framebuffer`) and its present interval (`set_present_interval`) begin one of sonarlib's frames,
  cleared to the game's copy clear color, submit it, and pace the ticks at one a game frame.
- **The heap**, `seam/heap.c`. The game's global `operator new` and `delete`, and their array forms, replace the
  process's, so sonarlib's C++ code, RmlUi's and the GPU driver's reach them too. A block for a thread that is not
  the game's, for code inside sonarlib's host scope, or from before the game's heap exists comes from the host's heap.
  Every block goes back to the heap it lies in, whichever thread frees it. `osp_heap` checks them.
- **The boot**, `seam/boot.cpp`. `main`'s override records each phase of `main_phase_table` the game enters, for
  the run's line; `osp_boot` checks the logos, the boot's load and the title, in order.
- **The movie.** `TMovie::TMovie` makes no player until step 19 reads the game's SFD movies, so the movie phase ends
  before its first frame, the game's own path for a player that failed.

## The rules

- **The decompilation is never edited.** `./osp check` proves this at every configure.
  - A change that keeps the match goes upstream to pso-decomp.
  - The fields and records read at the console's raw offsets and sizes are named by sonarlib's `layout` rewrite
    pass, as the build runs, in the build directory.
  - The integers that hold addresses are widened for a 64-bit host by sonarlib's `host64` rewrite pass, as the
    build runs, in the build directory.
  - Any other change is an override, a shadowed header or a replaced unit, tagged with its kind.
- **Only the seams call sonarlib.** The seam files and the adapter are the only code that includes sonarlib's
  headers. A seam audit will enforce this from the step that first compiles the game's units. Six of sonarlib's
  headers reach the game's code without a call into one of sonarlib's systems:
  - the shadowed type headers include `sonar/legacy/types.h`;
  - `sonar::legacy` forces `sonar/legacy/compiler.h` and `sonar/legacy/libm.h` into each unit;
  - the overrides that are C fallbacks of the game's assembly include `sonar/legacy/fp.h` and `sonar/legacy/math.h`,
    the console's instructions, as the forced headers are its compiler and its math library;
  - the overrides of kind `portability` that read or write data in a given byte order include `sonar/endian.h`, whose
    functions are all inline.
- **Generic in sonarlib.** Whatever another GameCube game could use is built in sonarlib, never here:
  - the Dolphin SDK's glue;
  - kits for MusyX, Ninja and Ginja, and AVE-TCP (sonarlib's D55), at their boundaries; CRI's ADX and file system
    are compiled as the game's units;
  - formats;
  - enhancements.

  This repository keeps what only this game has.
- **sonarlib's public API only.** The port uses:
  - the headers that sonarlib's targets export;
  - the targets themselves (`sonar::...`);
  - `SonarPort.cmake`.

  It never names a path inside sonarlib's sources. Today the build pins one sonarlib commit. From sonarlib 1.0 it
  pins a release, whose API and C ABI stay stable across a major version (sonarlib's D50). Moving to a new release
  then changes no code here.
- **Simple to use.** `./osp` is the one entry point. Nothing needs more than one command.

## Keeping up with the decompilation

pso-decomp keeps changing after it is matched: cleaner sources, folded units, renamed functions. The port takes all
of it with `./osp update`:

- each override is found again by its function's address, so a rename or a move does not lose it;
- each original that changed is merged into the port's copy three ways;
- the gate runs;
- if anything fails, nothing changes.

A conflict is left in `.sl_port/update/`. Resolve it there and run `./osp update --resolved .sl_port/update`.

## 64-bit and the host

The game was written for a 32-bit big-endian PowerPC. The port is not a patch on the decompilation. It is this
repository's own files, in this order of preference:

1. **The types, the C library and the compiler's intrinsics.** Each is fixed once, for every unit:
   - the decompilation's type headers, `include/types.h` and the SDK's `dolphin/types.h`, are shadowed onto
     sonarlib's `sonar/legacy/types.h`, so `u32` is 32 bits on every host; `include/types.h` also defines the
     console's layout checks (`LAYOUT_ASSERT`) and parameter alignments (`ATTRIBUTE_ALIGN_PARAM`) empty;
   - the host's C and C++ libraries replace the stand-ins that the decompilation, MSL and the SDK provide. `port.toml`
     lists them under `stand_ins`, and `osp_headers` proves that no unit reaches one;
   - CodeWarrior's extensions and intrinsics come from sonarlib's `sonar/legacy/compiler.h`, which the target
     `sonar::legacy` forces into each unit with the flags that keep the original compiler's behavior;
   - the game's math is the console's: MSL's math units, which `port.toml` keeps from `leave_out`, build as
     `osp_libm`, and sonarlib's `sonar/legacy/libm.h` gives them and the game's calls names of their own, so the host's
     math library computes none of it. `osp_libm_check` proves no object of `osp_libm` calls the host's, and
     `osp_math` checks the results. The SDK's `libc/math.h` is shadowed for the host, and so is its `libc/ctype.h`,
     which declares MSL's character classes and upper-case map for the units that read them directly;
   - MSL's other names the game uses come from `seam/`, whose units replace MSL's: `msl_ctype.c` defines those two
     tables once, as MSL's `ctype.c` does, and `msl_ansi_fp.c` defines `ansi_fp_abs`, which `include/stdlib.h`
     declares beside the host's `<stdlib.h>`, shadowing the decompilation's `clib/stdlib.h`. The host's C library
     stands in for the rest of both units;
   - CodeWarrior's runtime helpers, such as `__construct_array`, come with `sonar::legacy`, and each static
     initializer that the game registers in `.ctors` runs before `main`, by the overlay's `SL_CW_CTOR`;
   - GX's functions and render modes, which the game's drawing calls, are stubs in `seam/gx_stubs.c` (sonarlib's
     `docs/steps/pso-7e.md`). Each that draws or sets state draws nothing and logs its first call once, in the module
     `osp.gx`; the getters give back what their setters stored, and the SDK's arithmetic that sizes the game's
     buffers and places its labels (`GXGetTexBufferSize`, `GXGetYScaleFactor`, `GXAdjustForOverscan`, `GXProject`) is
     computed as the SDK computes it. `osp_gx_stubs` checks them. The file is scaffolding: steps 15 and 17 move each
     file that calls GX to a seam on the kits, as the port never links a GX front end, and the file goes with the last
     call;
   - the network is sonarlib's `kits/avetcp`, on core's network (sonarlib's `docs/kits-and-formats.md`, AVE-TCP).
     `port.toml` leaves the 47 units of the AVE-TCP stack out, and the game's own network code, its sockets, its
     set-up, its protocol and its sessions, compiles as it is and calls the kit under AVE-TCP's names. No adapter is
     emulated and no packet is built: the host's sockets carry the connections. `seam/launch_dol_context.cpp` gives
     `get_launch_dol_context`, which the stack's units defined, its block in place of the console's memory at
     `0x80003100`. The adapter calls `sl_avetcp_init` in a window and gives EXI channel 0, device 2 the adapter's
     type. `osp_avetcp_layout` checks the decompilation's network records against the kit's, and `osp_net` makes the
     game's own calls on the loopback;
2. **The address types, and the `host64` pass.** pso-decomp's `uaddr` and `saddr` are `u32` and `s32` on the
   console, which keeps the match, and `include/types.h` widens them here to `uintptr_t` and `intptr_t`. On a 64-bit
   host, the option `OSP_HOST64`, on by default there, runs sonarlib's `host64` rewrite pass as the build runs (its
   specification is sonarlib's `docs/porting.md`, The host64 pass). It types every integer of the decompilation that
   holds an address as `uaddr` or `saddr`, in each declaration, and spells each cast between a pointer and a 32-bit
   integer through them. Its edits are written into the build directory, never into this repository, so upstream's
   changes need no merge. `./osp build --no-host64` leaves it out, as a 32-bit target would.
   - `build/sl_port/rewrite/host64.txt` lists its edits by kind and the sites it leaves: those in macros and in the
     port's own files, the address read out of raw bytes, which waits for the importer's layouts, and the casts from
     a 32-bit integer to a pointer.
   - `osp_host64` checks that no unit, as it compiles, still converts an address through a 32-bit integer.
   - The option `OSP_LAYOUT`, on by default on every host, runs sonarlib's `layout` pass beside it (sonarlib's
     `docs/porting.md`, The layout pass). It lays out each record as CodeWarrior did and names the field at each raw
     offset the decompilation reads or writes, `__builtin_offsetof(T, field)`, and the record at each allocation of
     its console size, `sizeof(T)`, so the code finds its fields once `host64` and the host's alignment move them.
     `port.toml`'s `[rewrite.layout] allocators` adds the game's heap, `mem_alloc`, to C++'s and CodeWarrior's
     allocators. `build/sl_port/rewrite/layout.txt` lists the offsets it leaves, flagged to pso-decomp: inside a
     field, at the vtable pointer, or beyond a record declared short. `./osp build --no-layout` leaves it out.
3. **Overrides of kind `portability`.** Whatever is left, one function at a time. Among them, the byte order
   (sonarlib's `docs/porting.md`, 64-bit and endianness):
   - `bswap_16` and `bswap_32` turn little-endian data in memory to and from the CPU's order: the wire's packets,
     the words of the network's cipher and of `SubtractiveRng::crypt_data_be`, and the files the Dreamcast versions
     left little-endian. On the console they swap; here they are `sl_load_le16` and `sl_load_le32`, which do nothing
     on a little-endian host.
   - `TLanguage::read_file_header` builds each field of a GVM header from its bytes, little-endian, and then swaps
     it, which on the console gives the file's big-endian value. Its override reads the header big-endian.
   - `SubtractiveRng`'s `xor_buffer` and `apply_rng_cipher` work on a buffer's 32-bit words in the CPU's order,
     big-endian on the console. Their overrides read and write the words big-endian, so the same plain bytes give
     the console's encrypted bytes on the disc, the card and the wire.
   - `to_le_uint16_t` and `TSocket::set_ip_address` read a native value byte by byte; their overrides give the
     console's result.
   - `TUdpSocket`'s `open` and its two `send`s keep their swaps of the ports, through `sl_bswap16`: the stack reads the
     port, not the CPU, and the console gave it swapped.
   - CRI's ADX middleware reads ADX streams and ACX tables in place, big-endian, as the importer copies them from the
     disc; unlike the formats of point 4, they are never converted. Eleven overrides read their 16- and 32-bit
     fields big-endian: the magic number `adxb_decode_header` tests; the header's cutoff, loop points and loop block
     (`adx_parse_header_cutoff`, `adx_parse_header_loop_points`, `adx_parse_header_loop`); the footer's type and
     length (`adx_parse_packet_header_len`), the footer test of `decode_audio_stream_step` and the end marker
     (`adx_find_end_marker`); each frame's scale in `decode_adx_mono_blocks`, `decode_adx_stereo` and
     `decode_adx_stereo_downmix`; and an ACX table's count and offsets (`ADXT_StartMemIdx`). What the middleware
     reads a byte at a time, such as `adx_parse_header_info`'s fields, needs none.
4. **Data from the disc is converted when it is imported.** Its big-endian formats, Ginja's and GVM's among them, are
   byte-swapped, and their 32-bit offsets are turned into native pointers then, never at run time in the game's code.
   What the game reads as little-endian, through its byte swaps, stays as it is.

## The importer

`osp-import <source> <package> <cache>`, which `./osp import` runs, writes the package the game reads its files from,
on sonarlib's `sonar::import`. Only it and the tests read the disc. It runs in this order (`importer/import.cpp`):

1. **The disc.** The source is an ISO or GCM image, or a directory with the disc's `sys/` and `files/`. Its header
   must say `GPOE8P`, disc 0, revision 2, and `sys/main.dol`, `PsoV3.dol` and every file it converts must have the
   release's SHA-1s, which `importer/disc.txt` lists for every file of the release. Anything else stops the import
   with the file's name and SHA-1, and nothing is written. The files it copies are not hashed.
2. **The rules.** `importer/rules.cpp` is one ordered table, and the first of its rows whose pattern matches a file
   decides what the package holds of it: `convert` by a recipe, `copy` as it is, `later` for the step that converts
   it, copied until then only where the boot reads the file as bytes, or `leave` with its reason. A file that no row
   matches stops the import. Each row names the step it comes from. `osp_import_rules` checks that each file of the
   release has a row and each row decides a file.
3. **The package.** Each file copied or converted is at `files/<path>`, the disc's header at `sys/boot.bin`, and
   `osp/integrity.txt` records the console sizes and CRC-32s that the game's own integrity check reads
   (`importer/integrity.cpp`). The converters (`importer/converters.cpp`) give the game's records in the host's
   layouts and byte order: for `particleentry*.dat` and `screen.bin` through `importer/osp.schema`, whose records
   `sonar_add_schema` writes in C++ against the game's own types.

The other six converters, those of `Effect_nt.rel`, `PlyLevelTbl.cpt`, the language texts' `.pr2` and `.pr3`,
`AdDrawLineTask.prs` and `CharaMakingMot.bml`, wait for sonarlib's schema walker. Their rows and the layers they need
that the walker does not are written: the game's cipher in big-endian words (`importer/cipher.cpp`), PRS, the
relocation tables (`importer/relocs.cpp`) and the BML container (`importer/bml.cpp`). Until each converter is written,
the import fails on its files and names it; `--leave-out-unconverted` leaves them out instead.

## Files

| Path | What it is |
|---|---|
| `osp` | The commands. |
| `port.toml` | The manifest. It names the decompilation's config, configure steps, include roots and stand-ins for the host's headers, the units replaced or left out, and the gate. |
| `port.lock` | The pin: the decompilation's commit, and each edit's base. Written by `./osp`, never by hand. |
| `decomp/` | The decompilation, a submodule. |
| `include/`, `override/`, `seam/` | The edits, as above. |
| `adapter/` | `osp_port.c`, the program's `main` (The adapter, above). Planned: this game's kit settings and its interpolation hooks. |
| `importer/` | `osp-import`, as above: the rules, the release's files and SHA-1s (`disc.txt`), the converters and the layers under them, and `osp.schema`. |
| `tests/` | `osp_game_test`, the whole game in one program: `osp_link`, that it links and its static constructors run; `osp_byte_order`, that its functions whose results depend on the CPU's byte order give the console's, and `osp_adx` and `osp_adx_disc`, that CRI's ADX middleware reads ADX streams and ACX tables as the console did, the second from your disc and skipped without it; `osp_math`'s checks of the game's math, `osp_asm`'s of the C fallbacks of its assembly, `osp_sdk_calls`' of the game's SDK calls on `kits/dolphin_sdk`, `osp_musyx`'s of MusyX's runtime on `kits/musyx`, `osp_net`'s of the game's own network calls on `kits/avetcp`, on the loopback (`net_rest_of_game.cpp` stands in for the rest of the game), and the layout checks of the SDK's, MusyX's and the network's headers; `osp_heap`'s of the game's global `new` and `delete`; `osp_import_test`'s of the importer: `osp_import_units` (its rules, layers and converters on inputs it builds, and its refusals), `osp_import_rules` (every file of the release against the rules, and the integrity record's files against the game's `file_integrity_table`), `osp_import_cipher` (its cipher against the game's `SubtractiveRng`, linked in) and `osp_import_disc` (the disc in `decomp/orig/GPOE8P` imported, and the package read back, skipped without one); with the package, `osp_boot`, the boot to the title headless twice, and `osp_window`, the window's path with its settings. Planned: goldens, replays and the frame-rate sweep, compared with the original running in Dolphin. |

## Steps

The port is built in steps, each specified before it starts, in sonarlib's
roadmap (`dev/docs/roadmap.md`, Phantasy Star Online: Project OSP), because sonarlib is where the porting rules live.
