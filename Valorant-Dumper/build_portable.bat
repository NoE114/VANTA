@echo off
cd /d "%~dp0build"

echo [V] Using bundled MinGW (portable)...
set "CXX=C:\Program Files (x86)\MinGW-w64\mingw64\bin\g++.exe"
set "CFLAGS=-m32 -static -O2"
set "LDFLAGS=-m32 -static"

if not exist "%CXX%" (
    echo [V] Bundled MinGW not found.
    echo [V] Download: https://www.mingw-w64.org/
    pause
    exit /b
)

echo [V] Building...
"C:\Program Files (x86)\MinGW-w64\mingw64\bin\g++.exe" %CFLAGS% -c ..\src\loader.cpp
"C:\Program Files (x86)\MinGW-w64\mingw64\bin\g++.exe" %CFLAGS% -c ..\src\injector.cpp
"C:\Program Files (x86)\MinGW-w64\mingw64\bin\g++.exe" %CFLAGS% -c ..\src\scanner.cpp
"C:\Program Files (x86)\MinGW-w64\mingw64\bin\g++.exe" %CFLAGS% -c ..\src\vanguard_bypass.cpp
link %LDFLAGS% loader.obj injector.obj scanner.obj vanguard_bypass.obj -o ..\bin\ValorantCheat.exe

echo [V] Build complete.
cd ..
if not exist "bin" mkdir bin
pause