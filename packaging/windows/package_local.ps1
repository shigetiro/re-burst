# SPDX-License-Identifier: GPL-3.0-or-later
# Stages a self-contained portable Windows zip from a build directory.
param(
    [Parameter(Mandatory=$true)][string]$BuildDir,
    [Parameter(Mandatory=$true)][string]$OutZip
)

$ErrorActionPreference = "Stop"
$Stage = Join-Path ([System.IO.Path]::GetTempPath()) ("preburst-win-portable-" + [Guid]::NewGuid().ToString("N"))
$PkgRoot = Join-Path $Stage "preburst-windows-portable"
New-Item -ItemType Directory -Force -Path $PkgRoot | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $PkgRoot "userdata\saves") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $PkgRoot "userdata\config") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $PkgRoot "userdata\logs") | Out-Null

try {
    Copy-Item (Join-Path $BuildDir "preburst_port.exe") (Join-Path $PkgRoot "preburst_port.exe")
    Copy-Item (Join-Path $BuildDir "preburst-import.exe") (Join-Path $PkgRoot "preburst-import.exe")

    # Copy any compiler runtime DLLs placed alongside the executables (e.g. libc++.dll).
    Get-ChildItem -Path $BuildDir -Filter "*.dll" -File -ErrorAction SilentlyContinue | ForEach-Object {
        Copy-Item $_.FullName (Join-Path $PkgRoot $_.Name)
    }

    @"
# Presence of this file enables portable mode for pre:burst.
# All saves, settings, logs, and preburst.pkg stay inside this folder.
"@ | Set-Content -Path (Join-Path $PkgRoot "preburst.portable") -Encoding UTF8

    @"
pre:burst (Windows Portable)
============================

Required Disc Image:
  You must supply your own unmodified USA GameCube disc image of:
    Phantasy Star Online Episode I & II Plus (GPOE8P, revision 2)
  Format: uncompressed .iso or .gcm ONLY.
  (If you have an .rvz, .gcz, .wia, or .ciso file, convert it to .iso
   in Dolphin first: Right-click game -> Convert File... -> Format: ISO.)

Quick Start:
  1. Extract this entire "preburst-windows-portable" folder somewhere writable
     (do not run directly from inside the .zip).
  2. Double-click preburst_port.exe.
  3. On first launch, pick your GPOE8P rev 2 .iso or .gcm when prompted.
     The one-time import creates preburst.pkg (~1.9 GB) in this folder.

Optional CLI Import:
  .\preburst-import.exe C:\path\to\GPOE8P.iso .\preburst.pkg .\import-cache

Portable Folder Layout:
  preburst_port.exe      Game executable
  preburst-import.exe    One-time disc importer
  libc++.dll             Bundled C++ runtime (keep beside the .exe)
  preburst.portable      Enables portable mode (do not delete)
  preburst.pkg           Imported game assets (created on first launch)
  userdata\
    saves\               Memory card saves
    config\              settings.toml and servers.toml
    logs\                Runtime logs and crash reports

To reclaim space while keeping your saves, delete preburst.pkg and import-cache\.
"@ | Set-Content -Path (Join-Path $PkgRoot "README.txt") -Encoding UTF8

    $OutDir = Split-Path -Parent $OutZip
    if ($OutDir) { New-Item -ItemType Directory -Force -Path $OutDir | Out-Null }
    if (Test-Path $OutZip) { Remove-Item $OutZip -Force }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $AbsOutZip = [System.IO.Path]::GetFullPath($OutZip)
    [System.IO.Compression.ZipFile]::CreateFromDirectory(
        $Stage,
        $AbsOutZip,
        [System.IO.Compression.CompressionLevel]::Optimal,
        $false
    )
    Write-Host "Wrote $OutZip"
} finally {
    Remove-Item -Recurse -Force -Path $Stage -ErrorAction SilentlyContinue
}
