@echo off
setlocal

echo [V] Auto-detecting compiler (vswhere)...

set "VSINSTALL="
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"

if not defined VSINSTALL (
    echo [V] Visual Studio Build Tools not found.
    echo [V] Install with the "Desktop development with C++" workload.
    pause
    exit /b 1
)

call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul

if not exist bin mkdir bin

cl /O2 /std:c++17 /EHsc /Fe:bin\ValorantCheat.exe src\loader.cpp src\injector.cpp src\scanner.cpp src\vanguard_bypass.cpp src\auth.cpp src\esp.cpp user32.lib
if errorlevel 1 (
    echo [V] Build FAILED: ValorantCheat
    pause
    exit /b 1
)

cl /O2 /std:c++17 /EHsc /Fe:bin\VantaRecon.exe src\recon_reader.cpp psapi.lib
if errorlevel 1 (
    echo [V] Build FAILED: VantaRecon
    pause
    exit /b 1
)

echo [V] Build complete: bin\ValorantCheat.exe + bin\VantaRecon.exe
pause