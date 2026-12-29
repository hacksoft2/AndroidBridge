# Hacksoft Android Bridge user manual

**Windows 1.7.1 and Android 1.2.1** · [Project and build instructions](../README.md) · [Release files](https://github.com/hacksoft2/AndroidBridge/releases)

Use your PC to ask your phone to start its mobile hotspot. The request travels over Bluetooth. The phone can receive it while the PC is offline. Android controls whether the hotspot can start automatically.

[Install](#install) · [Pair](#pair-the-two-apps) · [Connect](#check-the-connection) · [Request the hotspot](#request-the-hotspot) · [Controls](#controls) · [Troubleshooting](#troubleshooting) · [Remove access](#remove-access)

## Install

You need a Windows 11 x64 PC and an ARM64 phone running Android 16 or later. Both must support Bluetooth Classic. Check that your phone can share its mobile data through a Wi-Fi hotspot. Mobile data charges can apply. The Bluetooth request works without Phone Link, ADB, a USB cable or a home Wi-Fi network. The optional Windows tools below require an authorized ADB connection.

### Read the manual offline

In the main window or tray menu, select **User manual**. Search for a term such as AutoTrim and choose a topic. Setup also installs MANUAL.md, ANDROID.md and POWERSHELL.md in the app folder. On Android, scroll to **Help** at the bottom of the app. Tap **Hotspot setup** for setup instructions or **User manual** for the full guide. Choose a topic, then tap **All topics** or **Close**.

### Verify the downloads

For HacksoftAndroidBridge, use the [PowerShell release](https://github.com/hacksoft2/AndroidBridge/releases). Download `SHA256.txt` and your chosen files from the same release. Open Command Prompt in the download folder. Run the command for each file you downloaded and compare the result with its line in `SHA256.txt`.

```bat
certutil -hashfile Hacksoft-Android-Bridge-Setup-1.7.1-x64.exe SHA256
certutil -hashfile HacksoftBridge-Portable-1.7.1-x64.zip SHA256
certutil -hashfile HacksoftAndroidBridge-PowerShell-1.7.1-x64.zip SHA256
certutil -hashfile HacksoftAndroidBridge.1.7.1.nupkg SHA256
certutil -hashfile HacksoftBridge-1.2.1.apk SHA256
type SHA256.txt
```

If a checksum fails, stop and download the files again from the release page. These hashes check that the files match the release. The Windows files are unsigned. The Android app uses a test certificate. Install only if you trust the source.

### Install the apps

1. Run **Hacksoft Android Bridge Setup**. The local build is `Hacksoft Android Bridge Setup 1.7.1 x64.exe`. GitHub uses hyphens in the download name. Choose who can use Bridge. To update, select the existing scope. Select **Close app** if Bridge is running. This stops live logging and the Bluetooth session. You can cancel before closing to leave the app running.
2. Keep **Open Hacksoft Android Bridge** selected on the last installer page. On first launch, select **Start with Windows** if you want the app in the tray at sign-in. It starts off by default. Logging and screen mirroring stay off. **Next** saves your choice and opens phone setup. **Save and finish** skips the phone. **Decide later** leaves the choice open for the next normal launch.
3. Connect an ARM64 phone with Android 16 or later over a USB data cable. Enable **Developer options → USB debugging**. Unlock the phone and approve this computer. If needed, select **ADB setup** and install Platform-Tools. Setup checks again for authorized USB phones. Wireless sessions are excluded.
4. Choose the intended phone and select **Install and open on phone**. The wizard checks the active Android user, OS and processor, then installs or updates the bundled 1.2.1 APK for the primary user. Approve any Android prompts and keep the phone connected. A signature conflict or newer installed version stops the update. The wizard never removes the existing app.
5. On the phone, tap **Allow nearby devices and alerts**. Approve the permissions and complete the separate pairing steps below. Tap **Add bridge tile** in Quick Settings if needed.

### Windows installation choices

| Choice | Default installation folder | Start menu shortcut |
| --- | --- | --- |
| **All users on this PC** | `%ProgramFiles%\Hacksoft\Android Bridge` | **Hacksoft Android Bridge (all users)** for everyone |
| **Only my Windows account** | `%LOCALAPPDATA%\Programs\Hacksoft\Android Bridge` | **Hacksoft Android Bridge** in your Start menu |

Select **Browse** on the next page to choose the installation folder, or enter the full path. Choose an empty folder for a new installation. For a shared copy, use a location that other users can read and only administrators can change. Setup moves the old default folder to the new default for your installation. It keeps a custom installation path unless you choose another folder. If you select another folder for the same installation, confirm the move. Setup installs the new copy, updates its shortcut and removes the old application files. Other Windows users with automatic startup enabled should save their settings again after a shared copy moves.

Setup asks for administrator approval to install for all users. If approval is declined, confirm installation for your account or cancel. A local installation needs no administrator rights. Changing the scope creates a separate copy. To keep a single copy, uninstall the old one before switching. Close Bridge in other sessions before updating a shared copy.

Each Windows account has its own preferences, startup entry and Bluetooth signing key. Android saves one approved key per computer Bluetooth address. Switching Windows accounts on the same PC requires forgetting that PC in Bridge on the phone and approving the new account. Windows manages Wi-Fi profiles separately.

For unattended setup, `/S` installs for the current account. Run `/S /ALLUSERS` from an elevated process to install for all users. To choose a folder, put the absolute path last without quotes, for example `/S /ALLUSERS /D=D:\Apps\Hacksoft\Android Bridge`. Silent setup exits with code 740 if elevation is required or 2 if Bridge is running in the current session.

Use **Settings → Run setup wizard** to repeat setup. **Settings → Start with Windows** changes the sign-in preference. Save to apply the change. The tray icon can be under the taskbar arrow.

For a portable copy, extract the entire ZIP to a permanent folder. Keep `HacksoftBridge.Core.dll` beside `HacksoftBridge.exe`. An older preview or a build without an embedded APK requires manual installation. Transfer the APK to your phone, open it, and review Android’s installation prompt.

## Pair the two apps

Bluetooth pairing and app approval are separate steps. Approve each computer once. The bridge accepts connections from each trusted computer automatically.

1. On both devices, turn on Bluetooth. In Windows, open **Settings → Bluetooth & devices → Add device → Bluetooth**. Select your phone and confirm the system pairing prompts. Skip this step if the devices are already paired.
2. In the Windows app, click **Refresh**. Select the correct phone. The suffix beside its name is the last part of its Bluetooth address.
3. Unlock the phone and open Hacksoft Android Bridge. Under **Trusted computers**, tap **Pair a computer** or **Pair another computer**. Select the PC from the list. This starts a 90-second timer.
4. Click **Pair** in the Windows app. Keep the phone app open. Compare the three groups of four characters shown on both devices.
5. If every character matches, tap **Codes match • Approve** on the phone. If the codes differ or you did not start pairing, tap **Reject**.

If the timer expires, start again at step 3. The verification code identifies the PC signing key. You never enter a Wi-Fi password into Hacksoft Android Bridge.

### Manage saved computers

Updating the phone app keeps your saved computers. To add a PC, follow the pairing steps on that PC. Pairing pauses normal connections. Approve only the PC whose code you checked. If pairing expires or you cancel, turn the bridge back on.

Under **Trusted computers**, use the address suffix to distinguish similar names. **Connected** means the PC has authenticated with its own key. **Saved** means it can reconnect. Multiple approved PCs can connect at the same time. The notification shows the most recent connection or hotspot request. A routine status update from another PC does not switch it. If the displayed PC disconnects, the notification shows another connected PC when available.

## Check the connection

The main window shows **Connected** and the phone shows **Computer connected** after authentication. To test reconnection without interrupting your Internet connection, leave Wi-Fi and the hotspot unchanged.

1. Tap the phone tile once to turn the bridge off. The main window should show **Waiting for phone** after it detects the disconnection.
2. Tap the tile again. The phone should show **Listening** and then **Connected**.
3. Leave the Windows app running. It waits about 10 seconds between connection attempts. Allow time for Bluetooth to reconnect.

## Automatic hotspot on Samsung Galaxy

Install the Android app first. On the phone, **Help → Hotspot setup** shows the instructions. The Windows app checks the On and Off routines separately and can create missing routines. Run setup again after updating if you have only the On routine. Unlock the phone, authorize ADB and choose **Set up automatic hotspot** on Windows. Select the correct device and leave the screen untouched while the app reads Samsung Modes and Routines. It checks the name, trigger and action. If a possible match needs review, it stops before creating another routine. On a supported Samsung interface it can create the missing routine. After a reset you must reinstall the app, authorize the PC and pair again. If setup cannot recognize the Samsung menus, use the manual steps below.

Samsung Modes and Routines can respond to a notification from Hacksoft Android Bridge. Set up this rule once if your phone offers both the notification filter and the Mobile Hotspot action. The routine acts on a **signed hotspot request**, so you can leave the phone locked during normal use if your device permits it.

1. Open **Settings → Modes and Routines → Routines**. Tap **+**.
2. Under **If**, select **Notification received**. Samsung can request notification access. This system permission lets Samsung Modes and Routines read notifications from other apps too. Enable it only if you accept that access.
3. Open **Apps**. Select **Hacksoft Android Bridge** as the only app. Tap **Done**.
4. Select **Notification with specific keyword**. Enter `Hotspot request approved` as one phrase, tap **+**, then tap **Done**. Confirm that both the app name and phrase appear under **If**. Do not use **Any notification**. The bridge also sends status messages.
5. Under **Then**, select **Connections → Mobile Hotspot → On**. Save as **Hacksoft Bridge Hotspot**. Use **On** so repeated requests leave an active hotspot running.
6. For remote shutoff, repeat steps 1 to 4 in a **separate** routine. Use the keyword `Stop sharing approved` and select **Mobile Hotspot → Off**. Save as **Hacksoft Stop Sharing**. Leave the On routine unchanged.
7. Keep bridge notifications enabled, including the **Automatic hotspot** channel. Keep the phone tile on and wait for **Connected** in the main window.

When you can briefly interrupt Wi-Fi, turn off the hotspot, lock the phone and select **Turn on mobile hotspot** on the PC. Check the Wi-Fi network on the PC. If necessary, check **Routines → History** on the phone. The original 1.0.0 preview does not wait for Samsung to finish. Version 1.0.1 and later check for a Wi-Fi tethering interface for up to about 11 seconds. A timeout means the app could not verify the result.

To stop automatic activation, disable or delete **Hacksoft Bridge Hotspot** in Samsung Routines. You can also revoke notification access from Samsung Modes and Routines if no other routines need it. Turning off the bridge tile stops further requests.

## Request the hotspot

1. Wait for **Connected** under the Hacksoft Android Bridge heading. Choose **Turn on mobile hotspot** in the window or its tray menu. The signed Bluetooth command works without Wi-Fi or Phone Link.
2. In **Settings**, the default **Automatic** option uses the phone’s saved network name or the hotspot profile from the ADB window. To override it, choose a saved Windows Wi-Fi profile. Select **Turn on phone hotspot only** to keep Windows on its current network.
3. If you are setting up a new PC, use the USB installation wizard or connect one authorized phone and select **Settings → Read from phone → Save**. On supported phones, the app reads the configured hotspot name over ADB. Only the name is retained. Repeat this after renaming the hotspot. If the name is unavailable, Bridge can suggest networks that appeared after the request. Check the suggested name against the phone before connecting.
4. The first time Windows joins a protected network, select the phone’s network in Windows Wi-Fi and enter its password. Windows stores the Wi-Fi profile. The Bluetooth device name can differ from the Wi-Fi name. On later requests Bridge uses the saved profile, retries the connection and checks for the gateway. The request leaves ADB and mirroring unchanged.

If Android cannot confirm sharing, check the phone or Samsung routine history. Allow at least 10 seconds between phone requests. Check Windows Wi-Fi, location access and the saved profile if discovery fails. Connecting can switch the active PC network and use mobile data. Turn off sharing from the tray or the phone when finished.

Windows may show its location indicator while Bridge is in the tray. Bridge checks nearby Wi-Fi networks and the connected profile to update the tray icon. Windows treats those checks as [location access](https://learn.microsoft.com/en-us/windows/win32/nativewifi/wi-fi-access-location-changes). Bridge does not request GPS coordinates. Blocking location access can prevent automatic Wi-Fi detection and connection.

## USB tethering

1. Use a USB data cable. Enable USB debugging and approve this PC. Select **Connect ADB** if the ADB server is not running.
2. Right-click the tray icon. Choose **USB tethering** for the desired phone, then **Turn on USB tethering**. The submenu appears when ADB detects an authorized USB device. The cable alone does not start sharing.
3. Finish any confirmation on the phone. Changing the USB function can interrupt file transfers, ADB and scrcpy. Bridge waits for the same phone and checks its USB address against a Windows Ethernet gateway. A gateway does not guarantee Internet access. Windows selects the route. This can use mobile data.
4. Select **Turn off USB tethering** to request charging mode. The phone's default USB mode stays unchanged. The Wi-Fi hotspot is controlled separately.

If the phone rejects the request, check **USB tethering** in Android settings. On Samsung, open **Connections → Mobile Hotspot and Tethering**. Check the Windows network driver if no gateway appears.

## Reconnect at sign-in

1. Pair the apps, keep the bridge enabled on both devices and test **Turn on mobile hotspot** once. Save the hotspot network in Windows. If necessary, select its profile in **Settings**. Choosing **Turn on phone hotspot only** disables automatic reconnection.
2. In **Settings** or the setup wizard, select **Start with Windows**, then **Turn on the phone hotspot and connect Wi-Fi at sign-in**. This can switch the PC to mobile data.
3. If the phone already accepts wireless ADB from this PC, you can also select **Reconnect ADB at sign-in** (called **Reconnect ADB after Wi-Fi connects** in the wizard). Save your choices. Both reconnection options are off by default.

Windows starts Bridge in the tray when you sign in. If the trusted phone connects over Bluetooth within two minutes, Bridge requests the hotspot once. It uses a saved Wi-Fi profile and waits for the phone gateway. For ADB it checks existing connections and advertised ports on that gateway, then uses port 5555 if no port was found. The phone must already allow debugging. Bridge does not enable debugging, accept a pairing prompt, start mirroring or start recording for you.

Opening Bridge normally leaves Wi-Fi unchanged. If the phone was unavailable, check the status in the main window and use **Turn on mobile hotspot**. Use **Connect ADB** in the tray menu to reconnect manually.

## When the phone returns

Use **Settings** in the desktop app. These options are independent of the sign-in action. Leave Bridge running in the tray and the phone tile enabled. Automatic joining uses the saved hotspot and can switch Wi-Fi networks and use mobile data.

- **Restore hotspot Wi-Fi when the phone returns** requests the hotspot once when an approved Bluetooth connection returns after a working hotspot session. This also works after the sign-in window expires.
- **Restart hotspot if it turned off while away** permits a restart when the phone observed sharing stop with no computer connected to Bridge. Android cannot tell an idle timeout from a manual stop. Clear this option to keep the hotspot off in either case. If you turn sharing off while connected to Bridge, automatic activation stays paused regardless of this preference. Use **Turn on mobile hotspot** or turn sharing on at the phone to resume.
- **Reconnect ADB when hotspot Wi-Fi returns** checks for the hotspot gateway before connecting. **Disconnect** in the ADB window and `Disconnect-ADB` in PowerShell pause automatic ADB recovery for the saved hotspot. Use **Connect ADB** or `Connect-ADB -Mode Hotspot` to resume. A transport lost while the same Wi-Fi stays up for at least 12 seconds is also treated as a pause. A network loss alone does not request repeated connections.

Use `Get-BridgeRecovery` to read the settings and ADB pause state. For example, `Set-BridgeRecovery -RestoreHotspot $true -ReconnectADB $true -RestartIfAway $false` restores Wi-Fi and ADB without restarting sharing after an observed shutdown while away. The Windows app monitors return events. Direct commands work with the desktop app closed.

## Windows tools

### First-time setup

If Bridge cannot find Android SDK Platform-Tools, select **ADB setup** on the phone installation page. You can skip setup and reopen it from the main window or tray. Review Google’s license, accept it if you agree, then click **Install Platform-Tools**. Bridge downloads the standalone Windows package from Google over HTTPS, verifies the pinned SHA-256 digest and tests the extracted ADB version. The current package is 37.0.3 and includes fastboot.

Installation uses a new folder under `%LOCALAPPDATA%\Hacksoft\Bridge\Tools`. Reinstall creates a fresh copy. The app activates it after verification. **Use existing SDK** selects the previously detected SDK when available. Bridge leaves the system PATH and existing SDK files unchanged. It uses the shared ADB server and selects a device by transport. Stopping a log ends just that logcat client.

### Connect a phone

For an existing SDK, put Platform-Tools in `%LOCALAPPDATA%\Android\Sdk` or set `ANDROID_SDK_ROOT` or `ANDROID_HOME` to your SDK folder. Restart the app. Choose **ADB & screen mirror**. Refresh after you authorize a phone. Select a specific device when several are available. For automatic selection, leave the address blank.

| Mode | Action |
| --- | --- |
| Auto | Prefer USB, then wireless ADB, then the selected hotspot. An explicit device or address takes priority. |
| USB | Use a data cable and approve the debugging prompt on the phone. |
| Wireless | If needed, use **Pair by code** on the same Wi-Fi network. On the phone open **Developer options → Wireless debugging → Pair device with pairing code** and enter the temporary IP, port and six digits in Bridge. Use a discovered address or enter the IP and connection port from Wireless debugging. The pairing port is separate. |
| Hotspot | Select a previously saved Windows Wi-Fi profile. Select **Request hotspot via bridge** to ask the paired phone to start sharing over Bluetooth before Windows joins it. Connecting can change the PC’s network. |

Hotspot mode uses the phone’s gateway address. It tries an available matching ADB port or port 5555 if no port is known. With a USB device selected, **Enable port 5555 via USB** requests legacy TCP debugging. Use this only on a trusted private network. **Stop port 5555** requests USB mode again and can end your connection. **Disconnect wireless** closes the selected PC connection. Android Wireless debugging has its own switch. Bluetooth cannot enable disabled debugging or grant approval.

### Mirror and record

In the first setup wizard or **Settings**, the scrcpy box shows the selected executable. You have three options.

* **Install scrcpy 5.2** downloads the [official Windows x64 archive](https://github.com/Genymobile/scrcpy/releases/tag/v5.2). Bridge checks the size and SHA-256 hash before extraction, then checks the version. Files go in `%LOCALAPPDATA%\Hacksoft\Bridge\Tools\scrcpy-win64-v5.2`. If the copy already exists, choose **Use installed 5.2**.
* **Browse** selects a local `scrcpy.exe` that you trust. Keep its support files in the same folder. If you move it, select the new path.
* **Use automatic detection** checks local folders on PATH, then `C:\Tools\ADB\SCRCPY`, then the Bridge copy.

Select **Save** in Settings, or **Next** or **Save and finish** in the wizard. Canceling leaves your previous selection in use. Downloaded files remain available. Bridge uses your selected Android SDK Platform-Tools for scrcpy. It leaves the system PATH unchanged.

**Connect ADB** only connects the device. Choose **Start mirror** separately to use an existing authorized ADB connection. If you are already connected, you can skip **Connect ADB**. Select the device explicitly when several are connected. **Stop mirror** closes this instance of scrcpy and leaves ADB connected. Leave **Audio on PC** clear to keep the phone’s audio route. Choose a rotation, frame rate, maximum video size and window size as needed. Leave limits empty to use scrcpy defaults. **Phone screen off** requires control, so clear **View only**. To record, choose a new MP4 or MKV filename. Use **Shortcuts** to see the commands for your installed version.

### Movie viewing

1. Start the video and hide the playback controls. Choose **Auto-trim black bars** to compare consecutive phone screen captures. If the borders change or the screen is black, the mirror keeps the full frame. For manual trim, clear the option and enter top and bottom pixels in the phone’s natural orientation.
2. Choose **Fit desktop height** to center a borderless picture at the largest size that fits the desktop while preserving proportions. Full screen overrides window size.
3. After the video changes, select **Recheck crop**. It restarts this app’s mirror on the same ADB connection. It is unavailable during recording. The check runs on demand. Protected or very dark video may prevent detection.

Use **Save log** to write a diagnostic file. **Remove private data** starts checked. Leave it checked to omit the current status text, Wi-Fi profile and device labels.

### Package manager

Select an authorized phone with the primary Android user active. Filter user apps, system apps or both by name or package ID. The app temporarily copies a label reader to Android’s local temporary directory, runs it and requests removal. It shows the package ID alone when a label is unavailable.

Hold Ctrl to select individual apps or Shift for a range. Choose **Uninstall** and review all selected apps before confirming. Removal applies to Android user 0 and can delete app data. System apps and Hacksoft Android Bridge are protected. Review the result for each package. Use **Install APK** to install or update one trusted APK.

### Save folders

Open **Settings** on the main window or tray. **Screenshot folder** defaults to the Windows Pictures folder under `ADB Screenshots`. **Android log folder** defaults to Windows Downloads. Pick local folders with **Browse**, then select **Save**. **Restore defaults** resets both fields. Select **Save** to apply the defaults. Preferences are per Windows account. Changing the log folder applies to new files and leaves an active capture in place.

### Android message log

1. Open **Android message log**. Select an authorized device and click **Start live log**. The viewer follows Android logcat from its most recent entry. It can stay open beside the other tools.
2. Type in **Filter view** to show matching text. **Pause view** freezes the screen so you can scroll and copy messages. **Clear view** affects the display only. The viewer keeps recent lines in memory and drops older ones as it fills.
3. Check **Save to file** before starting or during a session. The default is a new `Android-<date>-<time>-<milliseconds>.log` file in Downloads. **Settings** changes the default for the viewer and tray. Use **Browse** to choose an unused local filename. A text editor can read the UTF-8 file during capture. Saving starts with incoming messages and includes messages hidden by filters or a paused view.
4. Right-click the Bridge tray icon and select **Save Android log to PC** for a shortcut. One authorized device starts a background session. With multiple devices, select one in the viewer and click **Start live log**. The check mark indicates active file capture. Select the item again to stop saving. A visible viewer can continue to stream.
5. Use **Crash reports** to read up to 1,500 recent crash entries. Select a process to view its latest recognized crash. Android can remove older entries or restrict the messages available to ADB.

The source list also offers **Kernel (dmesg)**. This requires permission to read the kernel buffer and support for `dmesg -W` on the selected Android device. Bridge checks permission before opening a file. If access is denied, select **Android messages (logcat)**. A kernel recording uses the same log folder and a `Dmesg-` filename prefix.

**Privacy and disk use** — Phone logs can include private content, identifiers and app data. This is a raw log, separate from the redacted connection report. Review it before sharing. Files grow until you stop saving, the device disconnects, the disk fills or Bridge exits. File capture starts off each time you open Bridge.

### Send files from Android

1. Turn on the bridge on both devices. Wait for Bluetooth to connect. On Android, select **Send files to PC** and choose up to 32 files. In other apps, select **Share → Send to PC · Hacksoft**. Text and links arrive as a text file.
2. If several trusted PCs are connected, select the recipient. Review the names and tap **Send**.
3. In Windows, click the incoming notification or right-click the Bridge tray icon and select **Receive files**. Review the names. Choose **OK**, then choose a local folder and select **Receive here** within two minutes. **Cancel** declines the request.
4. Wait for the phone to confirm delivery. Windows adds a number if a filename already exists. If interrupted, check for files already saved before retrying. Open files only from sources you trust.

The transfer uses the encrypted Bluetooth connection and a signed request. No ADB connection is required. The hotspot command waits until this transfer ends. For large files, use USB and **Device and files**.

### Device and files

Select the authorized device to check its Android release, battery and storage. Double-click a folder to browse shared storage. **Copy to PC** downloads a selected file. **Copy to phone** asks you to confirm the file and destination. Transfers preserve existing files. Access depends on Android storage permissions. **Save screenshot** saves a timestamped PNG from the current display with one click. **Open folder** opens the screenshot directory. Protected content can appear blank.

### Display and window controls

Bridge uses the monitor work area and Windows scaling. Small windows can scroll vertically or horizontally. Use Shift and the mouse wheel for horizontal scrolling. The main window’s **X** hides Bridge in the tray. The log viewer’s **X** hides a running session. Use **Android message log** in the tray to reopen it. **Stop live log** or the viewer’s **Close** button ends capture. Use **Exit** to quit Bridge.

## Controls

### Android Quick Settings

| Action or state | Meaning |
| --- | --- |
| Tap | Turn the Bluetooth listener on or off. Before approval, a tap opens setup. Unlock the phone if asked. |
| Hold | Open Hacksoft Android Bridge settings. |
| Off | The phone does not accept requests. |
| Listening | The listener is on and waiting for the PC. |
| Connected | The paired computer has authenticated. |

Android chooses the tile colors. The phone shows a service notification while the listener runs. After a phone restart, turn the tile on again.

### Connection notification

Expand **Hacksoft Android Bridge** on Android to see the connection details.

- **Bluetooth** shows the computer name after the paired computer connects.
- **Hotspot** shows whether the phone is sharing Wi-Fi and whether that computer reports joining the hotspot.
- **Wi-Fi link** shows the negotiated receive (↓) and transmit (↑) rates from the PC’s perspective while connected to the hotspot. The display uses Mbps below 1,000 Mbps and Gbps at or above 1,000 Mbps. These are Wi-Fi link rates. Internet and application speeds may differ. The line is hidden when Windows reports no rate or the PC disconnects. Requires Windows 1.3.2 and Android 1.0.3 or later.
- **ADB** shows the computer name and any verified routes. **USB** means a cable. **Hotspot** means the ADB endpoint matches the gateway of the phone network. Other network transports show **Wireless**. Multiple routes can appear together.

Windows checks a temporary marker on each authorized ADB transport against the active Bluetooth session. The marker changes on reconnect. The phone accepts no commands through that local status socket. Windows sends the connection flags and optional Wi-Fi rates in signed Bluetooth messages. Device names, ADB serial numbers and Wi-Fi passwords are not part of those messages.

**Unverified** means Windows sees an ADB device but cannot match it to this phone. **Unknown** means no current report is available, for example when Bluetooth is disconnected or the PC uses an older release. Install Windows 1.2.4 and Android 1.0.2 or later for the three basic lines. Turn the phone tile back on if an update stopped the listener.

### Windows connection status

Windows sends a quiet notification when the Bluetooth bridge connects, the PC joins the hotspot, an authorized ADB device connects or a scrcpy window opens. Events close together can appear in one notification. Changes to link speed and screenshots do not trigger alerts. If you see no alerts, check Windows notification settings and Do not disturb.

The main window lists Bluetooth, hotspot, ADB and scrcpy below the Bluetooth controls. Green means connected or mirroring. Red means inactive, including a hotspot detected before the PC joins. Receive and transmit link rates appear beside the hotspot name and in the tray tooltip when available. The scrcpy row tracks video windows on this desktop, including mirrors started from PowerShell. The message below the rows gives details about retries and recent actions.

### Windows tray

| Tray color | Phone hotspot detected | Authorized ADB device connected |
| --- | --- | --- |
| Gray | No | No |
| Blue | Yes | No |
| Purple | No | Yes |
| Green | Yes | Yes |

Hover over the icon to see the Bluetooth phone, Wi-Fi hotspot name and authorized ADB models on separate lines. Long names are shortened to fit. The heading shows when logging is active. **Hotspot detected** means the phone recently confirmed sharing or Windows sees the matching network. **Hotspot connected** means the PC has joined it. Discovery can lag, and a network name alone cannot establish phone identity. ADB status covers authorized physical devices on the local server at port 5037. Monitoring does not start the server. The main window shows the separate Bluetooth connection state.

Left-click the tray icon to show the main window. Click it again to hide it. Right-click to use commands. Hotspot and ADB commands run in the background and report results through Windows notifications. To finish first-time Wi-Fi setup, open the main window.

**Turn on mobile hotspot** asks the phone to start sharing. When the Android 1.2.1 companion reports sharing is active, the tray shows **Turn off mobile hotspot**. This disconnects **all** users of that hotspot, including wireless ADB over that network. Bluetooth stays on. Automatic hotspot recovery pauses until sharing starts again. If Android blocks a direct stop, set up the separate Samsung Off routine. An older companion supports only the On command.

**Connect ADB** runs Auto mode in the background, checking USB, then wireless ADB, then a saved hotspot. The **Request hotspot via bridge** setting controls whether Bridge can ask the phone to start sharing as part of this action. The shortcut leaves screen mirroring off unless it is already running. Use **ADB & screen mirror** to pick a particular phone. If you cannot see it, check the hidden icons under the taskbar arrow. Closing or minimizing the window keeps the app running. **Exit** closes it. When you next open it, the app remembers whether the bridge was enabled.

Turning off either bridge stops communication. Bluetooth and the mobile hotspot keep their current settings.

## Windows settings

Under **Settings**, choose **Follow system** (default), **Dark** or **Light** in **App theme**, then select **Save**. Android follows the system theme automatically. The app version appears in the Windows title bar and beside Android Bridge on the phone.

**Receive files in** sets the starting folder for incoming files. The default is Downloads. Select **Browse** to change it. You still approve each batch and can change the destination before receiving.

The native app and PowerShell module use the same registry settings for the current Windows account under `HKEY_CURRENT_USER\Software\Hacksoft\Android Bridge`.

| Subkey | Values |
| --- | --- |
| `Scrcpy` | Executable, audio, view mode, rotation, resolution, frame rate, window size and trim options |
| `WiFi` | Saved profile, phone SSID, hotspot choice and Bluetooth request preference |
| `ADB` | Connection mode, last address, Platform-Tools selection, diagnostics privacy, screenshot and log folders |

The root keeps the theme, phone identifier, bridge power state and setup completion. Windows stores the signing key in its key storage provider. Startup options use the Windows Run entry. The app leaves Wi-Fi passwords with Windows.

On first use, the app renames the previous `HKCU\Software\Hacksoft\Bridge` key, including pairing and preferences, if the new key does not exist. If both exist, the new key takes priority. The migration introduced in version 1.3.2 copies known settings from the earlier `Mirror` key and root. It removes an old value only after it verifies the copy. It leaves unknown entries and conflicting values in place. Close older Bridge and PowerShell sessions before upgrading both so they do not write to the old location.

## PowerShell

The renamed module keeps the same commands and settings. Use the optional PowerShell ZIP for command-line access. Extract the ZIP and run `Import-Module .\HacksoftAndroidBridge\HacksoftAndroidBridge.psd1` from the extracted folder in Windows x64 PowerShell 7.2 or later. For installed modules, run `Update-Help -Module HacksoftAndroidBridge -Force` to refresh help. Try `Get-ADBDevice`, `Connect-ADB`, or `Connect-ADB -StartScrcpy -FitHeight -AutoTrim`. All 17 commands work without installing the Windows app. The module includes its own native DLL. When both are installed, use the same Windows account and privilege level. They share tool paths, phone approval, the ADB server and mirror sessions. Run `Get-ADBTools` to check for missing tools. Use `Install-ADBPlatformTools` and `Install-Scrcpy` as needed. Run `Get-BridgePhone` and use `Register-BridgePhone` for first-time Bluetooth pairing without the Windows app. `Connect-Hotspot` uses the running app’s Bluetooth link or opens its own when the app is closed.

Use `Get-ADBMirror` to see the phone, process ID and recording status. Bridge 1.6 and the module share one mirror per phone on the same desktop. Starting again keeps the original options. Stop it first to change settings or start recording. For multiple mirrors, specify `-DeviceSerial` or a unique `-DeviceModel` with `Stop-ADBMirror` or `Update-ADBCrop`. Bridge leaves manually launched scrcpy windows alone. When Android hides its hardware serial, use the same ADB endpoint in both interfaces. See the [module manual](https://github.com/hacksoft2/AndroidBridge/blob/main/PowerShell/HacksoftAndroidBridge/README.md).

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Phone or PC missing from a list | Verify system Bluetooth pairing. Click **Refresh** on Windows. Reopen **Pair a computer** on the phone. |
| No matching codes | Cancel the attempt. Check the selected devices and start pairing on the phone first. Complete approval within 90 seconds. |
| Tile opens the app | Complete pairing. Check Nearby devices permission and turn on Bluetooth. |
| Waiting for phone persists | Bring the devices closer. Check that the listener is on. Allow at least one retry. If the phone restarted, turn the tile on. |
| Hotspot detected but no Wi-Fi connection | Verify the hotspot name under Settings. Join the network once in Windows Wi-Fi so Windows has the correct profile. |
| No hotspot notification | Allow notifications for Hacksoft Android Bridge. Tap **Open Mobile Hotspot** or open the phone’s hotspot settings manually. |
| Android blocks automatic activation | On compatible Galaxy phones, configure the routine above. Otherwise, check the manual switch and mobile plan. |
| Approval missing or signing key unavailable | Check the Windows account. If necessary, remove access on both devices and pair again. |

## Remove access

To revoke access immediately, open Hacksoft Android Bridge on the phone. Under **Trusted computers**, tap **Forget** for that PC and confirm its name and address suffix. This disconnects that PC. Other connections stay active. Forgetting the last computer stops the bridge. Android Bluetooth pairings stay intact. On the PC, select **Forget** to remove the saved phone and signing key. Use this procedure if the PC is lost or you no longer trust it. You can revoke access on the phone without the PC.

The phone saves the approved computer’s name, Bluetooth address and public key. The private signing key stays with the Windows account. Each command uses a new challenge and a signature. Someone who can use your unlocked Windows account can send requests. Lock the PC when you leave it.

## Updates and removal

* **Windows** — Run the installer again to update. Both the installer and uninstaller offer to close Bridge. If another Bridge dialog is open, finish that task and close the dialog, then retry. Setup waits for Bridge to exit. Silent setup stops if the app is running. To remove an installed copy, open **Settings → Apps → Installed apps → Hacksoft Android Bridge → Uninstall** in Windows. The uninstaller removes the shortcut and the matching startup entry in the account running removal. For shared installations, other users should clear **Start with Windows** before removal. It keeps pairing, preferences, Platform-Tools, scrcpy, screenshots, logs and the Android app. Use **Forget** first to remove pairing. For a portable copy, clear **Start with Windows** and save before deleting or moving the EXE and DLL together.
* **Android** — An update needs a compatible signing key. If Android rejects a differently signed build, first remove access on both devices. Uninstalling the app clears its local settings. Install the new build, grant permissions again and repeat pairing.
* **Bluetooth** — Removing bridge approval leaves the system Bluetooth pairing in place. Remove that pairing separately in system settings if needed.
