"""Rebuild the user's split CPS-Dash sets without modifying the input ZIPs.

Python 3.12; optional Capstone for bounded disassembly. Output is private work.
"""
from pathlib import Path
from zipfile import ZipFile
import argparse
import hashlib
import json
import re
import struct


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_zip(path):
    with ZipFile(path) as archive:
        return {n: archive.read(n) for n in archive.namelist() if not n.endswith('/')}


def swap_words(data):
    assert len(data) % 2 == 0
    out = bytearray(len(data))
    out[::2], out[1::2] = data[1::2], data[::2]
    return out


def rebuild(files, shared, region):
    out = bytearray(0x180000)
    if region == 'japan':
        for i, name in enumerate(('psj23.bin', 'psj22.bin')):
            assert len(files[name]) == 0x80000
            out[i*0x80000:(i+1)*0x80000] = swap_words(files[name])
    else:
        prefix = {'world': 'pse_', 'usa': 'psu', 'hispanic': 'psh_'}[region]
        for bank, pair in enumerate(((26, 30), (27, 31), (24, 28), (25, 29))):
            for lane, number in enumerate(pair):
                names = [n for n in files if re.match(re.escape(prefix + str(number)) + r'[._]', n)]
                if len(names) != 1:
                    raise ValueError(f'{region}: ambiguous or missing ROM {number}: {names}')
                data = files[names[0]]
                assert len(data) == 0x20000
                out[bank*0x40000+lane:(bank+1)*0x40000:2] = data
    assert len(shared['ps_21.6f']) == 0x80000
    out[0x100000:] = swap_words(shared['ps_21.6f'])
    assert len(out) == 0x180000
    return bytes(out)


def graphics(shared):
    out = bytearray(0x400000)
    for base, names in ((0, ('ps-1m.3a', 'ps-3m.5a', 'ps-2m.4a', 'ps-4m.6a')),
                        (0x200000, ('ps-5m.7a', 'ps-7m.9a', 'ps-6m.8a', 'ps-8m.10a'))):
        for lane, name in enumerate(names):
            data = shared[name]
            assert len(data) == 0x80000
            out[base+lane*2:base+0x200000:8] = data[::2]
            out[base+lane*2+1:base+0x200000:8] = data[1::2]
            assert out[base+lane*2:base+0x200000:8] == data[::2]
    return bytes(out)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--inputs', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    shared = read_zip(args.inputs / 'punisher.zip')
    report = {'evidence': 'STATIC: reconstructed bytes, no MAME execution', 'regions': {}, 'inputs': {}}
    images = {}
    for region, filename in (('world', 'punisher.zip'), ('usa', 'punishru.zip'),
                             ('hispanic', 'punisherh.zip'), ('japan', 'punishrj.zip')):
        files = read_zip(args.inputs / filename)
        report['inputs'][filename] = {n: {'bytes': len(b), 'sha1': hashlib.sha1(b).hexdigest()} for n, b in files.items()}
        data = rebuild(files, shared, region)
        images[region] = data
        (args.out / f'{region}.program.bin').write_bytes(data)
        vectors = struct.unpack_from('>64I', data)
        report['regions'][region] = {'bytes': len(data), 'sha256': digest(data),
            'sp': f'0x{vectors[0]:06x}', 'reset': f'0x{vectors[1]:06x}', 'irq2': f'0x{vectors[26]:06x}'}
        # Candidates only: game text may use a custom encoding or image tiles.
        strings = [f'{m.start():06x}: {m.group().decode("ascii")}' for m in re.finditer(rb'[\x20-\x7e]{8,}', data)]
        (args.out / f'{region}.ascii_candidates.txt').write_text('\n'.join(strings), encoding='utf-8')
    gfx = graphics(shared)
    (args.out / 'graphics.planar.bin').write_bytes(gfx)
    samples = b''.join(shared[n] for n in ('ps-q1.1k', 'ps-q2.2k', 'ps-q3.3k', 'ps-q4.4k'))
    (args.out / 'qsound.samples.bin').write_bytes(samples)
    report['graphics'] = {'bytes': len(gfx), 'sha256': digest(gfx)}
    report['qsound_samples'] = {'bytes': len(samples), 'sha256': digest(samples)}
    for region, data in images.items():
        base = images['world']
        pages = [i for i in range(0, len(data), 0x100) if data[i:i+0x100] != base[i:i+0x100]]
        report['regions'][region].update(different_bytes_from_world=sum(a != b for a, b in zip(base, data)),
            different_256byte_pages=len(pages), shared_tail_512KiB=data[0x100000:] == base[0x100000:])
    try:
        import capstone
        if not hasattr(capstone, 'Cs'):
            raise ImportError('Capstone package incomplete or unreadable')
    except ImportError:
        report['disassembly'] = 'not generated: Capstone not installed'
    else:
        md = capstone.Cs(capstone.CS_ARCH_M68K, capstone.CS_MODE_M68K_000 | capstone.CS_MODE_BIG_ENDIAN)
        lines = []
        for start, end in ((0x578, 0x750), (0xaa6, 0xc00)):
            lines.append(f'\nBOUND {start:06x}..{end:06x}; linear decode, not recovered function boundaries')
            lines.extend(f'{i.address:06x}: {i.bytes.hex():22} {i.mnemonic} {i.op_str}'
                         for i in md.disasm(images['world'][start:end], start))
        (args.out / 'world.boot_irq.disasm.txt').write_text('\n'.join(lines), encoding='utf-8')
        report['disassembly'] = f'Capstone {capstone.__version__}; bounded static decode'
    (args.out / 'rom_audit.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps({k: v for k, v in report.items() if k != 'inputs'}, indent=2))


if __name__ == '__main__':
    main()
