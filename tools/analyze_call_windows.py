"""Describe external writes between measured native-call reference boundaries.
Does not certify native execution; pair this report with differential results.
"""
import argparse,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('references',nargs='+',type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
groups=[]
for root in a.references:
 manifest=json.loads((root/'window.json').read_text());folders=sorted(x.parent for x in root.rglob('states.json'))
 assert len(folders)==manifest['calls'],'Incomplete capture'
 transitions=[];prior=None
 for folder in folders:
  states=json.loads((folder/'states.json').read_text());meta=json.loads((folder/'metadata.json').read_text())
  if prior:
   old,oldstate,oldmeta=prior;changes={};nonstack={}
   sp=states['before']['SP']&65535
   for suffix in ['ram','video']:
    b0=(old/('after.'+suffix)).read_bytes();b1=(folder/('before.'+suffix)).read_bytes()
    diff=[i for i,(x,y) in enumerate(zip(b0,b1)) if x!=y]
    changes[suffix]=len(diff)
    nonstack[suffix]=len([i for i in diff if suffix!='ram' or not sp<=i<sp+4])
   transitions.append({'from':oldmeta['phase'],'to':meta['phase'],'frame_from':oldstate['after']['FRAME'],'frame_to':states['before']['FRAME'],'changed_bytes':changes,'changed_bytes_except_new_return_slot':nonstack})
  prior=(folder,states,meta)
 groups.append({'manifest':manifest,'transitions':transitions})
a.out.write_text(json.dumps({'scope':'MAME reference transitions only; excludes four bytes of newly pushed return address when counting non-stack writes. Other stack writes are still counted.','groups':groups},indent=2))
for g in groups:
 t=[x for x in g['transitions'] if x['to'] in ['service_lists','service_scene','render']]
 print(g['manifest']['group'], 'internal transitions',len(t),'non-return-slot bytes',sum(sum(x['changed_bytes_except_new_return_slot'].values()) for x in t))
