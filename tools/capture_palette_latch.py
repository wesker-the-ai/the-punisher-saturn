"""Probe palette DMA timing on the user's MAME board, without CPU patches."""
import argparse,json,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
if (out/'probe.lua').exists():raise SystemExit('Fresh output directory required')
lua='''local m=manager.machine
local prog=m.devices[":maincpu"].spaces["program"]
local screen=assert(m.screens[":screen"])
local palette=assert(screen.palette)
local dir=DIR
local function save(name,data) local f=assert(io.open(dir.."/"..name,"wb"));f:write(data);f:close() end
local function snapshot(name)
 local t={} for i=0,0xbff do t[#t+1]=string.pack(">I4",palette:pen_color(i)) end
 save(name..".pal",table.concat(t))
 t={} for i=0,0xbff do t[#t+1]=string.pack(">I2",prog:read_u16(0x914000+i*2)) end
 save(name..".raw",table.concat(t))
end
local frame=0
palette_probe=emu.add_machine_frame_notifier(function()
 frame=frame+1
 if frame~=200 then return end
 snapshot("initial")
 for pass=0,2 do
  for i=0,0xbff do prog:write_u16(0x914000+i*2,(i*37+pass*0x3457) & 0xffff) end
  snapshot("p"..pass.."_written")
  prog:write_u16(0x80014c,0x3f)
  prog:write_u16(0x80010a,0x9140)
  snapshot("p"..pass.."_latched")
 end
 m:exit()
end)
'''.replace('DIR',json.dumps(out.as_posix()))
(out/'probe.lua').write_text(lua)
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run','12','-autoboot_script',str(out/'probe.lua'),'-autoboot_delay','0']
for n in ['nvram','cfg','snapshot','state','input']:cmd+=['-'+n+'_directory',str(out/n)]
with (out/'stdout.txt').open('w') as log:r=subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,timeout=60)
if r.returncode:raise SystemExit((out/'stdout.txt').read_text())
assert '[LUA ERROR]' not in (out/'stdout.txt').read_text(),(out/'stdout.txt').read_text()
assert all((out/(name+suffix)).stat().st_size==size for name in ['initial']+[f'p{i}_{phase}' for i in range(3) for phase in ['written','latched']] for suffix,size in [('.pal',12288),('.raw',6144)])
print('Captured three palette RAM writes and DMA triggers')
