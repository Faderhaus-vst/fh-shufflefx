@echo off
rem Installs the Release VST3 into the system VST3 folder (CLAUDE.md 4).
rem Usage: tools\install.bat [build-dir]   (default: build-release)
setlocal
set BUILD=%~1
if "%BUILD%"=="" set BUILD=build-release
set SRC=%~dp0..\%BUILD%\ShuffleFX_artefacts\Release\VST3\FH ShuffleFX.vst3
set DST=%COMMONPROGRAMFILES%\VST3\FH ShuffleFX.vst3

if not exist "%SRC%" (
    echo Not found: %SRC%
    echo Build first:  cmake --build %BUILD% --config Release
    exit /b 1
)

if exist "%DST%" rmdir /s /q "%DST%"
xcopy /e /i /q /y "%SRC%" "%DST%" >nul
if errorlevel 1 (
    echo Copy failed. Run this script from an elevated prompt.
    exit /b 1
)
echo Installed to %DST%
echo In FL Studio: Plugin Manager -> scan, or restart the plugin in the mixer slot.
