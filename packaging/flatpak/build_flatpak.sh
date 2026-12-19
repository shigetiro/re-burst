#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a single-file Flatpak bundle (preburst-linux-x86_64.flatpak) from the repository.
set -euo pipefail

OUT_BUNDLE="${1:?usage: build_flatpak.sh <out-flatpak-file>}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORK_DIR="$(mktemp -d)"
CLEANUP_SONAR=0
cleanup() {
  rm -rf "${WORK_DIR}"
  if [[ "${CLEANUP_SONAR}" -eq 1 ]]; then
    rm -rf "${ROOT_DIR}/flatpak-sonarlib"
  fi
}
trap cleanup EXIT

if [[ -n "${SONARLIB_DIR:-}" && ! -d "${ROOT_DIR}/flatpak-sonarlib" ]]; then
  CLEANUP_SONAR=1
  cp -a "${SONARLIB_DIR}" "${ROOT_DIR}/flatpak-sonarlib"
fi

mkdir -p "$(dirname "${OUT_BUNDLE}")"

flatpak-builder \
  --force-clean \
  --disable-rofiles-fuse \
  --repo="${WORK_DIR}/repo" \
  "${WORK_DIR}/build-dir" \
  "${ROOT_DIR}/packaging/flatpak/io.github.teamosp.reburst.yml"

flatpak build-bundle \
  "${WORK_DIR}/repo" \
  "${OUT_BUNDLE}" \
  io.github.teamosp.reburst

echo "Wrote ${OUT_BUNDLE}"
