"""Compare submission cadence in the same 27 steady native steps."""
import json,statistics
from pathlib import Path
root=Path(__file__).resolve().parents[1]
sources={'baseline56':'game-baseline57','no_extra_hold':'game-pacing57','pipeline57':'game-pipeline-pacing57','final57':'game-aligned-pacing57'}
result={}
for name,folder in sources.items():
    r=json.loads((root/'work'/folder/'result.json').read_text());assert r['passed']
    times=[v for v in r['presentation_times'] if v['loop']==1]
    intervals=[b['frame']-a['frame'] for a,b in zip(times,times[1:])
        if b['tick']>=5 and b['submission']==a['submission']+1]
    assert len(intervals)==27
    result[name]={'steps':27,'vblanks_per_step':statistics.mean(intervals),
        'median':statistics.median(intervals),'min':min(intervals),'max':max(intervals),
        'approx_steps_per_second':59.94/statistics.mean(intervals),
        'hold_frames':r['hold_frames'],'source':f'work/{folder}/result.json'}
result['scope']='Same Saturn core, BIOS and 32-step sequence. Cadence of submitted steps 5..31, excluding CD boot, background rebuild and seed reload. Async submit can precede framebuffer change; next upload waits for prior completion. This is not a physical-console benchmark or proof of 60 Hz.'
result['improvement_factor']=result['baseline56']['vblanks_per_step']/result['final57']['vblanks_per_step']
(root/'analysis/game_performance_57.json').write_text(json.dumps(result,indent=2))
print(json.dumps(result,indent=2))
