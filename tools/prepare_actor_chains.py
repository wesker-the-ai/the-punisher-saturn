"""Derive four-call references, rejecting intervening game memory/register edits."""
import argparse,json,shutil
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('references',nargs='+',type=Path);a=p.parse_args()
root=Path(__file__).resolve().parent.parent;out=root/'work/player-window-build'
suite=json.loads((out/'cases.json').read_text());cases=[]
for reference in a.references:
 manifest=json.loads((reference/'window.json').read_text());assert manifest.get('actor_calls',0)>0
 folders=sorted(x.parent for x in reference.rglob('states.json'));assert len(folders)==manifest['calls']
 assert len(folders)%4==0
 for n in range(0,len(folders),4):
  block=folders[n:n+4];states=[json.loads((f/'states.json').read_text()) for f in block]
  assert [s['before']['PC'] for s in states]==[0x16db8,0x8fbb0,0x9620a,0x14c2e]
  for i in range(1,4):
   old,new=states[i-1]['after'],states[i]['before'];assert old['FRAME']==new['FRAME']
   for reg in [f'D{x}' for x in range(8)]+[f'A{x}' for x in range(7)]:assert old[reg]==new[reg],(n,i,reg)
   assert old['A7']==new['A7']+4 and old['SR']&31==new['SR']&31
   for suffix in ['ram','video']:
    b0=(block[i-1]/('after.'+suffix)).read_bytes();b1=(block[i]/('before.'+suffix)).read_bytes();sp=new['SP']&65535
    assert all(x==y or (suffix=='ram' and sp<=j<sp+4) for j,(x,y) in enumerate(zip(b0,b1))), (n,i,suffix)
  folder=out/'chain-fixtures'/f'{manifest["group"]}_{n//4:04d}';folder.mkdir(parents=True,exist_ok=True)
  for suffix in ['ram','video']:
   shutil.copyfile(block[0]/('before.'+suffix),folder/('before.'+suffix));shutil.copyfile(block[-1]/('after.'+suffix),folder/('after.'+suffix))
  c={'name':folder.name,'path':str(folder.resolve()),'before':states[0]['before'],'after':states[-1]['after'],'group':manifest['group']+'_chain','index':n//4,'phase':'four_call_chain'}
  cases.append(c)
suite['cases']=cases;suite['scope']='Native 16DB8 -> 8FBB0 -> 9620A -> 14C2E; no memory or register replay inside each four-call chain. Inter-frame external changes remain replayed.'
(out/'chain-cases.json').write_text(json.dumps(suite,indent=2));print('Validated four-call chain fixtures:',len(cases))
