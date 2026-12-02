@echo off
setlocal
set "SRC=%~dp0"
set "OUT=%~dp0..\LegionControl.exe"

where g++ >nul 2>&1
if %ERRORLEVEL%==0 (
    set "CXX=g++"
    set "WINDRES=windres"
) else if defined MINGW_BIN (
    set "CXX=%MINGW_BIN%\g++.exe"
    set "WINDRES=%MINGW_BIN%\windres.exe"
) else (
    echo Error: g++ / windres not found in PATH.
    echo Install MinGW-w64 ^(UCRT x86_64^) and add its bin folder to PATH, or set MINGW_BIN.
    exit /b 1
)

"%WINDRES%" "%SRC%resource.rc" -O coff -o "%SRC%resource.o" || exit /b 1
"%CXX%" -std=c++20 -O2 -Wall -Wextra -mwindows -municode ^
    -static -static-libgcc -static-libstdc++ ^
    "%SRC%main.cpp" "%SRC%resource.o" ^
    -o "%OUT%" ^
    -lhid -lsetupapi -lole32 -loleaut32 -lwbemuuid -lcomctl32 -lcomdlg32 -ldwmapi -lgdi32 -luser32 -lkernel32 -luuid ^
    || exit /b 1

echo Built successfully: %OUT%
