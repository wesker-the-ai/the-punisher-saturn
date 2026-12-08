"""Capture consecutive real calls in one running MAME session.
IRQs are masked only inside each measured call and restored on its return.
The rest of the arcade runs normally between calls with an input-only route.
"""
import argparse,hashlib,json,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path);p.add_argument('--out',required=True,type=Path);p.add_argument('--route',required=True,type=Path);p.add_argument('--start-frame',type=int,default=960);p.add_argument('--calls',type=int,default=96);p.add_argument('--name',default='walk');p.add_argument('--render',action='store_true');p.add_argument('--services',action='store_true',help='Capture player, 8FBB0, 9620A and renderer in order');p.add_argument('--updates',action='store_true',help='Capture full 16DB8 update and following services/render');p.add_argument('--frame',action='store_true',help='Capture active task-state 7CF8 through logical return 7B64');p.add_argument('--irq-body',action='store_true',help='Capture IRQ body AAE through checkpoint B92');p.add_argument('--trace-gaps',action='store_true',help='Also trace other arcade work between measured calls');p.add_argument('--aux-tasks',action='store_true',help='Capture active auxiliary task slices');p.add_argument('--aux-cycle',action='store_true',help='Capture scheduler dispatch 924 through task wait handler checkpoint 94A');p.add_argument('--task-round',action='store_true',help='Capture full first scan 888 -> 8CE after IRQ');p.add_argument('--scheduler-step',action='store_true',help='Capture kernel IRQ through first completed task round');a=p.parse_args()
bus_capture=a.irq_body or a.aux_tasks or a.aux_cycle or a.task_round or a.scheduler_step
if sum([a.render,a.services,a.updates,a.frame,a.irq_body,a.aux_tasks,a.aux_cycle,a.task_round,a.scheduler_step])>1:p.error('Choose a single capture mode')
assert 1<=a.calls<=512
out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
if (out/'debug.log').exists():raise SystemExit('Fresh capture directory required')
names=[f'D{i}' for i in range(8)]+[f'A{i}' for i in range(7)]+['SP','USP','SR','CURPC','FRAME','ORIG_SR']
expr=names[:];expr[-2:]=['temp9','temp8'];fmt=','.join(['%08X']*len(names));commands=[];folders=[]
phases=[(0x17216,0x16dd2,'player'),(0x14c2e,0x7d66,'render')] if a.render else [(0x17216,0x16dd2,'player')]
if a.services:phases=[(0x17216,0x16dd2,'player'),(0x8fbb0,0x7d5a,'service_lists'),(0x9620a,0x7d60,'service_scene'),(0x14c2e,0x7d66,'render')]
if a.updates:phases=[(0x16db8,0x7d54,'actors'),(0x8fbb0,0x7d5a,'service_lists'),(0x9620a,0x7d60,'service_scene'),(0x14c2e,0x7d66,'render')]
if a.frame:phases=[(0x7cf8,0x7b64,'task_frame')]
if a.irq_body:phases=[(0xaae,0xb92,'irq_body')]
aux_slots=[2,5,8,12,13,14,15]
if a.aux_tasks:phases=[(0xa802,0xa7f8,'task2'),(0x9bdb4,0x9bdae,'task5'),(0x4a82,0x4a7a,'task8'),(0xaed90,0xaed8a,'task12'),(0x9cad0,0x9caca,'task13'),(0xada70,0xada6c,'task14'),(0x9ca4c,0x9ca46,'task15')]
if a.aux_cycle:
 aux_slots=[2,4,5,8,12,13,14,15]
 phases=[(0x924,0x94a,'cycle'+str(slot)) for slot in aux_slots]
