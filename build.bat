@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" set "VSWHERE=%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"

if not exist "%VSWHERE%" (
    echo [!] vswhere bulunamadi. Visual Studio Installer kurulu degil.
    pause & exit /b 1
)

set "VSPATH="
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"

if not defined VSPATH (
    echo [!] MSVC toolset bulunamadi. "Desktop development with C++" bilesenini kur.
    pause & exit /b 1
)

echo [*] Visual Studio: !VSPATH!
call "!VSPATH!\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 ( echo [!] vcvars64 basarisiz. & pause & exit /b 1 )

echo [*] Release x64 derleniyor...
msbuild "hack-coding2.vcxproj" /m /p:Configuration=Release /p:Platform=x64 /v:minimal /nologo
if errorlevel 1 ( echo [!] DERLEME BASARISIZ. & pause & exit /b 1 )

set "OUT=build\x64\Release"
echo [*] Tamam: %OUT%\hack-coding2.exe
if exist "build_offsets.json" copy /y "build_offsets.json" "%OUT%\" >nul

pause