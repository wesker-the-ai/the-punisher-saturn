param(
    [string]$AvP = (Join-Path $env:USERPROFILE 'Documents\Codex\Projects\The Punisher CPSDash to SS\avpsaturn-release-v0.1.2-beta'),
    [string]$Python = (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe')
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$adapter = Join-Path $root 'work\lifter-curated'
$map = Join-Path $root 'work\code-map-curated'
$lift = Join-Path $root 'work\lifted-curated'
$env:PYTHONPATH = Join-Path $root 'work\deps-readable'
$env:PUNISHER_PROGRAM = Join-Path $root 'work\roms\world.program.bin'
$env:LEARN_OUT = $map
$env:PUNISHER_SCAN = '0'
$env:PUNISHER_FOLLOW_POINTERS = '0'
New-Item -ItemType Directory -Path $map -Force | Out-Null
& $Python (Join-Path $PSScriptRoot 'prepare_lifter.py') --avp $AvP --out $adapter
if ($LASTEXITCODE -ne 0) { throw 'No se ha preparado el adaptador.' }
& $Python -u (Join-Path $adapter 'learn_cfg68k.py') build
if ($LASTEXITCODE -ne 0) { throw 'No se ha generado el mapa.' }
& $Python -u (Join-Path $adapter 'lift68k.py') $lift local b98 4db4 6b94
if ($LASTEXITCODE -ne 0) { throw 'No se han traducido las funciones.' }
