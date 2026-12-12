@echo off
rem Builds the release ("package.bat nobuild" packages exes that are already built, e.g. after code signing):
rem   dist\MXB-Server-Manager-<ver>.zip
rem     Setup.exe                     <- people double-click this (after extracting the zip)
rem     README.txt, LICENSE.txt, THIRD_PARTY_NOTICES.txt
rem     Setup files\manager\...       <- what gets installed: the program, its web panel and Microsoft's WebView2 files
rem   dist\MXB-Ingame-Plugin-<plugin ver>.zip  <- the in-game plugin on its own (players, and the manager's plugin updates)
rem   dist\SHA256SUMS.txt             <- checksums of both zips; Update now and plugin updates refuse a download that doesn't match
rem Only programs and their documents go in the zip: the source code is on GitHub, not in the download.
rem Personal data (config.json, players.json, members.json, stats.json, logs, backups) is never included.
cd /d "%~dp0"
if /i not "%~1"=="nobuild" call "%~dp0build.bat" || exit /b 1
set VER=1.4.0
set OUT=dist
set ROOT=%OUT%\MXB-Server-Manager-%VER%
set M=%ROOT%\Setup files\manager
if exist "%OUT%" rmdir /s /q "%OUT%"
mkdir "%M%\www" "%M%\plugin"
copy /y setup\Setup.exe "%ROOT%\" >nul
copy /y README.md "%ROOT%\README.txt" >nul
copy /y LICENSE "%ROOT%\LICENSE.txt" >nul
copy /y THIRD_PARTY_NOTICES.txt "%ROOT%\" >nul
copy /y MxbManager.exe "%M%\" >nul
copy /y lib\Microsoft.Web.WebView2.Core.dll "%M%\" >nul
copy /y lib\Microsoft.Web.WebView2.WinForms.dll "%M%\" >nul
copy /y lib\WebView2Loader.dll "%M%\" >nul
copy /y lib\WebView2-LICENSE.txt "%M%\" >nul
copy /y README.md "%M%\" >nul
copy /y LICENSE "%M%\LICENSE.txt" >nul
copy /y THIRD_PARTY_NOTICES.txt "%M%\" >nul
if exist app.ico copy /y app.ico "%M%\" >nul
copy /y www\*.* "%M%\www\" >nul
rem the in-game plugin (built from ingame-plugin\): the setup wizard and the manager install this copy
call ingame-plugin\package.bat nobuild || (echo PACKAGE FAILED: in-game plugin & exit /b 1)
cd /d "%~dp0"
if not exist plugin mkdir plugin
set /p PVER=<ingame-plugin\dist\version.txt
copy /y "ingame-plugin\dist\MXB-Ingame-Plugin-%PVER%.zip" plugin\MXB-Ingame-Plugin.zip >nul
> plugin\version.txt echo %PVER%
copy /y plugin\MXB-Ingame-Plugin.zip "%M%\plugin\" >nul
copy /y plugin\version.txt "%M%\plugin\" >nul
copy /y plugin\MXB-Ingame-Plugin.zip "%OUT%\MXB-Ingame-Plugin-%PVER%.zip" >nul
powershell -NoProfile -ExecutionPolicy Bypass -File setup\make-zip.ps1 -Source "%ROOT%" -Zip "%CD%\%OUT%\MXB-Server-Manager-%VER%.zip" >nul
if errorlevel 1 (echo PACKAGE FAILED & exit /b 1)
powershell -NoProfile -Command "$s=''; foreach($f in Get-ChildItem '%OUT%\*.zip'){ $s += (Get-FileHash -Algorithm SHA256 $f.FullName).Hash.ToLower() + '  ' + $f.Name + [char]10 }; [IO.File]::WriteAllText('%CD%\%OUT%\SHA256SUMS.txt', $s)"
if errorlevel 1 (echo PACKAGE FAILED: checksums & exit /b 1)
echo Created %OUT%\MXB-Server-Manager-%VER%.zip, %OUT%\MXB-Ingame-Plugin-%PVER%.zip and %OUT%\SHA256SUMS.txt
