@echo off
rem Builds out\EmergencyMenu.dll and runs the tests. Needs Visual Studio 2022 Build Tools (C++). "build.cmd dll" builds the mod only.
setlocal
for /f "delims=" %%i in ('"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath') do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0
if not exist out\t mkdir out\t
set F=/nologo /std:c++17 /O2 /MT /EHa /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isdk
set L=user32.lib gdi32.lib d2d1.lib dwrite.lib
cl %F% /LD /Fo:out\ /Fe:out\EmergencyMenu.dll src\game.cpp src\parts.cpp src\menu.cpp src\draw.cpp %L% || exit /b 1
if "%1"=="dll" exit /b 0
if exist tests\test.cpp cl %F% /DES_TEST /Fo:out\t\ /Fe:out\test.exe tests\test.cpp src\parts.cpp src\menu.cpp src\draw.cpp %L% || exit /b 1
if not exist out\smoke mkdir out\smoke
cl %F% /LD /Fo:out\smoke\ /Fe:out\smoke\shvi_core.dll tests\smoke_core.cpp || exit /b 1
cl %F% /Fo:out\smoke\ /Fe:out\smoke\smoke.exe tests\smoke.cpp user32.lib || exit /b 1
copy /y out\EmergencyMenu.dll out\smoke >nul
