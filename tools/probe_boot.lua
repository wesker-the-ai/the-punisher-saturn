local m = manager.machine
local cpu = m.devices[":maincpu"]
local prog = cpu.spaces["program"]
local screen = m.screens[":screen"]
local out = assert(os.getenv("PUNISHER_PROBE_OUT"))
local frame = 0
local function save(path, bytes)
    local f = assert(io.open(path,"wb")); f:write(bytes); f:close()
end
local function dump(name, reader, size)
    local f = assert(io.open(out .. "/" .. name,"wb"))
    local bytes = {}
    for i=0,size-1 do
        bytes[#bytes+1] = string.char(reader(i))
        if #bytes == 4096 then f:write(table.concat(bytes)); bytes={} end
    end
    f:write(table.concat(bytes)); f:close()
end
punisher_probe = emu.add_machine_frame_notifier(function()
    frame = frame+1
    if frame == 1 then
        dump("mame.program.bin",function(a) return prog:read_u8(a) end,0x180000)
        local gfx = m.memory.regions[":gfx"]
        dump("mame.graphics.bin",function(a) return gfx:read_u8(a) end,gfx.size)
    end
    if frame % 60 == 0 then
        print(string.format("FRAME %d PC %06x SR %04x SP %06x tick %04x",frame,
            cpu.state["PC"].value,cpu.state["SR"].value,cpu.state["SP"].value,prog:read_u16(0xff5ade)))
    end
    if frame == 300 or frame == 1200 then
        local px,w,h = screen:pixels()
        save(out .. "/f" .. frame .. ".rgb",px)
        print(string.format("PICTURE %d %d %d",frame,w,h))
    end
    if frame == 1200 then m:exit() end
end)
