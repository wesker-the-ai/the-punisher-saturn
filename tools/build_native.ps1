param([string]$Toolchain = (Join-Path $env:USERPROFILE 'Documents\Codex\Projects\Konami PS1 to SS\toolchain\gnu-sh'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'work\native-build'
New-Item -ItemType Directory -Path $out -Force | Out-Null
$cc = Join-Path $Toolchain 'bin\sh-elf-gcc.exe'
$env:PATH = (Join-Path $Toolchain 'bin') + ';' + $env:PATH
$flags = @('-m2','-mb','-std=c99','-O2','-Wall','-Wextra','-Werror','-ffreestanding',
    '-I', (Join-Path $Toolchain 'sh-elf\include\yaul'), '-I', (Join-Path $root 'saturn'))
foreach ($name in @('cpsdash_objects','punisher_vdp1','punisher_frame','punisher_cache','punisher_present','punisher_tasks','punisher_coroutine','punisher_task_call','cpsdash_video_ram','punisher_decimal','punisher_inputs','punisher_eeprom')) {
    & $cc @flags '-c' (Join-Path $root "saturn\$name.c") '-o' (Join-Path $out "$name.o")
    if ($LASTEXITCODE -ne 0) { throw "No se ha podido compilar $name" }
}
$objdump = Join-Path $Toolchain 'sh-elf\bin\objdump.exe'
& $cc '-m2' '-mb' '-c' (Join-Path $root 'saturn\punisher_coroutine_switch.S') '-o' (Join-Path $out 'punisher_coroutine_switch.o')
if ($LASTEXITCODE -ne 0) { throw 'No se ha podido ensamblar el cambio de contexto.' }
foreach ($name in @('cpsdash_objects','punisher_vdp1','punisher_frame','punisher_cache','punisher_present','punisher_tasks','punisher_coroutine','punisher_task_call','cpsdash_video_ram','punisher_decimal','punisher_inputs','punisher_eeprom','punisher_coroutine_switch')) {
    $inspection = & $objdump '-h' (Join-Path $out "$name.o")
    if ($LASTEXITCODE -ne 0) { throw "No se ha podido inspeccionar $name" }
    $inspection | Set-Content -LiteralPath (Join-Path $out "$name.sections.txt") -Encoding UTF8
}
Write-Host 'Modulos nativos compilados para SH-2. No es un ejecutable completo.'
