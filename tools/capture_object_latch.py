"""Controlled object-buffer probe; no CPU patches, not a gameplay capture."""
import argparse,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser()
for n in ['mame','rompath','out']:p.add_argument('--'+n,required=True,type=Path)
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
lua='''local m=manager.machine
local prog=m.devices[":maincpu"].spaces["program"]
local regs=assert(m.memory.shares[":cps_a_regs"])
local item=emu.item(assert(m.devices[":"].items["0/m_buffered_obj"]))
assert(item.size==2 and item.count==1024)
local dir=DIR
local phase=-1
local frame=0
local function save(name,data) local f=assert(io.open(dir.."/"..name,"wb"));f:write(data);f:close() end
local function buffered(name)
 local t={} for i=0,1023 do t[#t+1]=string.pack(">I2",item:read(i)) end
 save(name..".obj",table.concat(t))
end
local function pattern(offset,bank)
 local i=(offset-(bank==0 and 0x900000 or 0x904000))//2
 if i%4==3 then return 0xff00 end
 return (phase*0x1234+bank*0x3456+i*37)&0xffff
end
-- Keep both controlled source tables stable against normal CPU writes.
tap_a=prog:install_write_tap(0x900000,0x9007ff,"probe_obj_a",function(o,d,mask) if phase>=0 then return pattern(o,0) end end)
tap_b=prog:install_write_tap(0x904000,0x9047ff,"probe_obj_b",function(o,d,mask) if phase>=0 then return pattern(o,1) end end)
tap_r=prog:install_write_tap(0x800100,0x800101,"probe_obj_reg",function(o,d,mask) if phase>=0 then return phase%2==0 and 0x9000 or 0x9040 end end)
local cpu=m.devices[":maincpu"]
tap_irq=prog:install_read_tap(0xaa6,0xaa7,"probe_obj_irq",function()
 -- On this 68000 core, a genuine vector fetch exposes PC=68, not AA6.
 if phase<0 or cpu.state["PC"].value~=0x68 then return end
 buffered("p"..phase.."_irq")
end)
object_probe=emu.add_machine_frame_notifier(function()
 frame=frame+1
 if frame<200 then return end
 local pass=frame-200
 buffered("p"..pass.."_before")
 if pass==4 then m:exit();return end
 phase=pass
 for bank=0,1 do
  local base=bank==0 and 0x900000 or 0x904000
  local t={}
  for i=0,1023 do local value=pattern(base+i*2,bank);prog:write_u16(base+i*2,value);t[#t+1]=string.pack(">I2",value) end
  save("p"..pass.."_bank"..bank..".raw",table.concat(t))
 end
 prog:write_u16(0x800100,phase%2==0 and 0x9000 or 0x9040)
 buffered("p"..pass.."_written")
end)
'''.replace('DIR',json.dumps(out.as_posix()))
(out/'probe.lua').write_text(lua)
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run','12','-autoboot_script',str(out/'probe.lua'),'-autoboot_delay','0']
for n in ['nvram','cfg','snapshot','state','input']:cmd+=['-'+n+'_directory',str(out/n)]
with (out/'stdout.txt').open('w') as log:r=subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,timeout=60)
assert r.returncode==0,(out/'stdout.txt').read_text()
assert '[LUA ERROR]' not in (out/'stdout.txt').read_text(),(out/'stdout.txt').read_text()
for i in range(4):
 assert (out/f'p{i}_before.obj').read_bytes()==(out/f'p{i}_written.obj').read_bytes(),'Register/RAM writes changed buffered objects immediately'
 assert (out/f'p{i+1}_before.obj').read_bytes()==(out/f'p{i}_bank{i%2}.raw').read_bytes(),'Object buffer did not capture selected table at next frame boundary'
 assert (out/f'p{i}_irq.obj').read_bytes()==(out/f'p{i}_bank{i%2}.raw').read_bytes(),'Selected table not buffered by next IRQ entry'
report={'passed':True,'transfers':4,'bytes_per_transfer':2048,'immediate_write_holds':4,'selected_table_buffered_by_next_irq_entry':True,'bases':['9000','9040'],'scope':'Controlled full object-buffer reads from MAME saved item. RAM/base writes hold current buffer; next IRQ entry and machine frame notification contain selected source table. Exact scanline not measured; no extra two-frame delay imposed.'}
(out/'result.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
