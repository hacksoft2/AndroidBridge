# Hacksoft Android Bridge for Android

## Get started
Hacksoft Android Bridge lets an approved Windows computer ask this phone to turn its Wi-Fi hotspot on or off over Bluetooth. Turning it off disconnects all hotspot users. On Samsung, run **Set up automatic hotspot** again on the PC to add the separate Off routine. For manual setup, see **Hotspot setup** in the phone app. The computer can then join the network. This can use mobile data. Your carrier may limit tethering.

Use an ARM64 phone with Android 16 or later and a Windows 11 x64 PC with Bluetooth Classic. Install Bridge on both devices. You can use the Windows setup wizard over an authorized USB cable, or open the signed APK on the phone.

Open Hacksoft Android Bridge. Allow Nearby devices so the bridge can use Bluetooth. Allow notifications to see status and to use a Samsung routine. The Bluetooth bridge does not require ADB, Phone Link or an Internet connection.

## Approve a computer
1. Pair the phone and PC in their Bluetooth settings. Check the prompts on both screens.

2. On the PC, open Hacksoft Android Bridge. Select Refresh and choose this phone. The address suffix helps distinguish devices with similar names.

3. Unlock the phone. Under Trusted computers, tap Pair a computer or Pair another computer. Select the PC. Keep this screen open.

4. Within 90 seconds, select Pair on the PC. Compare all three groups of characters. Approve only if they match and you started the pairing. Otherwise tap Reject.

Pairing pauses normal connections. After approval, trusted PCs can reconnect automatically. If pairing expires or you cancel, turn the bridge back on. Previously approved PCs stay saved.

## Use more than one PC
Turn on the bridge on your phone and each approved PC. A trusted PC can connect without a selection on the phone. Each PC uses its own signing key. Bluetooth pairing alone does not grant access.

Connected means a PC has authenticated. Saved means it can reconnect. The notification shows the most recent connection or hotspot request. Routine status updates from another PC do not switch the notification. If the displayed PC disconnects, the phone shows another connected PC if available.

To remove access, tap Forget under the computer name and confirm its address suffix. This disconnects that PC and keeps other approvals. Removing the last computer stops the bridge. Forget the phone in the Windows app too if you have access to that PC. Remove the Bluetooth pairing separately in Android settings if needed.

## Send files to a PC
Connect your trusted PC over Bluetooth. On the phone, tap Send files to PC and select up to 32 files. You can also use Share in another app and choose Send to PC · Hacksoft. Shared text or a link becomes a text file.

Choose the PC if more than one is connected. Check the list and tap Send. On Windows, click the notification or choose Receive files in the tray menu within two minutes. Check the names and choose a local folder. Cancel to decline. Existing files are preserved.

Keep both bridges on. Bluetooth works without ADB or Wi-Fi. Large files can take time. Hotspot requests on this connection wait during a transfer. If interrupted, check the destination for completed files before trying again. Use USB and Device and files in Windows for larger transfers.

## Quick Settings and power
Tap Add bridge tile and approve. Open Quick Settings, edit the tile layout and drag Hacksoft Android Bridge to a convenient position. Available positions depend on your phone.

Tap the tile to turn the bridge on or off. Hold the tile to open this app. Unlock the phone if requested. After an app update or phone restart, turn the tile on again if it is off.

While the bridge is on, its status stays in the notification panel. Android can allow a swipe when the phone is unlocked. The bridge requests a silent refresh after dismissal. Keep notifications enabled. Turn off the tile to remove the status.

Turning off the bridge stops new Bluetooth requests and disconnects computers. To stop sharing mobile data, turn off Mobile Hotspot in Android settings.

## When your phone returns

Windows Settings can restore a previously connected hotspot when this computer reconnects over Bluetooth. Keep the Bridge tile on. If Mobile Hotspot turns off while an approved PC is connected to Bridge over Bluetooth, the phone pauses automatic activation, including at sign-in. Android does not report whether you tapped Off or the idle timer expired. The Windows setting **Restart hotspot if it turned off while away** lets that PC restart sharing after a shutdown with no connected computer. This includes a manual shutdown while away. Clear the checkbox to leave the hotspot off in that case. To resume, turn Mobile Hotspot on yourself or use Turn on mobile hotspot in Windows. A manual request from PowerShell also works.

## Start the hotspot
For setup instructions, scroll to Help at the bottom of the app. Tap Hotspot setup. User manual opens this guide.

1. Set up the phone hotspot with a strong password. Turn it on manually the first time.

2. Connect the PC in Windows Wi-Fi settings. Save the network. In Bridge Settings on Windows, choose the profile or use Read from phone with one authorized phone. Windows keeps the Wi-Fi password.

3. When Bluetooth shows Connected, select Turn on mobile hotspot in Windows. The phone tries to start sharing. If Android requires a manual step, open the notification or tap Open Mobile Hotspot.

The hotspot name can differ from the Bluetooth name. If you rename the hotspot, save the new network on the PC and update its profile.

## Samsung automatic hotspot
On the PC, select Set up automatic hotspot. Use an authorized USB or wireless ADB connection. Keep your Galaxy phone unlocked in portrait mode. Setup checks for an existing routine and creates one if missing. If it finds a possible match, review it before you make changes. Check the instructions before granting access. Notification access lets Samsung Modes and Routines read other notifications too.

For manual setup, open Modes and Routines and add a routine. For If, select Notification received. Choose only Hacksoft Android Bridge. Set the keyword to Hotspot request approved. For Then, select Mobile Hotspot and On. Save one routine. Keep notifications and the Automatic hotspot channel enabled.

Use both filters. If your phone lacks either option, skip the routine. Some phones require manual activation.

## Read the notification
Expand the Bridge notification. Bluetooth shows the computer that last connected or requested the hotspot. Hotspot shows whether sharing is on and whether that PC joined.

Wi-Fi link shows the PC receive rate (↓) and transmit rate (↑) in Mbps or Gbps when available. These are negotiated link speeds. Actual Internet throughput can be lower.

ADB shows verified USB, wireless or hotspot routes to this phone. Unknown means there is no current report. Unverified means the PC could not match an ADB device to this phone. The desktop app and phone both need compatible versions for full details.

## ADB and screen mirroring
ADB is optional. For USB, enable USB debugging in Developer options and approve the computer on the phone. For wireless pairing, use Wireless debugging on a trusted network. Enter the pairing address and code in the Windows app. The connection port can differ from the pairing port.

In Windows, open ADB and screen mirror. Choose Connect ADB, then Start mirror. Use Settings to install scrcpy or browse for a local copy. Audio stays on the phone unless you select Audio on PC. Do not combine View only with Phone screen off.

Stop mirror leaves ADB connected. Forgetting a computer in Bridge does not revoke ADB authorization. Use Developer options to disable debugging or revoke debugging access separately.

## Troubleshooting
Waiting for a computer • Check Bluetooth on both devices, the phone tile and Nearby devices permission. Open the Windows app and turn on its bridge. Allow time for the PC to retry.

No code • Select the intended Bluetooth device on both sides and retry within 90 seconds. If a PC was reinstalled or changed Windows accounts, remove only its old Bridge approval before pairing again.

Hotspot on but PC offline • Check the saved Windows Wi-Fi profile, network password and Wi-Fi adapter. Review Windows location access if it cannot read the Wi-Fi name.

No status notification • Check Android notification permissions. If Android stops the service, reopen Bridge and enable it again. Check the phone’s battery restrictions.

Lost computer • Forget that computer in Bridge, remove its Bluetooth pairing and revoke its debugging access. Change your hotspot password if the computer had saved it.
