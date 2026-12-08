# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
# Run in an x86 Visual Studio developer shell with CMake, Ninja, Rust and Python.
[CmdletBinding()]
param([string]$WorkDirectory)
$ErrorActionPreference = 'Stop'
if (-not $WorkDirectory) { $WorkDirectory = Join-Path $PSScriptRoot 'build-windows' }
[void](New-Item -ItemType Directory -Force -Path $WorkDirectory)
$WorkDirectory = (Resolve-Path -LiteralPath $WorkDirectory).Path
function Run([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}
$python = & python -c 'import sys; print(sys.executable)'
if ($LASTEXITCODE -ne 0) { throw 'Cannot run Python' }
$bits = & $python -c 'import struct; print(struct.calcsize(chr(80))*8)'
if ($LASTEXITCODE -ne 0 -or $bits -ne '32') { throw 'Use 32-bit Python for the x86 PIME build and tests' }
$source = Join-Path $WorkDirectory 'libchewing'
$prefix = Join-Path $WorkDirectory 'chewing-prefix'
$chewingBuild = Join-Path $WorkDirectory 'chewing-build'
$coreBuild = Join-Path $WorkDirectory 'core-build'
$commit = 'f071d2e95c531cc39bb4325cd5a5d0e1d51daef8'
if (-not (Test-Path -LiteralPath $source)) {
    Run git @('clone', '--depth', '1', '--branch', 'v0.13.1', 'https://codeberg.org/chewing/libchewing.git', $source)
}
$actual = & git -C $source rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $actual -ne $commit) { throw 'Unexpected libchewing revision' }
Run git @('-C', $source, 'submodule', 'update', '--init', '--depth', '1', 'data')
Run rustup @('toolchain', 'install', 'stable', '--profile', 'minimal')
$env:RUSTUP_TOOLCHAIN = 'stable'
Run rustup @('target', 'add', 'i686-pc-windows-msvc')
Run cmake @('-S', $source, '-B', $chewingBuild, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
    "-DCMAKE_INSTALL_PREFIX=$prefix", '-DRust_CARGO_TARGET=i686-pc-windows-msvc',
    '-DBUILD_TESTING=OFF', '-DBUILD_DOC=OFF', '-DBUILD_DATA=ON', '-DWITH_SQLITE3=OFF')
Run cmake @('--build', $chewingBuild, '--parallel', '2')
Run cmake @('--install', $chewingBuild)
Run cmake @('-S', (Join-Path $PSScriptRoot 'native'), '-B', $coreBuild, '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=Release', "-DCMAKE_PREFIX_PATH=$prefix", "-DPython3_EXECUTABLE=$python")
Run cmake @('--build', $coreBuild, '--parallel', '2')
# Keep the dependency beside the core for Python's restricted DLL search path.
Copy-Item -LiteralPath (Join-Path $prefix 'bin\chewing-msvc.dll') -Destination $coreBuild
$env:MC_TEST_DICT = Join-Path $prefix 'share\libchewing'
Run ctest @('--test-dir', $coreBuild, '--output-on-failure')
$notices = Join-Path $WorkDirectory 'dictionary-notices.txt'
$text = "libchewing-data bfba418ea8a4bd2fe10b9bf80b4bf81ec01af5f4`nhttps://codeberg.org/chewing/libchewing-data`n"
foreach ($file in Get-ChildItem (Join-Path $source 'data\dict\chewing\*.csv')) {
    $text += "`n$($file.Name)`n" + ((Get-Content -LiteralPath $file.FullName -TotalCount 6 -Encoding UTF8) -join "`n") + "`n"
}
[IO.File]::WriteAllText($notices, $text, (New-Object Text.UTF8Encoding($false)))
Run python @((Join-Path $PSScriptRoot 'package.py'), '--core', (Join-Path $coreBuild 'mixed_chewing_core.dll'),
    '--chewing', (Join-Path $coreBuild 'chewing-msvc.dll'), '--dict', $env:MC_TEST_DICT,
    '--dependency-license', (Join-Path $source 'COPYING'), '--dependency-license', (Join-Path $source 'AUTHORS'),
    '--dependency-license', $notices, '--output', (Join-Path $WorkDirectory 'mixed-chewing-pime-x86-preview.zip'))
