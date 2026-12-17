@echo off
setlocal
:: Stage available Lua decoder DLLs before running Inno Setup.
pushd "%~dp0" || exit /b 1
make -C ..\V2G_Libraries\v2gLib -f lua.mk lua-package LUA_PLATFORM=windows || goto :failed

:: prepare installer readme
set "README_REPO=..\dist\windows\dsV2Gshark_README.txt"
set "README_INSTALLER=dsV2Gshark_README.txt"
findstr /V /B /C:"![" /C:"[![" %README_REPO% > %README_INSTALLER% || goto :failed

iscc.exe InstallerScript.iss || goto :failed
move /Y "%README_INSTALLER%" "%~dp0Output\%README_INSTALLER%" || goto :failed
popd
echo SUCCESS
if not defined CI pause
exit /b 0

:failed
popd
echo Installer build failed!
if not defined CI pause
exit /b 1