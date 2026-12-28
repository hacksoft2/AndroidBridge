# HacksoftAndroidBridge for PowerShell

Use 64-bit PowerShell 7.2 or later on Windows 11 x64. All 15 commands work without installing the Windows app. The module includes its own native DLL. When both are installed, use the same Windows account and privilege level. They share tool paths, phone approval, the ADB server and mirror sessions.

## Install or migrate

The module was previously called `HacksoftBridge`. Install `HacksoftAndroidBridge` once under its new name. The original command names and shared Windows settings are unchanged. Use a new PowerShell session to avoid an older imported module. For a registered repository, specify its name when installing. After installation, use `Update-Module HacksoftAndroidBridge` for package updates.

For a portable installation, extract the PowerShell ZIP. Open PowerShell in the folder that contains the extracted `HacksoftAndroidBridge` folder.

```powershell
Import-Module .\HacksoftAndroidBridge\HacksoftAndroidBridge.psd1
Get-Command -Module HacksoftAndroidBridge
Get-ADBTools
```

## First use

`Install-Module` copies the files. When PowerShell loads the module it checks the tool paths. In an interactive PowerShell console it offers to install missing tools. Press Enter to skip. Scripts can run `Get-ADBTools` to check the paths. The module does not change PATH or stop the ADB server.

