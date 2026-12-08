"""One seed, profiled ROM pages and full physical graphics; no frame replay."""
import argparse,hashlib,json,struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--out',type=Path,default=root/'work/game-build',help='Build folder (default: work/game-build)')
out=p.parse_args().out;out.mkdir(parents=True,exist_ok=True)
suite=json.loads((root/'work/scheduler-step-build/cases.json').read_text());seed=suite['cases'][0];before=seed['before']
# cases.json records the absolute path of the machine that captured it.
# Prefer the copy inside this project (work/<capture>/<case>).
recorded=Path(seed['path'].replace('\\','/'));folder=root/'work'/recorded.parts[-2]/recorded.parts[-1]
if not folder.exists():folder=recorded
ram=bytearray((folder/'before.ram').read_bytes());sp=before['SP']&65535;sr=int.from_bytes(ram[sp:sp+2],'big');pc=int.from_bytes(ram[sp+2:sp+6],'big')
values=[before[f'D{i}'] for i in range(8)]+[before[f'A{i}'] for i in range(7)]+[before['SP']+6]+[int(bool(sr&m)) for m in [4,8,1,2,16]]
cpu=struct.pack('>21I',*values);ram[sp:sp+6]=bytes([0xa5])*6
regs=(root/'work/game-objects-reference01/f01291.regs').read_bytes();video=(folder/'before.video').read_bytes();assert video==(root/'work/game-objects-reference01/f01291.video').read_bytes()
head=bytearray(2048);struct.pack_into('>4I',head,0,0x50353653,1,pc,sr)
seed_data=head+cpu+regs+bytes(2048-212)+ram+video
assert len(seed_data)==130*2048
(out/'SEED.BIN').write_bytes(seed_data)
pages=[0,1,2,3,7,8,9,10,11,12,16,17,19,20,21,22,23]
rom=(root/'work/roms/world.program.bin').read_bytes();header=bytearray(2048);struct.pack_into('>2I',header,0,0x50353652,len(pages))
for i,page in enumerate(pages):struct.pack_into('>I',header,8+i*4,page)
(out/'ROM.BIN').write_bytes(header+b''.join(rom[p*65536:(p+1)*65536] for p in pages))
source=(root/'work/scheduler-step-build/lifted_local.c').read_text()
old='static inline u8 *punisher_profile_page(unsigned page){player_pages_used[page]=1;return PAGE[page];}'
new='extern void game_runtime_missing_page(unsigned) __attribute__((noreturn));\nstatic inline u8 *punisher_profile_page(unsigned page){player_pages_used[page]=1;if(!PAGE[page])game_runtime_missing_page(page);return PAGE[page];}'
assert old in source;source=source.replace(old,new).replace('PAGE[(a>>16)&255]','punisher_profile_page((a>>16)&255)')
if not (out/'lifted_runtime.c').exists() or (out/'lifted_runtime.c').read_text()!=source:(out/'lifted_runtime.c').write_text(source)
(out/'seed.json').write_text(json.dumps({'frame':before['FRAME'],'pc':pc,'sr':sr,'pages':pages,'seed_sha256':hashlib.sha256(seed_data).hexdigest(),'scope':'One native normal-play seed, 32 bounded automatic steps; no clean boot, free controls or audio.'},indent=2));print('Prepared seeded boot resources')
