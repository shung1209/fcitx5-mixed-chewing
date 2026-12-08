# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
# Installer smoke test: real x86 Python/core, mock TSF registration DLL.
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Setup, [Parameter(Mandatory=$true)][string]$WorkDirectory)
$ErrorActionPreference = 'Stop'
$fixture = Join-Path $WorkDirectory 'PIME setup fixture'
$pythonRoot = Split-Path (Get-Command python).Source -Parent
$backend = Join-Path $fixture 'python'
[void](New-Item -ItemType Directory -Force -Path $backend)
[void](New-Item -ItemType Junction -Path (Join-Path $backend 'python3') -Target $pythonRoot)
[IO.File]::WriteAllText((Join-Path $backend 'textService.py'), "class TextService: pass`n")
$original = Join-Path $backend 'input_methods\chewing'
[void](New-Item -ItemType Directory -Force -Path $original)
[IO.File]::WriteAllText((Join-Path $original 'sentinel'), 'original chewing unchanged')
$x86 = Join-Path $fixture 'x86'
[void](New-Item -ItemType Directory -Force -Path $x86)
$c = Join-Path $WorkDirectory 'mock-registration.c'
$def = Join-Path $WorkDirectory 'mock-registration.def'
[IO.File]::WriteAllText($c, "#include <windows.h>`nHRESULT __stdcall DllRegisterServer(void) { return S_OK; }`n")
[IO.File]::WriteAllText($def, "EXPORTS`nDllRegisterServer`n")
& cl.exe /nologo /LD /MT $c "/Fo$WorkDirectory\mock-registration.obj" /link "/DEF:$def" "/OUT:$x86\PIMETextService.dll"
if ($LASTEXITCODE -ne 0) { throw 'Mock TSF registration DLL build failed' }
$env:LOCALAPPDATA = Join-Path $WorkDirectory 'fixture-user-data'
$config = Join-Path $env:LOCALAPPDATA 'MixedChewing\pime.json'
[void](New-Item -ItemType Directory -Force -Path (Split-Path $config -Parent))
[IO.File]::WriteAllText($config, '{"layout":"default"}')
$arguments = '/S /D=' + $fixture
$process = Start-Process -FilePath $Setup -ArgumentList $arguments -Wait -PassThru
if ($process.ExitCode -ne 0) { throw "First install failed: $($process.ExitCode)" }
$module = Join-Path $backend 'input_methods\mixed_chewing'
if (-not (Test-Path -LiteralPath (Join-Path $module 'native\mixed_chewing_core.dll'))) { throw 'Module missing after install' }
[IO.File]::WriteAllText((Join-Path $module 'upgrade-sentinel'), 'previous mixed module')
$process = Start-Process -FilePath $Setup -ArgumentList $arguments -Wait -PassThru
if ($process.ExitCode -ne 0) { throw "Upgrade failed: $($process.ExitCode)" }
$backups = @(Get-ChildItem -LiteralPath (Join-Path $fixture 'MixedChewingBackups') -Directory)
if ($backups.Count -ne 1) { throw 'Expected one retained backup' }
if (-not (Test-Path -LiteralPath (Join-Path $backups[0].FullName 'upgrade-sentinel'))) { throw 'Old module not retained' }
if (Test-Path -LiteralPath (Join-Path $module 'upgrade-sentinel')) { throw 'Old-only file leaked into new module' }
if ((Get-Content -LiteralPath $config -Raw) -ne '{"layout":"default"}') { throw 'User layout configuration changed' }
if ((Get-Content -LiteralPath (Join-Path $original 'sentinel') -Raw) -ne 'original chewing unchanged') { throw 'Original chewing modified' }
Write-Host 'EXE first install and upgrade passed; original module, config and backup verified.'
