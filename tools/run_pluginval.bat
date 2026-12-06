@echo off
rem Downloads pluginval (pinned release) into the build folder and validates the VST3.
rem Usage: tools\run_pluginval.bat [build-dir] [strictness]   (defaults: build-release 5)
setlocal
set BUILD=%~1
if "%BUILD%"=="" set BUILD=build-release
set LEVEL=%~2
if "%LEVEL%"=="" set LEVEL=5
set VERSION=v1.0.4
set HERE=%~dp0..
set PLUGIN=%HERE%\%BUILD%\ShuffleFX_artefacts\Release\VST3\FH ShuffleFX.vst3
set TOOLDIR=%HERE%\%BUILD%\pluginval-%VERSION%
set BIN=%TOOLDIR%\pluginval.exe

if not exist "%BIN%" (
    mkdir "%TOOLDIR%" 2>nul
    echo Downloading pluginval %VERSION%
    curl -fsSL "https://github.com/Tracktion/pluginval/releases/download/%VERSION%/pluginval_Windows.zip" -o "%TOOLDIR%\pluginval_Windows.zip" || exit /b 1
    tar -xf "%TOOLDIR%\pluginval_Windows.zip" -C "%TOOLDIR%" || exit /b 1
)

if not exist "%PLUGIN%" (
    echo Not found: %PLUGIN%  (build Release first)
    exit /b 1
)

"%BIN%" --strictness-level %LEVEL% --validate-in-process --timeout-ms 300000 --validate "%PLUGIN%"
