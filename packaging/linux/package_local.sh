#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Packages a self-contained portable Linux tarball from an existing build directory.
set -euo pipefail

BUILD_DIR="${1:?usage: package_local.sh <build-dir> <out-tar-gz>}"
OUT_TAR="${2:?usage: package_local.sh <build-dir> <out-tar-gz>}"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGE_DIR}"' EXIT

PKG_ROOT="${STAGE_DIR}/preburst-linux-local"
mkdir -p "${PKG_ROOT}"

cp "${BUILD_DIR}/preburst_port" "${PKG_ROOT}/preburst_port"
cp "${BUILD_DIR}/preburst-import" "${PKG_ROOT}/preburst-import"
chmod +x "${PKG_ROOT}/preburst_port" "${PKG_ROOT}/preburst-import"
strip --strip-unneeded "${PKG_ROOT}/preburst_port" "${PKG_ROOT}/preburst-import" 2>/dev/null || true

: > "${PKG_ROOT}/preburst.portable"
cp "${BUILD_DIR}/generated/icons/hicolor/256x256/apps/io.github.zeroz41.reburst.png" "${PKG_ROOT}/icon.png"

cat > "${PKG_ROOT}/README.txt" <<'EOF'
re:burst — pre:burst (Linux Portable)
===================================

Quick start:
  Run ./preburst_port (or double-click it in your file manager).
  On first launch, you will be prompted to select your unmodified USA
  Phantasy Star Online Episode I & II Plus (GPOE8P, revision 2) .iso or .gcm.
  The importer will write preburst.pkg right in this folder.

You can also import from a terminal beforehand:
  ./preburst-import /path/to/GPOE8P.iso ./preburst.pkg ./import-cache

Data & Saves:
  This portable build keeps everything inside ./userdata/:
    - Saves:    ./userdata/saves/
    - Settings: ./userdata/config/settings.toml
    - Logs:     ./userdata/logs/

To remove game assets while keeping your saves, delete preburst.pkg and import-cache/.
EOF

mkdir -p "$(dirname "${OUT_TAR}")"
tar -C "${STAGE_DIR}" -czf "${OUT_TAR}" "preburst-linux-local"
echo "Wrote ${OUT_TAR}"
