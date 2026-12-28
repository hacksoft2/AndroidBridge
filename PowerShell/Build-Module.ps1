#Requires -Version 7.2
[CmdletBinding()]
param([string]$HelpFeedPath)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$source = Join-Path $PSScriptRoot 'HacksoftAndroidBridge'
$manifest = Test-ModuleManifest "$source\HacksoftAndroidBridge.psd1"
$version = $manifest.Version.ToString()
$dll = Get-Item -LiteralPath "$root\Windows\HacksoftBridge.Core.dll"
if ($dll.VersionInfo.FileVersion -ne $version) { throw 'Build the matching Windows library first.' }
$destination = Join-Path $root 'Binaries'
$stage = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
$module = Join-Path $stage 'HacksoftAndroidBridge'
$null = New-Item -Path $destination -ItemType Directory -Force
$null = New-Item -Path $module -ItemType Directory
try {
    foreach ($name in 'HacksoftAndroidBridge.psm1','HacksoftAndroidBridge.psd1','Native.cs','README.md') {
        Copy-Item -LiteralPath "$source\$name" -Destination $module
    }
    Copy-Item -LiteralPath $dll.FullName,"$root\LICENSE.txt" -Destination $module
    if ((Get-FileHash "$module\$($dll.Name)").Hash -ne (Get-FileHash $dll.FullName).Hash) {
        throw 'Module DLL does not match the desktop build.'
    }
    & "$PSScriptRoot\Build-Help.ps1" -ModulePath $module -FeedPath $HelpFeedPath
    # Direct the packaged functions to the localized help that Update-Help replaces.
    $script = Join-Path $module 'HacksoftAndroidBridge.psm1'
    $body = (Get-Content -Raw -LiteralPath $script) -replace '(?s)<#\s*\.SYNOPSIS.*?#>', '# .EXTERNALHELP HacksoftAndroidBridge.psm1-Help.xml'
    Set-Content -LiteralPath $script -Value $body -Encoding utf8
    Compress-PSResource -Path $module -DestinationPath $stage
    $package = Get-Item -LiteralPath "$stage\HacksoftAndroidBridge.$version.nupkg"
    $zip = "HacksoftAndroidBridge-PowerShell-$version-x64.zip"
    Compress-Archive -LiteralPath $module -DestinationPath "$stage\$zip"
    Copy-Item -LiteralPath $package.FullName,"$stage\$zip" -Destination $destination -Force
    Get-Item -LiteralPath "$destination\$($package.Name)","$destination\$zip"
} finally {
    if ((Split-Path -Parent $stage) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        (Split-Path -Leaf $stage) -match '^[0-9a-f-]{36}$') {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
