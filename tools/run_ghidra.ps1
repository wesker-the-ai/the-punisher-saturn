param(
    [string]$Ghidra = 'C:\Program Files\Ghidra',
    [string]$Java = 'C:\Program Files\Amazon Corretto\jdk-27.0.1.0.3\bin\java.exe'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$projects = Join-Path $root 'work\ghidra'
$settings = Join-Path $root 'work\ghidra-settings'
$cache = Join-Path $root 'work\ghidra-cache'
$listing = Join-Path $root 'work\disasm'
New-Item -ItemType Directory -Path $projects,$settings,$cache,$listing -Force | Out-Null
$arguments = @(
    '-Xmx1G', '-Djava.system.class.loader=ghidra.GhidraClassLoader',
    "-Dapplication.settingsdir=$settings", "-Dapplication.cachedir=$cache",
    '-cp', (Join-Path $Ghidra 'Ghidra\Framework\Utility\lib\Utility.jar'),
    'ghidra.Ghidra', 'ghidra.app.util.headless.AnalyzeHeadless',
    $projects, 'punisher_world'
)
if (Test-Path -LiteralPath (Join-Path $projects 'punisher_world.gpr')) {
    $arguments += @('-process', 'world.program.bin')
} else {
    $arguments += @('-import', (Join-Path $root 'work\roms\world.program.bin'),
        '-loader', 'BinaryLoader', '-processor', '68000:BE:32:default')
}
$arguments += @('-noanalysis', '-scriptPath', $PSScriptRoot,
    '-postScript', 'PunisherBootstrap.java', $listing,
    '-log', (Join-Path $root 'work\ghidra_latest.log'))
$started = Get-Date
& $Java @arguments
if ($LASTEXITCODE -ne 0) { throw "Ghidra returned $LASTEXITCODE" }
# Ghidra can return 0 after script errors; require both expected outputs.
foreach ($name in @('world.bootstrap.ghidra.txt','world.bootstrap.pseudocode.c')) {
    $file = Get-Item -LiteralPath (Join-Path $listing $name)
    if ($file.Length -eq 0) { throw "Empty output: $name" }
    if ($file.LastWriteTime -lt $started) { throw "Output was not regenerated: $name" }
}
