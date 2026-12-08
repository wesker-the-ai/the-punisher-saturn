"""Capture real buffered objects and register banks at genuine IRQ entry."""
import argparse,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser()
for n in ['mame','rompath','route','out']:p.add_argument('--'+n,required=True,type=Path)
p.add_argument('--first',type=int,default=1291);p.add_argument('--count',type=int,default=32)
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
lua='''local m=manager.machine
local cpu=m.devices[":maincpu"]
local prog=cpu.spaces["program"]
local item=emu.item(assert(m.devices[":"].items["0/m_buffered_obj"]))
local ra=assert(m.memory.shares[":cps_a_regs"])
local rb=assert(m.memory.shares[":cps_b_regs"])
local dir=DIR
local frame=0
local function save(name,data) local f=assert(io.open(dir.."/"..name,"wb"));f:write(data);f:close() end
local fields={}
FIELDS
local steps={}
for line in io.lines(ROUTE) do local x,y=line:match("^(%d+) (%d+)");if x then steps[tonumber(x)]=tonumber(y) end end
route_hook=emu.add_machine_frame_notifier(function()
 frame=frame+1
 local w=steps[frame]
 if w then for i,f in ipairs(fields) do if w & (1 << (i-1)) ~=0 then f:set_value(1) else f:clear_value() end end end
 if frame>LAST then m:exit() end
end)
irq_hook=prog:install_read_tap(0xaa6,0xaa7,"game_object_irq",function()
 if cpu.state["PC"].value~=0x68 or frame<FIRST or frame>LAST then return end
 local prefix=string.format("f%05d",frame)
 local t={} for i=0,1023 do t[#t+1]=string.pack(">I2",item:read(i)) end
 save(prefix..".obj",table.concat(t))
 t={} for _,r in ipairs({ra,rb}) do for i=0,31 do t[#t+1]=string.pack(">I2",r:read_u16(i*2)) end end
 save(prefix..".regs",table.concat(t))
 t={} for i=0,0x2ffff do t[#t+1]=string.char(prog:read_u8(0x900000+i)) end
 save(prefix..".video",table.concat(t))
end)
'''
fields='\n'.join('fields[#fields+1]=assert(m.ioport.ports['+json.dumps(tag)+'].fields['+json.dumps(field)+'])' for tag,field in [(':IN0','Coin 1'),(':IN0','1 Player Start'),(':IN1','P1 Right'),(':IN1','P1 Left'),(':IN1','P1 Down'),(':IN1','P1 Up'),(':IN1','P1 Button 1'),(':IN1','P1 Button 2')])
lua=lua.replace('FIELDS',fields).replace('DIR',json.dumps(out.as_posix())).replace('ROUTE',json.dumps(a.route.resolve().as_posix())).replace('FIRST',str(a.first)).replace('LAST',str(a.first+a.count-1))
(out/'capture.lua').write_text(lua)
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run','40','-autoboot_script',str(out/'capture.lua'),'-autoboot_delay','0']
for n in ['nvram','cfg','snapshot','state','input']:cmd+=['-'+n+'_directory',str(out/n)]
with (out/'stdout.txt').open('w') as log:r=subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,timeout=120)
assert r.returncode==0 and '[LUA ERROR]' not in (out/'stdout.txt').read_text(),(out/'stdout.txt').read_text()
for frame in range(a.first,a.first+a.count):
 regs=(out/f'f{frame:05d}.regs').read_bytes();obj=(out/f'f{frame:05d}.obj').read_bytes();video=(out/f'f{frame:05d}.video').read_bytes()
 assert len(regs)==128 and len(obj)==2048 and len(video)==196608
 offset=(int.from_bytes(regs[:2],'big')<<8)&0x3ffff
 assert obj==video[offset:offset+2048],f'Buffered source mismatch at IRQ {frame}'
report={'passed':True,'frames':a.count,'first_frame':a.first,'last_frame':a.first+a.count-1,'buffer_matches_selected_source_at_irq':True,'scope':'Natural gameplay and input-only route. Real MAME object saved item equals selected GFX table before IRQ CPU body.'}
(out/'result.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
