@echo off
setlocal
rem Builds build\bin\neko\plugins\AnneWaveHud.dll (x86, l4n 2.50.0 ABI 2). Needs Visual Studio 2022 x86 C++ tools.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_DIR=%%i"
if not defined VS_DIR (
    echo ERROR: Visual Studio x86 C++ build tools not found.
    exit /b 2
)
call "%VS_DIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
if %ERRORLEVEL% neq 0 exit /b 3

pushd "%~dp0"
if not exist build\bin\neko\plugins mkdir build\bin\neko\plugins
if not exist build\obj mkdir build\obj
cl /utf-8 /nologo /std:c++17 /O2 /MT /EHsc /W4 /WX /LD src\AnneWaveHud.cpp /Fo:build\obj\AnneWaveHud.obj /Fe:build\bin\neko\plugins\AnneWaveHud.dll /link /DEF:src\Plugin.def /INCREMENTAL:NO
set "RC=%ERRORLEVEL%"
popd
exit /b %RC%
