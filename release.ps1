<#
    Neue Version veroeffentlichen:

        .\release.ps1 1.0.1 "What is new" "Was ist neu"

    Release-Text zweisprachig, Englisch zuerst: der englische Text, danach eine Zeile "**Deutsch:**"
    und der deutsche Text. Die App zeigt den Teil der eingestellten Sprache (ohne deutschen Teil: Englisch).

    Setzt die Versionsnummer, committet alle Aenderungen, erstellt den Tag v1.0.1 und pusht.
    GitHub Actions baut dann die .exe und veroeffentlicht das Release. Die installierte App
    findet es beim naechsten Start (oder ueber Einstellungen -> Allgemein -> "Jetzt nach Updates suchen").
#>
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string]$Notes = "",
    [string]$NotesDe = ""
)

# Git schreibt Hinweise (z.B. zu Zeilenenden) auf stderr - das sind keine Fehler.
# Erfolg wird deshalb ueber den Exit-Code geprueft.
$ErrorActionPreference = "Continue"
Set-Location $PSScriptRoot

function Invoke-Git
{
    $output = & git @args 2>&1
    $output | ForEach-Object { Write-Host "  $_" }
    if ($LASTEXITCODE -ne 0) { throw "git $($args -join ' ') ist fehlgeschlagen (Exit-Code $LASTEXITCODE)." }
}

if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Version bitte als X.Y.Z angeben, z.B. 1.0.1" }

$current = (Get-Content VERSION -TotalCount 1).Trim()
if ([version]$Version -le [version]$current) { throw "Neue Version ($Version) muss hoeher sein als die aktuelle ($current)." }
if (git tag -l "v$Version") { throw "Tag v$Version gibt es schon." }

[IO.File]::WriteAllText((Join-Path $PSScriptRoot "VERSION"), "$Version`n")

if ([string]::IsNullOrWhiteSpace($Notes)) { $Notes = "Vocal Chain $Version" }
if (-not [string]::IsNullOrWhiteSpace($NotesDe)) { $Notes = "$Notes`n`n**Deutsch:**`n$NotesDe" }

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
Write-Host "v$Version ist gepusht. GitHub baut jetzt das Release (ca. 10 Minuten)."
Write-Host "Fortschritt ansehen:  gh run watch"
