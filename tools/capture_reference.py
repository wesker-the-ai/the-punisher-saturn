"""Run two isolated golden recordings and compare their exact bytes.

MAME and the kit are supplied by the caller; all outputs stay under --out.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import subprocess
import sys


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--mame', required=True, type=Path)
    p.add_argument('--kit', required=True, type=Path)
    p.add_argument('--rompath', required=True, type=Path)
    p.add_argument('--out', required=True, type=Path)
    p.add_argument('--config', required=True, type=Path)
    p.add_argument('--frames', type=int, default=1200)
    p.add_argument('--route', type=Path)
    a = p.parse_args()
    out = a.out.resolve()
    env = dict(os.environ, MAME_EXE=str(a.mame.resolve()), CPS2SAT_ROMPATH=str(a.rompath.resolve()),
               CPS2SAT_WORK=str(out), CPS2SAT_NVRAM_BASELINE='')
    for name in ('reference-a', 'reference-b'):
        cmd = [sys.executable, str(a.kit/'tools/mame_golden_run.py'), '--config', str(a.config),
               '--name', name, '--out-root', str(out), '--last', str(a.frames), '--delta', '--timeout', '120']
        if a.route:
            cmd += ['--route', str(a.route)]
        subprocess.run(cmd, env=env, check=True, timeout=130)
    result = {'frames_requested': a.frames, 'files': {}, 'evidence': 'MAME 0.289 repeatability only'}
    for name in ('golden.bin', 'golden.bin.io.txt', 'golden.bin.obj.txt'):
        left, right = out/'reference-a'/name, out/'reference-b'/name
        result['files'][name] = {'bytes': left.stat().st_size, 'sha256_a': sha(left), 'sha256_b': sha(right),
                                 'identical': left.read_bytes() == right.read_bytes()}
    result['identical'] = all(f['identical'] for f in result['files'].values())
    result['irq_records'] = (out/'reference-a/golden.bin.io.txt').read_text().count('V\n')
    # One matching record can merely be a halted boot: require sustained IRQs.
    result['valid'] = result['identical'] and result['irq_records'] >= a.frames // 2 and result['files']['golden.bin']['bytes'] > 0
    (out/'repeatability.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(result, indent=2))
    if not result['valid']:
        raise SystemExit('reference capture not valid')


if __name__ == '__main__':
    main()
