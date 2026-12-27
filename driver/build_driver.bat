@echo off
setlocal
rem VANTA driver build (vanta.sys). Reproducible one-shot: compile + link.
rem SDK version pinned to what is installed here (10.0.28000.0); adjust if SDK changes.

set "VSINSTALL="
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
    echo [V] VS Build Tools not found.
    pause
    exit /b 1
)
call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul

set "SDKKM=C:\Program Files (x86)\Windows Kits\10\Include\10.0.28000.0\km"
set "SDKSHARED=C:\Program Files (x86)\Windows Kits\10\Include\10.0.28000.0\shared"
set "SDKLIB=C:\Program Files (x86)\Windows Kits\10\Lib\10.0.28000.0\km\x64"

cl /kernel /std:c17 /I "%SDKKM%" /I "%SDKSHARED%" /Fo"build\\" /c driver\vanta_driver.c
if errorlevel 1 (
    echo [V] Compile FAILED
    pause
    exit /b 1
)

link /DRIVER /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /LIBPATH:"%SDKLIB%" /OUT:build\vanta.sys build\vanta_driver.obj ntoskrnl.lib wdm.lib BufferOverflowK.lib
if errorlevel 1 (
    echo [V] Link FAILED
    pause
    exit /b 1
)

echo [V] Driver built: build\vanta.sys
pause