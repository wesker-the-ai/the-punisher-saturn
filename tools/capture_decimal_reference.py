"""Capture a bounded main-CPU routine at MAME debugger breakpoints."""
import argparse,json,re,subprocess,hashlib
from pathlib import Path

p=argparse.ArgumentParser()
p.add_argument('--mame',required=True,type=Path)
p.add_argument('--rompath',required=True,type=Path)
p.add_argument('--out',required=True,type=Path)
p.add_argument('--entry',type=lambda s:int(s,16),default=0x6936)
p.add_argument('--exit',type=lambda s:int(s,16),default=0x6836)
p.add_argument('--seconds',type=int,default=30,help='Emulated capture horizon, 1..300 seconds')
p.add_argument('--ports',action='store_true')
p.add_argument('--video',action='store_true',help='Also capture 192 KiB graphics RAM')
p.add_argument('--nvram',type=Path,help='Initial 128-byte EEPROM image')
p.add_argument('--condition',default='1',help='Debugger condition for the entry breakpoint')
p.add_argument('--route',type=Path,help='Input-only route, first eight P1 route bits')
p.add_argument('--trace',action='store_true',help='Record every instruction between entry and return')
a=p.parse_args()
if not 1<=a.seconds<=300:p.error("seconds must be 1..300")
out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
if any((out/name).exists() for name in ('before.ram','after.ram','states.json','debug.log')):
    raise SystemExit('Use a fresh output directory; refusing to reuse reference files.')
names=[f'D{i}' for i in range(8)]+[f'A{i}' for i in range(7)]+['SP','USP','SR','CURPC']
if a.nvram:
    data=a.nvram.read_bytes()
    if len(data)!=128:raise SystemExit('EEPROM seed must contain 128 bytes')
    target=out/'nvram/punisher/eeprom';target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(data)
expressions=names[:]
if a.ports:names+=['PORT_SYSTEM','PORT_PLAYERS'];expressions+=['b@800018','w@800000']
fmt=','.join(['%08X']*len(names))
commands=[]
for number,(label,address) in enumerate((('before',a.entry),('after',a.exit)),1):
    action=('do SR=SR|700;' if number==1 else '')
    if a.trace:action+=(f'trace "{(out/"trace.log").as_posix()}",0,noloop;' if number==1 else 'trace off,0;')
    action+=f'save "{(out/(label+".ram")).as_posix()}",ff0000,10000;printf "PUNISHER_{label.upper()},{fmt}\\n",'+','.join(expressions)
    if number==1:action+=';bpenable 2'
    action+=f';bpdisable {number};'+('go' if number==1 else 'quit')
    if a.video:
        marker=f';bpdisable {number};'
        action=action.replace(marker,f';save "{(out/(label+".video")).as_posix()}",900000,30000'+marker)
    condition=a.condition if number==1 else '1'
    commands.append(f'bpset {address:x},{{{condition}}},{{{action}}}')
commands.extend(['bpdisable 2','go'])
script=out/'capture.cmd';script.write_text('\n'.join(commands)+'\n')
lua=out/'capture.lua'
route_lua=''
if a.route:
    route_lua='local fields={}\n'
    for tag,name in [(':IN0','Coin 1'),(':IN0','1 Player Start'),(':IN1','P1 Right'),(':IN1','P1 Left'),(':IN1','P1 Down'),(':IN1','P1 Up'),(':IN1','P1 Button 1'),(':IN1','P1 Button 2')]:
        route_lua+='fields[#fields+1]=assert(manager.machine.ioport.ports['+json.dumps(tag)+'].fields['+json.dumps(name)+'])\n'
    route_lua+='local steps={}\nfor line in io.lines('+json.dumps(a.route.resolve().as_posix())+') do local x,y=line:match("^(%d+) (%d+)");if x then steps[tonumber(x)]=tonumber(y) end end\nlocal frame=0\npunisher_route=emu.add_machine_frame_notifier(function() frame=frame+1;d:command("do temp9="..string.format("%x",frame));local w=steps[frame];if w then for i,f in ipairs(fields) do if w & (1 << (i-1)) ~=0 then f:set_value(1) else f:clear_value() end end end end)\n'
lua.write_text('local d=assert(manager.machine.debugger,"debugger unavailable")\n'+route_lua+
    'print("PUNISHER_DEBUGGER_READY")\n'+
    'for line in io.lines('+json.dumps(script.as_posix())+') do d:command(line) end\n')
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig',
     '-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run',str(a.seconds),
     '-debug','-debugger','none','-autoboot_script',str(lua),'-autoboot_delay','0','-debuglog']
for name in ('nvram','cfg','snapshot','state','input'):
    cmd.extend(['-'+name+'_directory',str(out/name)])
with (out/'stdout.txt').open('w') as log:
    result=subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,timeout=max(90,a.seconds*3))
if result.returncode:raise SystemExit((out/'stdout.txt').read_text())
log=(out/'debug.log').read_text(errors='replace')
states={}
for label in ('before','after'):
    matches=re.findall('PUNISHER_'+label.upper()+r',([0-9A-Fa-f,]+)',log)
    if len(matches)!=1:raise RuntimeError(f'{label} breakpoint not captured: {log[-1500:]}')
    values=[int(v,16) for v in matches[0].split(',')]
    if len(values)!=len(names):raise RuntimeError('Register count mismatch')
    states[label]=dict(zip(names,values))
    states[label]['PC']=states[label].pop('CURPC')
    states[label]['SSP']=states[label]['SP']
    states[label]['A7']=states[label]['SSP'] if states[label]['SR']&0x2000 else states[label]['USP']
    states[label]['SP']=states[label]['A7']
    if (out/(label+'.ram')).stat().st_size!=65536:raise RuntimeError('RAM length mismatch')
if states['before']['PC']!=a.entry or states['after']['PC']!=a.exit:raise RuntimeError('Breakpoint PC mismatch')
if states['after']['SP']!=states['before']['SP']+4:raise RuntimeError('Active stack did not consume the return address')
before=(out/'before.ram').read_bytes();off=states['before']['SP']&65535
if int.from_bytes(before[off:off+4],'big')!=a.exit:raise RuntimeError('Logical return address mismatch')
if a.ports and any(states['before'][key]!=states['after'][key] for key in ('PORT_SYSTEM','PORT_PLAYERS')):raise RuntimeError('Input latches changed during capture')
(out/'states.json').write_text(json.dumps(states,indent=2))
if a.video:
    for label in ('before','after'):
        if (out/(label+'.video')).stat().st_size!=0x30000:raise RuntimeError('Video length mismatch')
version=re.search(r'MAME debugger version ([^\s]+)',log)
if not version:raise RuntimeError('MAME version missing from debugger log')
metadata=dict(engine='MAME',version=version[1],set='punisher',entry_pc=a.entry,exit_pc=a.exit,
    main_cpu_irq_masked=True,pc_source='CURPC',entry_condition=a.condition,captured_ports=a.ports,active_stack='SSP if S=1, USP if S=0',
    ram_sha256={name:hashlib.sha256((out/(name+'.ram')).read_bytes()).hexdigest() for name in ('before','after')})
if a.route:metadata['input_route_sha256']=hashlib.sha256(a.route.read_bytes()).hexdigest()
metadata['instruction_trace']=a.trace
if a.video:metadata['video_sha256']={name:hashlib.sha256((out/(name+'.video')).read_bytes()).hexdigest() for name in ('before','after')}
(out/'metadata.json').write_text(json.dumps(metadata,indent=2))
print(f'Captured MAME {a.entry:x} before/after RAM and registers:',out)
