@{
    RootModule = 'HacksoftBridge.psm1'
    ModuleVersion = '1.5.0'
    GUID = '102e93cc-3934-4dcd-9783-3736afee94f6'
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
            ReleaseNotes = 'Full offline command help and shared settings under HKCU\Software\Hacksoft\Android Bridge. Bluetooth requests require the paired desktop application.'
        }
    }
}
