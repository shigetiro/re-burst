#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a single-file Flatpak bundle (preburst-linux-x86_64.flatpak) from the repository.
set -euo pipefail

OUT_BUNDLE="${1:?usage: build_flatpak.sh <out-flatpak-file>}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORK_DIR="$(mktemp -d)"
SRC_ARCHIVE="${ROOT_DIR}/flatpak-src.tar"
CLEANUP_SONAR=0
cleanup() {
  rm -rf "${WORK_DIR}" "${SRC_ARCHIVE}"
  if [[ "${CLEANUP_SONAR}" -eq 1 ]]; then
    rm -rf "${ROOT_DIR}/flatpak-sonarlib"
  fi
}
trap cleanup EXIT

if [[ -n "${SONARLIB_DIR:-}" && ! -d "${ROOT_DIR}/flatpak-sonarlib" ]]; then
  CLEANUP_SONAR=1
  mkdir -p "${ROOT_DIR}/flatpak-sonarlib"
  tar -C "${SONARLIB_DIR}" --exclude='./.git' --exclude='./build' --exclude='./build-*' -cf - . \
    | tar -C "${ROOT_DIR}/flatpak-sonarlib" -xf -
fi

if ! flatpak info org.freedesktop.Sdk.Extension.llvm20//24.08 >/dev/null 2>&1; then
  echo "error: org.freedesktop.Sdk.Extension.llvm20//24.08 is required for Flatpak builds." >&2
  echo "Install it with: flatpak install --user -y flathub org.freedesktop.Sdk.Extension.llvm20//24.08" >&2
  exit 1
fi

# Package the source tree with .git and .git/modules/decomp intact so sl_port.py and version.cmake
# can inspect repository metadata inside flatpak-builder (type: dir strips .git).
rm -f "${SRC_ARCHIVE}"
tar -C "${ROOT_DIR}" \
  --exclude='./.flatpak-builder' \
  --exclude='./flatpak-src.tar' \
  --exclude='./dist' \
  --exclude='./build' \
  --exclude='./build-*' \
  --exclude='./decomp/build' \
  --exclude='./decomp/objdiff.json' \
  --exclude='./decomp/compile_commands.json' \
  --exclude='./decomp/orig/*/[!.]*' \
  --exclude='./import-cache*' \
  --exclude='./textures' \
  --exclude='./soak' \
  --exclude='./*.pkg' \
  -cf "${SRC_ARCHIVE}" .

mkdir -p "$(dirname "${OUT_BUNDLE}")"

flatpak-builder \
  --force-clean \
  --disable-rofiles-fuse \
  --state-dir="${WORK_DIR}/state" \
  --repo="${WORK_DIR}/repo" \
  "${WORK_DIR}/build-dir" \
  "${ROOT_DIR}/packaging/flatpak/io.github.teamosp.reburst.yml"

flatpak build-bundle \
  "${WORK_DIR}/repo" \
  "${OUT_BUNDLE}" \
  io.github.teamosp.reburst

echo "Wrote ${OUT_BUNDLE}"
