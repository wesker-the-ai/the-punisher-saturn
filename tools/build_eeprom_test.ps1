param([string]$Toolchain = (Join-Path $env:USERPROFILE 'Documents\Codex\Projects\Konami PS1 to SS\toolchain\gnu-sh'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root 'work\eeprom-test'
New-Item -ItemType Directory -Path $out -Force | Out-Null
$env:PATH = (Join-Path $Toolchain 'bin') + ';' + $env:PATH
$cc = Join-Path $Toolchain 'bin\sh-elf-gcc.exe'
foreach ($name in @('punisher_eeprom','eeprom_test')) {
    $folder = if ($name -eq 'eeprom_test') { 'tools' } else { 'saturn' }
    & $cc '-m2' '-mb' '-O2' '-Wall' '-Wextra' '-Werror' '-ffreestanding' '-fno-builtin' '-I' (Join-Path $root 'saturn') '-c' (Join-Path $root "$folder\$name.c") '-o' (Join-Path $out "$name.o")
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $name" }
}
'ENTRY(_eeprom_test) SECTIONS { . = 0x06004000; .text : { *(.text*) *(.rodata*) } .data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } _test_bss_end = .; }' | Set-Content (Join-Path $out 'test.ld') -Encoding ascii
& $cc '-m2' '-mb' '-nostdlib' '-T' (Join-Path $out 'test.ld') (Join-Path $out 'punisher_eeprom.o') (Join-Path $out 'eeprom_test.o') '-lgcc' '-o' (Join-Path $out 'test.elf')
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& (Join-Path $Toolchain 'bin\sh-elf-objcopy.exe') '-O' 'binary' (Join-Path $out 'test.elf') (Join-Path $out 'test.bin')
if ($LASTEXITCODE -ne 0) { throw 'Binary conversion failed' }
$symbols = @{}
& (Join-Path $Toolchain 'sh-elf\bin\nm.exe') '-n' (Join-Path $out 'test.elf') | ForEach-Object {
    if ($_ -match '^([0-9a-fA-F]+)\s+\S\s+(\S+)$') { $symbols[$Matches[2]] = [Convert]::ToInt64($Matches[1],16) }
}
if ($LASTEXITCODE -ne 0) { throw 'Symbol extraction failed' }
$symbols | ConvertTo-Json | Set-Content (Join-Path $out 'symbols.json') -Encoding ascii
