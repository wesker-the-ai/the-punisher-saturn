-- Probe: names of memory shares and of the sound CPU's spaces, then stop.
local m = manager.machine
for tag, share in pairs(m.memory.shares) do print("share", tag, share.size) end
for tag, dev in pairs(m.devices) do if tag:find("audio") or tag:find("qs") then print("device", tag) end end
local cpu = m.devices[":maincpu"]
for name, sp in pairs(cpu.spaces) do print("space", name) end
print("rate", m.sound.sample_rate or -1)
emu.register_frame_done(function() if m.screens[":screen"]:frame_number() > 5 then m:exit() end end)
