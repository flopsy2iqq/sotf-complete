<#
.SYNOPSIS
  Tests check-imports.ps1, make-package.ps1 and release-notes.ps1, and installs
  the finished zip into a fake game folder.

.DESCRIPTION
  Needs the built setup program (-Setup) and the MSVC linker, and no build of
  the mod: small stand-ins for hid.dll are linked here from an export list. They
  are never loaded.

  Everything is written under -WorkRoot, which is deleted before and after the
  run, and only when it holds the marker file of this script.

  Exits 0 when every check passes, 1 otherwise.

.EXAMPLE
  powershell -NoProfile -ExecutionPolicy Bypass -File tools\test-release-tools.ps1
#>
param(
    [string]$WorkRoot,
    [string]$Setup,
    [switch]$Keep
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0
$repo = Split-Path -Parent $PSScriptRoot
if (-not $WorkRoot) { $WorkRoot = Join-Path $repo '.work\release-tools-test' }
if (-not $Setup) { $Setup = Join-Path $repo 'build\installer\release\sotf-complete-setup.exe' }
$WorkRoot = [IO.Path]::GetFullPath($WorkRoot).TrimEnd('\')
$Setup = [IO.Path]::GetFullPath($Setup)
$marker = Join-Path $WorkRoot '.sotf-complete-release-tools-test'
$utf8 = New-Object System.Text.UTF8Encoding($false)

function Remove-WorkRoot {
    if (-not (Test-Path -LiteralPath $WorkRoot)) { return }
    if (-not (Test-Path -LiteralPath $marker)) { throw "$WorkRoot is not a folder of this script; it is not deleted" }
    Remove-Item -LiteralPath $WorkRoot -Recurse -Force
}

$script:passed = 0
$script:failed = @()
function Check([bool]$Condition, [string]$Name) {
    if ($Condition) { $script:passed++; Write-Host "  ok    $Name" } else { $script:failed += $Name; Write-Host "  FAIL  $Name" }
}

function Write-Text([string]$Path, [string]$Text) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    [IO.File]::WriteAllText($Path, $Text, $utf8)
}

# Runs a script of tools\ and returns its exit code and output.
function Invoke-Tool([string]$Name, [string[]]$Arguments) {
    $ErrorActionPreference = 'Continue'
    $output = & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot $Name) @Arguments 2>&1 | ForEach-Object { "$_" }
    return [pscustomobject]@{ Code = $LASTEXITCODE; Text = ($output -join "`n") }
}

function Assert-Tool($Result, [int]$Code, [string]$Says, [string]$Name) {
    $good = $Result.Code -eq $Code -and $Result.Text.Contains($Says)
    if (-not $good) { Write-Host "      exit code $($Result.Code), expected $Code and the text '$Says' in:`n$($Result.Text)" }
    Check $good $Name
}

