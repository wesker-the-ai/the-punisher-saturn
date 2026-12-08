dofile(assert(os.getenv("PUNISHER_GOLDEN_LUA")))
local m=manager.machine
local screen=m.screens[":screen"]
local dir=assert(os.getenv("PUNISHER_SCENE_OUT"))
local frame=0
local wanted={}
for n in assert(os.getenv("PUNISHER_SCENE_FRAMES")):gmatch("%d+") do wanted[tonumber(n)]=true end
punisher_scene=emu.add_machine_frame_notifier(function()
    frame=frame+1
    if wanted[frame] then
        local px,w,h=screen:pixels()
        local name=string.format("%s/f%05d.rgb",dir,frame)
        local f=assert(io.open(name,"wb"));f:write(px);f:close()
        print(string.format("SCENE_FRAME %d %d %d",frame,w,h))
    end
end)
