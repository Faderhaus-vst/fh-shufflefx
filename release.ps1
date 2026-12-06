<#
    Neue Version veroeffentlichen:

        .\release.ps1 1.0.2 "Was ist neu"

    Setzt die Versionsnummer in CMakeLists.txt (project(ShuffleFX VERSION ...)), committet alle Aenderungen,
    erstellt den Tag v1.0.2 und pusht. GitHub Actions baut dann VST3 + Standalone, fuehrt die Tests aus
    und veroeffentlicht das Release (FHShuffleFX.vst3.zip, FHShuffleFX-Standalone.zip). Die Faderhaus-App zeigt
    das Update danach an.
#>
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$Notes = ""
)

# Git schreibt Hinweise (z.B. zu Zeilenenden) auf stderr - das sind keine Fehler.
$ErrorActionPreference = "Continue"
Set-Location $PSScriptRoot

function Invoke-Git
{
    $output = & git @args 2>&1
    $output | ForEach-Object { Write-Host "  $_" }
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') ist fehlgeschlagen (Exit-Code $LASTEXITCODE)." }
}

if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Version bitte als X.Y.Z angeben, z.B. 1.0.2" }

$cmakeFile = Join-Path $PSScriptRoot "CMakeLists.txt"
$cmake = [IO.File]::ReadAllText($cmakeFile)
$pattern = '(project\(\s*ShuffleFX\s+VERSION\s+)([0-9]+\.[0-9]+\.[0-9]+)'
$m = [regex]::Match($cmake, $pattern)
if (-not $m.Success) { throw "Keine Versionsnummer in CMakeLists.txt gefunden." }

$current = $m.Groups[2].Value
if ([version]$Version -le [version]$current) { throw "Neue Version ($Version) muss hoeher sein als die aktuelle ($current)." }
if (git tag -l "v$Version") { throw "Tag v$Version gibt es schon." }

[IO.File]::WriteAllText($cmakeFile, [regex]::Replace($cmake, $pattern, "`${1}$Version", 1))

if ([string]::IsNullOrWhiteSpace($Notes)) { $Notes = "FH ShuffleFX $Version" }

try
{
    Invoke-Git add -A
    Invoke-Git commit -m "Version $Version"
    Invoke-Git tag -a "v$Version" -m $Notes
    Invoke-Git push origin HEAD
    Invoke-Git push origin "v$Version"
}
catch
{
    Write-Host ""
    Write-Host "FEHLER: $_" -ForegroundColor Red
    Write-Host "Pruefe mit 'git status' und 'git log', was schon passiert ist."
    exit 1
}

Write-Host ""
Write-Host "v$Version ist gepusht. GitHub baut jetzt das Release."
Write-Host "Fortschritt ansehen:  gh run watch"
