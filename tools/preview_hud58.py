"""Host composition and palette feasibility from real 1P and 2P captures."""
import json,sys
from pathlib import Path
from PIL import Image
from hud_layout58 import compact_rows,verify_palettes
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(Path(sys.argv[1])/'tools'))
import cfg,cps_video,cps_tiles,video_check,cps_objects
c=cfg.load(root/'configs/punisher.video-candidate.yaml');gfx=(root/'work/video-start-01/scene/gfx.bin').read_bytes();out=root/'work/hud-compact58';out.mkdir(exist_ok=True)
samples=[('1p',root/'work/game-aligned57/0000')]+[(f'2p-{n}',root/f'work/hud-two-players58/f{n:05d}') for n in [1200,1500,1800]]
results=[]
for name,path in samples:
    video=(path/'video.bin').read_bytes() if path.is_dir() else path.with_suffix('.video').read_bytes()
    regs=(path/'regs.bin').read_bytes() if path.is_dir() else path.with_suffix('.regs').read_bytes()
    a,b=cps_video.regs(regs);f=cps_video.Frame(video,a,b,video_check.game_video(c),gfx,cps_tiles.mapper_from(c));rows=compact_rows(f);mixed=verify_palettes(rows)
    palette=(path/'palette.bin').read_bytes() if path.is_dir() else video[0x14000:0x15800]
    objects=(path/'objects.bin').read_bytes() if path.is_dir() else video[((a[0]<<8)&0x3ffff):((a[0]<<8)&0x3ffff)+2048]
    original=f.enabled;f.enabled=lambda layer:False if layer==0 else original(layer)
    base=cps_video.render(f,objects,cps_objects.geometry(c));rgb=bytearray()
    colors=[]
    for at in range(0,6144,2):
        word=int.from_bytes(palette[at:at+2],'big');light=15+2*(word>>12)
        vals=[(((word>>s)&15)*17*light//45)>>3 for s in [8,4,0]];colors.append(bytes((v<<3)|(v>>2) for v in vals))
    for y in range(224):
        for x in range(352):
            pen,index,group=rows[y][x];rgb.extend(colors[index if pen!=15 else base[y*384+x+16]])
    Image.frombytes('RGB',(352,224),bytes(rgb)).save(out/(name+'.png'))
    results.append(dict(name=name,mixed_palette_cells=mixed))
(out/'result.json').write_text(json.dumps(results,indent=2));print(json.dumps(results,indent=2))
assert not any(r['mixed_palette_cells'] for r in results),'Needs multi-palette cell handling'
