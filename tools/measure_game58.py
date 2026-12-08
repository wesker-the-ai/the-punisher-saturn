"""Compare steady cadence with the already measured 57 baseline."""
import json,statistics
from pathlib import Path
root=Path(__file__).resolve().parents[1]
r=json.loads((root/'work/game-pacing58/result.json').read_text());assert r['passed']
t=[v for v in r['presentation_times'] if v['loop']==1]
intervals=[b['frame']-a['frame'] for a,b in zip(t,t[1:]) if b['tick']>=5 and b['submission']==a['submission']+1]
assert len(intervals)==27
old=json.loads((root/'analysis/game_performance_57.json').read_text())['final57']
result={'passed':True,'steps':27,'vblanks_per_step':statistics.mean(intervals),'approx_steps_per_second':59.94/statistics.mean(intervals),'previous57_steps_per_second':old['approx_steps_per_second'],'scope':'Steady submission cadence in same core at default zero hold, steps 5..31. Excludes boot, initial HUD rebuilds and CD seed reload. Not physical-console timing or native 2P gameplay.'}
(root/'analysis/game_performance_58.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
