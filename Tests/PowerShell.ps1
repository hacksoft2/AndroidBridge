#Requires -Version 7.2
[CmdletBinding()]
param([switch]$Live, [switch]$OnlineHelp)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$version = (Test-ModuleManifest "$root\PowerShell\HacksoftAndroidBridge\HacksoftAndroidBridge.psd1").Version
$dir = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$null = New-Item -ItemType Directory -Path $dir
try {
    Expand-Archive -LiteralPath "$root\Binaries\HacksoftAndroidBridge-PowerShell-$version-x64.zip" -DestinationPath $dir
    [IO.Compression.ZipFile]::ExtractToDirectory("$root\Binaries\HacksoftAndroidBridge.$version.nupkg","$dir\package")
    $module = "$dir\HacksoftAndroidBridge"
    foreach ($file in 'HacksoftBridge.Core.dll','HacksoftAndroidBridge.psm1','Native.cs','HacksoftAndroidBridge.psd1','LICENSE.txt','README.md',
        'en-GB\HacksoftAndroidBridge.psm1-Help.xml','en-US\HacksoftAndroidBridge.psm1-Help.xml','en-CA\HacksoftAndroidBridge.psm1-Help.xml') {
        if ((Get-FileHash "$module\$file").Hash -ne (Get-FileHash "$dir\package\$file").Hash) { throw "Package mismatch for $file" }
    }
    if ((Get-FileHash "$module\HacksoftBridge.Core.dll").Hash -ne (Get-FileHash "$root\Windows\HacksoftBridge.Core.dll").Hash) {
        throw 'Desktop and module libraries differ.'
    }
    if ($OnlineHelp) {
        # Verify the unqualified module version and help discovery without touching installed help.
        $checkScript = Join-Path $dir 'UpdateCheck.ps1'
        @'
$ErrorActionPreference = 'Stop'
$env:PSModulePath = "$PSScriptRoot;$PSHOME\Modules"
$module = Get-Module -ListAvailable HacksoftAndroidBridge
if (@($module).Count -ne 1 -or $module.ModuleBase -ne "$PSScriptRoot\HacksoftAndroidBridge" -or !$module.HelpInfoUri) {
    throw 'Expected one temporary module with its help feed.'
}
$file = Join-Path $module.ModuleBase 'en-GB\HacksoftAndroidBridge.psm1-Help.xml'
Move-Item -LiteralPath $file -Destination "$PSScriptRoot\original.xml"
Update-Help -Module HacksoftAndroidBridge -Scope AllUsers -UICulture en-GB -Force
if (!(Test-Path $file) -or ([xml](Get-Content -Raw $file)).SelectNodes('/*/*[local-name()="command"]').Count -ne 17) {
    throw 'The public feed did not restore all 17 commands.'
}
'Public help check passed.'
'@ | Set-Content -LiteralPath $checkScript
        & "$PSHOME\pwsh.exe" -NoProfile -NonInteractive -File $checkScript
        if ($LASTEXITCODE) { throw 'Online help check failed.' }
    }
    # Exit the child session before deleting its loaded DLL.
    $script = Join-Path $dir 'Checks.ps1'
    @'
param([switch]$Live)
$ErrorActionPreference = 'Stop'
Import-Module "$PSScriptRoot\HacksoftAndroidBridge\HacksoftAndroidBridge.psd1" -Force
if (@(Get-Command -Module HacksoftAndroidBridge).Count -ne 17) { throw 'Incorrect command list.' }
# Qualify help names so older .ps1 files on PATH cannot supply their help.
foreach ($command in Get-Command -Module HacksoftAndroidBridge) {
    $help = Get-Help "HacksoftAndroidBridge\$($command.Name)" -Full
    if (!$help.description -or !$help.examples.example -or !$help.inputTypes.inputType -or !$help.returnValues.returnValue) {
        throw "Incomplete help for $command"
    }
    foreach ($name in $command.Parameters.Keys) {
        if ($name -in [System.Management.Automation.Cmdlet]::CommonParameters -or $name -in [System.Management.Automation.Cmdlet]::OptionalCommonParameters) { continue }
        $entry = $help.parameters.parameter | Where-Object name -eq $name
        if (!$entry.description.text) { throw "Missing help for $command -$name" }
    }
}
$connectHelp = Get-Help HacksoftAndroidBridge\Connect-ADB -Full | Out-String -Width 230
foreach ($option in (Get-Help HacksoftAndroidBridge\Start-ADBMirror -Full).parameters.parameter.name) {
    if ($option -notin 'DeviceSerial','DeviceModel','WhatIf','Confirm' -and !$connectHelp.Contains("-$option ")) {
        throw "Missing documentation for -StartScrcpy -$option"
    }
}
'Checked offline help for 17 commands and dynamic mirror options.'
function Get-Completions([string]$line) {
    (TabExpansion2 $line $line.Length).CompletionMatches.CompletionText
}
if ((Get-Completions 'Connect-ADB -AutoT') -contains '-AutoTrim') { throw 'Early mirror parameter.' }
if ((Get-Completions 'Connect-ADB -StartScrcpy -AutoT') -notcontains '-AutoTrim') { throw 'Missing mirror parameter.' }
Connect-ADB -StartScrcpy -Rotation 90 -FitHeight -MaxFps 30 -WhatIf
Connect-Hotspot -WhatIf
Connect-Hotspot -USB -WhatIf
Connect-Hotspot -USB -DeviceSerial 'test' -Disconnect -WhatIf
$invalid = $false
try { Connect-Hotspot -USB -WiFiOnly -WhatIf } catch [System.Management.Automation.ParameterBindingException] { $invalid = $true }
if (!$invalid) { throw 'USB and Wi-Fi parameters were accepted together.' }
Install-ADBPlatformTools -WhatIf
Install-Scrcpy -WhatIf
$options=Get-BridgeRecovery
Set-BridgeRecovery -RestoreHotspot $true -RestartIfAway $true -ReconnectADB $true -WhatIf
if(($options|ConvertTo-Json) -ne (Get-BridgeRecovery|ConvertTo-Json)){throw 'WhatIf changed recovery settings.'}
if($options.AdbPaused -isnot [bool]){throw 'Recovery state is missing.'}
Register-BridgePhone -BluetoothAddress '001122334455' -WhatIf
Stop-ADBMirror -DeviceSerial 'test' -WhatIf
Update-ADBCrop -DeviceModel 'test' -WhatIf
if (@(Get-ADBTools).Count -ne 2) { throw 'Tool discovery failed.' }
$null = Get-ADBMirror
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
