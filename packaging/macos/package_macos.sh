#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Creates an ad-hoc signed macOS .app bundle and .dmg from a build directory.
set -euo pipefail

BUILD_DIR="${1:?usage: package_macos.sh <build-dir> <out-dmg> [version]}"
OUT_DMG="${2:?usage: package_macos.sh <build-dir> <out-dmg> [version]}"
VERSION="${3:-0.1.0}"

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STAGE_DIR="$(mktemp -d)"
trap 'rm -rf "${STAGE_DIR}"' EXIT

APP_DIR="${STAGE_DIR}/dmg/reburst.app"
MACOS_DIR="${APP_DIR}/Contents/MacOS"
RES_DIR="${APP_DIR}/Contents/Resources"
FW_DIR="${APP_DIR}/Contents/Frameworks"

mkdir -p "${MACOS_DIR}" "${RES_DIR}" "${FW_DIR}"

cp "${BUILD_DIR}/preburst_port" "${MACOS_DIR}/preburst_port"
cp "${BUILD_DIR}/preburst-import" "${MACOS_DIR}/preburst-import"
chmod +x "${MACOS_DIR}/preburst_port" "${MACOS_DIR}/preburst-import"

cp "${BUILD_DIR}/generated/preburst.icns" "${RES_DIR}/preburst.icns"
sed "s/@PREBURST_APP_VERSION@/${VERSION}/g" "${ROOT_DIR}/packaging/macos/Info.plist.in" > "${APP_DIR}/Contents/Info.plist"

# Bundle any non-system Homebrew dylibs (e.g. libfreetype) so the .app runs on Macs without Homebrew.
bundle_dylibs() {
  local bin="$1"
  local dep
  while IFS= read -r dep; do
    case "${dep}" in
      /opt/homebrew/*|/usr/local/*)
        local base
        base="$(basename "${dep}")"
        if [[ ! -f "${FW_DIR}/${base}" ]]; then
          cp "${dep}" "${FW_DIR}/${base}"
          chmod 755 "${FW_DIR}/${base}"
          install_name_tool -id "@executable_path/../Frameworks/${base}" "${FW_DIR}/${base}"
          bundle_dylibs "${FW_DIR}/${base}"
        fi
        install_name_tool -change "${dep}" "@executable_path/../Frameworks/${base}" "${bin}"
        ;;
    esac
  done < <(otool -L "${bin}" | awk 'NR>1 {print $1}')
}

bundle_dylibs "${MACOS_DIR}/preburst_port"
bundle_dylibs "${MACOS_DIR}/preburst-import"

# Ad-hoc signature required on Apple Silicon so macOS permits execution.
codesign --force --deep --sign - "${APP_DIR}"

ln -s /Applications "${STAGE_DIR}/dmg/Applications"

cat > "${STAGE_DIR}/dmg/README.txt" <<'EOF'
re:burst — pre:burst (macOS)
============================

1. Drag "reburst.app" (displays as "re:burst") into Applications.
2. On first launch, macOS Gatekeeper may warn because the app is not notarized:
   Right-click "reburst.app" -> Open (or run: xattr -cr "/Applications/reburst.app").
3. On first launch, select your unmodified USA Phantasy Star Online Episode I & II Plus
   (GPOE8P, rev 2) .iso or .gcm disc image.

Files & Saves:
  - Saves & settings: ~/Library/Application Support/reburst/preburst/saves/
  - Imported package: ~/Library/Application Support/reburst/preburst/preburst.pkg
  - Shader cache:     ~/Library/Caches/reburst/preburst/

To remove game assets while keeping saves, delete preburst.pkg (not saves/).
EOF

mkdir -p "$(dirname "${OUT_DMG}")"
rm -f "${OUT_DMG}"
hdiutil create -volname "reburst" -srcfolder "${STAGE_DIR}/dmg" -ov -format UDZO "${OUT_DMG}"
echo "Wrote ${OUT_DMG}"
