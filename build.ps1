# Builds dist/radio-blood.exe and puts the fonts it needs next to it.
# With -Installer, also builds dist/radio-blood-windows-x64-setup.exe. That needs NSIS.
param([switch]$Installer)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if ($Installer) {
        # The NSIS setup does not add makensis to PATH, so look in its default folder too.
        $makensis = Get-Command makensis, "${env:ProgramFiles(x86)}\NSIS\makensis.exe" -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if (-not $makensis) { throw 'NSIS not found. Install it with: winget install NSIS.NSIS' }
    }
    New-Item -ItemType Directory -Force dist | Out-Null
    blood build radio_blood.main -o dist/radio-blood.exe
    if ($LASTEXITCODE -ne 0) { throw "blood build failed with exit code $LASTEXITCODE" }
    & ./packaging/embed-icon.ps1 dist/radio-blood.exe packaging/radio-blood.ico
    Copy-Item assets dist -Recurse -Force
    Copy-Item LICENSE dist -Force
    Copy-Item packaging/licenses dist -Recurse -Force
    Write-Host 'Built dist/radio-blood.exe'
    if ($Installer) {
        & $makensis.Source /V2 packaging/installer.nsi
        if ($LASTEXITCODE -ne 0) { throw "makensis failed with exit code $LASTEXITCODE" }
        Write-Host 'Built dist/radio-blood-windows-x64-setup.exe'
    }
} finally {
    Pop-Location
}
