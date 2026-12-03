@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1

rem Reuse an existing tool install. Bootstrap still verifies the source archives.
set "bootstrapOptions="
if exist ".tools\python\cmake\data\bin\cmake.exe" if exist ".tools\python\cmake\data\bin\ctest.exe" if exist ".tools\python\clang_format\data\bin\clang-format.exe" set "bootstrapOptions=--skip-python-tools"
py -3 scripts\bootstrap.py %bootstrapOptions%
if errorlevel 1 goto :failed

py -3 scripts\native_env.py -- cmake --preset windows-release -DBUILD_TESTING=OFF
if errorlevel 1 goto :failed

py -3 scripts\native_env.py -- cmake --build --preset windows-release --target world_playtest fabric
if errorlevel 1 goto :failed

echo.
echo World:  "%CD%\build\windows-release\Release\world_playtest.exe"
echo Fabric: "%CD%\build\windows-release\Release\fabric.exe"
popd
exit /b 0

:failed
set "buildExit=%errorlevel%"
popd
exit /b %buildExit%
