#Requires -Version 7.2
[CmdletBinding()]
param([switch]$Live)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = (Test-ModuleManifest "$root\PowerShell\HacksoftBridge\HacksoftBridge.psd1").Version
$dir = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$null = New-Item -ItemType Directory -Path $dir
try {
    Expand-Archive -LiteralPath "$root\Binaries\HacksoftBridge-PowerShell-$version-x64.zip" -DestinationPath $dir
    [IO.Compression.ZipFile]::ExtractToDirectory("$root\Binaries\HacksoftBridge.$version.nupkg","$dir\package")
    $module = "$dir\HacksoftBridge"
    foreach ($file in 'HacksoftBridge.Core.dll','HacksoftBridge.psm1','Native.cs','HacksoftBridge.psd1','LICENSE.txt','README.md',
        'en-GB\HacksoftBridge.psm1-Help.xml','en-US\HacksoftBridge.psm1-Help.xml','en-CA\HacksoftBridge.psm1-Help.xml') {
        if ((Get-FileHash "$module\$file").Hash -ne (Get-FileHash "$dir\package\$file").Hash) { throw "Package mismatch for $file" }
    }
    if ((Get-FileHash "$module\HacksoftBridge.Core.dll").Hash -ne (Get-FileHash "$root\Windows\HacksoftBridge.Core.dll").Hash) {
        throw 'Desktop and module libraries differ.'
    }
    # Exit the child session before deleting its loaded DLL.
    $script = Join-Path $dir 'Checks.ps1'
    @'
param([switch]$Live)
$ErrorActionPreference = 'Stop'
Import-Module "$PSScriptRoot\HacksoftBridge\HacksoftBridge.psd1" -Force
if (@(Get-Command -Module HacksoftBridge).Count -ne 9) { throw 'Incorrect command list.' }
# Qualify help names so older .ps1 files on PATH cannot supply their help.
foreach ($command in Get-Command -Module HacksoftBridge) {
    $help = Get-Help "HacksoftBridge\$($command.Name)" -Full
    if (!$help.description -or !$help.examples.example -or !$help.inputTypes.inputType -or !$help.returnValues.returnValue) {
        throw "Incomplete help for $command"
    }
    foreach ($name in $command.Parameters.Keys) {
        if ($name -in [System.Management.Automation.Cmdlet]::CommonParameters -or $name -in [System.Management.Automation.Cmdlet]::OptionalCommonParameters) { continue }
        $entry = $help.parameters.parameter | Where-Object name -eq $name
        if (!$entry.description.text) { throw "Missing help for $command -$name" }
    }
}
$connectHelp = Get-Help HacksoftBridge\Connect-ADB -Full | Out-String -Width 230
foreach ($option in (Get-Help HacksoftBridge\Start-ADBMirror -Full).parameters.parameter.name) {
    if ($option -notin 'DeviceSerial','DeviceModel','WhatIf','Confirm' -and !$connectHelp.Contains("-$option ")) {
        throw "Missing documentation for -StartScrcpy -$option"
    }
}
'Checked offline help for nine commands and dynamic mirror options.'
function Get-Completions([string]$line) {
    (TabExpansion2 $line $line.Length).CompletionMatches.CompletionText
}
if ((Get-Completions 'Connect-ADB -AutoT') -contains '-AutoTrim') { throw 'Early mirror parameter.' }
if ((Get-Completions 'Connect-ADB -StartScrcpy -AutoT') -notcontains '-AutoTrim') { throw 'Missing mirror parameter.' }
Connect-ADB -StartScrcpy -Rotation 90 -FitHeight -MaxFps 30 -WhatIf
Connect-Hotspot -WhatIf
$profiles = @(Get-HotspotProfile)
if ($profiles.Count -and (Get-Completions 'Connect-Hotspot -HotspotProfile ') -notcontains ("'{0}'" -f $profiles[0].Replace("'","''"))) {
    throw 'Missing profile completion.'
}
if ($Live) {
    $phones = @(Get-ADBDevice)
    if (!$phones.Count) { throw 'Live test requires an authorized phone.' }
    $device = $phones[0]
    foreach ($name in 'DeviceSerial','DeviceModel') {
        if ((Get-Completions "Connect-ADB -$name ") -notcontains ("'{0}'" -f $device.$name.Replace("'","''"))) { throw "Missing $name" }
    }
    if ((Connect-ADB -DeviceSerial $device.DeviceSerial).DeviceSerial -cne $device.DeviceSerial) { throw 'Wrong target.' }
    $refused = $false
    try { Connect-ADB -DeviceSerial ([guid]::NewGuid().ToString()) }
    catch { $refused = $_.Exception.Message -like '*selected phone is unavailable*' }
    if (!$refused) { throw 'Missing target did not fail as expected.' }
}
'@ | Set-Content -LiteralPath $script
    $arguments = if ($Live) { @('-Live') } else { @() }
    & "$PSHOME\pwsh.exe" -NoProfile -NonInteractive -File $script @arguments
    if ($LASTEXITCODE) { throw 'Module checks failed.' }
    "PowerShell checks passed for $version."
} finally {
    if ((Split-Path -Parent $dir) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        (Split-Path -Leaf $dir) -match '^[0-9a-f-]{36}$') {
        Remove-Item -LiteralPath $dir -Recurse -Force
    }
}
