"""Convert physical 16x16 ROM tiles using lamb2k's decoder.

Keys are physical ROM tile numbers, not game codes: PAL mapping stays pending.
Checks every decoded pixel against the inverse Saturn pen mapping.
"""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import sys


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--kit', required=True, type=Path)
    p.add_argument('--gfx', required=True, type=Path)
    p.add_argument('--out', required=True, type=Path)
    a = p.parse_args()
    tools = a.kit / 'tools'
    sys.path.insert(0, str(tools))
    import cps_tiles
    raw = a.gfx.read_bytes()
    if len(raw) != 0x400000:
        raise ValueError('Expected the reconstructed 4 MiB graphics region')
    packed = bytearray()
    visible = []
    for key in range(len(raw) // 128):
        pixels = cps_tiles.pens(raw, key * 128, 16, 16, 8)
        payload, solid = cps_tiles.payload(raw, 0, key, sprite_base=0)
        flat = [v for row in pixels for v in row]
        restored = [((n - 1) & 15) for byte in payload for n in (byte >> 4, byte & 15)]
        if restored != flat:
            raise ValueError(f'Pixel roundtrip failed for physical tile {key:#x}')
        packed.extend(payload)
        if solid:
            visible.append(key)
    a.out.mkdir(parents=True, exist_ok=True)
    (a.out / 'sprites.physical.4bpp.bin').write_bytes(packed)
    report = {'evidence': 'HOST pixel roundtrip; not MAME or Saturn output',
              'tiles': len(raw) // 128, 'pixels_checked': len(raw) * 2,
              'nonblank_tiles': len(visible), 'bytes': len(packed),
              'sha256': hashlib.sha256(packed).hexdigest(),
              'key_space': 'physical ROM; game mapper not applied',
              'palette': 'not supplied; pens only',
              'kit_decoder_sha256': hashlib.sha256((tools / 'cps_tiles.py').read_bytes()).hexdigest()}
    (a.out / 'sprite_conversion.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
