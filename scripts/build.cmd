@echo off
setlocal
if not "%~1"=="" if /i not "%~1"=="Release" (
  echo Usage: build.cmd Release [Qt MSVC x64 directory]
  exit /b 2
)
set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\Release"
if not "%~2"=="" set "QTDIR=%~2"
if not defined QTDIR set "QTDIR=C:\Qt\6.8.3\msvc2022_64"
if not exist "%QTDIR%\bin\windeployqt.exe" (
  echo Qt tools not found in "%QTDIR%". Set QTDIR or pass the Qt directory.
  exit /b 1
)
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSPATH="
for /f "usebackq delims=" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH (
  echo Install Visual Studio Build Tools with Desktop development with C++.
  exit /b 1
)
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=%QTDIR%\bin;%PATH%"
for /f "tokens=2 delims=:" %%i in ('chcp') do set "CP=%%i"
chcp 65001 >nul
call :compile
set "RESULT=%errorlevel%"
if defined CP chcp %CP% >nul
exit /b %RESULT%

:compile
cmake -S "%ROOT%" -B "%OUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=%QTDIR%" || exit /b 1
cmake --build "%OUT%" || exit /b 1
windeployqt --release --no-translations --no-compiler-runtime --qmldir "%ROOT%\qml" "%OUT%\ZapretGUI.exe" || exit /b 1
echo Ready: %OUT%\ZapretGUI.exe
