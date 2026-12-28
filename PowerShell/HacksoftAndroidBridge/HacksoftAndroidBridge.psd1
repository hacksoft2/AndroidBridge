@{
    RootModule = 'HacksoftAndroidBridge.psm1'
    ModuleVersion = '1.5.0'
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
        'Start-ADBMirror','Stop-ADBMirror','Update-ADBCrop','Get-ADBShortcut')
    CmdletsToExport = @()
    AliasesToExport = @()
    VariablesToExport = @()
    PrivateData = @{
        PSData = @{
            Tags = @('Windows','Android','ADB','scrcpy','Hotspot','Bluetooth')
            LicenseUri = 'https://hacksoft2.github.io/powershell-module-help/licenses/Sustainable-Use-1.0.txt'
            ProjectUri = 'https://github.com/hacksoft2/HacksoftBridge'
            ReleaseNotes = 'New module name with the same nine commands and its own Update-Help feed. Bluetooth requests require the paired desktop application.'
        }
    }
}
