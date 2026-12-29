@{
    RootModule = 'HacksoftAndroidBridge.psm1'
    ModuleVersion = '1.6.1'
    GUID = '3a5620a3-7a41-4006-937e-6a324365465f'
    Author = 'Hacksoft'
    CompanyName = 'Hacksoft'
    Copyright = 'Copyright Hacksoft'
    Description = 'Connect Android devices over USB, Wi-Fi or a paired mobile hotspot. Control scrcpy through the native Hacksoft Android Bridge library on Windows x64.'
    PowerShellVersion = '7.2'
    HelpInfoURI = 'https://hacksoft2.github.io/powershell-module-help/'
    CompatiblePSEditions = @('Core')
    ProcessorArchitecture = 'Amd64'
    FunctionsToExport = @('Get-ADBDevice','Get-HotspotProfile','Connect-Hotspot','Connect-ADB','Disconnect-ADB',
        'Start-ADBMirror','Stop-ADBMirror','Update-ADBCrop','Get-ADBShortcut',
        'Get-ADBTools','Install-ADBPlatformTools','Install-Scrcpy','Get-ADBMirror','Get-BridgePhone','Register-BridgePhone')
    CmdletsToExport = @()
    AliasesToExport = @()
    VariablesToExport = @()
    PrivateData = @{
        PSData = @{
            Tags = @('Windows','Android','ADB','scrcpy','Hotspot','Bluetooth')
            LicenseUri = 'https://hacksoft2.github.io/powershell-module-help/licenses/Sustainable-Use-1.0.txt'
            ProjectUri = 'https://github.com/hacksoft2/HacksoftBridge'
            ReleaseNotes = 'Standalone Bluetooth pairing, tool downloads and shared mirror control. The desktop app is optional.'
        }
    }
}
