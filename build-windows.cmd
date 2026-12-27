@echo off
rem MSVC x86 release build into build\ (make build-windows). Skips, exit 0, when no Visual Studio with the C++ tools is installed.
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo build-windows: skipped, no Visual Studio installer found
  exit /b 0
)
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
  echo build-windows: skipped, no Visual Studio with the C++ build tools
  exit /b 0
)
rem vcvars32.bat runs vswhere by name.
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
cd build
if not defined PYTHON set "PYTHON=python"
rem Every time, as the docker build does: a build folder from an older configure.py can't be reparsed.
"%PYTHON%" ..\configure.py --enable-optimize --targets=x86 || exit /b 1
ambuild || exit /b 1