# A DLL of nothing but an export list, forwarded to $From, and a version resource.
function New-FakeDll([string]$Path, [string[]]$Exports, [string]$Version = "$ours", [string]$From = 'KERNEL32.Sleep') {
    $dir = Split-Path -Parent $Path
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    Write-Text "$dir\fake.def" ("LIBRARY hid`nEXPORTS`n" + (($Exports | ForEach-Object { "  $_=$From" }) -join "`n") + "`n")
    Write-Text "$dir\fake.rc" ("1 VERSIONINFO`nFILEVERSION $($Version.Replace('.', ',')),0`nPRODUCTVERSION $($Version.Replace('.', ',')),0`nBEGIN`n" +
        "BLOCK `"StringFileInfo`" BEGIN BLOCK `"040904B0`" BEGIN VALUE `"FileVersion`", `"$Version`" VALUE `"ProductName`", `"sotf-complete`" END END`n" +
        "BLOCK `"VarFileInfo`" BEGIN VALUE `"Translation`", 0x409, 1200 END`nEND`n")
    & $rc /nologo /fo "$dir\fake.res" "$dir\fake.rc" | Out-Null
    & $link /NOLOGO /DLL /NOENTRY /MACHINE:X64 "/DEF:$dir\fake.def" "/OUT:$Path" "$dir\fake.res" | Out-Null
    if (-not (Test-Path -LiteralPath $Path)) { throw "the linker made no $Path" }
    # The build writes the default ini next to the DLL.
    Write-Text "$dir\sotf-complete.ini" "; settings`n[general]`nenabled=1`nquality=auto`n"
}

Remove-WorkRoot
Write-Text $marker 'made by tools\test-release-tools.ps1'
try {
    if (-not (Test-Path -LiteralPath $Setup)) { throw "$Setup was not found; build it first (cargo build --release in installer\) or pass -Setup" }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $link = & $vswhere -latest -products * -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\link.exe' | Select-Object -First 1
    $rc = Get-ChildItem (Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin\10.*\x64\rc.exe') | Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
    . (Join-Path $PSScriptRoot 'hid-exports.ps1')

    # The packages of this test have the version of the setup program that was built.
    $info = (Get-Item -LiteralPath $Setup).VersionInfo
    $ours = "$($info.FileMajorPart).$($info.FileMinorPart).$($info.FileBuildPart)"

    Write-Host 'check-imports.ps1'
    $good = Join-Path $WorkRoot 'good\hid.dll'
    New-FakeDll $good $HidExports
    Assert-Tool (Invoke-Tool 'check-imports.ps1' @('-Dll', $good)) 0 'OK' 'a hid.dll without imports passes'
    Assert-Tool (Invoke-Tool 'check-imports.ps1' @('-Dll', (Join-Path $env:SystemRoot 'System32\hid.dll'))) 1 'outside the allow-list' 'an import outside the allow-list is refused'

    Write-Host 'make-package.ps1'
    $out = Join-Path $WorkRoot 'out'
    $package = @('-Dll', $good, '-Setup', $Setup, '-OutDir', $out, '-Version', "$ours")
    Assert-Tool (Invoke-Tool 'make-package.ps1' $package) 0 "sotf-complete-$ours.zip" 'the package is built'
    $zip = Join-Path $out "sotf-complete-$ours.zip"
    $sha = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
    Check ([IO.File]::ReadAllText("$zip.sha256") -ceq "$sha  sotf-complete-$ours.zip`n") 'the checksum beside the zip is right'
    $other = Join-Path $WorkRoot 'other\hid.dll'
    New-FakeDll $other $HidExports -Version '9.9.8'
    Assert-Tool (Invoke-Tool 'make-package.ps1' (@('-Dll', $other) + $package[2..7])) 1 '9.9.8' 'a hid.dll of another version is refused'
    Assert-Tool (Invoke-Tool 'make-package.ps1' ($package[0..5] + @('-Version', '9.9.9'))) 1 '9.9.9' 'a setup program of another version is refused'
    $short = Join-Path $WorkRoot 'short\hid.dll'
    New-FakeDll $short @($HidExports | Where-Object { $_ -ne 'HidP_GetCaps' })
    Assert-Tool (Invoke-Tool 'make-package.ps1' (@('-Dll', $short) + $package[2..7])) 1 'HidP_GetCaps' 'a hid.dll with a function missing is refused'
    $ini = Join-Path $WorkRoot 'empty.ini'
    Write-Text $ini "[general]`nenabled=1`n"
    Assert-Tool (Invoke-Tool 'make-package.ps1' ($package + @('-Ini', $ini))) 1 'quality=auto' 'an ini without the quality is refused'

    Write-Host 'the zip, unpacked and installed'
    # Unpacked by Windows' own tar into a path that is hard on scripts.
    $user = Join-Path $WorkRoot ('user ' + [char]0x0418 + [char]0x0433 + [char]0x0440 + [char]0x044B + ' [x64] & co')
    $game = Join-Path $user 'Sons Of The Forest'
    New-Item -ItemType Directory -Path $game | Out-Null
    [void](Invoke-Tool 'make-package.ps1' $package)
    Push-Location -LiteralPath $user
    try { & "$env:SystemRoot\System32\tar.exe" -xf $zip } finally { Pop-Location }
    $top = Join-Path $user "sotf-complete-$ours"
    $names = @(Get-ChildItem -LiteralPath $top -Recurse -File | ForEach-Object { $_.FullName.Substring($top.Length + 1) })
    foreach ($name in 'sotf-complete-setup.exe', 'SHA256SUMS.txt', 'files\hid.dll', 'files\sotf-complete\sotf-complete.ini', 'docs\INSTALL.md', 'docs\INSTALL.ru.md', 'docs\LICENSE') {
        Check ($names -contains $name) "the zip holds $name"
    }
    $listed = @([IO.File]::ReadAllLines("$top\SHA256SUMS.txt") | Where-Object { $_ })
    Check ($listed.Count -eq $names.Count - 1) 'the checksums name every file but their own'
    $wrong = @($listed | Where-Object { $sum, $file = $_ -split '  ', 2; (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $top $file)).Hash -ne $sum })
    Check ($wrong.Count -eq 0) 'every checksum is right'

    # dinput8.dll of Windows imports hid.dll, as the game's UnityPlayer.dll does.
    Write-Text "$game\SonsOfTheForest.exe" 'not the game'
    Copy-Item -LiteralPath "$env:SystemRoot\System32\dinput8.dll" -Destination "$game\UnityPlayer.dll"
    if (Get-Process -Name 'SonsOfTheForest' -ErrorAction SilentlyContinue) { throw 'the game is running, so the setup program would refuse to work; close it first' }
    $setupCopy = Join-Path $top 'sotf-complete-setup.exe'
    $ErrorActionPreference = 'Continue'
    & $setupCopy --install --game $game --quality low | Out-Null
    Check ($LASTEXITCODE -eq 0) 'the setup program installs from the zip'
    Check ((Get-FileHash -LiteralPath "$game\hid.dll").Hash -eq (Get-FileHash -LiteralPath $good).Hash) 'hid.dll is in the game folder'
    Check ([IO.File]::ReadAllText("$game\sotf-complete\sotf-complete.ini") -match '(?m)^quality=low\r?$') 'the quality is in the ini'
    'n' | & $setupCopy --uninstall --game $game | Out-Null
    Check ($LASTEXITCODE -eq 0) 'the setup program uninstalls'
    Check (((Get-ChildItem -LiteralPath $game -Recurse).Name -join ', ') -eq 'SonsOfTheForest.exe, UnityPlayer.dll') 'the game folder is as it was before'
    $ErrorActionPreference = 'Stop'

    Write-Host 'release-notes.ps1'
    $log = Join-Path $WorkRoot 'CHANGELOG.md'
    Write-Text $log "# Changelog`n`n## [9.9.9] - unreleased`n`n- later`n`n## [$ours] - 2027-01-02`n`n- first thing`n`n## [0.0.9] - 2026-12-01`n"
    $notes = Join-Path $WorkRoot 'notes.md'
    $common = @('-Changelog', $log, '-OutFile', $notes, '-Zip', $zip)
    # The zip was built again above, with new times in it.
    $sha = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash.ToLowerInvariant()
    Assert-Tool (Invoke-Tool 'release-notes.ps1' ($common + @('-Version', "$ours", '-Tag', "v$ours"))) 0 'notes.md' 'the notes are written'
    $text = if (Test-Path -LiteralPath $notes) { [IO.File]::ReadAllText($notes) } else { '' }
    Check ($text.Contains('- first thing') -and -not $text.Contains('later') -and $text.Contains($sha) -and $text.Contains('gh attestation verify')) 'they hold the section, the checksum and the check'
    Check (-not $text.Contains('Linux')) 'and nothing about Linux without its package'
    $tar = Join-Path $WorkRoot "sotf-complete-$ours-linux.tar.gz"
    Write-Text $tar 'the package for Linux'
    $tarSha = (Get-FileHash -Algorithm SHA256 -LiteralPath $tar).Hash.ToLowerInvariant()
    Assert-Tool (Invoke-Tool 'release-notes.ps1' ($common + @('-Version', "$ours", '-Tag', "v$ours", '-Linux', $tar))) 0 'notes.md' 'the notes are written with the package for Linux'
    $text = [IO.File]::ReadAllText($notes)
    Check ($text.Contains("| ``$sha`` |`n| ``sotf-complete-$ours-linux.tar.gz`` | ``$tarSha`` |`n") -and $text.Contains('INSTALL.md#linux')) 'they hold both checksums and the way to the Linux guide'
    Assert-Tool (Invoke-Tool 'release-notes.ps1' ($common + @('-Version', "$ours", '-Tag', "v$ours", '-Linux', $zip))) 1 'linux.tar.gz' 'another file is not taken for the package for Linux'
    Assert-Tool (Invoke-Tool 'release-notes.ps1' ($common + @('-Version', "$ours", '-Tag', 'v9.9.7'))) 1 'v9.9.7' 'a tag of another version is refused'
    Assert-Tool (Invoke-Tool 'release-notes.ps1' ($common + @('-Version', '9.9.9', '-Tag', 'v9.9.9'))) 1 'unreleased' 'a section without a date is not released'
    Assert-Tool (Invoke-Tool 'release-notes.ps1' @('-Changelog', $log, '-Version', '9.9.9')) 0 'later' 'without a zip the section is only checked'
    Assert-Tool (Invoke-Tool 'release-notes.ps1' @('-Changelog', $log, '-Version', '0.0.9')) 1 'empty' 'an empty section is refused'
    Assert-Tool (Invoke-Tool 'release-notes.ps1' @('-Changelog', $log, '-Version', '3.0.0')) 1 'no section' 'a missing section is refused'
} catch {
    $script:failed += "stopped: $($_.Exception.Message) (line $($_.InvocationInfo.ScriptLineNumber))"
}
if (-not $Keep) { Remove-WorkRoot }
Write-Host ''
if ($script:failed.Count -gt 0) {
    Write-Host "test-release-tools: $($script:passed) passed, $($script:failed.Count) FAILED"
    $script:failed | ForEach-Object { Write-Host "  $_" }
    exit 1
}
Write-Host "test-release-tools: $($script:passed) passed"
exit 0
