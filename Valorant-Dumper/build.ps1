# Auto-detect compiler
$env:VCINSTALLDIR = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC"
$clPath = "$env:VCINSTALLDIR\Tools\MSVC\14.44.35207\bin\Hostx64\x64\cl.exe"

Write-Host "Compiler: $clPath"

# Compile with explicit include paths
& $clPath /O2 /EHsc /I:"C:\Program Files\Cheat Engine\include" /I:"C:\Users\zero\Documents\Default Project\Valorant-Dumper\src" "C:\Users\zero\Documents\Default Project\Valorant-Dumper\src\loader.cpp" "C:\Users\zero\Documents\Default Project\Valorant-Dumper\src\injector.cpp" "C:\Users\zero\Documents\Default Project\Valorant-Dumper\src\scanner.cpp" "C:\Users\zero\Documents\Default Project\Valorant-Dumper\src\vanguard_bypass.cpp"
