# Hacksoft Bridge

Request your Android phone’s mobile hotspot from a Windows PC over Bluetooth. You can send the request before the PC has Wi-Fi or Internet access.

[Download the preview](https://github.com/hacksoft2/HacksoftBridge/releases/tag/v1.0.0-preview.1) · [User manual](docs/MANUAL.md) · [Build from source](#build-from-source) · [Troubleshooting](docs/MANUAL.md#troubleshooting)

The Windows app runs from a single executable. The Android app has a Quick Settings tile and accepts requests from one approved computer. Pair once by comparing the code on both screens. After that, use the Windows tray icon to request the hotspot.

> **What to expect**
>
> On a compatible Samsung Galaxy, [set up one automatic routine](docs/MANUAL.md#automatic-hotspot-on-samsung-galaxy) so the phone can turn on its hotspot without a tap for each request. The Android 1.0.1 source build checks Wi-Fi tethering before reporting success. The original 1.0.0 preview can still ask for a tap even if Samsung ran the routine.
>
> On phones without a matching routine or direct tethering permission, you may need to turn the hotspot on manually. The main window shows Bluetooth status. The current tray icon combines hotspot detection with authorized ADB status. The original preview download only sends the Bluetooth request.

## Windows tools in the source build

The native Windows app has automatic hotspot setup for Samsung, wireless ADB pairing, a package manager, device details, file transfers and screenshots. Open **Android message log** for live messages and crash reports. Right-click the tray icon and check **Save Android log to PC** to start a local log.

Use **ADB setup** to download [Google’s standalone Platform-Tools](https://developer.android.com/tools/releases/platform-tools#downloads) or use your existing Android SDK. Install scrcpy separately for mirroring. Bluetooth requests work without either tool.

Use **Movie viewing** to trim black bars and fit the picture to the desktop. See the [Windows tools guide](docs/MANUAL.md#windows-tools) for connection modes, recording, screen controls and app management.

### Windows installer and first launch

The source build creates `HacksoftBridge-Setup-1.2.1-x64.exe`. The installer includes Android app 1.0.1 and runs for the current Windows account. The original preview links below point to older portable files. On first launch, **Start with Windows** is optional and off by default. Use **Next** to set up the phone over USB. See [Install the apps](docs/MANUAL.md#install-the-apps).

## Get started

| Device | Requirements | Download |
| --- | --- | --- |
| PC | Windows 11 x64 and Bluetooth Classic | [HacksoftBridge.exe](https://github.com/hacksoft2/HacksoftBridge/releases/download/v1.0.0-preview.1/HacksoftBridge.exe) |
| Phone | Android 16 (API 36) or later, ARM64, Bluetooth Classic and mobile hotspot support | [HacksoftBridge.apk](https://github.com/hacksoft2/HacksoftBridge/releases/download/v1.0.0-preview.1/HacksoftBridge.apk) |

These are preview builds. The EXE has no Windows publisher signature. The APK uses an Android debug certificate. See [download verification](docs/MANUAL.md#verify-the-downloads) and [SHA256.txt](https://github.com/hacksoft2/HacksoftBridge/releases/download/v1.0.0-preview.1/SHA256.txt).

1. Pair the PC and phone in Bluetooth settings. Open Hacksoft Bridge on both devices.
2. On Android, allow **Nearby devices** and notifications. Tap **Pair a computer** and choose your PC.
3. Within 90 seconds, select the phone in the Windows app and click **Pair**. Compare all three groups of characters. Approve on the phone only if they match.
4. When the main window shows **Connected**, click **Request mobile hotspot**. The source build joins the saved Wi-Fi network. To learn the phone’s network name, use **Settings → Read from phone** with one authorized phone. On a new PC, enter the hotspot password in Windows Wi-Fi the first time. See the [tray color guide](docs/MANUAL.md#windows-tray).

For quick access, tap **Add bridge tile** in the Android app. After pairing, tap the tile to turn the listener on or off. Hold it to open settings. Turning off the bridge leaves the hotspot unchanged.

## Build from source

Use Command Prompt on Windows x64. Run the commands from the repository root. Each app builds independently.

```bat
git clone https://github.com/hacksoft2/HacksoftBridge.git
cd HacksoftBridge
```

### Windows app

Install Visual Studio or Build Tools with the **Desktop development with C++** workload, MSVC x64 tools and a Windows SDK. The build uses C++17, the static C++ runtime and Windows APIs. Install JDK 21, Android SDK Platform 37 and Build Tools 37.0.0 to compile the embedded Android package label reader. Set `JAVA_HOME` and `ANDROID_HOME` to the JDK and SDK directories if they are outside their default locations.

```bat
Windows\build.cmd
```

The output is `Windows\HacksoftBridge.exe`. Close an existing copy in that folder with **Exit** before rebuilding. The EXE contains the icon, dialogs and package label reader. It launches the SDK and mirroring tools directly when you use those features.

### Android app

The phone project uses C# and .NET Native AOT. The Windows build environment used for this preview has the following components.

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

Use absolute paths. The build verifies the APK signature, package ID and version, then embeds the signed APK in the Windows executable. It writes `Binaries\HacksoftBridge-Setup-1.2.1-x64.exe`. The installer requires a signed 1.0.1 APK. The regular Windows build can run without one, with USB app installation unavailable. Keep the signing identity consistent when you distribute phone updates. Windows binaries from this build have no publisher signature.

## Run the tests

For both checks, use a Windows PC with Bluetooth enabled and at least one paired device. The second test also requires .NET 11 and the C++ build tools.

```bat
start "" /wait Windows\HacksoftBridge.exe --self-test
echo %ERRORLEVEL%
Windows\build.cmd test
```

Exit code `0` means the local Windows checks passed. The second command uses a temporary signing key to test the phone verifier against requests from the C++ code. It checks pairing, the connection check and the hotspot command. It also checks rejection of altered requests. The native tests cover simulated routine and package operations, device selection, crop detection and scrcpy options. Set `HB_TEST_TOOLS_DOWNLOAD=1` before the second command to also test the verified Platform-Tools download in a temporary directory. This optional test needs Internet access. For a live test, follow [Check the connection](docs/MANUAL.md#check-the-connection).

## Source and license

- [Windows](Windows) contains the desktop app, Bluetooth client, signing code, tray controls and build script.
- [Phone](Phone) contains the Android app, Bluetooth listener, Quick Settings tile and signature verifier.
- [Tests](Tests) contains the C++ and C# compatibility checks.

Hacksoft code and documentation are subject to the [Sustainable Use License 1.0](LICENSE.txt). Review the limits on commercial redistribution before sharing a build. The [.NET runtime](ThirdParty/dotnet) and [.NET for Android](ThirdParty/android) retain their own licenses and notices.