- `Install-ADBPlatformTools` downloads Google Platform-Tools with adb and fastboot. Read the [Android SDK license](https://developer.android.com/studio/terms) first. For unattended use, add `-AcceptLicense` only if you accept the terms.
- `Install-Scrcpy` installs the verified scrcpy package from Genymobile or selects the existing managed copy. Both installers use the current Windows account.

## Bluetooth without the desktop app

1. Install the Android companion, enable the Bridge tile and pair the phone in Windows Bluetooth settings. Configure automatic hotspot activation on the phone. Join the hotspot once so Windows saves the Wi-Fi profile.
2. Run `Get-BridgePhone`. If the phone shows **Registered**, keep the existing pairing. Otherwise exit the desktop app if open, select **Pair a computer** on Android, select the PC, and run `Register-BridgePhone -BluetoothAddress` with Tab to select the phone. Only approve matching codes.
3. Run `Get-HotspotProfile` and then `Connect-Hotspot -HotspotProfile 'My phone'` with the saved profile name. A running app supplies its Bluetooth connection. With the app closed the module opens a temporary authenticated Bluetooth link, requests the hotspot and releases the link. Use `-WiFiOnly` if you turned the hotspot on yourself.

## Connect a device

```powershell
Get-ADBDevice
Connect-ADB
Connect-ADB -Mode USB
Connect-ADB -Mode Wireless -Endpoint '192.168.1.25:37111'
Get-HotspotProfile
Connect-Hotspot
Connect-Hotspot -HotspotProfile 'My phone' -WiFiOnly
Connect-ADB -Mode Hotspot -HotspotProfile 'My phone'
```

Choose the example that matches your connection. Use your own address and profile. A hotspot connection can switch Wi-Fi networks and use mobile data. **WiFiOnly** skips the Bluetooth request when the network is already available. **Hotspot** mode requests the hotspot when needed. **Auto** prefers USB, then wireless ADB, then the saved hotspot. It follows your saved Bluetooth request preference. Add `-RequestHotspot` to allow a Bluetooth request on fallback. If the phone needs authorization, unlock it and approve ADB. Bridge uses its private Platform-Tools installation or the existing Android SDK.

Use Tab after `-DeviceSerial`, `-DeviceModel` or `-HotspotProfile`. Choose a serial if multiple devices or transports share a model. Use either selector with a currently authorized device. Use `-Endpoint` separately for a new wireless address. `Disconnect-ADB -DeviceSerial '192.168.1.25:37111'` disconnects that IP session and leaves the ADB server running.

## Mirror the screen

Run `Install-Scrcpy` or choose your own copy in Bridge Settings. Audio stays on the phone unless you add `-AudioOnPC`. Start a mirror separately or use `-StartScrcpy` with Connect-ADB to enable mirror parameters and Tab completion.

```powershell
Connect-ADB -StartScrcpy -ViewOnly -MaxSize 1080 -MaxFps 30
Stop-ADBMirror
Start-ADBMirror -FitHeight -AutoTrim -Rotation 90
Update-ADBCrop
Get-ADBShortcut
Stop-ADBMirror
```

Use `-Record .\capture.mp4` or a new MKV path for recording. Rechecking the crop restarts the mirror and requires a session without recording. `-ScreenOff` requires control. Run `Get-Help Start-ADBMirror -Full` for the available parameters.

Use `Get-ADBMirror` to see the phone, process ID and recording status. Bridge 1.6 and the module share one mirror per phone on the same desktop. Starting again keeps the original options. Stop it first to change settings or start recording. For multiple mirrors, specify `-DeviceSerial` or a unique `-DeviceModel` with `Stop-ADBMirror` or `Update-ADBCrop`. Bridge leaves manually launched scrcpy windows alone. When Android hides its hardware serial, use the same ADB endpoint in both interfaces.

The module has its own commands. It does not replace your script files or use Phone Link automation. If an existing script is on PATH, installing the module alone can leave the script first. Run `Import-Module HacksoftAndroidBridge` in each session, or put that line in your PowerShell profile after installation. Run `Get-Command Connect-ADB, Connect-Hotspot -All` to see the order. You can also use `HacksoftAndroidBridge\Connect-ADB` to select this module or the complete path to run the script. Exit PowerShell before replacing its DLL.

[Project, build instructions and license](https://github.com/hacksoft2/HacksoftBridge)

## Offline help

English help is included. Run `Update-Help -Module HacksoftAndroidBridge -Force` to refresh it from the [public help feed](https://hacksoft2.github.io/powershell-module-help/). The feed supports en-GB, en-US and en-CA. For another language, add `-UICulture en-US`. `Update-Help` with the old name can report an error if an earlier version lacks a help URI. Check the new module with `Get-Module -ListAvailable HacksoftAndroidBridge | Select-Object Version, HelpInfoUri`. Use `Get-Help HacksoftAndroidBridge\Connect-ADB -Full` if a script with the same name is on PATH.

Run `Get-Help HacksoftAndroidBridge\Connect-ADB -Full` for connection modes, examples and mirror options. Use `Get-Help Start-ADBMirror -Parameter AutoTrim` for a single mirror option. Commands that make changes accept `-WhatIf` to preview the action and `-Confirm` to ask before it runs.

## Command reference

- Get-ADBDevice lists authorized phones. Unlock the intended phone and approve the debugging prompt if you see a warning.
- Get-HotspotProfile lists saved Windows Wi-Fi profiles. Check which profile belongs to your phone.
- Connect-Hotspot joins the saved profile. Add -WiFiOnly if the phone is already broadcasting and no Bluetooth request is needed.
- Connect-ADB tries USB, wireless ADB and then hotspot in Auto mode. Use -Mode to choose one route. Add -RequestHotspot to request activation on fallback. Use -StartScrcpy for mirroring.
- Disconnect-ADB closes one IP connection. It leaves the shared server running.
- Start-ADBMirror opens scrcpy for an authorized connection.
- Update-ADBCrop detects the bars again and restarts a non-recording mirror on the same connection.
- Stop-ADBMirror closes the selected Bridge mirror. It keeps ADB connected.
- Get-ADBShortcut reads the shortcuts for the selected scrcpy version.

## Mirror options

Use -ViewOnly to disable input or -ScreenOff to turn off the phone display. Use -AudioOnPC to forward audio. Use -AutoTrim to detect black bars or -TrimTop and -TrimBottom to specify pixels. Use -Rotation with 0, 90, 180 or 270 degrees. Use -FitHeight for a proportional fit or -Fullscreen for the entire screen. Use -WindowWidth and -WindowHeight for initial dimensions, and -Borderless to remove the frame. Use -MaxSize to limit the longer video edge and -MaxFps for a frame-rate limit. Use -Record with a new MP4 or MKV file. Stop the mirror to finish writing the recording.
