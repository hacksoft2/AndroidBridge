# Hacksoft Android Bridge

**Turn on your Android phone’s hotspot from your PC, even when the phone is locked and its screen is off.** After setup, the Windows tray app or a standalone PowerShell command sends an authenticated Bluetooth request. Windows joins the saved Wi-Fi network and can reconnect ADB. The request works without Internet access, a home Wi-Fi network or an existing ADB connection.

**Leave with your phone and come back.** The Windows app can restore your hotspot connection when the phone returns to Bluetooth range. You can choose whether to restart sharing if it switched off while you were away. [Configure automatic reconnection](docs/MANUAL.md#when-the-phone-returns).

Keep the phone powered on, Bluetooth enabled and the Android Bridge tile active. Compatible Galaxy phones use a [Samsung routine](docs/MANUAL.md#automatic-hotspot-on-samsung-galaxy) for hands-free activation. Other phones may require confirmation.

[Download version 1.7.1](https://github.com/hacksoft2/AndroidBridge/releases/tag/v1.7.1) · [Build from source](#build-from-source) · [User manual](docs/MANUAL.md) · [Troubleshooting](docs/MANUAL.md#troubleshooting)

## Install a prebuilt package

| Download | Use |
| --- | --- |
| [Hacksoft Android Bridge Setup](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/Hacksoft-Android-Bridge-Setup-1.7.1-x64.exe) | Install for all users or just your account. Includes the Android app and a USB setup wizard. |
| [Portable Windows ZIP](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/HacksoftBridge-Portable-1.7.1-x64.zip) | Extract the entire folder. Keep the EXE and DLL together. |
| [PowerShell module ZIP](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/HacksoftAndroidBridge-PowerShell-1.7.1-x64.zip) | Use [17 PowerShell commands](PowerShell/HacksoftAndroidBridge/README.md) with the same native DLL. |
| [PowerShell package](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/HacksoftAndroidBridge.1.7.1.nupkg) | Add the module to a local PowerShell repository. |
| [Android APK 1.2.1](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/HacksoftBridge-1.2.1.apk) | Install the companion directly on your phone. |

Use Windows 11 x64 and an ARM64 phone with Android 16 or later. Both devices need Bluetooth Classic. The Windows files are unsigned. The APK uses a test signing key. [Verify the downloads](docs/MANUAL.md#verify-the-downloads) with [SHA256.txt](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/SHA256.txt).

1. Run the installer. Choose **All users on this PC** or **Only my Windows account**. Keep the suggested folder or use **Browse** to select another one. Windows asks for administrator approval for all users. If you decline, confirm the local installation or cancel. Each account has separate settings and pairing. If Bridge is already running, choose **Close app**. Select **Next** in Bridge to install the Android app over authorized USB, or install the APK on the phone yourself.
2. Pair the devices in Bluetooth settings. Open Bridge on both devices. Allow **Nearby devices** and notifications on the phone.
3. On the phone, tap **Pair a computer** and choose the PC. Within 90 seconds, select the phone in Windows and click **Pair**. Approve only if the codes match.
4. On a compatible Galaxy phone, [set up the Samsung routine](docs/MANUAL.md#automatic-hotspot-on-samsung-galaxy) for unattended hotspot activation. Other phones may need a tap to enable sharing.
5. Select **Turn on mobile hotspot** in the Windows tray menu. Enter the hotspot password in Windows Wi-Fi the first time. Under **Settings**, select the saved Wi-Fi profile or use **Read from phone** with one authorized phone.

Connect an authorized USB phone and use **USB tethering** in the Windows tray or run `Connect-Hotspot -USB`. Use `Connect-Hotspot -USB -Disconnect` to stop. See [USB tethering](docs/MANUAL.md#usb-tethering).

For automatic connection after a restart, select **Settings → Start with Windows**, then enable hotspot and Wi-Fi reconnection. You can also enable **Reconnect ADB at sign-in**. Both options start off. See [Reconnect at sign-in](docs/MANUAL.md#reconnect-at-sign-in) for prerequisites and limits.

On Android, tap **Add bridge tile** for quick access. Tap the tile to turn the listener on or off. Hold it to open the app. Turning the listener off leaves the hotspot unchanged.

Select **User manual** in Windows to search the Windows, Android and PowerShell guides offline. On the phone, go to **Help** at the bottom of the app. Choose **Hotspot setup** for setup instructions or tap **User manual** to read the [Android guide](docs/ANDROID.md). The default shared installation folder is `%ProgramFiles%\Hacksoft\Android Bridge`. The executable, APK package ID and PowerShell module name are unchanged.

## Send files from Android

Tap **Send files to PC** or choose **Share → Send to PC · Hacksoft** for files, photos, text or a link. Confirm the trusted PC. On Windows, select the notification or **Receive files** in the tray menu and choose a folder. This uses encrypted Bluetooth without ADB. See [file transfers](docs/MANUAL.md#send-files-from-android).

## Connection status

Windows sends a notification when the Bluetooth bridge connects, the PC joins the phone hotspot, ADB connects or scrcpy starts mirroring. Events that occur together can share a notification.

Hover over the Windows tray icon to see the Bluetooth phone, the hotspot name and the authorized ADB models on separate lines. Expand the Android notification to see the paired PC, hotspot, negotiated Wi-Fi receive and transmit rates, and ADB route. On Android, [save multiple computers](docs/MANUAL.md#manage-saved-computers), accept connections automatically from each approved PC, and forget one without removing the others. Bridge can show USB, wireless, hotspot or simultaneous connections. [How status is verified](docs/MANUAL.md#connection-notification)

Windows and PowerShell share [per-user settings](docs/MANUAL.md#windows-settings) under `HKCU\Software\Hacksoft\Android Bridge`. The first launch moves your earlier settings, including the `Scrcpy`, `WiFi` and `ADB` subkeys.

## Automatic reconnection

Version 1.7 introduces [return settings](docs/MANUAL.md#when-the-phone-returns) with Android companion 1.2. Inspect the preferences with `Get-BridgeRecovery` or change them with `Set-BridgeRecovery`. Use `Connect-Hotspot` for one immediate request or `Connect-ADB -Mode Hotspot` to connect ADB too.

## Standalone PowerShell

All 17 commands work without installing the Windows app. The module includes its own native DLL. When both are installed, use the same Windows account and privilege level. They share tool paths, phone approval, the ADB server and mirror sessions. Start with `Get-ADBTools`. Use `Install-ADBPlatformTools` or `Install-Scrcpy` for missing tools. See the [PowerShell guide](PowerShell/HacksoftAndroidBridge/README.md) for Bluetooth pairing and shared mirror control.

## Windows tools

Click the tray icon to show or hide the window. Right-click to start or stop the hotspot and see results in Windows notifications. To enable remote shutoff on Samsung, update the phone app and run **Set up automatic hotspot** again. It checks the existing On routine and adds a separate Off routine if needed. Turning off the hotspot disconnects all devices using it.

Right-click the tray icon and choose **Connect ADB** to connect in Auto mode without starting scrcpy. To choose a specific phone, open **ADB & screen mirror**.

Use **ADB setup** to install [Google Platform-Tools](https://developer.android.com/tools/releases/platform-tools#downloads) or use an existing Android SDK. Bridge can pair wireless ADB, manage packages, transfer files, take screenshots and stream Android logs. In the setup wizard or **Settings**, select **Install scrcpy 5.2** for a [verified download](https://github.com/Genymobile/scrcpy/releases/tag/v5.2), or use **Browse** to select an existing scrcpy.exe. The text box shows the path for mirroring, recording and **Movie viewing**. Bluetooth requests work without ADB or scrcpy. See [Windows tools](docs/MANUAL.md#windows-tools).

## Build from source

Use Command Prompt on Windows x64. Run the commands from the repository root. For the portable Windows app alone, follow **Windows app**. For the complete installer, install the Windows prerequisites, build the Android APK, then follow **Build the Windows installer**. That step also compiles the Windows app.

```bat
git clone https://github.com/hacksoft2/AndroidBridge.git
cd AndroidBridge
```

### Windows app

Install Visual Studio or Build Tools with the **Desktop development with C++** workload, MSVC x64 tools and a Windows SDK. The build uses C++17, the static C++ runtime and Windows APIs. Install JDK 21, Android SDK Platform 37 and Build Tools 37.0.0 to compile the embedded Android package label reader. Set `JAVA_HOME` and `ANDROID_HOME` to the JDK and SDK directories if they are outside their default locations.

```bat
Windows\build.cmd
```

Keep `Windows\HacksoftBridge.exe` and `Windows\HacksoftBridge.Core.dll` together. The executable loads the DLL from its own folder. The Windows GUI works without PowerShell. Close an existing copy in that folder with **Exit** before rebuilding. The EXE contains the icon, dialogs and package label reader. It launches the SDK and mirroring tools directly when you use those features.

### Android app

The phone project uses C# and .NET Native AOT. The Android build uses these tools.

| Component | Version |
| --- | --- |
| .NET SDK and Android workload | 11.0.101 and 37.2.31 |
| Android SDK platform and Build Tools | API 37 and 37.0.0 |
| Android NDK | 28.2.13676358 |
| JDK | 21 |

Install the .NET 11 SDK and Android workload. Use the Android SDK Manager to install the platform, build tools and NDK. If Visual Studio already manages the workload, use Visual Studio Installer to make changes.

```bat
dotnet workload list
rem For a standalone .NET SDK without the Android workload
dotnet workload install android
```

Set `NDK` to your NDK directory. The example uses the default Android Studio SDK location on Windows.

```bat
set "NDK=%LOCALAPPDATA%\Android\Sdk\ndk\28.2.13676358"
set "PATH=%SystemRoot%\System32;%NDK%\toolchains\llvm\prebuilt\windows-x86_64\bin;%PATH%"
dotnet publish .\Phone\Hacksoft.Bridge.csproj -c Release --artifacts-path .\artifacts -p:StripSymbols=false -p:UseSharedCompilation=false
dir /s /b artifacts\publish\*-Signed.apk
```

The expected package is `artifacts\publish\Hacksoft.Bridge\release_android-arm64\ca.hacksoft.bridge-Signed.apk`. If automatic discovery fails, pass `-p:AndroidSdkDirectory="..."`, `-p:AndroidNdkDirectory="..."` and `-p:JavaSdkDirectory="..."` to the same publish command with your local paths. See [Phone/Hacksoft.Bridge.csproj](Phone/Hacksoft.Bridge.csproj).

Your build uses your local signing identity. A package signed with a different key cannot update the installed preview in place. Read [Updates and removal](docs/MANUAL.md#updates-and-removal) before switching builds. Keep private signing keys outside the repository.

### Build the Windows installer

Build the Android app first. Install or unpack NSIS 3.11 and point `MAKENSIS` to its compiler if it is outside PATH. From the repository root, run these commands in Command Prompt.

```bat
set "MAKENSIS=C:\Tools\nsis-3.11\makensis.exe"
set "HB_PHONE_APK=%CD%\artifacts\publish\Hacksoft.Bridge\release_android-arm64\ca.hacksoft.bridge-Signed.apk"
Windows\build.cmd installer
```

Use absolute paths. For a Windows-only rebuild, you can also set `HB_PHONE_APK` to the absolute path of the signed 1.2.1 APK from the Android build. The build verifies the APK signature, package ID and version, then embeds the signed APK in the Windows executable. It writes `Binaries\Hacksoft Android Bridge Setup 1.7.1 x64.exe`. The installer requires a signed 1.2.1 APK. The regular Windows build can run without one, with USB app installation unavailable. Keep the signing identity consistent when you distribute phone updates. Windows binaries from this build have no publisher signature.

### Build the optional PowerShell module

Build the Windows app first. Use Windows x64 PowerShell 7.2 or later with Microsoft.PowerShell.PSResourceGet 1.2.0 or later. From the repository root, run the following commands in PowerShell.

```powershell
.\PowerShell\Build-Module.ps1
.\Tests\PowerShell.ps1
```

The build writes a ZIP and a local `.nupkg` to `Binaries`. It copies the desktop DLL into the module, checks that the two files match and keeps your account settings out of the packages. It does not publish the module. See [module setup and examples](PowerShell/HacksoftAndroidBridge/README.md).

The package includes English help for all 17 commands. To build update files for a local test, run `.\PowerShell\Build-Module.ps1 -HelpFeedPath .\Binaries\Help`. The public [help feed](https://hacksoft2.github.io/powershell-module-help/) supports en-GB, en-US and en-CA. The module is now `HacksoftAndroidBridge`. Install it once under the new name. It retains the original commands and settings. Use the [module release checksums](https://github.com/hacksoft2/AndroidBridge/releases/download/v1.7.1/SHA256.txt) for the renamed ZIP and package. To test a real help download after building, run `.\Tests\PowerShell.ps1 -OnlineHelp`.

```powershell
Import-Module HacksoftAndroidBridge
Update-Help -Module HacksoftAndroidBridge -Force
Get-Help HacksoftAndroidBridge\Connect-ADB -Full
```

## Run the tests

For both checks, use a Windows PC with Bluetooth enabled and at least one paired device. The second test also requires .NET 11 and the C++ build tools.

```bat
start "" /wait Windows\HacksoftBridge.exe --self-test
echo %ERRORLEVEL%
Windows\build.cmd test
```

Exit code `0` means the local Windows checks passed. The second command uses a temporary signing key to test the phone verifier against requests from the C++ code. It checks pairing, connection status, file requests and the hotspot command. It also checks rejection of altered requests. The native tests cover startup preferences, hotspot address selection, simulated routine and package operations, device selection, crop detection and scrcpy options. Set `HB_TEST_TOOLS_DOWNLOAD=1` before the second command to also test the verified Platform-Tools download in a temporary directory. Set `HB_TEST_SCRCPY_DOWNLOAD=1` to test the scrcpy download, verification, extraction and version check. These optional tests need Internet access. For a live test, follow [Check the connection](docs/MANUAL.md#check-the-connection).

## Source and license

- [Windows](Windows) contains the desktop app, Bluetooth client, signing code, tray controls and build script.
- [PowerShell](PowerShell) contains the module, its native bindings and its package builder.
- [Phone](Phone) contains the Android app, Bluetooth listener, Quick Settings tile and signature verifier.
- [Tests](Tests) contains the C++ and C# compatibility checks.

Hacksoft code and documentation are subject to the [Sustainable Use License 1.0](LICENSE.txt). Review the limits on commercial redistribution before sharing a build. The [.NET runtime](ThirdParty/dotnet) and [.NET for Android](ThirdParty/android) retain their own licenses and notices.
