# The functions that hid.dll of Windows 10 and 11 exports. The game and its plugins
# get ours in its place, so it has to offer all of them (dot-sourced).

$HidExports = @(
    'HidD_FlushQueue', 'HidD_FreePreparsedData', 'HidD_GetAttributes', 'HidD_GetConfiguration', 'HidD_GetFeature',
    'HidD_GetHidGuid', 'HidD_GetIndexedString', 'HidD_GetInputReport', 'HidD_GetManufacturerString',
    'HidD_GetMsGenreDescriptor', 'HidD_GetNumInputBuffers', 'HidD_GetPhysicalDescriptor', 'HidD_GetPreparsedData',
    'HidD_GetProductString', 'HidD_GetSerialNumberString', 'HidD_Hello', 'HidD_SetConfiguration', 'HidD_SetFeature',
    'HidD_SetNumInputBuffers', 'HidD_SetOutputReport', 'HidP_GetButtonCaps', 'HidP_GetCaps', 'HidP_GetData',
    'HidP_GetExtendedAttributes', 'HidP_GetLinkCollectionNodes', 'HidP_GetScaledUsageValue', 'HidP_GetSpecificButtonCaps',
    'HidP_GetSpecificValueCaps', 'HidP_GetUsageValue', 'HidP_GetUsageValueArray', 'HidP_GetUsages', 'HidP_GetUsagesEx',
    'HidP_GetValueCaps', 'HidP_InitializeReportForID', 'HidP_MaxDataListLength', 'HidP_MaxUsageListLength',
    'HidP_SetData', 'HidP_SetScaledUsageValue', 'HidP_SetUsageValue', 'HidP_SetUsageValueArray', 'HidP_SetUsages',
    'HidP_TranslateUsagesToI8042ScanCodes', 'HidP_UnsetUsages', 'HidP_UsageListDifference',
    'HidP_GetButtonArray', 'HidP_SetButtonArray', 'HidP_GetVersionInternal'
)

# The functions of that list that $Dll does not export, read with dumpbin.
function Get-MissingHidExports([string]$Dll) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $dumpbin = & $vswhere -latest -products * -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\dumpbin.exe' | Select-Object -First 1
    if (-not $dumpbin) { throw 'dumpbin.exe was not found; it comes with the MSVC build tools' }
    $text = (& $dumpbin /nologo /exports $Dll) -join "`n"
    $found = @([regex]::Matches($text, '\bHid[DP]_\w+') | ForEach-Object { $_.Value })
    return @($HidExports | Where-Object { $found -cnotcontains $_ })
}
