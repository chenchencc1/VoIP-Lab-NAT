@echo off
setlocal
cd /d "%~dp0"
where msbuild >nul 2>&1 || (echo Open Developer Command Prompt for VS 2019 first. & exit /b 1)
if exist "VoipLab-Enhanced.exe" del /q "VoipLab-Enhanced.exe"
if exist "VoipLab-Enhanced.exe" (echo Close the running program first. & exit /b 1)
msbuild pjproject-2.15.1\pjproject-vs14.sln /t:pjsua /m /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v142 /p:BuildToolset=v142 /p:WindowsTargetPlatformVersion=10.0
if errorlevel 1 exit /b 1
set "built=pjproject-2.15.1\pjsip-apps\bin\pjsua-x86_64-x64-vc14-Release.exe"
if not exist "%built%" (
    echo Build finished but expected output was not found. Check pjsip-apps\bin.
    exit /b 1
)
copy /y "%built%" "VoipLab-Enhanced.exe" >nul
if errorlevel 1 exit /b 1
msbuild pjproject-2.15.1\pjproject-vs14.sln /t:pjsua /m /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v142 /p:BuildToolset=v142 /p:WindowsTargetPlatformVersion=10.0 /p:LabProbe=1
if errorlevel 1 exit /b 1
copy /y "%built%" "probe.exe" >nul
if errorlevel 1 exit /b 1
echo Success: %CD%\VoipLab-Enhanced.exe
