@echo off
setlocal EnableExtensions
pushd "%~dp0" || exit /b 1
set "PATH=%SystemRoot%\System32;%PATH%"
set "VS="
for /f "usebackq tokens=*" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%I"
if not defined VS goto tools
set "VC="
for /f "delims=" %%I in ('dir /b /ad /o-n "%VS%\VC\Tools\MSVC"') do if not defined VC if exist "%VS%\VC\Tools\MSVC\%%I\bin\Hostx64\x64\cl.exe" set "VC=%VS%\VC\Tools\MSVC\%%I"
set "KIT=%ProgramFiles(x86)%\Windows Kits\10"
set "KVER="
for /f "delims=" %%I in ('dir /b /ad /o-n "%KIT%\Include"') do if not defined KVER if exist "%KIT%\bin\%%I\x64\rc.exe" set "KVER=%%I"
if not defined VC goto tools
if not defined KVER goto tools
set "PATH=%VC%\bin\Hostx64\x64;%KIT%\bin\%KVER%\x64;%PATH%"
set "INCLUDE=%VC%\include;%KIT%\Include\%KVER%\um;%KIT%\Include\%KVER%\shared;%KIT%\Include\%KVER%\ucrt;%KIT%\Include\%KVER%\winrt"
set "LIB=%VC%\lib\x64;%KIT%\Lib\%KVER%\um\x64;%KIT%\Lib\%KVER%\ucrt\x64"
set "CFLAGS=/nologo /utf-8 /EHsc /std:c++17 /W4 /O2 /MT /DUNICODE /D_UNICODE /guard:cf"
if not exist obj mkdir obj
if /I "%~1"=="test" goto test
if not defined JAVA_HOME for /d %%D in ("%ProgramFiles%\Android\openjdk\jdk-*") do set "JAVA_HOME=%%D"
if not exist "%JAVA_HOME%\bin\javac.exe" goto tools
set "JAR="
set "D8="
for %%D in ("%ANDROID_HOME%" "%ANDROID_SDK_ROOT%" "%LocalAppData%\Android\Sdk" "%ProgramFiles(x86)%\Android\android-sdk") do if not defined D8 if not "%%~D"=="" if exist "%%~D\platforms" (
  for /d %%P in ("%%~D\platforms\android-*") do if exist "%%P\android.jar" set "JAR=%%P\android.jar"
  for /d %%B in ("%%~D\build-tools\*") do if exist "%%B\lib\d8.jar" set "D8=%%B\lib\d8.jar"
)
if not defined JAR goto tools
if not defined D8 goto tools
"%JAVA_HOME%\bin\javac.exe" --release 8 -Xlint:-options -encoding UTF-8 -cp "%JAR%" -d obj PackageLabels.java || goto fail
"%JAVA_HOME%\bin\java.exe" -cp "%D8%" com.android.tools.r8.D8 --min-api 26 --lib "%JAR%" --output obj\PackageLabels.jar obj\PackageLabels.class || goto fail
set "RFLAGS="
if not defined HB_PHONE_APK if exist "..\artifacts-v104final\publish\Hacksoft.Bridge\release_android-arm64\ca.hacksoft.bridge-Signed.apk" set "HB_PHONE_APK=..\artifacts-v104final\publish\Hacksoft.Bridge\release_android-arm64\ca.hacksoft.bridge-Signed.apk"
if not defined HB_PHONE_APK if exist "..\Binaries\HacksoftBridge-1.0.4.apk" set "HB_PHONE_APK=..\Binaries\HacksoftBridge-1.0.4.apk"
if not defined HB_PHONE_APK if exist "..\artifacts\publish\Hacksoft.Bridge\release_android-arm64\ca.hacksoft.bridge-Signed.apk" set "HB_PHONE_APK=..\artifacts\publish\Hacksoft.Bridge\release_android-arm64\ca.hacksoft.bridge-Signed.apk"
if not defined HB_PHONE_APK goto noPhone
for %%B in ("%D8%") do set "BTOOLS=%%~dpB.."
"%JAVA_HOME%\bin\java.exe" -jar "%BTOOLS%\lib\apksigner.jar" verify "%HB_PHONE_APK%" || goto fail
"%BTOOLS%\aapt.exe" dump badging "%HB_PHONE_APK%" > obj\badging.txt || goto fail
findstr /b /c:"package: name='ca.hacksoft.bridge' versionCode='5' versionName='1.0.4'" obj\badging.txt >nul || goto fail
copy /b /y "%HB_PHONE_APK%" obj\BridgePhone.apk >nul || goto fail
set "RFLAGS=/d INCLUDE_PHONE"
goto resources
:noPhone
if /i "%~1"=="installer" goto missingPhone
echo Building the Windows tools without the optional embedded APK.
:resources
rc /nologo %RFLAGS% Bridge.rc || goto fail
rc /nologo /d HB_DLL /fo obj\Core.res Bridge.rc || goto fail
cl %CFLAGS% /LD Bridge.cpp obj\Core.res /Fe:HacksoftBridge.Core.dll /link /MANIFEST:EMBED /IMPLIB:obj\Bridge.lib /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf || goto fail
cl %CFLAGS% Launcher.cpp Bridge.res /Fe:HacksoftBridge.exe /link /SUBSYSTEM:WINDOWS /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf || goto fail
if /i "%~1"=="installer" (
    if not defined MAKENSIS set "MAKENSIS=makensis.exe"
    goto installer
)
goto ok
:installer
if not exist "..\Binaries" mkdir "..\Binaries" || goto fail
"%MAKENSIS%" /V2 Setup.nsi || goto fail
goto ok
:missingPhone
echo Set HB_PHONE_APK to the absolute path of the signed Hacksoft Android Bridge 1.0.4 APK.
goto fail
:test
rc /nologo /d HB_LAYOUT_TEST /fo obj\Layout.res Bridge.rc || goto fail
cl %CFLAGS% ..\Tests\Generate.cpp obj\Layout.res /Fe:Generate.exe /link /IMPLIB:obj\Generate.lib /SUBSYSTEM:CONSOLE || goto fail
Generate.exe > obj\test-vectors.txt || goto fail
set "DOTNET=dotnet.exe"
if exist "%ProgramFiles%\dotnet\dotnet.exe" set "DOTNET=%ProgramFiles%\dotnet\dotnet.exe"
if defined DOTNET_ROOT if exist "%DOTNET_ROOT%\dotnet.exe" set "DOTNET=%DOTNET_ROOT%\dotnet.exe"
"%DOTNET%" run --project ..\Tests\Verify.csproj -p:NuGetAudit=false < obj\test-vectors.txt || goto fail
:ok
popd
exit /b 0
:tools
echo Check MSVC x64, Windows SDK, JAVA_HOME and ANDROID_HOME.
:fail
popd
exit /b 1