if a.task_round:phases=[(0x888,0x8ce,'task_round')]
if a.scheduler_step:phases=[(0xaa6,0x8ce,'scheduler_step')]
count=a.calls*len(phases)
for i in range(count):
 entry,exit,phase=phases[i%len(phases)]
 folder=out/f'{a.name}_{i:04d}_{phase}';folder.mkdir();folders.append(folder)
 for side,pc in [('before',entry),('after',exit)]:
  before=side=='before';bp=2*i+(1 if before else 2)
  condition=(f'(sr&2000)!=0 && temp9>={a.start_frame:x} && w@ff5ace==8' if a.irq_body else f'(sr&2000)==0 && d@usp=={exit:x} && temp9>={a.start_frame:x} && w@ff5ace==8') if before else '1'
  if before and a.aux_tasks:condition=f'(sr&2000)==0 && d@ff5004=={0xffff4e00+aux_slots[i%len(aux_slots)]*32:x} && temp9>={a.start_frame:x} && w@ff5ace==8'
  if before and a.aux_cycle:condition=f'(sr&2000)!=0 && a0=={0xffff4e00+aux_slots[i%len(aux_slots)]*32:x} && temp9>={a.start_frame:x} && w@ff5ace==8'
  if before and a.task_round:condition=f'(sr&2000)!=0 && temp9>={a.start_frame:x} && w@ff5ace==8 && b@ff5008!=0 && w@ff4e80==4'
  if before and a.scheduler_step:condition=f'(sr&2000)!=0 && w@sp==2000 && (d@(sp+2)==8c6 || d@(sp+2)==8ca || d@(sp+2)==8ce) && sp+6==d@ff5000+a && temp9>={a.start_frame:x} && w@ff5ace==8'
  if not before and a.scheduler_step:condition='temp1==1'
  action=('trace off,0;' if a.trace_gaps else '')+'do temp8=SR;do SR=SR|700;' if before else 'trace off,0;'
  if (a.aux_cycle or a.task_round or a.scheduler_step) and before:action=action.replace('do SR=SR|700;','')
  if a.scheduler_step and before:action+='do temp1=0;'
  if bus_capture:action+=f'do temp7={i+1:x};' if before else 'do temp7=0;'
  if before:action+=f'trace "{(folder/"trace.log").as_posix()}",0,noloop;'
  action+=f'save "{(folder/(side+".ram")).as_posix()}",ff0000,10000;save "{(folder/(side+".video")).as_posix()}",900000,30000;'
  action+=f'printf "PLAYER_{side.upper()}_{i:04d},{fmt}\\n",'+','.join(expr)+f';bpdisable 0x{bp:x};'
  if before:action+=f'bpenable 0x{bp+1:x};go'
  else:
   if not (a.aux_cycle or a.task_round or a.scheduler_step):action+='do SR=(SR&f8ff)|(temp8&700);'
   if i+1<count:
    action+=f'bpenable 0x{bp+1:x};'
    if a.trace_gaps:action+=f'trace "{(folder/"gap.log").as_posix()}",0,noloop;'
    action+='go'
   else:action+='quit'
  commands.append(f'bpset {pc:x},{{{condition}}},{{{action}}}')
if a.scheduler_step:commands += ['bpset 888,{temp7!=0},{do temp1=1;go}']
if bus_capture:
 commands=['do temp7=0',
  'wpset 800000,2,r,temp7,{printf "BUS_R16,%X,%X,%X\\n",temp7,wpaddr,w@wpaddr;go}',
  'wpset 800018,1,r,temp7,{printf "BUS_R8,%X,%X,%X\\n",temp7,wpaddr,b@wpaddr;go}',
  'wpset 80001e,1,r,temp7,{printf "BUS_R8,%X,%X,%X\\n",temp7,wpaddr,b@wpaddr;go}',
  'wpset f18000,2000,r,temp7,{printf "BUS_R8,%X,%X,%X\\n",temp7,wpaddr,b@wpaddr;go}',
  'wpset f18000,2000,w,temp7,{printf "BUS_W,%X,%X,%X\\n",temp7,wpaddr,wpdata;go}',
  'wpset 800000,200,w,temp7,{printf "BUS_W,%X,%X,%X\\n",temp7,wpaddr,wpdata;go}']+commands
