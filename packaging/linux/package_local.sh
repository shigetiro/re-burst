#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Packages a self-contained portable Linux tarball from an existing build directory.
set -euo pipefail

BUILD_DIR="${1:?usage: package_local.sh <build-dir> <out-tar-gz>}"
OUT_TAR="${2:?usage: package_local.sh <build-dir> <out-tar-gz>}"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGE_DIR}"' EXIT

PKG_ROOT="${STAGE_DIR}/preburst-linux-portable"
mkdir -p "${PKG_ROOT}/userdata/saves" "${PKG_ROOT}/userdata/config" "${PKG_ROOT}/userdata/logs"

cp "${BUILD_DIR}/preburst_port" "${PKG_ROOT}/preburst_port"
cp "${BUILD_DIR}/preburst-import" "${PKG_ROOT}/preburst-import"
chmod +x "${PKG_ROOT}/preburst_port" "${PKG_ROOT}/preburst-import"
strip --strip-unneeded "${PKG_ROOT}/preburst_port" "${PKG_ROOT}/preburst-import" 2>/dev/null || true

cat > "${PKG_ROOT}/preburst.portable" <<'EOF'
# Presence of this file enables portable mode for pre:burst.
# All saves, settings, logs, and preburst.pkg stay inside this folder.
EOF
cp "${BUILD_DIR}/generated/icons/hicolor/256x256/apps/io.github.teamosp.reburst.png" "${PKG_ROOT}/icon.png"

cat > "${PKG_ROOT}/README.txt" <<'EOF'
pre:burst (Linux Portable)
==========================

Required Disc Image:
  You must supply your own unmodified USA GameCube disc image of:
    Phantasy Star Online Episode I & II Plus (GPOE8P, revision 2)
  Format: uncompressed .iso or .gcm ONLY.
  (If you have an .rvz, .gcz, .wia, or .ciso file, convert it to .iso
   in Dolphin first: Right-click game -> Convert File... -> Format: ISO.)

Quick Start:
  1. Extract this "preburst-linux-portable" folder somewhere writable.
  2. Run ./preburst_port (or double-click it in your file manager).
  3. On first launch, select your GPOE8P rev 2 .iso or .gcm when prompted.
     The one-time import creates preburst.pkg (~1.9 GB) in this folder.

Optional CLI Import:
  ./preburst-import /path/to/GPOE8P.iso ./preburst.pkg ./import-cache

Portable Folder Layout:
  preburst_port          Game executable
  preburst-import        One-time disc importer
  preburst.portable      Enables portable mode (do not delete)
  preburst.pkg           Imported game assets (created on first launch)
  userdata/
    saves/               Memory card saves
    config/              settings.toml and servers.toml
    logs/                Runtime logs and crash reports

To reclaim space while keeping your saves, delete preburst.pkg and import-cache/.
EOF

mkdir -p "$(dirname "${OUT_TAR}")"
tar -C "${STAGE_DIR}" -czf "${OUT_TAR}" "preburst-linux-portable"
echo "Wrote ${OUT_TAR}"
