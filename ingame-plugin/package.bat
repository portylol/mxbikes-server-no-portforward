@echo off
setlocal
rem Builds the release zip MXB-Ingame-Plugin-<ver>.zip:
rem   plugins\mxbmanager.dlo           <- goes in  <Steam>\steamapps\common\MX Bikes\plugins
rem   plugins\mxbmanager_data\fonts\   <- fonts for the in-game menu
rem   plugins\mxbmanager_data\README.txt
rem Everything sits under plugins\ so nothing else lands in the game's plugins folder.
rem The MXB Server Manager ships this zip, and installs updates of it from its GitHub releases (checked against SHA256SUMS.txt).
rem "package.bat nobuild" packages a plugin that is already built (e.g. after code signing).
cd /d "%~dp0"
if /i not "%~1"=="nobuild" call "%~dp0build.bat" || exit /b 1
for /f "tokens=2 delims==" %%v in ('findstr /b /c:"set VER=" build.bat') do set VER=%%v
if not exist build\mxbmanager.dlo (echo PACKAGE FAILED: build\mxbmanager.dlo is missing & exit /b 1)
set ROOT=dist\MXB-Ingame-Plugin-%VER%
if exist dist rmdir /s /q dist
mkdir "%ROOT%\plugins\mxbmanager_data"
copy /y build\mxbmanager.dlo "%ROOT%\plugins\" >nul
xcopy /e /i /y /q build\mxbmanager_data "%ROOT%\plugins\mxbmanager_data\" >nul
copy /y README.md "%ROOT%\plugins\mxbmanager_data\README.txt" >nul
copy /y THIRD_PARTY_NOTICES.txt "%ROOT%\plugins\mxbmanager_data\" >nul
if exist ..\LICENSE copy /y ..\LICENSE "%ROOT%\plugins\mxbmanager_data\LICENSE.txt" >nul
powershell -NoProfile -ExecutionPolicy Bypass -File tools\make-zip.ps1 -Source "%ROOT%" -Zip "%CD%\dist\MXB-Ingame-Plugin-%VER%.zip" >nul || (echo PACKAGE FAILED & exit /b 1)
> dist\version.txt echo %VER%
echo Created dist\MXB-Ingame-Plugin-%VER%.zip
