@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1

set "scope=%~1"
if not defined scope set "scope=engine"
if not "%~2"=="" goto :usage
for %%S in (engine bt dc active legacy) do if "%scope%"=="%%S" goto :build
:usage
echo Usage: build-windows.bat [engine^|bt^|dc^|active^|legacy]
popd
exit /b 2

:build
rem Reuse an existing tool install. Bootstrap still verifies the source archives.
set "bootstrapOptions="
if exist ".tools\python\cmake\data\bin\cmake.exe" if exist ".tools\python\cmake\data\bin\ctest.exe" if exist ".tools\python\clang_format\data\bin\clang-format.exe" set "bootstrapOptions=--skip-python-tools"
py -3 scripts\bootstrap.py %bootstrapOptions%
if errorlevel 1 goto :failed

py -3 scripts\build.py --scope "%scope%"
if errorlevel 1 goto :failed
echo Built %scope% in "%CD%\build\windows-release\Release"
popd
exit /b 0

:failed
set "buildExit=%errorlevel%"
popd
exit /b %buildExit%
