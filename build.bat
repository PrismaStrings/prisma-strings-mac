@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
rem compilador em ingles: com ele em portugues o Ninja nao entende o /showIncludes e nao recompila quando muda um .h
set VSLANG=1033
set "PATH=%PATH%;%LOCALAPPDATA%\Microsoft\WinGet\Packages\Kitware.CMake_Microsoft.Winget.Source_8wekyb3d8bbwe\cmake-4.4.4-windows-x86_64\bin;%LOCALAPPDATA%\Microsoft\WinGet\Packages\Ninja-build.Ninja_Microsoft.Winget.Source_8wekyb3d8bbwe"
cd /d "%~dp0"
if not exist build\build.ninja cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release || exit /b 1
set "EXE=build\PrismaStrings_artefacts\Release\Prisma Strings.exe"

del /q "build\PrismaStrings_artefacts\Release\Prisma Strings.old*.exe" >nul 2>&1

if exist "%EXE%" ren "%EXE%" "Prisma Strings.old%RANDOM%.exe" >nul 2>&1

cmake --build build --config Release || exit /b 1
echo BUILD OK
