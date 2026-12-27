<#
.SYNOPSIS
  Fails when hid.dll depends on anything outside the allow-list.

.DESCRIPTION
  UnityPlayer.dll imports hid.dll, so the game does not start when it cannot load. It may only import DLLs that
  exist on every Windows 10/11 x64 installation, and none whose name another mod takes in the game folder
  (version.dll, winhttp.dll, dxgi.dll): the loader would give us that mod's file. This runs "dumpbin /dependents",
  found through vswhere, and CMake registers it as the "imports" test.

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\check-imports.ps1 -Dll .work\build\Release\hid.dll
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Dll
)

$ErrorActionPreference = 'Stop'
$allowList = @('KERNEL32.dll', 'USER32.dll')

if (-not (Test-Path -LiteralPath $Dll -PathType Leaf)) {
    Write-Host "check-imports: file not found: $Dll"
    exit 1
}
$dllPath = (Resolve-Path -LiteralPath $Dll).Path

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
    Write-Host "check-imports: vswhere.exe not found at $vswhere"
    exit 1
}
$dumpbin = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\dumpbin.exe' | Select-Object -First 1
if (-not $dumpbin -or -not (Test-Path -LiteralPath $dumpbin -PathType Leaf)) {
    Write-Host 'check-imports: dumpbin.exe not found through vswhere'
    exit 1
}

$output = & $dumpbin /nologo /dependents $dllPath
if ($LASTEXITCODE -ne 0) {
    Write-Host "check-imports: dumpbin failed with exit code $LASTEXITCODE"
    $output | ForEach-Object { Write-Host $_ }
    exit 1
}

# Dependency lines are indented bare file names. The headers around them are localized, so they are not used.
$dependencies = @($output | ForEach-Object { if ($_ -match '^\s+(\S+\.dll)\s*$') { $Matches[1] } } | Sort-Object -Unique)
$offenders = @($dependencies | Where-Object { $allowList -notcontains $_ })

Write-Host "check-imports: $dllPath"
Write-Host ("  dependencies: " + ($(if ($dependencies.Count) { $dependencies -join ', ' } else { '(none)' })))
if ($offenders.Count -gt 0) {
    Write-Host 'check-imports: FAILED, dependencies outside the allow-list:'
    $offenders | ForEach-Object { Write-Host "  $_" }
    exit 1
}
Write-Host 'check-imports: OK'
exit 0
