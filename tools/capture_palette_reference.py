"""Private synthetic CPS colour oracle: drive MAME palette latch, read pen RGB."""
import argparse,json,subprocess,hashlib,struct
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--mame',required=True,type=Path);p.add_argument('--rompath',required=True,type=Path);p.add_argument('--out',required=True,type=Path);a=p.parse_args()
out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
if (out/'colors.argb').exists():raise SystemExit('Use a fresh output directory')
lua=out/'capture.lua'
lua.write_text('''local m=manager.machine
local space=assert(m.devices[":maincpu"].spaces["program"])
local palette=assert(m.screens[":screen"].palette)
local frame=0
punisher_palette_oracle=emu.add_machine_frame_notifier(function()
 frame=frame+1
 if frame~=1200 then return end
 local out=assert(io.open('''+json.dumps((out/'colors.argb').as_posix())+''',"wb"))
 for batch=0,127 do
  for i=0,511 do space:write_u16(0x914000+i*2,batch*512+i) end
  space:write_u16(0x80010a,0x9140)
  local colors={}
  for i=0,511 do colors[#colors+1]=string.pack(">I4",palette:pen_color(i)) end
  out:write(table.concat(colors))
 end
 out:close();m:exit()
end)
''')
cmd=[str(a.mame.resolve()),'punisher','-rompath',str(a.rompath.resolve()),'-noreadconfig','-skip_gameinfo','-video','none','-sound','none','-nothrottle','-seconds_to_run','30','-autoboot_delay','0','-autoboot_script',str(lua)]
for name in ['nvram','cfg','snapshot','state','input']:cmd.extend(['-'+name+'_directory',str(out/name)])
with (out/'stdout.txt').open('w') as log:subprocess.run(cmd,cwd=out,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=90)
data=(out/'colors.argb').read_bytes();assert len(data)==65536*4
mismatches=[]
for raw,(actual,) in enumerate(struct.iter_unpack('>I',data)):
 brightness=15+2*(raw>>12);rgb=[((raw>>shift)&15)*17*brightness//45 for shift in [8,4,0]]
 expected=0xff000000|(rgb[0]<<16)|(rgb[1]<<8)|rgb[2]
 if actual!=expected:mismatches.append((raw,actual,expected))
report=dict(engine='MAME 0.289',scope='Synthetic 65536-word palette fixture at sprite bank; CPU writes plus palette-base latch; not a natural gameplay capture',cases=65536,mismatches=len(mismatches),sha256=hashlib.sha256(data).hexdigest(),passed=not mismatches)
(out/'result.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
if mismatches:raise SystemExit(str(mismatches[:5]))
