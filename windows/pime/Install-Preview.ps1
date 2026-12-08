# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
[CmdletBinding()]
param([string]$Archive, [switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
if (-not $Archive) {
    $desktop = [Environment]::GetFolderPath('Desktop')
    $packages = @(Get-ChildItem -LiteralPath $desktop -Filter 'mixed-chewing-pime-x86-preview*.zip' -File)
    if ($packages.Count -ne 1) {
        throw 'Expected exactly one preview ZIP on Desktop. Specify its full path with -Archive.'
    }
    $Archive = $packages[0].FullName
}
$Archive = (Resolve-Path -LiteralPath $Archive).Path
$pime = Join-Path ${env:ProgramFiles(x86)} 'PIME'
$python = Join-Path $pime 'python\python3\python.exe'
if (-not (Test-Path -LiteralPath $python)) { throw "PIME Python not found: $python" }
if (-not $CheckOnly) {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($identity)
    if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Open Windows PowerShell as Administrator. Installing into Program Files and registering the new input profile requires it.'
    }
}
$installer = Join-Path $PSScriptRoot 'install_pime.py'
$arguments = @('-I', $installer, '--archive', $Archive, '--pime-root', $pime)
if ($CheckOnly) { $arguments += '--check-only' }
Write-Host "Preview archive: $Archive"
& $python @arguments
if ($LASTEXITCODE -ne 0) { throw "Preview installation/check failed with exit code $LASTEXITCODE" }
