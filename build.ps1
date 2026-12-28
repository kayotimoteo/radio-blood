# Builds dist/radio-blood.exe and puts the fonts it needs next to it.
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force dist | Out-Null
    blood build radio_blood.main -o dist/radio-blood.exe
    if ($LASTEXITCODE -ne 0) { throw "blood build failed with exit code $LASTEXITCODE" }
    & ./packaging/embed-icon.ps1 dist/radio-blood.exe packaging/radio-blood.ico
    Copy-Item assets dist -Recurse -Force
    Copy-Item LICENSE dist -Force
    Write-Host 'Built dist/radio-blood.exe'
} finally {
    Pop-Location
}
