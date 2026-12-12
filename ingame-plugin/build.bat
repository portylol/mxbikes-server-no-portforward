@echo off
rem Builds the MXB In-game Plugin (modern menu drawn with Dear ImGui, third_party\imgui, MIT licence):
rem   build\mxbmanager.dlo             the MX Bikes plugin (C++, x64, static runtime: nothing else to install)
rem   build\mxbmanager_data\fonts\     fonts for the in-game menu
rem Everything is in game (the MXB menu): there is no separate settings window any more.
rem Needs Visual Studio 2019/2022 with "Desktop development with C++".
setlocal
cd /d "%~dp0"
set VER=1.4.0
set VNUM=1,4,0,0
set VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSDIR=%%i
if not defined VSDIR (echo Visual Studio with C++ tools not found & exit /b 1)
rem vcvars64.bat looks for vswhere.exe on PATH
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if exist build rmdir /s /q build
mkdir build\obj build\mxbmanager_data
rc /nologo /dPLUGIN_VNUM=%VNUM% /dPLUGIN_VSTR=\"%VER%\" /fo build\obj\plugin.res src\plugin.rc || (echo BUILD FAILED: resources & exit /b 1)
set IMGUI=third_party\imgui
cl /nologo /std:c++17 /O2 /MT /EHsc /W3 /c /I%IMGUI% /Fobuild\obj\ %IMGUI%\imgui.cpp %IMGUI%\imgui_draw.cpp %IMGUI%\imgui_tables.cpp %IMGUI%\imgui_widgets.cpp %IMGUI%\backends\imgui_impl_opengl2.cpp || (echo BUILD FAILED: Dear ImGui & exit /b 1)
cl /nologo /std:c++17 /O2 /MT /EHsc /W3 /LD /I%IMGUI% /DPLUGIN_VERSION=\"%VER%\" /Fobuild\obj\ src\plugin.cpp build\obj\imgui*.obj build\obj\plugin.res /link /OUT:build\mxbmanager.dlo /IMPLIB:build\obj\mxbmanager.lib user32.lib gdi32.lib opengl32.lib shell32.lib ole32.lib ws2_32.lib bcrypt.lib || (echo BUILD FAILED: mxbmanager.dlo & exit /b 1)
rem fonts for the in-game menu (Inter, SIL Open Font License: see fonts\OFL.txt)
mkdir build\mxbmanager_data\fonts
copy /y assets\fonts\*.* build\mxbmanager_data\fonts\ >nul
del /q build\mxbmanager.exp 2>nul
echo Built build\mxbmanager.dlo and build\mxbmanager_data (version %VER%)
