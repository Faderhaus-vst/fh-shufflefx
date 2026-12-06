@echo off
rem Regenerates the committed golden reference files. Run this deliberately, never from the build.
rem Follow docs\GOLDEN_REGEN.md. A changed golden file means every existing seed may sound different.
rem Usage: tools\regen_golden.bat <hashes^|distributions^|recipes^|all> [build-dir] [config]
setlocal
set WHAT=%~1
if "%WHAT%"=="" goto usage
if "%WHAT%"=="hashes" goto ok
if "%WHAT%"=="distributions" goto ok
if "%WHAT%"=="recipes" goto ok
if "%WHAT%"=="all" goto ok
goto usage

:usage
echo Usage: tools\regen_golden.bat ^<hashes^|distributions^|recipes^|all^> [build-dir] [config]
echo No default on purpose: regenerating a golden file is a decision, not a step.
exit /b 2

:ok
set BUILD=%~2
if "%BUILD%"=="" set BUILD=build-debug
set CONFIG=%~3
if "%CONFIG%"=="" set CONFIG=Release
set HERE=%~dp0..
set GEN=%HERE%\%BUILD%\ShuffleFX_golden_artefacts\%CONFIG%\ShuffleFX_golden.exe

if not exist "%GEN%" (
    echo Not found: %GEN%
    echo Build first:  cmake --build %BUILD% --config %CONFIG% --target ShuffleFX_golden
    exit /b 1
)

pushd "%HERE%"
if "%WHAT%"=="hashes"        "%GEN%" hashes tests/golden/hashes_v1.json
if "%WHAT%"=="distributions" "%GEN%" distributions tests/golden/distributions_v1.json
if "%WHAT%"=="recipes"       "%GEN%" recipes tests/golden/recipes_v1.json
if "%WHAT%"=="all" (
    "%GEN%" hashes tests/golden/hashes_v1.json
    "%GEN%" distributions tests/golden/distributions_v1.json
    "%GEN%" recipes tests/golden/recipes_v1.json
)
git --no-pager diff --stat -- tests/golden
echo.
echo Now read the diff before committing it (docs\GOLDEN_REGEN.md step 5).
popd