commands += [f'bpdisable 0x{i:x}' for i in range(2,2*count+1)]+['go'];(out/'capture.cmd').write_text('\n'.join(commands)+'\n')
lua='local d=assert(manager.machine.debugger)\nlocal fields={}\n'
for tag,name in [(':IN0','Coin 1'),(':IN0','1 Player Start'),(':IN1','P1 Right'),(':IN1','P1 Left'),(':IN1','P1 Down'),(':IN1','P1 Up'),(':IN1','P1 Button 1'),(':IN1','P1 Button 2')]:lua+='fields[#fields+1]=assert(manager.machine.ioport.ports['+json.dumps(tag)+'].fields['+json.dumps(name)+'])\n'
lua+='local steps={}\nfor line in io.lines('+json.dumps(a.route.resolve().as_posix())+') do local x,y=line:match("^(%d+) (%d+)");if x then steps[tonumber(x)]=tonumber(y) end end\nlocal frame=0\nplayer_route=emu.add_machine_frame_notifier(function() frame=frame+1;d:command("do temp9="..string.format("%x",frame));local w=steps[frame];if w then for i,f in ipairs(fields) do if w & (1 << (i-1)) ~=0 then f:set_value(1) else f:clear_value() end end end end)\n'
lua+='for line in io.lines('+json.dumps((out/'capture.cmd').as_posix())+') do d:command(line) end\n';(out/'capture.lua').write_text(lua)
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run','90','-debug','-debugger','none','-autoboot_script',str(out/'capture.lua'),'-autoboot_delay','0','-debuglog']
for n in ('nvram','cfg','snapshot','state','input'):cmd+=['-'+n+'_directory',str(out/n)]
with (out/'stdout.txt').open('w') as log:r=subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,timeout=240)
if r.returncode:raise SystemExit((out/'stdout.txt').read_text())
log=(out/'debug.log').read_text(errors='replace');frames=[]
if 'Invalid breakpoint' in log:raise RuntimeError('Invalid breakpoint command; capture is not accepted')
for i,folder in enumerate(folders):
 entry,exit,phase=phases[i%len(phases)]
 states={}
 for side in ['before','after']:
  matches=re.findall(f'PLAYER_{side.upper()}_{i:04d},([0-9A-Fa-f,]+)',log)
  if len(matches)!=1:raise RuntimeError(f'Missing call {i} {side}; see {out}/debug.log')
  values=[int(x,16) for x in matches[0].split(',')];assert len(values)==len(names)
  s=dict(zip(names,values));s['PC']=s.pop('CURPC');s['SSP']=s['SP'];s['A7']=s['SSP'] if s['SR']&0x2000 else s['USP'];s['SP']=s['A7'];states[side]=s
  assert (folder/(side+'.ram')).stat().st_size==65536 and (folder/(side+'.video')).stat().st_size==0x30000
 assert states['after']['SP']==states['before']['SP']+(6 if a.scheduler_step else -10 if a.aux_cycle else 0 if a.irq_body or a.aux_tasks or a.task_round else 4)
 if a.aux_cycle or a.task_round or a.scheduler_step:assert not re.search(r'^000AA6:',(folder/'trace.log').read_text(),re.M),'Nested IRQ: reject cycle reference'
 before=(folder/'before.ram').read_bytes();sp=states['before']['SP']&65535;assert a.irq_body or a.aux_tasks or a.aux_cycle or a.task_round or a.scheduler_step or int.from_bytes(before[sp:sp+4],'big')==exit
 (folder/'states.json').write_text(json.dumps(states,indent=2));(folder/'metadata.json').write_text(json.dumps({'engine':'MAME 0.289','entry_pc':entry,'exit_pc':exit,'phase':phase,'checkpoint_pc':exit if a.irq_body or a.aux_tasks or a.aux_cycle or a.task_round or a.scheduler_step else None,'consecutive_group':a.name,'consecutive_index':i,'main_cpu_irq_masked_only_inside_call':not (a.aux_cycle or a.task_round or a.scheduler_step),'route_sha256':hashlib.sha256(a.route.read_bytes()).hexdigest()},indent=2));frames.append(states['before']['FRAME'])
 if bus_capture:
  events=[]
  for kind,idx,addr,value in re.findall(r'BUS_(R8|R16|W),([0-9A-Fa-f]+),([0-9A-Fa-f]+),([0-9A-Fa-f]+)',log):
   if int(idx,16)==i+1:
    address=int(addr,16);width=8 if kind=='R8' or address==0x800030 or 0xf18000<=address<0xf1a000 else 16
    events.append({'kind':1 if kind.startswith('R') else 2,'width':width,'address':address,'value':int(value,16)})
  assert a.aux_tasks or a.aux_cycle or a.task_round or a.scheduler_step or (events and any(e['kind']==1 for e in events))
  (folder/'io.json').write_text(json.dumps(events,indent=2))
(out/'window.json').write_text(json.dumps({'calls':count,'traced_gaps':a.trace_gaps,'scheduler_steps':count if a.scheduler_step else 0,'task_rounds':count if a.task_round else 0,'auxiliary_cycles':count if a.aux_cycle else 0,'auxiliary_slices':count if a.aux_tasks else 0,'irq_body_calls':a.calls if a.irq_body else 0,'task_frame_calls':a.calls if a.frame else 0,'player_calls':0 if a.updates or a.frame or a.irq_body or a.aux_tasks or a.aux_cycle or a.task_round or a.scheduler_step else a.calls,'actor_calls':a.calls if a.updates else 0,'render_calls':a.calls if a.render or a.services or a.updates else 0,'service_calls':2*a.calls if a.services or a.updates else 0,'group':a.name,'first_frame':frames[0],'last_frame':frames[-1],'input_only_route':True,'scope':('Normal IRQ policy; cycles with nested IRQ2 rejected; other tasks run between captures' if a.aux_cycle or a.task_round or a.scheduler_step else 'Consecutive measured calls; other arcade tasks execute between captures; IRQ mask restored after each call')},indent=2));print((out/'window.json').read_text())
