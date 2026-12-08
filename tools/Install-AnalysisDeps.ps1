param([string]$Python = (Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$deps = Join-Path $root 'work\python-deps'
New-Item -ItemType Directory -Path $deps -Force | Out-Null
& $Python -m pip install --disable-pip-version-check --index-url https://pypi.org/simple --target $deps 'capstone==5.0.9'
if ($LASTEXITCODE -ne 0) { throw 'No se ha podido instalar Capstone.' }
@'
import sys
sys.path.insert(0, sys.argv[1])
import capstone
c = capstone.Cs(capstone.CS_ARCH_M68K, capstone.CS_MODE_M68K_000 | capstone.CS_MODE_BIG_ENDIAN)
instructions = list(c.disasm(bytes([0x4e, 0x75]), 0))
assert len(instructions) == 1 and instructions[0].mnemonic == 'rts'
print('Capstone', capstone.__version__, 'verificado')
'@ | & $Python - $deps
if ($LASTEXITCODE -ne 0) { throw 'Capstone no supera la comprobación de funcionamiento.' }
