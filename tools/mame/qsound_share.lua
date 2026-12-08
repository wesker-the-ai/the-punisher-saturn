-- Dump the two RAMs the sound CPU shares with the 68000 (0xC000 and 0xF000 of the Z80) at some frames, and
-- log every byte the 68000 writes there until then: what a sound board on its own has to be given.
--   QS_OUT: text file. QS_FRAMES: "10,60,700" (default).
local m = manager.machine
local out = assert(io.open(assert(os.getenv("QS_OUT")), "w"))
local prog = m.devices[":maincpu"].spaces["program"]
local want = {}
for x in (os.getenv("QS_FRAMES") or "10,60,700"):gmatch("%d+") do want[tonumber(x)] = true end
local last = 0
for k in pairs(want) do if k > last then last = k end end
local frame = 0
local function now() return m.time:as_double() end
local tap = prog:install_write_tap(0xf18000, 0xf19fff, "share1", function(offset, data, mask)
    if frame < last then out:write(string.format("%.6f w1 %06x %04x %04x\n", now(), offset, data, mask)) end
end)
local tap2 = prog:install_write_tap(0xf1e000, 0xf1ffff, "share2", function(offset, data, mask)
    if frame < last then out:write(string.format("%.6f w2 %06x %04x %04x\n", now(), offset, data, mask)) end
end)
local keep = emu.register_frame_done(function()
    frame = frame + 1
    if want[frame] then
        for _, name in ipairs({ ":qsound_ram1", ":qsound_ram2" }) do
            local share = m.memory.shares[name]
            local t = {}
            for i = 0, share.size - 1 do t[#t + 1] = string.format("%02x", share:read_u8(i)) end
            out:write(string.format("%.6f dump %d %s %s\n", now(), frame, name, table.concat(t)))
        end
    end
    if frame >= last then out:close(); m:exit() end
end)
