# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
# Read-only PIME environment inventory. Does not register an input method.
[CmdletBinding()]
param(
    [string]$PimeRoot,
    [string]$OutputPath
)
$ErrorActionPreference = 'Stop'

# Resolve automatic script variables after parameter binding. Some Windows
# PowerShell invocations leave PSScriptRoot empty in parameter defaults.
if (-not $OutputPath) {
    $scriptDirectory = $PSScriptRoot
    if (-not $scriptDirectory) {
        $scriptFile = $PSCommandPath
        if (-not $scriptFile) {
            $scriptFile = $MyInvocation.MyCommand.Path
        }
        if ($scriptFile) {
            $scriptDirectory = Split-Path -Parent $scriptFile
        }
    }
    if (-not $scriptDirectory) {
        throw 'Cannot locate the script folder. Run again with -OutputPath "C:\Users\Public\pime-environment.json".'
    }
    $OutputPath = Join-Path $scriptDirectory 'pime-environment.json'
}

if (-not $PimeRoot) {
    $roots = @(${env:ProgramFiles(x86)}, $env:ProgramFiles, $env:LOCALAPPDATA) |
        Where-Object { $_ } | ForEach-Object { Join-Path $_ 'PIME' } |
        Where-Object { Test-Path -LiteralPath (Join-Path $_ 'python\textService.py') }
    $roots = @($roots | Select-Object -Unique)
    if ($roots.Count -ne 1) {
        throw 'Cannot uniquely locate PIME. Run again with -PimeRoot "C:\path\to\PIME".'
    }
    $PimeRoot = $roots[0]
}
$PimeRoot = (Resolve-Path -LiteralPath $PimeRoot).Path
$backend = Join-Path $PimeRoot 'python'
if (-not (Test-Path -LiteralPath (Join-Path $backend 'textService.py'))) {
    throw 'The selected folder does not contain the PIME Python backend.'
}

# Use PIME's own interpreter; system Python may have a different architecture.
$interpreters = @(Get-ChildItem -LiteralPath $backend -Filter python.exe -File -Recurse)
$runtimes = @()
foreach ($interpreter in $interpreters) {
    $entry = [ordered]@{ path = $interpreter.FullName }
    $process = New-Object System.Diagnostics.Process
    try {
        # Avoid PowerShell 5.1 native argument quote rewriting and stderr
        # promotion to terminating errors. The Python source has no quotes.
        $process.StartInfo.FileName = $interpreter.FullName
        $process.StartInfo.Arguments = '-I -c "import sys,struct; print(sys.version.split()[0]); print(struct.calcsize(chr(80))*8)"'
        $process.StartInfo.WorkingDirectory = $interpreter.DirectoryName
        $process.StartInfo.UseShellExecute = $false
        $process.StartInfo.CreateNoWindow = $true
        $process.StartInfo.RedirectStandardOutput = $true
        $process.StartInfo.RedirectStandardError = $true
        [void]$process.Start()
        $stdoutTask = $process.StandardOutput.ReadToEndAsync()
        $stderrTask = $process.StandardError.ReadToEndAsync()
        if (-not $process.WaitForExit(10000)) {
            $process.Kill()
            $process.WaitForExit()
            $entry.error = 'Interpreter probe timed out after 10 seconds'
        } else {
            $stdout = $stdoutTask.GetAwaiter().GetResult()
            $stderr = $stderrTask.GetAwaiter().GetResult()
            $entry.exitCode = $process.ExitCode
            $lines = @($stdout -split '\r?\n' | Where-Object { $_.Trim() })
            if ($process.ExitCode -eq 0 -and $lines.Count -eq 2 -and $lines[1] -match '^(32|64)$') {
                $entry.version = $lines[0].Trim()
                $entry.bits = [int]$lines[1]
            } else {
                $entry.error = 'Interpreter probe failed'
                $entry.stdout = $stdout
                $entry.stderr = $stderr
            }
        }
    } catch {
        $entry.error = $_.Exception.Message
    } finally {
        $process.Dispose()
    }
    $runtimes += $entry
}

$methods = @()
$methodsPath = Join-Path $backend 'input_methods'
if (Test-Path -LiteralPath $methodsPath) {
    foreach ($manifest in Get-ChildItem -LiteralPath $methodsPath -Filter ime.json -File -Recurse) {
        try {
            $ime = Get-Content -LiteralPath $manifest.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
            $methods += [ordered]@{ name = $ime.name; version = $ime.version; module = $ime.moduleName; folder = $manifest.Directory.Name }
        } catch {
            $methods += [ordered]@{ folder = $manifest.Directory.Name; error = 'Cannot parse ime.json' }
        }
    }
}
$libraries = @(Get-ChildItem -LiteralPath $backend -Filter '*chewing*.dll' -File -Recurse | ForEach-Object {
    [ordered]@{ path = $_.FullName; fileVersion = $_.VersionInfo.FileVersion; bytes = $_.Length }
})
$report = [ordered]@{
    schema = 1
    pimeRoot = $PimeRoot
    os64Bit = [Environment]::Is64BitOperatingSystem
    runtimes = $runtimes
    inputMethods = $methods
    chewingLibraries = $libraries
}
$json = $report | ConvertTo-Json -Depth 6
[IO.File]::WriteAllText([IO.Path]::GetFullPath($OutputPath), $json, (New-Object Text.UTF8Encoding($false)))
Write-Output $json
Write-Host "Saved report: $OutputPath"
