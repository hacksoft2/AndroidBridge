using namespace Hacksoft.AndroidBridge.V150
using namespace System.Management.Automation

if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Hacksoft Android Bridge requires PowerShell 7.2 or later for Windows x64.'
}
if (!('Hacksoft.AndroidBridge.V150.Native' -as [type])) { Add-Type -Path "$PSScriptRoot\Native.cs" -ErrorAction Stop }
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
    <#
    .SYNOPSIS
    List authorized Android phones.
    .DESCRIPTION
    Queries the shared ADB server. USB and wireless connections to one phone can produce separate entries. An unauthorized device produces a warning. Unlock it and approve the debugging prompt.
    .EXAMPLE
    Get-ADBDevice
    .EXAMPLE
    Get-ADBDevice | Format-Table DeviceModel, DeviceSerial, Transport
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, Transport and Status.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Connect-ADB
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Devices
}
function Get-HotspotProfile {
    <#
    .SYNOPSIS
    List saved Windows Wi-Fi profiles.
    .DESCRIPTION
    Returns profile names for the local Wi-Fi adapters, including ordinary networks. A saved name does not prove that the network is visible or belongs to the phone.
    .EXAMPLE
    Get-HotspotProfile
    .EXAMPLE
    Get-HotspotProfile | Where-Object { $_ -like "*phone*" }
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.String. One saved profile name per result.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Connect-Hotspot
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Profiles
}
function Connect-Hotspot {
    <#
    .SYNOPSIS
    Join a saved phone hotspot.
    .DESCRIPTION
    If necessary, request activation through the running, paired desktop app over Bluetooth. Wait for Wi-Fi and a gateway. Changing Wi-Fi networks can interrupt Internet access and use mobile data.
    .PARAMETER HotspotProfile
    Name of the saved Windows Wi-Fi profile. Press Tab to list profiles. If omitted, Bridge uses its saved profile when available.
    .PARAMETER WiFiOnly
    Join the saved network without sending a Bluetooth request. The hotspot must already be on.
    .EXAMPLE
    Connect-Hotspot
    .EXAMPLE
    Connect-Hotspot -HotspotProfile 'My phone' -WiFiOnly
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with HotspotProfile, Gateway and Status.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Get-HotspotProfile
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$HotspotProfile,
        [switch]$WiFiOnly
    )
    $target = if ($HotspotProfile) { $HotspotProfile } else { 'Saved hotspot' }
    if ($PSCmdlet.ShouldProcess($target,'Connect Wi-Fi')) {
        Invoke-Bridge Hotspot $PSBoundParameters
    }
}
function Start-ADBMirror {
    <#
    .SYNOPSIS
    Start scrcpy on an authorized ADB connection.
    .DESCRIPTION
    Connect first with Connect-ADB. Select a serial when more than one connection matches. Use Bridge Settings to install or select scrcpy. One mirror can run in this PowerShell process. Audio stays on the phone by default.
    .PARAMETER DeviceSerial
    Select one authorized ADB serial exactly as shown by Get-ADBDevice. Omit DeviceModel. Press Tab to list choices.
    .PARAMETER DeviceModel
    Select an authorized model name. Omit DeviceSerial. If a model matches multiple connections, use DeviceSerial instead.
    .PARAMETER AudioOnPC
    Forward audio to the PC. By default audio stays on the phone.
    .PARAMETER ViewOnly
    Disable keyboard and mouse control of the phone. Omit ScreenOff.
    .PARAMETER ScreenOff
    Turn the phone screen off while mirroring. Requires control. Omit ViewOnly.
    .PARAMETER FitHeight
    Fit to the desktop work area height and preserve aspect ratio. Overrides initial dimensions. Omit Fullscreen.
    .PARAMETER AutoTrim
    Detect black bars from the current screen. Start playback first. Omit manual trim values. Run Update-ADBCrop when the picture changes.
    .PARAMETER Fullscreen
    Start in full screen. Omit FitHeight.
    .PARAMETER Borderless
    Remove the window frame and title bar.
    .PARAMETER Rotation
    Rotate the displayed picture by 0, 90, 180 or 270 degrees. Default is 0.
    .PARAMETER MaxSize
    Limit the longer video dimension to 1 through 32767 pixels. Omit to keep the scrcpy default.
    .PARAMETER MaxFps
    Limit video to 1 through 1000 frames per second. The device can deliver fewer frames.
    .PARAMETER WindowWidth
    Initial window width in pixels, 1 through 32767. Omit to let scrcpy choose.
    .PARAMETER WindowHeight
    Initial window height in pixels, 1 through 32767. Omit to let scrcpy choose.
    .PARAMETER TrimTop
    Remove 0 through 32767 pixels from the top. Leave a visible image and omit AutoTrim.
    .PARAMETER TrimBottom
    Remove 0 through 32767 pixels from the bottom. Leave a visible image and omit AutoTrim.
    .PARAMETER Record
    Save the session in a new .mp4 or .mkv file. Choose an existing directory and an unused filename. Stop the mirror to finish writing the file.
    .EXAMPLE
    Start-ADBMirror -ViewOnly -MaxSize 1280 -MaxFps 30
    .EXAMPLE
    Start-ADBMirror -FitHeight -AutoTrim -Rotation 90
    .EXAMPLE
    Start-ADBMirror -AudioOnPC -Record '.\Session.mkv'
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, Transport and Status.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Stop-ADBMirror
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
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
    <#
    .SYNOPSIS
    Connect to Android over USB, wireless ADB or a hotspot.
    .DESCRIPTION
    Auto tries USB first, then wireless ADB, then the configured hotspot. Phone approval or wireless pairing must already be in place. A device selector must match a current authorized connection. Mirroring is optional.
    .PARAMETER Mode
    Choose Auto (default), USB, Wireless or Hotspot. Hotspot requests activation through the paired desktop app if necessary.
    .PARAMETER DeviceSerial
    Select one authorized ADB serial exactly as shown by Get-ADBDevice. Omit DeviceModel. Press Tab to list choices.
    .PARAMETER DeviceModel
    Select an authorized model name. Omit DeviceSerial. If a model matches multiple connections, use DeviceSerial instead.
    .PARAMETER HotspotProfile
    Name of the saved Windows Wi-Fi profile. Press Tab to list profiles. If omitted, Bridge uses its saved profile when available.
    .PARAMETER Endpoint
    Wireless connection address in IPv4:port or [IPv6]:port form. Use the connection port after pairing. Omit DeviceSerial and DeviceModel. Incompatible with USB mode.
    .PARAMETER RequestHotspot
    Allow a Bluetooth activation request when Auto falls back to the hotspot. Requires the paired desktop app. Hotspot mode already requests activation.
    .PARAMETER StartScrcpy
    Start mirroring after ADB connects. Put this switch before mirror options for Tab completion. See Get-Help Start-ADBMirror -Full.
    .EXAMPLE
    Connect-ADB
    .EXAMPLE
    Connect-ADB -Mode Wireless -Endpoint '192.168.1.25:37111'
    .EXAMPLE
    Connect-ADB -Mode Hotspot -HotspotProfile 'My phone'
    .EXAMPLE
    Connect-ADB -Mode USB -StartScrcpy -AutoTrim -FitHeight -MaxFps 30
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, Transport and Status. StartScrcpy adds a second result for the mirror.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.

    After -StartScrcpy, these additional parameters are available. Use Get-Help Start-ADBMirror -Parameter Name for individual details.
    -AudioOnPC  Forward audio to the PC. By default audio stays on the phone.
    -ViewOnly  Disable keyboard and mouse control of the phone. Omit ScreenOff.
    -ScreenOff  Turn the phone screen off while mirroring. Requires control. Omit ViewOnly.
    -FitHeight  Fit to the desktop work area height and preserve aspect ratio. Overrides initial dimensions. Omit Fullscreen.
    -AutoTrim  Detect black bars from the current screen. Start playback first. Omit manual trim values. Run Update-ADBCrop when the picture changes.
    -Fullscreen  Start in full screen. Omit FitHeight.
    -Borderless  Remove the window frame and title bar.
    -Rotation  Rotate the displayed picture by 0, 90, 180 or 270 degrees. Default is 0.
    -MaxSize  Limit the longer video dimension to 1 through 32767 pixels. Omit to keep the scrcpy default.
    -MaxFps  Limit video to 1 through 1000 frames per second. The device can deliver fewer frames.
    -WindowWidth  Initial window width in pixels, 1 through 32767. Omit to let scrcpy choose.
    -WindowHeight  Initial window height in pixels, 1 through 32767. Omit to let scrcpy choose.
    -TrimTop  Remove 0 through 32767 pixels from the top. Leave a visible image and omit AutoTrim.
    -TrimBottom  Remove 0 through 32767 pixels from the bottom. Leave a visible image and omit AutoTrim.
    -Record  Save the session in a new .mp4 or .mkv file. Choose an existing directory and an unused filename. Stop the mirror to finish writing the file.
    .LINK
    Start-ADBMirror
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ValidateSet('Auto','USB','Wireless','Hotspot')][string]$Mode = 'Auto',
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceModel,
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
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
    <#
    .SYNOPSIS
    Disconnect one wireless ADB endpoint.
    .DESCRIPTION
    Close only the specified IP connection. The ADB server, USB and Wi-Fi remain available. This does not turn off wireless debugging on the phone.
    .PARAMETER DeviceSerial
    Currently connected wireless IP address and port from Get-ADBDevice. Accepts the DeviceSerial property from the pipeline.
    .EXAMPLE
    Disconnect-ADB -DeviceSerial '192.168.1.25:37111'
    .EXAMPLE
    Get-ADBDevice | Where-Object Transport -eq Wireless | Disconnect-ADB -WhatIf
    .INPUTS
    Objects with a DeviceSerial string property.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, Transport and Status.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Get-ADBDevice
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [Parameter(Mandatory,ValueFromPipelineByPropertyName)]
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial
    )
    process {
        if ($PSCmdlet.ShouldProcess($DeviceSerial,'Disconnect wireless ADB')) { Invoke-Bridge Disconnect $PSBoundParameters }
    }
}
function Stop-ADBMirror {
    <#
    .SYNOPSIS
    Close the mirror started by this PowerShell process.
    .DESCRIPTION
    Leave ADB connected. A mirror started in the Windows app or another PowerShell process is managed there.
    .EXAMPLE
    Stop-ADBMirror
    .EXAMPLE
    Stop-ADBMirror -WhatIf
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, Transport and Status.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Start-ADBMirror
    #>
    [CmdletBinding(SupportsShouldProcess)] param()
    if ($PSCmdlet.ShouldProcess('Current PowerShell mirror','Stop scrcpy')) { Invoke-Bridge Stop }
}
function Update-ADBCrop {
    <#
    .SYNOPSIS
    Detect black bars again on a running mirror.
    .DESCRIPTION
    Start the new video and wait until the controls disappear. This restarts scrcpy on the same ADB connection. Requires a non-recording mirror started in this PowerShell process.
    .EXAMPLE
    Update-ADBCrop
    .EXAMPLE
    Update-ADBCrop -Confirm
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, Transport and Status.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Start-ADBMirror
    #>
    [CmdletBinding(SupportsShouldProcess)] param()
    if ($PSCmdlet.ShouldProcess('Current PowerShell mirror','Recheck crop')) { Invoke-Bridge Recheck }
}
function Get-ADBShortcut {
    <#
    .SYNOPSIS
    Show shortcuts for the selected scrcpy version.
    .DESCRIPTION
    Read shortcut information from the installed scrcpy executable. Choose a binary in Bridge Settings first. This command does not launch a mirror.
    .EXAMPLE
    Get-ADBShortcut
    .EXAMPLE
    Get-ADBShortcut | Out-Host -Paging
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.String. Shortcut help from scrcpy.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Start-ADBMirror
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Shortcuts
}
