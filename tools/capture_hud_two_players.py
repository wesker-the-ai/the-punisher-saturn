"""Capture real two-player HUD from MAME, driving only coin/start inputs."""
import argparse,json,subprocess,struct
from pathlib import Path
from PIL import Image
p=argparse.ArgumentParser();p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
out=a.out.resolve();out.mkdir(parents=True,exist_ok=False)
lua='''local m=manager.machine
local space=m.devices[":maincpu"].spaces["program"]
local screen=m.screens[":screen"]
local fields={}
'''
for tag,name in [(':IN0','Coin 1'),(':IN0','Coin 2'),(':IN0','1 Player Start'),(':IN0','2 Players Start')]:
    lua+='fields[#fields+1]=assert(m.ioport.ports['+json.dumps(tag)+'].fields['+json.dumps(name)+'])\n'
lua+='''local regs={};for i=1,64 do regs[i]=0 end
punisher_hud_tap=space:install_write_tap(0x800100,0x80017f,"hud_registers",function(offset,data,mask)
 local i=(offset-0x800100)//2+1
 regs[i]=(regs[i]&(~mask))|(data&mask)
end)
local frame=0
local function save(name,data)
 local f=assert(io.open(OUT.."/"..name,"wb"));f:write(data);f:close()
end
punisher_hud_frames=emu.add_machine_frame_notifier(function()
 frame=frame+1
 if frame==600 then fields[1]:set_value(1);fields[2]:set_value(1) end
 if frame==604 then fields[1]:clear_value();fields[2]:clear_value() end
 if frame==660 then fields[3]:set_value(1);fields[4]:set_value(1) end
 if frame==664 then fields[3]:clear_value();fields[4]:clear_value() end
 if frame==1200 or frame==1500 or frame==1800 then
  local stem=string.format("f%05d",frame)
  local px,w,h=screen:pixels();save(stem..".rgb",px)
  local words={};for i=1,64 do words[i]=string.pack(">I2",regs[i]) end;save(stem..".regs",table.concat(words))
  words={};for at=0,0x2ffff,4 do words[#words+1]=string.pack(">I4",space:read_u32(0x900000+at)) end;save(stem..".video",table.concat(words))
  print(string.format("HUD_CAPTURE %s %d %d",stem,w,h))
 end
 if frame==1801 then m:exit() end
end)
'''
lua='local OUT='+json.dumps(out.as_posix())+'\n'+lua
(out/'capture.lua').write_text(lua)
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run','45','-autoboot_delay','0','-autoboot_script',str(out/'capture.lua'),'-keyboardprovider','none','-mouseprovider','none','-joystickprovider','none']
for name in ['nvram','cfg','snapshot','state','input']:cmd.extend(['-'+name+'_directory',str(out/name)])
with (out/'stdout.txt').open('w') as log:subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=120)
for frame in [1200,1500,1800]:
    stem=f'f{frame:05d}';data=(out/(stem+'.rgb')).read_bytes();assert len(data)==384*224*4
    Image.frombytes('RGB',(384,224),data,'raw','BGRX').save(out/(stem+'.png'))
print('Captured actual two-player-start route; inspect HUD to confirm both actors.')
