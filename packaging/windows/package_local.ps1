# SPDX-License-Identifier: GPL-3.0-or-later
# Stages a self-contained portable Windows zip from a build directory.
param(
    [Parameter(Mandatory=$true)][string]$BuildDir,
    [Parameter(Mandatory=$true)][string]$OutZip
)

$ErrorActionPreference = "Stop"
$Stage = Join-Path ([System.IO.Path]::GetTempPath()) ("preburst-win-local-" + [Guid]::NewGuid().ToString("N"))
$PkgRoot = Join-Path $Stage "preburst-windows-local"
New-Item -ItemType Directory -Force -Path $PkgRoot | Out-Null

try {
    Copy-Item (Join-Path $BuildDir "preburst_port.exe") (Join-Path $PkgRoot "preburst_port.exe")
    Copy-Item (Join-Path $BuildDir "preburst-import.exe") (Join-Path $PkgRoot "preburst-import.exe")

    # Copy any compiler runtime DLLs placed alongside the executables (e.g. MinGW/libc++ if dynamic).
    Get-ChildItem -Path $BuildDir -Filter "*.dll" -File -ErrorAction SilentlyContinue | ForEach-Object {
        Copy-Item $_.FullName (Join-Path $PkgRoot $_.Name)
    }

    New-Item -ItemType File -Force -Path (Join-Path $PkgRoot "preburst.portable") | Out-Null

    @"
re:burst — pre:burst (Windows Portable)
=====================================

Quick start:
  Double-click preburst_port.exe.
  On first launch, you will be prompted to select your unmodified USA
  Phantasy Star Online Episode I & II Plus (GPOE8P, revision 2) .iso or .gcm.
  The importer will write preburst.pkg right in this folder.

You can also import from PowerShell or Command Prompt beforehand:
  .\preburst-import.exe C:\path\to\GPOE8P.iso .\preburst.pkg .\import-cache

Data & Saves:
  This portable build keeps everything inside .\userdata\:
    - Saves:    .\userdata\saves\
    - Settings: .\userdata\config\settings.toml
    - Logs:     .\userdata\logs\

To remove game assets while keeping your saves, delete preburst.pkg and import-cache\.
"@ | Set-Content -Path (Join-Path $PkgRoot "README.txt") -Encoding UTF8

    $OutDir = Split-Path -Parent $OutZip
    if ($OutDir) { New-Item -ItemType Directory -Force -Path $OutDir | Out-Null }
    if (Test-Path $OutZip) { Remove-Item $OutZip -Force }
    Compress-Archive -Path $PkgRoot -DestinationPath $OutZip -CompressionLevel Optimal
    Write-Host "Wrote $OutZip"
} finally {
    Remove-Item -Recurse -Force -Path $Stage -ErrorAction SilentlyContinue
}
