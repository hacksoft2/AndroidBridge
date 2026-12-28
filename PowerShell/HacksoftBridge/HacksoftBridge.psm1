using namespace Hacksoft.Bridge.V132
using namespace System.Management.Automation

if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Hacksoft Bridge requires PowerShell 7.2 or later for Windows x64.'
}
if (!('Hacksoft.Bridge.V132.Native' -as [type])) { Add-Type -Path "$PSScriptRoot\Native.cs" -ErrorAction Stop }
[Native]::Initialize((Resolve-Path -LiteralPath "$PSScriptRoot\HacksoftBridge.Core.dll" -ErrorAction Stop).ProviderPath)

function Invoke-Bridge {
    param([string]$Task, [System.Collections.IDictionary]$Bound = @{})
    $settings = [Options]::new()
    foreach ($key in 'DeviceSerial','DeviceModel','HotspotProfile','Endpoint','Rotation','MaxSize','MaxFps','WindowWidth','WindowHeight','TrimTop','TrimBottom') {
        if ($Bound.ContainsKey($key)) { $settings.$key = $Bound[$key] }
    }
    if ($Bound['Record']) {
        $settings.Record = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Bound['Record'])
    }
    if ($Bound['Mode']) { $settings.Mode = @{ Auto=0; USB=1; Wireless=2; Hotspot=3 }[$Bound['Mode']] }
    $bit = 1
    foreach ($name in 'AudioOnPC','ViewOnly','ScreenOff','FitHeight','AutoTrim','Fullscreen','Borderless','RequestHotspot','WiFiOnly') {
        if ($Bound[$name]) { $settings.Flags += $bit }
        $bit *= 2
    }
    foreach ($row in [Native]::Run($Task, $settings)) {
        if ($Task -in 'Profiles','Shortcuts') { $row[0] }
        elseif ($Task -eq 'Hotspot') {
            [pscustomobject]@{ HotspotProfile=$row[0]; Gateway=$row[1]; Status=$row[3] }
        } elseif (!$row[0] -and $Task -eq 'Devices') { Write-Warning $row[3] }
        else { [pscustomobject]@{ DeviceSerial=$row[0]; DeviceModel=$row[1]; Transport=$row[2]; Status=$row[3] } }
    }
}

function Complete-BridgeValue {
    param($Name, $Word)
    $prefix = $Word.Trim([char[]]@(34,39))
    try {
        $values = if ($Name -eq 'HotspotProfile') { Get-HotspotProfile }
                  else { (Get-ADBDevice -WarningAction SilentlyContinue).$Name }
        foreach ($value in ($values | Sort-Object -Unique)) {
            if ($value -and $value.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) {
                [CompletionResult]::new(("'{0}'" -f $value.Replace("'","''")), $value, 'ParameterValue', $value)
            }
        }
    } catch { return }
}

