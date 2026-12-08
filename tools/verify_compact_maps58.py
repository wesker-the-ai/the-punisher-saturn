"""Decode native 2P PND/atlas output against independent CPS pixel mapping."""
import json,struct,sys
from pathlib import Path
from hud_layout58 import compact_rows,uncovered_unscaled_pixels
root=Path(__file__).resolve().parents[1];sys.path.insert(0,str(Path(sys.argv[1])/'tools'))
import cfg,cps_video,cps_tiles,video_check
out=root/'work/maps-compact58';behavior=json.loads((out/'behavior.json').read_text());assert behavior['passed']
layout=struct.unpack('>6I',(out/'layout.bin').read_bytes());c=cfg.load(root/'configs/punisher.video-candidate.yaml');gfx=(root/'work/video-start-01/scene/gfx.bin').read_bytes();samples=[]
for sample in behavior['frames']:
    n=sample['frame'];base=root/f'work/hud-two-players58/f{n:05d}';a,b=cps_video.regs(base.with_suffix('.regs').read_bytes());f=cps_video.Frame(base.with_suffix('.video').read_bytes(),a,b,video_check.game_video(c),gfx,cps_tiles.mapper_from(c));hud=compact_rows(f)
    assert not uncovered_unscaled_pixels(f),'Unscaled HUD content lost'
    plan=(out/f'f{n}.plan').read_bytes();atlas=(out/f'f{n}.pixels').read_bytes();assert struct.unpack_from('>2I',plan)==(1,0)
    names=struct.unpack_from('>16384I',plan,layout[1]);lines=struct.unpack_from('>224I',plan,layout[2]);sx=struct.unpack_from('>4I',plan,layout[3]);sy=struct.unpack_from('>4I',plan,layout[4])
    def pixel(layer,x,y):
        tx=(x+((lines[y] if layer==1 else sx[layer])>>16))&511;ty=(y+(sy[layer]>>16))&511;name=names[layer*4096+(ty//8)*64+tx//8];slot=(name&32767)-sample['char_base']//32
        assert 0<=slot<sample['cached_cells'];px=tx&7;py=ty&7
        if name&0x40000000:px=7-px
        if name&0x80000000:py=7-py
        v=atlas[slot*32+py*4+px//2];pen=v&15 if px&1 else v>>4
        return pen,512+((name>>16)&127)*16+((pen+15)&15)
    for y in range(224):
        for layer in range(3):
            expected=hud[y] if layer==0 else list(f.scroll_line(layer,y))[16:368]
            for x,(pen,index,group) in enumerate(expected):
                actual,color=pixel(layer,x,y);assert bool(actual)==(pen!=15) and (not actual or color==index),(n,layer,x,y,actual,color,pen,index)
                if layer==2:
                    actual,color=pixel(3,x,y);mask=b[video_check.game_video(c)['priority'][group]//2];opaque=pen!=15 and bool(mask>>pen&1)
                    assert bool(actual)==opaque and (not actual or color==index),(n,'front',x,y)
    samples.append(sample);print('Matched actual native 2P compact maps',n,flush=True)
positions=[(x*143+59)//119 for x in range(120)];errors=[]
for filled in range(145):
    actual=sum(x<filled for x in positions);wanted=filled*120/144;errors.append(abs(actual-wanted))
assert max(errors)<=1 and positions[0]==0 and positions[-1]==143
result={'passed':True,'two_player_snapshots':3,'native_layer_pixels_compared':3*352*224*4,'health_fill_cases':145,'max_fill_error_output_pixels':max(errors),'samples':samples,'scope':'Compiled SH-2 generation of all four PND planes and atlas checked against independent planar CPS source and compact HUD mapping. Real 2P source captures, not native 2P gameplay or physical GPU.'}
(root/'analysis/hud_native_2p_58.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
