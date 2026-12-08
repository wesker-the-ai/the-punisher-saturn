"""Pin installed MAME's machine definition and audit the user's ZIPs.

No fabricated PAL/firmware files; a failed audit is retained as a failed audit.
"""
from pathlib import Path
import argparse
import json
import subprocess
import xml.etree.ElementTree as ET


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--mame', required=True, type=Path)
    p.add_argument('--rompath', required=True, type=Path)
    p.add_argument('--out', required=True, type=Path)
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    xml = subprocess.run([str(a.mame), '-listxml', 'punisher'], capture_output=True, check=True, timeout=60).stdout
    (a.out / 'punisher.machine.xml').write_bytes(xml)
    tree = ET.fromstring(xml)
    machine = next(m for m in tree.findall('machine') if m.get('name') == 'punisher')
    audit = subprocess.run([str(a.mame), '-rompath', str(a.rompath), '-verifyroms', 'punisher'],
                           capture_output=True, timeout=60)
    log = audit.stdout.decode('utf-8', errors='replace') + audit.stderr.decode('utf-8', errors='replace')
    (a.out / 'audit.txt').write_text(log, encoding='utf-8')
    result = {'mame_build': tree.get('build'), 'machine': machine.get('name'),
              'description': machine.findtext('description'),
              'audit_exit': audit.returncode, 'audit_clean': audit.returncode == 0,
              'devices': [dict(x.attrib) for x in machine.findall('chip')],
              'display': [dict(x.attrib) for x in machine.findall('display')],
              'required_roms': [dict(x.attrib) for x in machine.findall('rom')]}
    (a.out / 'machine_summary.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(result['mame_build'], result['description'], 'AUDIT_CLEAN=', result['audit_clean'])
    print(log)


if __name__ == '__main__':
    main()
