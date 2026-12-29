#Requires -Version 7.2
# Build the offline MAML and the optional public Update-Help feed from the same source.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ModulePath,
    [string]$FeedPath,
    [version]$HelpVersion = '1.7.1.0'
)
$ErrorActionPreference = 'Stop'
$manifest = Import-PowerShellDataFile "$ModulePath\HacksoftAndroidBridge.psd1"
$source = Join-Path $PSScriptRoot 'HacksoftAndroidBridge\HacksoftAndroidBridge.psm1'
$ast = [System.Management.Automation.Language.Parser]::ParseFile($source,[ref]$null,[ref]$null)
$functions = $ast.FindAll({param($node) $node -is [System.Management.Automation.Language.FunctionDefinitionAst]}, $false)
function ConvertTo-HelpXml([string]$Value) { [Security.SecurityElement]::Escape($Value.Trim()) }
function New-HelpParagraphs([string]$Value) {
    foreach ($line in ($Value.Trim() -split '\r?\n')) {
        if ($line.Trim()) { "<maml:para>$(ConvertTo-HelpXml $line)</maml:para>" }
    }
}
$commands = foreach ($name in $manifest.FunctionsToExport) {
    $fn = $functions | Where-Object Name -eq $name
    $info = $fn.GetHelpContent()
    if (!$info.Synopsis) { throw "Missing help for $name" }
    $verb,$noun = $name.Split('-')
    $parameters = foreach ($paramNode in $fn.Body.ParamBlock.Parameters) {
        $key = $paramNode.Name.VariablePath.UserPath
        $type = $paramNode.StaticType.Name
        $required = if ($paramNode.Extent.Text -match 'Mandatory') { 'true' } else { 'false' }
        $pipeline = if ($paramNode.Extent.Text -match 'ValueFromPipelineByPropertyName') { 'true (ByPropertyName)' } else { 'false' }
        $value = if ($type -ne 'SwitchParameter') { "<command:parameterValue required=""true"" variableLength=""false"">$type</command:parameterValue>" }
        $details = $info.Parameters[$key.ToUpperInvariant()]
        if (!$details) { throw "Missing help for $name -$key" }
        $default = if ($paramNode.DefaultValue) { ConvertTo-HelpXml $paramNode.DefaultValue.Extent.Text }
        @"
<command:parameter required="$required" pipelineInput="$pipeline" position="named" globbing="false" variableLength="false">
<maml:name>$key</maml:name>
<maml:description>$(New-HelpParagraphs $details)</maml:description>
$value
<dev:type><maml:name>$type</maml:name></dev:type>
<dev:defaultValue>$default</dev:defaultValue>
</command:parameter>
"@
    }
    $syntax = if ($name -eq 'Connect-Hotspot') {
        foreach ($set in 'WiFi','USB') {
            $subset = for ($index=0; $index -lt $fn.Body.ParamBlock.Parameters.Count; $index++) {
                if ($fn.Body.ParamBlock.Parameters[$index].Extent.Text.Contains("ParameterSetName='$set'")) { $parameters[$index] }
            }
            "<command:syntaxItem><maml:name>$name</maml:name>$subset</command:syntaxItem>"
        }
    } else {
        "<command:syntaxItem><maml:name>$name</maml:name>$parameters</command:syntaxItem>"
    }
    $number = 0
    $examples = foreach ($example in $info.Examples) {
        $number++
        "<command:example><maml:title>Example $number</maml:title><dev:code>$(ConvertTo-HelpXml $example)</dev:code></command:example>"
    }
    $supports = if ($fn.Body.ParamBlock.Extent.Text -match 'SupportsShouldProcess') { 'true' } else { 'false' }
    @"
<command:command>
<command:details><command:name>$name</command:name><maml:description>$(New-HelpParagraphs $info.Synopsis)</maml:description><command:verb>$verb</command:verb><command:noun>$noun</command:noun></command:details>
<maml:description>$(New-HelpParagraphs $info.Description)</maml:description>
<command:syntax>$syntax</command:syntax>
<command:parameters>$parameters</command:parameters>
<command:inputTypes><command:inputType><dev:type><maml:name>$(ConvertTo-HelpXml $info.Inputs[0])</maml:name></dev:type></command:inputType></command:inputTypes>
<command:returnValues><command:returnValue><dev:type><maml:name>$(ConvertTo-HelpXml $info.Outputs[0])</maml:name></dev:type></command:returnValue></command:returnValues>
<maml:alertSet><maml:alert>$(New-HelpParagraphs $info.Notes)$(if($supports -eq 'true'){'<maml:para>Use -WhatIf to preview the action or -Confirm to ask before running.</maml:para>'})</maml:alert></maml:alertSet>
<command:examples>$examples</command:examples>
<maml:relatedLinks><maml:navigationLink><maml:linkText>$(ConvertTo-HelpXml $info.Links[0])</maml:linkText></maml:navigationLink></maml:relatedLinks>
</command:command>
"@
}
$xml = @"
<?xml version="1.0" encoding="utf-8"?>
<helpItems schema="maml" xmlns="http://msh" xmlns:maml="http://schemas.microsoft.com/maml/2004/10" xmlns:command="http://schemas.microsoft.com/maml/dev/command/2004/10" xmlns:dev="http://schemas.microsoft.com/maml/dev/2004/10">
$commands
</helpItems>
"@
$null = [xml]$xml
$cultures = 'en-US','en-GB','en-CA'
$file = 'HacksoftAndroidBridge.psm1-Help.xml'
$prefix = "HacksoftAndroidBridge_$($manifest.GUID)"
if ($FeedPath) { $null = New-Item -ItemType Directory -Path $FeedPath -Force }
$entries = foreach ($culture in $cultures) {
    $dir = Join-Path $ModulePath $culture
    $null = New-Item -ItemType Directory -Path $dir -Force
    Set-Content -LiteralPath "$dir\$file" -Value $xml -Encoding utf8
    if ($FeedPath) {
        $cab = Join-Path $FeedPath "$($prefix)_$($culture)_HelpContent.cab"
        & makecab.exe /D CompressionType=MSZIP "$dir\$file" $cab | Out-Null
        if ($LASTEXITCODE) { throw "Cannot build $cab" }
        "<UICulture><UICultureName>$culture</UICultureName><UICultureVersion>$HelpVersion</UICultureVersion></UICulture>"
    }
}
if ($FeedPath) {
    @"
<?xml version="1.0" encoding="utf-8"?>
<HelpInfo xmlns="http://schemas.microsoft.com/powershell/help/2010/05">
<HelpContentURI>$($manifest.HelpInfoURI)</HelpContentURI>
<SupportedUICultures>$entries</SupportedUICultures>
</HelpInfo>
"@ | Set-Content -LiteralPath "$FeedPath\$($prefix)_HelpInfo.xml" -Encoding utf8BOM -NoNewline
}
