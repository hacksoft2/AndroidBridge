# HacksoftBridge for PowerShell

Use 64-bit PowerShell 7.2 or later on Windows 11 x64. This module uses the same native DLL as the Windows desktop app. Each package includes its own copy. Both use the same settings for the current Windows account. Connect ADB over USB or Wi-Fi without opening the GUI. To ask the phone to turn on its hotspot, keep the desktop app connected over Bluetooth. Join the phone hotspot once in Windows and save the profile in Bridge Settings.

Extract the PowerShell ZIP. Open PowerShell in the folder that contains the extracted `HacksoftBridge` folder.

```powershell
Import-Module .\HacksoftBridge\HacksoftBridge.psd1
Get-Command -Module HacksoftBridge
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

Install scrcpy or choose your own copy in Bridge Settings. Audio stays on the phone unless you add `-AudioOnPC`. Start a mirror separately or use `-StartScrcpy` with Connect-ADB to enable mirror parameters and Tab completion.

```powershell
Connect-ADB -StartScrcpy -ViewOnly -MaxSize 1080 -MaxFps 30
Stop-ADBMirror
Start-ADBMirror -FitHeight -AutoTrim -Rotation 90
Update-ADBCrop
Get-ADBShortcut
Stop-ADBMirror
```

Use `-Record .\capture.mp4` or a new MKV path for recording. Rechecking the crop restarts the mirror and requires a session without recording. `-ScreenOff` requires control. Run `Get-Help Start-ADBMirror -Full` for the available parameters. Mirror commands control the session started from this PowerShell process. They leave GUI mirrors alone.

The module has its own commands. It does not replace your script files or use Phone Link automation. If an existing script is on PATH, installing the module alone can leave the script first. Run `Import-Module HacksoftBridge` in each session, or put that line in your PowerShell profile after installation. Run `Get-Command Connect-ADB, Connect-Hotspot -All` to see the order. You can also use `HacksoftBridge\Connect-ADB` to select this module or the complete path to run the script. Exit PowerShell before replacing its DLL.

[Project, build instructions and license](https://github.com/hacksoft2/HacksoftBridge)
