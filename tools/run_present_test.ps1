param(
    [string]$Toolchain = (Join-Path $env:USERPROFILE 'Documents\Codex\Projects\Konami PS1 to SS\toolchain\gnu-sh'),
    [string]$Python = (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
foreach ($name in @('cases.json','payload.bin','palette.expected.bin')) {
    if (-not (Test-Path -LiteralPath (Join-Path $root "work\cache-test\$name"))) {
        throw "Falta work/cache-test/$name. Preparar primero los casos de cache del avance 37."
    }
}
& $Python (Join-Path $PSScriptRoot 'build_cache_test.py') --present --toolchain $Toolchain
if ($LASTEXITCODE -ne 0) { throw 'Fallo al compilar la prueba del presentador.' }
foreach ($name in @('cases.json','payload.bin','palette.expected.bin')) {
    Copy-Item -LiteralPath (Join-Path $root "work\cache-test\$name") -Destination (Join-Path $root "work\present-test\$name") -Force
}
& (Join-Path $PSScriptRoot 'run_differential.ps1') -Present
