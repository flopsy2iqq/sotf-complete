<#
.SYNOPSIS
  Writes the GitHub release notes of a version: its CHANGELOG.md section, the
  checksums of the packages, and how to check where they were built.

.DESCRIPTION
  Without -Zip it only checks that the section exists and is not empty, and prints
  it; CI does that on every push. With -Tag, the tag has to be v<Version> and the
  section has to carry a date instead of "unreleased".

  Exit code 0 on success; 1 on any failure, and then nothing is written.

.PARAMETER Linux
  The tar.gz for Linux, which gets a line of its own. Optional.

.PARAMETER Version
  Default: the project VERSION in CMakeLists.txt.

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\release-notes.ps1 -Tag v0.1.0 -Zip build\package\sotf-complete-0.1.0.zip -OutFile build\notes.md
#>
param(
    [string]$Version,
    [string]$Tag,
    [string]$Zip,
    [string]$Linux,
    [string]$OutFile,
    [string]$Changelog
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
$repo = Split-Path -Parent $PSScriptRoot
if (-not $Changelog) { $Changelog = Join-Path $repo 'CHANGELOG.md' }
$utf8 = New-Object System.Text.UTF8Encoding($false)

try {
    if (-not $Version) {
        $m = [regex]::Match([IO.File]::ReadAllText((Join-Path $repo 'CMakeLists.txt')), 'project\s*\(\s*\S+\s+VERSION\s+([0-9][0-9.]*)')
        if (-not $m.Success) { throw 'no project VERSION in CMakeLists.txt; pass -Version' }
        $Version = $m.Groups[1].Value
    }
    if ($Tag -and $Tag -ne "v$Version") { throw "the tag $Tag does not fit version $Version (expected v$Version)" }

    # From "## [<Version>] - <date>" to the next heading of that level.
    $text = [IO.File]::ReadAllText($Changelog, $utf8) -replace "`r`n", "`n"
    $m = [regex]::Match($text, "(?ms)^## \[$([regex]::Escape($Version))\] - (?<date>[^\n]*)\n(?<body>.*?)(?=^## |\z)")
    if (-not $m.Success) { throw "$Changelog has no section '## [$Version] - <date>'" }
    $section = $m.Groups['body'].Value.Trim()
    if (-not $section) { throw "the section of $Version is empty" }
    if ($Tag -and $m.Groups['date'].Value -notmatch '^\d{4}-\d\d-\d\d\s*$') {
        throw "the section of $Version says '$($m.Groups['date'].Value.Trim())' where its date belongs"
    }
    if (-not $Zip) {
        Write-Host $section
        exit 0
    }

    $name = "sotf-complete-$Version.zip"
    if ((Split-Path -Leaf $Zip) -ne $name) { throw "the zip has to be $name" }
    $sha = (Get-FileHash -Algorithm SHA256 -LiteralPath $Zip).Hash.ToLowerInvariant()
    $linuxRow = ''
    $linuxHelp = ''
    if ($Linux) {
        $linuxName = "sotf-complete-$Version-linux.tar.gz"
        if ((Split-Path -Leaf $Linux) -ne $linuxName) { throw "the package for Linux has to be $linuxName" }
        $linuxSha = (Get-FileHash -Algorithm SHA256 -LiteralPath $Linux).Hash.ToLowerInvariant()
        $linuxRow = "`n| ``$linuxName`` | ``$linuxSha`` |"
        $linuxHelp = "`n`n**Linux:** take ``$linuxName``. [How to install it](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md#linux). On Linux, ``sha256sum`` shows the checksum."
    }
    $notes = @"
$section

## Check the download

| File | SHA-256 |
|---|---|
| ``$name`` | ``$sha`` |$linuxRow

In PowerShell: ``Get-FileHash $name``. GitHub Actions built it from this repository and attests it: ``gh attestation verify $name --repo flopsy2iqq/sotf-complete``.$linuxHelp

Windows may warn about ``sotf-complete-setup.exe``, because it is not signed. [What that means, and how to install by hand](https://github.com/flopsy2iqq/sotf-complete/blob/main/docs/INSTALL.md#windows-warns-about-the-program).

## Support

sotf-complete is free. If you want to say thank you, you can [buy a coffee on Ko-fi](https://ko-fi.com/flopsy2iq) or [join on Patreon](https://www.patreon.com/c/flopsy2iq).
"@ -replace "`r`n", "`n"
    [IO.File]::WriteAllText([IO.Path]::GetFullPath($OutFile), "$notes`n", $utf8)
    Write-Host "release-notes: $OutFile"
    exit 0
} catch {
    Write-Host "release-notes: FAILED: $($_.Exception.Message)"
    exit 1
}
