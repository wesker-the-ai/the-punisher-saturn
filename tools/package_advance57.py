"""Checkpoint sources, verification and the new runnable CD as one update."""
import hashlib,json,zipfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
print('Preparing verified advance 57 checkpoint',flush=True)
assert json.loads((root/'analysis/game_integration_57.json').read_text())['passed']
assert json.loads((root/'analysis/game_pacing_57.json').read_text())['passed']
paths=[root/'README.md',root/'Copy-ToProject.ps1']
for directory in ['analysis','configs','routes','saturn','tools','outputs/game57']:
    paths.extend(p for p in (root/directory).rglob('*') if p.is_file() and '__pycache__' not in p.parts and p.name!='build_identity_57.json')
for relative in ['work/game-build/game.elf','work/game-build/game.map','work/game-build/symbols.json',
    'work/game-build/build.json','work/game-build/seed.json','work/game-build/lifted_runtime.c',
    'work/scheduler-step-build/lifted_local.c','work/scheduler-step-build/dispatch.c',
    'work/scheduler-step-build/cases.json']:
    paths.append(root/relative)
print('Hashing',len(paths),'files',flush=True)
identity={str(p.relative_to(root)).replace('\\','/'):{'bytes':p.stat().st_size,
    'sha256':hashlib.sha256(p.read_bytes()).hexdigest()} for p in sorted(set(paths))}
manifest=root/'analysis/build_identity_57.json';manifest.write_text(json.dumps(identity,indent=2))
paths.append(manifest)
archive=root/'outputs/punisher_57_completo.zip'
staged=root/'outputs/punisher_integracion_57.part'
with staged.open('wb') as output:
    with zipfile.ZipFile(output,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for path in sorted(set(paths)):z.write(path,path.relative_to(root).as_posix())
with zipfile.ZipFile(staged) as z:
    assert z.testzip() is None
    for name,value in identity.items():assert hashlib.sha256(z.read(name)).hexdigest()==value['sha256']
staged.replace(archive)
print(json.dumps({'archive':str(archive),'bytes':archive.stat().st_size,'files':len(set(paths)),
    'sha256':hashlib.sha256(archive.read_bytes()).hexdigest()},indent=2))
