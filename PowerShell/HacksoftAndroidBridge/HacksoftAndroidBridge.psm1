using namespace Hacksoft.AndroidBridge.V171
using namespace System.Management.Automation

if (!$IsWindows -or [Runtime.InteropServices.RuntimeInformation]::ProcessArchitecture -ne 'X64') {
    throw 'Hacksoft Android Bridge requires PowerShell 7.2 or later for Windows x64.'
}
if (!('Hacksoft.AndroidBridge.V171.Native' -as [type])) { Add-Type -Path "$PSScriptRoot\Native.cs" -ErrorAction Stop }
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
    if ($Task -eq 'SetRecovery') {
        $bit = 1
        foreach ($name in 'RestoreHotspot','ReconnectADB','RestartIfAway') {
            if ($Bound.ContainsKey($name)) {
                $settings.Flags += 8 * $bit
                if ($Bound[$name]) { $settings.Flags += $bit }
            }
            $bit *= 2
        }
    }
    foreach ($row in [Native]::Run($Task, $settings)) {
        if ($Task -in 'Profiles','Shortcuts','PairCode') { $row[0] }
        elseif ($Task -in 'Recovery','SetRecovery') {
            [pscustomobject]@{ RestoreHotspot=($row[0] -eq '1'); ReconnectADB=($row[1] -eq '1'); RestartIfAway=($row[2] -eq '1'); AdbPaused=($row[3] -eq '1') }
        }
        elseif ($Task -in 'Tools','InstallAdb','InstallScrcpy') {
            [pscustomobject]@{ Name=$row[0]; Path=$row[1]; InstallCommand=$row[2]; Status=$row[3] }
        } elseif ($Task -eq 'Mirrors') {
            [pscustomobject]@{ DeviceSerial=$row[0]; DeviceModel=$row[1]; ProcessId=[int]$row[2]; Status=$row[3] }
        } elseif ($Task -in 'Phones','RegisterPhone') {
            [pscustomobject]@{ Name=$row[0]; BluetoothAddress=$row[1]; Status=$row[3] }
        } elseif ($Task -in 'UsbOn','UsbOff') {
            [pscustomobject]@{ DeviceSerial=$row[0]; DeviceModel=$row[1]; Transport='USB'; Gateway=$row[2]; Status=$row[3] }
        } elseif ($Task -eq 'Hotspot') {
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
    Connect to an Android Wi-Fi hotspot or use USB tethering.
    .DESCRIPTION
    After one-time setup, the phone can stay locked with the screen off. Keep it powered on and the Bridge tile enabled. On a compatible phone, this command can start sharing without Internet access or a prior ADB connection. Use Register-BridgePhone to pair once. The module reuses the desktop Bluetooth connection when available or connects directly. Wait for Wi-Fi and a gateway. Changing Wi-Fi networks can interrupt Internet access and use mobile data.
    .PARAMETER HotspotProfile
    Name of the saved Windows Wi-Fi profile. Press Tab to list profiles. If omitted, Bridge uses its saved profile when available.
    .PARAMETER USB
    Use USB tethering instead of Wi-Fi. Connect a data cable and authorize USB debugging. Bridge requests RNDIS and checks that Windows has the phone's USB gateway. USB mode changes can interrupt ADB, file transfers and mirroring. Windows chooses the Internet route. Mobile data charges can apply.
    .PARAMETER DeviceSerial
    Select an authorized USB phone by serial number with -USB. Press Tab to list connected USB phones. Required if multiple USB phones are present.
    .PARAMETER Disconnect
    With -USB, stop USB tethering and request charging mode. This leaves the Wi-Fi hotspot and the phone's default USB mode unchanged.
    .PARAMETER WiFiOnly
    Join the saved network without sending a Bluetooth request. The hotspot must already be on.
    .EXAMPLE
    Connect-Hotspot
    .EXAMPLE
    Connect-Hotspot -HotspotProfile 'My phone' -WiFiOnly
    .EXAMPLE
    Connect-Hotspot -USB
    .EXAMPLE
    Connect-Hotspot -USB -DeviceSerial 'ABC123' -Disconnect
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with Gateway and Status. Wi-Fi includes HotspotProfile. USB includes DeviceSerial, DeviceModel and Transport.
    .NOTES
    Requires Windows x64 and PowerShell 7.2 or later.
    .LINK
    Get-HotspotProfile
    #>
    [CmdletBinding(SupportsShouldProcess, DefaultParameterSetName='WiFi')]
    param(
        [Parameter(ParameterSetName='WiFi')]
        [ArgumentCompleter({param($c,$p,$w) & (Get-Module HacksoftAndroidBridge) { Complete-BridgeValue @args } $p $w})]
        [ValidateNotNullOrEmpty()][string]$HotspotProfile,
        [Parameter(ParameterSetName='WiFi')][switch]$WiFiOnly,
        [Parameter(Mandatory,ParameterSetName='USB')][switch]$USB,
        [Parameter(ParameterSetName='USB')]
        [ArgumentCompleter({
            param($command,$parameter,$word)
            $prefix = $word.Trim([char[]]@(34,39))
            foreach ($device in Get-ADBDevice -WarningAction SilentlyContinue) {
                if ($device.Transport -eq 'USB' -and $device.DeviceSerial.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)) {
                    "'$($device.DeviceSerial)'"
                }
            }
        })]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [Parameter(ParameterSetName='USB')][switch]$Disconnect
    )
    if ($PSCmdlet.ParameterSetName -eq 'USB') {
        if (!$USB) { throw 'Specify -USB to change USB tethering.' }
        $target = if ($DeviceSerial) { $DeviceSerial } else { 'Authorized USB phone' }
        $action = if ($Disconnect) { 'Turn off USB tethering' } else { 'Turn on USB tethering' }
        if ($PSCmdlet.ShouldProcess($target,$action)) {
            $task = if ($Disconnect) { 'UsbOff' } else { 'UsbOn' }
            Invoke-Bridge $task $PSBoundParameters
        }
        return
    }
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
    Connect first with Connect-ADB. Select a serial when more than one connection matches. Use Install-Scrcpy to install scrcpy. The module shares one mirror per phone with the desktop app. A second start keeps the existing options. Audio stays on the phone by default.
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
    Choose Auto (default), USB, Wireless or Hotspot. Hotspot requests activation over paired Bluetooth if necessary.
    .PARAMETER DeviceSerial
    Select one authorized ADB serial exactly as shown by Get-ADBDevice. Omit DeviceModel. Press Tab to list choices.
    .PARAMETER DeviceModel
    Select an authorized model name. Omit DeviceSerial. If a model matches multiple connections, use DeviceSerial instead.
    .PARAMETER HotspotProfile
    Name of the saved Windows Wi-Fi profile. Press Tab to list profiles. If omitted, Bridge uses its saved profile when available.
    .PARAMETER Endpoint
    Wireless connection address in IPv4:port or [IPv6]:port form. Use the connection port after pairing. Omit DeviceSerial and DeviceModel. Incompatible with USB mode.
    .PARAMETER RequestHotspot
    Allow a Bluetooth activation request when Auto falls back to the hotspot. Use Register-BridgePhone for standalone pairing. Hotspot mode already requests activation.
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
    Close only the specified IP connection. Disconnecting the saved hotspot endpoint also pauses automatic ADB recovery. Run Connect-ADB -Mode Hotspot to resume. The ADB server, USB and Wi-Fi remain available. This does not turn off wireless debugging on the phone.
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
    Close a mirror started by the module or Windows app.
    .DESCRIPTION
    Leave ADB connected. Use Get-ADBMirror to list sessions. Select one when several mirrors are active.
    .PARAMETER DeviceSerial
    Select the exact serial from Get-ADBMirror. Omit DeviceModel.
    .PARAMETER DeviceModel
    Select one model from Get-ADBMirror. Use DeviceSerial for identical models.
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
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ArgumentCompleter({param($c,$p,$w) (Get-ADBMirror).$p | Where-Object { $_ -like "$w*" } | ForEach-Object { "'{0}'" -f $_.Replace("'","''") }})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [ArgumentCompleter({param($c,$p,$w) (Get-ADBMirror).$p | Where-Object { $_ -like "$w*" } | ForEach-Object { "'{0}'" -f $_.Replace("'","''") }})]
        [ValidateNotNullOrEmpty()][string]$DeviceModel
    )
    $target = if ($DeviceSerial) { $DeviceSerial } elseif ($DeviceModel) { $DeviceModel } else { 'Single Bridge mirror' }
    if ($PSCmdlet.ShouldProcess($target,'Stop scrcpy')) { Invoke-Bridge Stop $PSBoundParameters }
}
function Update-ADBCrop {
    <#
    .SYNOPSIS
    Detect black bars again on a running mirror.
    .DESCRIPTION
    Start the new video and wait until the controls disappear. This restarts scrcpy on the same ADB connection. Requires a non-recording mirror started by the module or desktop app.
    .PARAMETER DeviceSerial
    Select the exact serial from Get-ADBMirror. Omit DeviceModel.
    .PARAMETER DeviceModel
    Select one model from Get-ADBMirror. Use DeviceSerial for identical models.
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
    [CmdletBinding(SupportsShouldProcess)]
    param(
        [ArgumentCompleter({param($c,$p,$w) (Get-ADBMirror).$p | Where-Object { $_ -like "$w*" } | ForEach-Object { "'{0}'" -f $_.Replace("'","''") }})]
        [ValidateNotNullOrEmpty()][string]$DeviceSerial,
        [ArgumentCompleter({param($c,$p,$w) (Get-ADBMirror).$p | Where-Object { $_ -like "$w*" } | ForEach-Object { "'{0}'" -f $_.Replace("'","''") }})]
        [ValidateNotNullOrEmpty()][string]$DeviceModel
    )
    $target = if ($DeviceSerial) { $DeviceSerial } elseif ($DeviceModel) { $DeviceModel } else { 'Single Bridge mirror' }
    if ($PSCmdlet.ShouldProcess($target,'Recheck crop')) { Invoke-Bridge Recheck $PSBoundParameters }
}
function Get-ADBShortcut {
    <#
    .SYNOPSIS
    Show shortcuts for the selected scrcpy version.
    .DESCRIPTION
    Read shortcut information from the installed scrcpy executable. Use Install-Scrcpy if necessary. This command does not launch a mirror.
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

function Get-ADBTools {
    <#
    .SYNOPSIS
    Check the ADB and scrcpy executable paths.
    .DESCRIPTION
    Show the current per-user tools and the command to install each missing tool. This check does not download files or start the ADB server.
    .EXAMPLE
    Get-ADBTools
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with Name, Path, InstallCommand and Status.
    .NOTES
    Requires PowerShell 7.2 or later on Windows x64. The desktop application is optional.
    .LINK
    Install-Scrcpy
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Tools
}

function Install-ADBPlatformTools {
    <#
    .SYNOPSIS
    Download Google Android SDK Platform-Tools for this Windows account.
    .DESCRIPTION
    Read https://developer.android.com/studio/terms first. Verify the pinned Google download and select the new private copy of adb and fastboot for Bridge. Existing SDK files and the running ADB server stay in place. The command does not change PATH.
    .PARAMETER AcceptLicense
    Confirm that you have read and accepted the Google Android SDK license. Required in unattended sessions.
    .EXAMPLE
    Install-ADBPlatformTools -WhatIf
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with Name, Path, InstallCommand and Status.
    .NOTES
    Requires PowerShell 7.2 or later on Windows x64. The desktop application is optional.
    .LINK
    Get-ADBTools
    #>
    [CmdletBinding(SupportsShouldProcess)] param([switch]$AcceptLicense)
    if (!$PSCmdlet.ShouldProcess('Current Windows account','Download and select Android SDK Platform-Tools 37.0.3')) { return }
    if (!$AcceptLicense) {
        if (!(Test-BridgeInteractive)) { throw 'Review https://developer.android.com/studio/terms and use -AcceptLicense only if you agree.' }
        if ((Read-Host 'Do you accept the Android SDK terms at https://developer.android.com/studio/terms? [y/N]') -notin 'y','yes') { return }
    }
    Invoke-Bridge InstallAdb
}

function Install-Scrcpy {
    <#
    .SYNOPSIS
    Download scrcpy for this Windows account.
    .DESCRIPTION
    Verify the pinned Genymobile Windows archive, or reuse the installed managed copy. Select this executable in the module and desktop app. This leaves other copies and PATH unchanged.
    .EXAMPLE
    Install-Scrcpy
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with Name, Path, InstallCommand and Status.
    .NOTES
    Requires PowerShell 7.2 or later on Windows x64. The desktop application is optional.
    .LINK
    Get-ADBTools
    #>
    [CmdletBinding(SupportsShouldProcess)] param()
    if ($PSCmdlet.ShouldProcess('Current Windows account','Install and select scrcpy 5.2')) { Invoke-Bridge InstallScrcpy }
}

function Get-ADBMirror {
    <#
    .SYNOPSIS
    List running Bridge mirrors on this desktop.
    .DESCRIPTION
    Show sessions started by the module or Windows app in this Windows session. A manually launched scrcpy window stays independent. Use DeviceSerial with Stop-ADBMirror or Update-ADBCrop to select a session.
    .EXAMPLE
    Get-ADBMirror
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with DeviceSerial, DeviceModel, ProcessId and Status.
    .NOTES
    Requires PowerShell 7.2 or later on Windows x64. The desktop application is optional.
    .LINK
    Start-ADBMirror
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Mirrors
}

function Get-BridgePhone {
    <#
    .SYNOPSIS
    List devices paired in Windows Bluetooth settings.
    .DESCRIPTION
    Find the Bluetooth address for Register-BridgePhone. The list can include devices other than phones. Registered identifies the phone selected for signed hotspot requests.
    .EXAMPLE
    Get-BridgePhone
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with Name, BluetoothAddress and Status.
    .NOTES
    Requires PowerShell 7.2 or later on Windows x64. The desktop application is optional.
    .LINK
    Register-BridgePhone
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Phones
}

function Register-BridgePhone {
    <#
    .SYNOPSIS
    Approve a Bluetooth phone for standalone hotspot requests.
    .DESCRIPTION
    Pair the phone in Windows Bluetooth settings. Exit the desktop app if running. On Android, enable the Bridge tile and select Pair a computer and this PC. Run the command and approve only a matching code on the phone. Registration selects this phone for both Windows interfaces. It keeps the current Windows signing key.
    .PARAMETER BluetoothAddress
    Select the 12 hexadecimal digits shown by Get-BridgePhone. Press Tab for paired addresses.
    .EXAMPLE
    Register-BridgePhone -BluetoothAddress '001122AABBCC'
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with Name, BluetoothAddress and Status.
    .NOTES
    Requires PowerShell 7.2 or later on Windows x64. The desktop application is optional.
    .LINK
    Get-BridgePhone
    #>
    [CmdletBinding(SupportsShouldProcess)] param(
        [Parameter(Mandatory)]
        [ArgumentCompleter({param($c,$p,$w) (Get-BridgePhone).BluetoothAddress | Where-Object { $_ -like "$w*" }})]
        [ValidatePattern('^[0-9A-Fa-f]{12}$')][string]$BluetoothAddress
    )
    if (!$PSCmdlet.ShouldProcess($BluetoothAddress,'Register this phone as the Bridge hotspot device')) { return }
    $argsForPhone = @{ DeviceSerial=$BluetoothAddress }
    $code = Invoke-Bridge PairCode $argsForPhone
    Write-Host "Approve only if your phone shows the same code as this PC ($code)."
    Invoke-Bridge RegisterPhone $argsForPhone
}

function Get-BridgeRecovery {
    <#
    .SYNOPSIS
    Show the automatic recovery settings for this Windows account.
    .DESCRIPTION
    Read the settings shared with the desktop app. AdbPaused shows whether a disconnect paused recovery. To resume, explicitly connect to the hotspot with Connect-ADB -Mode Hotspot.
    .EXAMPLE
    Get-BridgeRecovery
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with RestoreHotspot, ReconnectADB, RestartIfAway and AdbPaused.
    .NOTES
    Reading settings does not start the app or change a connection. The running Windows app monitors Bluetooth and Wi-Fi.
    .LINK
    Set-BridgeRecovery
    #>
    [CmdletBinding()] param()
    Invoke-Bridge Recovery
}

function Set-BridgeRecovery {
    <#
    .SYNOPSIS
    Set automatic recovery after a phone returns within Bluetooth range.
    .DESCRIPTION
    Change the saved preferences for the current account. Omitted settings stay unchanged, except that turning RestoreHotspot off also clears RestartIfAway. These settings are separate from Start with Windows. The Windows tray app must be running to monitor connections. Direct module commands work independently.
    .PARAMETER RestoreHotspot
    Set to $true to request the previously connected phone hotspot after Bluetooth reconnects. Requires a saved Wi-Fi profile and Android companion 1.2 or later.
    .PARAMETER ReconnectADB
    Set to $true to connect ADB when the hotspot network returns. Disconnect-ADB pauses this until you run Connect-ADB for that hotspot.
    .PARAMETER RestartIfAway
    With RestoreHotspot enabled, set to $true to restart a hotspot that switched off while no computer was connected to the phone bridge. This includes a manual shutdown while away. Set to $false to keep it off. A shutdown while connected always pauses automatic activation.
    .EXAMPLE
    Set-BridgeRecovery -RestoreHotspot $true -ReconnectADB $true -RestartIfAway $true
    .EXAMPLE
    Set-BridgeRecovery -RestartIfAway $false
    .INPUTS
    None. This command does not accept pipeline input.
    .OUTPUTS
    System.Management.Automation.PSCustomObject with RestoreHotspot, ReconnectADB, RestartIfAway and AdbPaused.
    .NOTES
    Automatic connections can switch Wi-Fi networks and use mobile data. Reopen the Windows Settings dialog to see changes made in PowerShell.
    .LINK
    Get-BridgeRecovery
    #>
    [CmdletBinding(SupportsShouldProcess)]
    param([bool]$RestoreHotspot, [bool]$ReconnectADB, [bool]$RestartIfAway)
    if (!$PSBoundParameters.ContainsKey('RestoreHotspot') -and !$PSBoundParameters.ContainsKey('ReconnectADB') -and !$PSBoundParameters.ContainsKey('RestartIfAway')) {
        throw 'Specify RestoreHotspot, ReconnectADB or RestartIfAway.'
    }
    if ($PSCmdlet.ShouldProcess('Current Windows account','Save automatic hotspot and ADB recovery settings')) {
        Invoke-Bridge SetRecovery $PSBoundParameters
    }
}

function Test-BridgeInteractive {
    $Host.Name -eq 'ConsoleHost' -and [Environment]::UserInteractive -and
        ![Console]::IsInputRedirected -and ![Console]::IsOutputRedirected -and
        !([Environment]::GetCommandLineArgs() -match '^-(?:noni.*|c|command.*|e|enc.*|f|file)$')
}

# Install-Module only copies files. Check on load, including command auto-load.
# Never prompt during completion, script execution or unattended installation.
function Initialize-BridgeTools {
    $missing = @(Get-ADBTools | Where-Object Status -eq 'Missing')
    if (!$missing.Count) { return }
    $stack = Get-PSCallStack
    if ($stack.Command -match 'TabExpansion|CompleteInput|Complete-BridgeValue') { return }
    $interactive = (Test-BridgeInteractive) -and !$WhatIfPreference -and
        !($stack.ScriptName -match '\.ps1$') -and !($stack.InvocationInfo.Line -match '-WhatIf|Install-(ADBPlatformTools|Scrcpy)')
    foreach ($tool in $missing) {
        Write-Warning "$($tool.Name) is missing. Run $($tool.InstallCommand) to install it."
        if ($interactive -and (Read-Host "Run $($tool.InstallCommand) now? [y/N]") -in 'y','yes') {
            try {
                if ($tool.Name -eq 'adb') { $null = Install-ADBPlatformTools }
                else { $null = Install-Scrcpy }
            } catch { Write-Warning $_.Exception.Message }
        }
    }
}
Initialize-BridgeTools
