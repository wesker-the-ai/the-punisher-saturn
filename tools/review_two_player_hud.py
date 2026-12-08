"""Measure what the current 1P HUD mapping discards in real 2P captures."""
import json,sys
from pathlib import Path
root=Path(__file__).resolve().parents[1]
kit=Path(sys.argv[1]);sys.path.insert(0,str(kit/'tools'))
import cfg,cps_video,cps_tiles,video_check
c=cfg.load(root/'configs/punisher.video-candidate.yaml');gfx=(root/'work/video-start-01/scene/gfx.bin').read_bytes()
samples=[]
for frame in [1200,1500,1800]:
    base=root/'work/hud-two-players58'/f'f{frame:05d}'
    ra,rb=cps_video.regs(base.with_suffix('.regs').read_bytes())
    f=cps_video.Frame(base.with_suffix('.video').read_bytes(),ra,rb,video_check.game_video(c),gfx,cps_tiles.mapper_from(c))
    lost=0;portrait=0
    for y in range(224):
        row=list(f.scroll_line(0,y));gaps=range(224,256) if y>=8 else list(range(128,144))+list(range(240,256))
        for x in gaps:
            if row[x][0]!=15:
                lost+=1
                if 224<=x<232 and 8<=y<32:portrait+=1
    samples.append(dict(frame=frame,opaque_hud_pixels_discarded_by_57=lost,discarded_in_right_portrait_rectangle=portrait))
report={'actual_arcade_two_player_capture':True,'samples':samples,
    'current_layout_supports_two_players':False,
    'method':'Independent CPS scroll1 renderer over captured live 2P RAM/registers. Count non-transparent pixels in gaps dropped by the 57 one-player mapping. Screenshot inspection confirms Punisher and Nick Fury with both HUDs; no synthesized second actor.',
    'scope':'Analysis only. No native 2P runtime, no new Saturn ISO, no claim of a completed replacement HUD.'}
(root/'analysis/hud_two_players_58.json').write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
