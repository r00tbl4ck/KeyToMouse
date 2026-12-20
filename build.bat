@echo off
rem Builds KeyToMouse with Visual Studio Build Tools (MSVC) and CMake.
rem Usage:  build.bat            (Release build + unit tests)
rem         build.bat debug      (Debug build)
rem Output: dist\KeyToMouse.exe
setlocal EnableExtensions

set "CONFIG=Release"
if /I "%~1"=="debug" set "CONFIG=Debug"
set "ROOT=%~dp0"
set "BUILD=%ROOT%build"

rem --- Locate the MSVC environment if cl.exe is not already available -------
where cl >nul 2>nul
if not errorlevel 1 goto :have_msvc

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" goto :find_vs
echo ERROR: Visual Studio Build Tools not found.
echo Install them from https://visualstudio.microsoft.com/visual-cpp-build-tools/
echo and select the "Desktop development with C++" workload.
exit /b 1

:find_vs
set "VSINSTALL="
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%I"
if defined VSINSTALL goto :init_vs
echo ERROR: no Visual Studio installation with the C++ x64 tools was found.
echo Add the "Desktop development with C++" workload in the Visual Studio Installer.
exit /b 1

:init_vs
call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
where cl >nul 2>nul
if not errorlevel 1 goto :have_msvc
echo ERROR: could not initialise the MSVC environment.
exit /b 1

:have_msvc

where cmake >nul 2>nul
if errorlevel 1 (
    echo ERROR: cmake not found. It is included with the Build Tools C++ workload
    echo ^("C++ CMake tools for Windows"^) or available from https://cmake.org/download/
    exit /b 1
)

rem Ninja ships with the Build Tools; fall back to NMake otherwise.
set "GENERATOR=NMake Makefiles"
where ninja >nul 2>nul
if not errorlevel 1 set "GENERATOR=Ninja"

cmake -S "%ROOT%." -B "%BUILD%" -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=%CONFIG%
if errorlevel 1 exit /b 1
cmake --build "%BUILD%"
if errorlevel 1 exit /b 1

echo.
echo Running unit tests...
"%BUILD%\unit_tests.exe"
if errorlevel 1 (
    echo ERROR: unit tests failed.
    exit /b 1
)

if not exist "%ROOT%dist" mkdir "%ROOT%dist"
copy /Y "%BUILD%\KeyToMouse.exe" "%ROOT%dist\KeyToMouse.exe" >nul
echo.
echo Build succeeded: %ROOT%dist\KeyToMouse.exe
echo Optional end-to-end test (synthesizes real input, keep hands off the keyboard):
echo   "%BUILD%\integration_test.exe" "%ROOT%dist\KeyToMouse.exe"
endlocal
