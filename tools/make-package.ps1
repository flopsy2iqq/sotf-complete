<#
.SYNOPSIS
  Builds the release zip sotf-complete-<Version>.zip.

.DESCRIPTION
  Writes <OutDir>\sotf-complete-<Version>\, a zip of that folder next to it, and
  the zip's checksum as <zip>.sha256:
    sotf-complete-setup.exe   the installer (-Setup)
    files\                    laid out as in the game folder, so that it can also be
                              copied there by hand:
      hid.dll                 the mod (-Dll)
      sotf-complete\          sotf-complete.ini with the defaults (-Ini), which the
                              build writes next to hid.dll
    docs\                     guides, changelog and licences
    SHA256SUMS.txt            every file above; the installer checks files\ with it

  It fails when hid.dll could keep the game from starting (check-imports.ps1, or
  one of Windows' hid.dll functions missing), when the version of a binary is not
  the package's, or when the ini has no quality to set.

.PARAMETER Version
  Default: the project VERSION in CMakeLists.txt.

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-package.ps1
#>
param(
    [string]$Dll,
    [string]$Setup,
    [string]$Ini,
    [string]$OutDir,
    [string]$Version
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Dll) { $Dll = Join-Path $repo 'build\Release\hid.dll' }
if (-not $Setup) { $Setup = Join-Path $repo 'build\installer\release\sotf-complete-setup.exe' }
if (-not $Ini) { $Ini = Join-Path (Split-Path -Parent $Dll) 'sotf-complete.ini' }
if (-not $OutDir) { $OutDir = Join-Path $repo 'build\package' }
$docs = @('docs\INSTALL.md', 'docs\INSTALL.ru.md', 'docs\FEATURES.md', 'docs\COMPATIBILITY.md', 'CHANGELOG.md', 'LICENSE', 'THIRD_PARTY_NOTICES.txt')

. (Join-Path $PSScriptRoot 'hid-exports.ps1')

function Get-Sha256([string]$Path) { return (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToLowerInvariant() }

try {
    if (-not $Version) {
        $m = [regex]::Match([IO.File]::ReadAllText((Join-Path $repo 'CMakeLists.txt')), 'project\s*\(\s*\S+\s+VERSION\s+([0-9][0-9.]*)')
        if (-not $m.Success) { throw 'no project VERSION in CMakeLists.txt; pass -Version' }
        $Version = $m.Groups[1].Value
    }
    if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "unusable version '$Version'" }
    foreach ($file in $Dll, $Setup, $Ini) {
        if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "$file was not found; build it first" }
    }
    foreach ($file in $Dll, $Setup) {
        # Explorer, the installer's messages and the log archive show this version.
        $info = (Get-Item -LiteralPath $file).VersionInfo
        $found = "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart)"
        if ($info.ProductName -ne 'sotf-complete' -or $found -ne $Version) {
            throw "$file says it is '$($info.ProductName)' $found in its version resource, not 'sotf-complete' $Version"
        }
    }
    $check = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'check-imports.ps1') -Dll $Dll)
    if ($LASTEXITCODE -ne 0) { throw ($check -join ' ') }
    $missing = @(Get-MissingHidExports $Dll)
    if ($missing.Count -gt 0) { throw "$Dll does not export $($missing -join ', '), and the game could not start with it" }
    # The installer sets this value for the first start.
    if ([IO.File]::ReadAllText($Ini) -notmatch '(?ms)^\[general\].*?^quality=auto\r?$') { throw "$Ini has no quality=auto in [general]" }

    $name = "sotf-complete-$Version"
    $OutDir = [IO.Path]::GetFullPath($OutDir)
    $folder = Join-Path $OutDir $name
    $zip = "$folder.zip"
    foreach ($old in $folder, $zip, "$zip.sha256") { if (Test-Path -LiteralPath $old) { Remove-Item -LiteralPath $old -Recurse -Force } }
    New-Item -ItemType Directory -Force -Path "$folder\files\sotf-complete", "$folder\docs" | Out-Null
    Copy-Item -LiteralPath $Setup -Destination "$folder\sotf-complete-setup.exe"
    Copy-Item -LiteralPath $Dll -Destination "$folder\files\hid.dll"
    Copy-Item -LiteralPath $Ini -Destination "$folder\files\sotf-complete\sotf-complete.ini"
    foreach ($doc in $docs) { Copy-Item -LiteralPath (Join-Path $repo $doc) -Destination "$folder\docs" }

    $files = @(Get-ChildItem -LiteralPath $folder -Recurse -File | ForEach-Object { $_.FullName.Substring($folder.Length + 1) } | Sort-Object)
    $utf8 = New-Object System.Text.UTF8Encoding($false)
    $sums = $files | ForEach-Object { "$(Get-Sha256 (Join-Path $folder $_))  $($_.Replace('\', '/'))`n" }
    [IO.File]::WriteAllText("$folder\SHA256SUMS.txt", ($sums -join ''), $utf8)
    # Windows' own tar: Compress-Archive of PowerShell 5.1 writes backslashes into the zip.
    & "$env:SystemRoot\System32\tar.exe" -a -c -f $zip -C $OutDir $name
    if ($LASTEXITCODE -ne 0) { throw 'tar could not write the zip' }
    [IO.File]::WriteAllText("$zip.sha256", "$(Get-Sha256 $zip)  $name.zip`n", $utf8)

    $sums | ForEach-Object { Write-Host "  $($_.TrimEnd())" }
    Write-Host "make-package: $zip ($((Get-Item -LiteralPath $zip).Length) bytes, SHA-256 $(Get-Sha256 $zip))"
    exit 0
} catch {
    Write-Host "make-package: FAILED: $($_.Exception.Message)"
    exit 1
}