function Get-ADBDevice {
    <# .SYNOPSIS
    List authorized Android phones and warn when a phone needs approval.
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Devices
}
function Get-HotspotProfile {
    <# .SYNOPSIS
    List the Wi-Fi profiles saved in Windows. This list can include ordinary networks.
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Profiles
}
function Connect-Hotspot {
    <# .SYNOPSIS
    Join the saved phone hotspot. Use WiFiOnly to skip the Bluetooth request.
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$HotspotProfile,
        [switch]$WiFiOnly
    )
    $target = if ($HotspotProfile) { $HotspotProfile } else { 'Saved hotspot' }
    if ($PSCmdlet.ShouldProcess($target,'Connect Wi-Fi')) {
        Invoke-Bridge Hotspot $PSBoundParameters
    }
}
function Start-ADBMirror {
    <# .SYNOPSIS
    Start scrcpy for an authorized device. Audio stays on the phone unless AudioOnPC is set.
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceModel,
        [switch]$AudioOnPC, [switch]$ViewOnly, [switch]$ScreenOff,
        [switch]$FitHeight, [switch]$AutoTrim, [switch]$Fullscreen, [switch]$Borderless,
        [ValidateSet(0,90,180,270)][int]$Rotation,
        [ValidateRange(1,32767)][int]$MaxSize,
        [ValidateRange(1,1000)][int]$MaxFps,
        [ValidateRange(1,32767)][int]$WindowWidth,
        [ValidateRange(1,32767)][int]$WindowHeight,
        [ValidateRange(0,32767)][int]$TrimTop,
        [ValidateRange(0,32767)][int]$TrimBottom,
        [ValidateNotNullOrEmpty()][string]$Record
    )
    if ($PSCmdlet.ShouldProcess('Authorized Android device','Start scrcpy')) { Invoke-Bridge Start $PSBoundParameters }
}
function Connect-ADB {
    <# .SYNOPSIS
    Connect ADB over USB, wireless debugging or a saved hotspot. Add StartScrcpy to show mirror options.
    .EXAMPLE
    Connect-ADB -Mode Auto -StartScrcpy -FitHeight -AutoTrim
    .EXAMPLE
    Connect-ADB -Mode Hotspot -HotspotProfile 'My phone'
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ValidateSet('Auto','USB','Wireless','Hotspot')][string]$Mode = 'Auto',
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceModel,
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$HotspotProfile,
        [ValidateNotNullOrEmpty()][string]$Endpoint,
        [switch]$RequestHotspot,
        [switch]$StartScrcpy
    )
    dynamicparam {
        if ($StartScrcpy) {
            $params = [RuntimeDefinedParameterDictionary]::new()
            foreach ($item in (Get-Command Start-ADBMirror -CommandType Function).Parameters.Values) {
                if ($item.Name -in 'DeviceSerial','DeviceModel' -or $item.Name -in [Cmdlet]::CommonParameters -or $item.Name -in [Cmdlet]::OptionalCommonParameters) { continue }
                $params.Add($item.Name,[RuntimeDefinedParameter]::new($item.Name,$item.ParameterType,$item.Attributes))
            }
            $params
        }
    }
    end {
        if (!$PSCmdlet.ShouldProcess($Mode,'Connect ADB and start mirroring only if requested')) { return }
        $device = Invoke-Bridge Connect $PSBoundParameters
        $device
        if ($StartScrcpy -and $device.DeviceSerial) {
            $mirror = @{}
            foreach ($key in $PSBoundParameters.Keys) { $mirror[$key] = $PSBoundParameters[$key] }
            $mirror.Remove('DeviceModel')
            $mirror.Remove('Endpoint')
            $mirror.DeviceSerial = $device.DeviceSerial
            Invoke-Bridge Start $mirror
        }
    }
}
function Disconnect-ADB {
    <# .SYNOPSIS
    Disconnect one IP-based wireless ADB session without stopping the ADB server.
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [Parameter(Mandatory,ValueFromPipelineByPropertyName)]
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial
    )
    process {
        if ($PSCmdlet.ShouldProcess($DeviceSerial,'Disconnect wireless ADB')) { Invoke-Bridge Disconnect $PSBoundParameters }
    }
}
function Stop-ADBMirror {
    <# .SYNOPSIS
    Stop the mirror started by this PowerShell process. Keep ADB connected.
    #>
    [CmdletBinding(SupportsShouldProcess)] param()
    if ($PSCmdlet.ShouldProcess('Current PowerShell mirror','Stop scrcpy')) { Invoke-Bridge Stop }
}
function Update-ADBCrop {
    <# .SYNOPSIS
    Check black bars again and restart the current non-recording mirror.
    #>
    [CmdletBinding(SupportsShouldProcess)] param()
    if ($PSCmdlet.ShouldProcess('Current PowerShell mirror','Recheck crop')) { Invoke-Bridge Recheck }
}
function Get-ADBShortcut {
    <# .SYNOPSIS
    Show keyboard shortcuts from the selected scrcpy executable.
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Shortcuts
}
