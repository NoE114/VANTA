@echo off
cd /d "%~dp0bin"

set "EXE=ValorantCheat.exe"
if not exist "%EXE%" (
    echo [V] Binary not found. Run build.bat first.
    pause
    exit /b
)

echo [V] Launching...
start "%EXE%"
pause