@echo off
setlocal

if "%~1"=="" (
    echo Please provide the path to your Wireshark installation
    exit /b 1
)

if not exist "%~1" (
    echo The directory "%~1" does not exist.
    exit /b 1
)

set "WIRESHARK_DIR=%~f1"
set "WIRESHARK_DIR=%WIRESHARK_DIR:\=/%"
pushd "%~dp0" || exit /b 1
make for-wireshark
set "result=%ERRORLEVEL%"
popd
exit /b %result%