#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a single-file Flatpak bundle (preburst-linux-x86_64.flatpak) from the repository.
set -euo pipefail

OUT_BUNDLE="${1:?usage: build_flatpak.sh <out-flatpak-file>}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORK_DIR="$(mktemp -d)"
trap 'rm -rf "${WORK_DIR}"' EXIT

mkdir -p "$(dirname "${OUT_BUNDLE}")"

flatpak-builder \
  --force-clean \
  --disable-rofiles-fuse \
  --repo="${WORK_DIR}/repo" \
  "${WORK_DIR}/build-dir" \
  "${ROOT_DIR}/packaging/flatpak/io.github.zeroz41.reburst.yml"

flatpak build-bundle \
  "${WORK_DIR}/repo" \
  "${OUT_BUNDLE}" \
  io.github.zeroz41.reburst

echo "Wrote ${OUT_BUNDLE}"
