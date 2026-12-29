@{
    RootModule = 'HacksoftAndroidBridge.psm1'
    ModuleVersion = '1.7.1'
    GUID = '3a5620a3-7a41-4006-937e-6a324365465f'
    Author = 'Hacksoft'
    CompanyName = 'Hacksoft'
    Copyright = 'Copyright Hacksoft'
    Description = 'Turn on a paired Android phone''s hotspot from PowerShell over Bluetooth and automatically join its Wi-Fi, even with the phone locked and the screen off. No Internet or existing ADB connection is needed to start sharing. Requires a compatible phone and one-time setup. Share mobile data over an authorized USB cable. Connect ADB over USB, Wi-Fi or hotspot, control scrcpy, and configure automatic reconnection in the optional Windows tray app.'
    PowerShellVersion = '7.2'
    HelpInfoURI = 'https://hacksoft2.github.io/powershell-module-help/'
    CompatiblePSEditions = @('Core')
    ProcessorArchitecture = 'Amd64'
    FunctionsToExport = @('Get-ADBDevice','Get-HotspotProfile','Connect-Hotspot','Connect-ADB','Disconnect-ADB',
        'Start-ADBMirror','Stop-ADBMirror','Update-ADBCrop','Get-ADBShortcut',
        'Get-ADBTools','Install-ADBPlatformTools','Install-Scrcpy','Get-ADBMirror','Get-BridgePhone','Register-BridgePhone',
        'Get-BridgeRecovery','Set-BridgeRecovery')
    CmdletsToExport = @()
    AliasesToExport = @()
    VariablesToExport = @()
    PrivateData = @{
        PSData = @{
            Tags = @('Windows','Android','ADB','scrcpy','Hotspot','Bluetooth')
            LicenseUri = 'https://hacksoft2.github.io/powershell-module-help/licenses/Sustainable-Use-1.0.txt'
            ProjectUri = 'https://github.com/hacksoft2/AndroidBridge'
            ReleaseNotes = 'Use Connect-Hotspot -USB for cable tethering. Configure return and hotspot recovery. A manual hotspot ADB disconnect pauses recovery until an explicit connection.'
        }
    }
}
