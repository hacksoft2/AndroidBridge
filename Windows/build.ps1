param([switch]$Test)
$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
Add-Type -AssemblyName System.Drawing
$bmp=[Drawing.Bitmap]::new(64,64)
$g=[Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode='AntiAlias'
$g.FillEllipse([Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#102E46')),1,1,62,62)
$pen=[Drawing.Pen]::new([Drawing.Color]::White,4)
$pen.StartCap=$pen.EndCap='Round'
$g.DrawLine($pen,17,19,17,45)
$g.DrawLine($pen,47,19,47,45)
$g.DrawLine($pen,12,40,52,40)
$pen.Color=[Drawing.ColorTranslator]::FromHtml('#54E2C6')
$g.DrawBezier($pen,17,23,25,36,39,36,47,23)
$icon=[Drawing.Icon]::FromHandle($bmp.GetHicon())
$out=[IO.File]::Create((Join-Path $PSScriptRoot 'bridge.ico'))
try {$icon.Save($out)} finally {$out.Dispose();$icon.Dispose();$bmp.Dispose();$g.Dispose();$pen.Dispose()}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'Install Visual Studio C++ desktop build tools.'}
$vc=(Get-ChildItem -Directory "$vs\VC\Tools\MSVC" | Where-Object {Test-Path "$($_.FullName)\bin\Hostx64\x64\cl.exe"} | Sort-Object {[version]$_.Name} -Descending | Select-Object -First 1).FullName
$kit=(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots').KitsRoot10
$v=(Get-ChildItem "$kit\Include" -Directory | Where-Object {Test-Path "$kit\bin\$($_.Name)\x64\rc.exe"} | Sort-Object {[version]$_.Name} -Descending | Select-Object -First 1).Name
$save=$env:Path,$env:INCLUDE,$env:LIB
try {
    $env:Path="$vc\bin\Hostx64\x64;$kit\bin\$v\x64;$env:WINDIR\System32;$env:Path"
    $env:INCLUDE="$vc\include;$kit\Include\$v\um;$kit\Include\$v\shared;$kit\Include\$v\ucrt"
    $env:LIB="$vc\lib\x64;$kit\Lib\$v\um\x64;$kit\Lib\$v\ucrt\x64"
    if ($Test) {
        & cl.exe /nologo /utf-8 /EHsc /std:c++17 /W4 /O2 /MT /DUNICODE /D_UNICODE ../Tests/Generate.cpp /Fe:Generate.exe /link /SUBSYSTEM:CONSOLE
        if ($LASTEXITCODE) {throw 'Test build failed.'}
        $data=& .\Generate.exe
        if ($LASTEXITCODE) {throw "Windows check failed ($LASTEXITCODE)."}
        $data | dotnet run --project ../Tests/Verify.csproj -p:NuGetAudit=false
        if ($LASTEXITCODE) {throw 'Verification failed.'}
        return
    }
    & rc.exe /nologo Bridge.rc
    if ($LASTEXITCODE) { throw 'Resources failed.' }
    & cl.exe /nologo /utf-8 /EHsc /std:c++17 /W4 /O2 /MT /DUNICODE /D_UNICODE /guard:cf Bridge.cpp Bridge.res /Fe:HacksoftBridge.exe /link /SUBSYSTEM:WINDOWS /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf
    if ($LASTEXITCODE) { throw 'Build failed.' }
} finally { $env:Path,$env:INCLUDE,$env:LIB=$save }
} finally { Pop-Location }
