# re:burst / pre:burst

***Work in progress — pre-release software.***

**re:burst** is a planned native PC port of *Phantasy Star Online Blue Burst* built on the GameCube engine and
[sonarlib](https://github.com/team-osp/sonarlib).

This repository currently builds **pre:burst**: a native PC port of *Phantasy Star Online Episode I & II Plus*
(GameCube, USA `GPOE8P`, revision 2), compiled natively from [pso-decomp](https://github.com/zeroz41/pso-decomp) on
sonarlib.

---

## Playing pre:burst

### 1. Required Disc Image

This repository contains **no copyrighted game assets**. To play, you must supply your own unmodified **USA GameCube**
disc image of:

- **Phantasy Star Online Episode I & II Plus** (`GPOE8P`, **revision 2**)
- **Format:** uncompressed **`.iso`** or **`.gcm`** only.

> **Have an `.rvz`, `.gcz`, `.wia`, or `.ciso` image?**
> The importer reads raw disc bytes only. Convert it to `.iso` in **Dolphin** first:
> right-click the game in Dolphin → **Convert File...** → **Format: ISO** → **Convert**.

### 2. Download & Run

Download the build for your platform from the [GitHub Releases](https://github.com/team-osp/re-burst/releases) page:

- **Windows Installer (`preburst-windows-x64-setup.exe`)**
  1. Run `preburst-windows-x64-setup.exe`.
  2. You can select your `.iso`/`.gcm` during installation, or leave it blank to be prompted on first launch.
  3. Launch **pre:burst** from the Start Menu or Desktop shortcut.

- **Windows Portable (`preburst-windows-x64-local.zip`)**
  1. Extract the entire `preburst-windows-portable` folder to a writable location (do not run from inside the `.zip`).
  2. Double-click `preburst_port.exe`.
  3. Select your `GPOE8P` rev 2 `.iso` or `.gcm` when prompted. The one-time import creates `preburst.pkg` (~1.9 GB)
     inside the portable folder.
  4. Keep `preburst.portable`, `libc++.dll`, and `preburst-import.exe` beside `preburst_port.exe`.

- **Linux Portable (`preburst-linux-x86_64-local.tar.gz`)**
  1. Extract `preburst-linux-portable/` and run `./preburst_port`.
  2. Select your `GPOE8P` rev 2 `.iso` or `.gcm` when prompted.

- **Linux Flatpak (`preburst-linux-x86_64.flatpak`)**
  1. Install with `flatpak install --user preburst-linux-x86_64.flatpak`.
  2. Launch **pre:burst** from your application menu and select your `.iso`/`.gcm` on first launch.

*(macOS builds are currently disabled in CI/CD until macOS-specific test issues are resolved.)*

### 3. In-Game Menu & Online Play

- Press **F1** at any time to open the settings overlay (display, resolution, ray-traced shadows, audio, controllers,
  and online server settings).
- For **Online Play**, choose **ONLINE GAME** on the title screen, select **Add a server**, and enter `host[:port]`.
  pre:burst automatically generates and stores a per-server Hunter's License in your user data folder — back up your
  `servers/` folder if you want to keep your account credentials. See
  [docs/architecture.md](docs/architecture.md#online-play) for details.

### 4. Where Files & Saves Are Stored

| Release | Imported Assets (`preburst.pkg`) | Saves, Settings & Logs | Uninstall Behavior |
|---|---|---|---|
| **Windows Portable** | `.\preburst.pkg` | `.\userdata\saves\`, `.\userdata\config\`, `.\userdata\logs\` | Self-contained in folder |
| **Windows Installer** | `%LOCALAPPDATA%\reburst\preburst\preburst.pkg` | `%APPDATA%\reburst\preburst\` | Deletes `preburst.pkg` & caches; **preserves saves & settings** |
| **Linux Portable** | `./preburst.pkg` | `./userdata/saves/`, `./userdata/config/`, `./userdata/logs/` | Self-contained in folder |
| **Linux Flatpak** | `~/.var/app/io.github.teamosp.reburst/data/preburst.pkg` | `~/.local/share/reburst/preburst/` & `~/.config/reburst/preburst/` | `--delete-data` removes `preburst.pkg`; **preserves host saves & settings** |

You can also run the one-time disc import manually from a terminal instead of using the GUI picker:

```sh
# Windows
.\preburst-import.exe C:\path\to\GPOE8P.iso .\preburst.pkg .\import-cache

# Linux
./preburst-import /path/to/GPOE8P.iso ./preburst.pkg ./import-cache
```

---

## Building from Source (Developers)

MSVC and `clang-cl` are **not supported** — `sonar::legacy` requires GCC or Clang (`clang`/`clang++`).

### Prerequisites

#### Windows (MSYS2 CLANG64)

1. Install [MSYS2](https://www.msys2.org/) (default path `C:\msys64`) and install the `CLANG64` toolchain in an
   **MSYS2 CLANG64** shell:
   ```sh
   pacman -Sy --needed \
     git mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-clang-libs \
     mingw-w64-clang-x86_64-cmake mingw-w64-clang-x86_64-ninja \
     mingw-w64-clang-x86_64-python mingw-w64-clang-x86_64-glslang \
     mingw-w64-clang-x86_64-spirv-tools
   ```
2. Optional (to build the Windows `.exe` installer locally): install **Inno Setup 6** (`winget install JRSoftware.InnoSetup`).

`.\preburst` automatically detects `C:\msys64\clang64\bin` and normalizes `decomp/` line endings on Windows.

#### Linux (Ubuntu 24.04 example)

```sh
sudo apt-get install -y \
  cmake ninja-build git clang clang-20 libclang-20-dev python3-clang-20 \
  glslang-tools spirv-tools libfreetype-dev libgl-dev libegl-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxfixes-dev \
  libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev libdbus-1-dev \
  libudev-dev libasound2-dev libpulse-dev libpipewire-0.3-dev
```

### Clone, Build, Import, and Play

```sh
git clone --recurse-submodules https://github.com/team-osp/re-burst.git
cd re-burst

# Build (disc-free; fetches pinned sonarlib and patched SDL3 automatically)
./preburst build

# Import your uncompressed GPOE8P rev 2 .iso/.gcm into ./preburst.pkg
./preburst import /path/to/GPOE8P.iso

# Play
./preburst play
```

> Putting a single `.iso` or `.gcm` inside `decomp/orig/GPOE8P/` lets you run `./preburst import` with no path argument
> and unlocks the disc-based test suite.

### Testing & Packaging

```sh
./preburst test           # Build and run ctest
./preburst gate           # Full gate (default compiler + --clang)
./preburst sanitize       # Linux only: Clang ASan + UBSan run
./preburst                # List all helper commands
```

To build against a local sonarlib checkout: `SONARLIB_DIR=/path/to/sonarlib ./preburst build`.

To create release packages locally after building (e.g. from `build-rel/`):

```powershell
# Windows Portable ZIP
powershell -ExecutionPolicy Bypass -File .\packaging\windows\package_local.ps1 `
  -BuildDir build-rel -OutZip dist\preburst-windows-x64-local.zip

# Windows Inno Setup Installer
iscc /DBUILD_DIR="$PWD\build-rel" /DSOURCE_DIR="$PWD" /DOUT_DIR="$PWD\dist" /DVERSION=0.1.0 packaging\windows\preburst.iss
```

```sh
# Linux Portable Tarball & Flatpak
./packaging/linux/package_local.sh build-rel dist/preburst-linux-x86_64-local.tar.gz
./packaging/flatpak/build_flatpak.sh dist/preburst-linux-x86_64.flatpak
```

### Build Options & Architecture Notes

- `--clang`: build with Clang into `build-clang/`.
- `--no-rays` / `--rays`: disable or enable sonarlib's patched SDL3 ray-query shadow support (on by default on Linux
  and Windows; off on macOS).
- `--no-host64`, `--no-layout`, `--no-convert`: toggle sonarlib's build-time `sl_port` rewrite passes over `decomp/`
  (all on by default on 64-bit hosts). The `decomp/` submodule is never edited directly.
- `./preburst update`: advances `decomp/` to `pso-decomp`'s `master`, merges port overrides, and runs the gate.

See [docs/development.md](docs/development.md) and [docs/architecture.md](docs/architecture.md) for full technical
documentation.

---

## Legacy Fixed-Function Sink & Dreamcast (KallistiOS PowerVR2)

sonarlib includes a shared legacy fixed-function console sink (`SL_GPU_BACKEND_GL1` / `FixedSink`, zero FBOs, zero
shaders, native triangle strips, 16-bit & VQ texture packing, frustum culling, CPU skinning/lighting, hardware
antialiasing, and FBO-less RmlUi menus with compact console fonts) backed by native KallistiOS PowerVR2 (`PvrDriver`)
on Dreamcast and `Gl1Driver` on desktop GL 1.2 and legacy consoles.

- **Test legacy GL1 on desktop Linux:**
  ```sh
  ./build/preburst_port --package preburst.pkg --backend gl1
  # Or build the shader-less legacy profile:
  cmake --preset legacy-gl1 -DSONARLIB_DIR=../sonarlib
  cmake --build --preset legacy-gl1
  ```
- **Dreamcast (stock 16 MB hardware: 16 MB Main RAM, 8 MB VRAM, 2 MB AICA Sound RAM):**

***RUNS POORLY. highly experimental.*** -----
  1. Build the 32-bit host importer & `sl-package` (`dreamcast-import` preset) and pack assets into a seekable
     LZ4-block v2 package (`--exclude-ext .sfd` shrinks `preburst.pkg` from 1.27 GiB to ~942 MiB and `preburst-dc.cdi`
     to ~1.1 GB):
     ```sh
     cmake --preset dreamcast-import -DSONARLIB_DIR=../sonarlib
     cmake --build --preset dreamcast-import
     ./build-dreamcast-import/preburst-import "decomp/orig/GPOE8P/GPOE8P.iso" \
       build-dreamcast-import/preburst-raw.pkg import-cache-dc
     ./build-dreamcast-import/_deps/sonarlib-build/tools/sl-package pack --exclude-ext .sfd \
       build-dreamcast-import/preburst-raw.pkg build-dreamcast-import/preburst.pkg
     ./build-dreamcast-import/_deps/sonarlib-build/tools/sl-package verify build-dreamcast-import/preburst.pkg
     ```
  2. Build the Dreamcast SH-4 ELF (~5.94 MiB) and self-booting CDI using local KallistiOS (`mkdcdisc`, `python3-clang`)
     or [cmake/Containerfile.dreamcast](cmake/Containerfile.dreamcast):
     ```sh
     source /opt/toolchains/dc/kos/environ.sh
     cmake --preset dreamcast-kos -DSONARLIB_DIR=../sonarlib
     cmake --build --preset dreamcast-kos --target preburst-dreamcast-cdi -j$(nproc)
     ```
  3. Run in Flycast on stock 16 MB Dreamcast settings (`Dreamcast.RamMod32MB = no`).

---

## Contributing

No formal contributing guide yet. Bug fixes, platform improvements, and issue reports aligned with the project's
direction are welcome and reviewed case by case.

## License

GPL-3.0-or-later ([LICENSE](LICENSE)). No game data is included in this repository.
