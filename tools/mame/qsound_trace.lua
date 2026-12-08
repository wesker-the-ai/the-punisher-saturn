-- Log what the sound CPU writes to the QSound chip (0xD000 data high, 0xD001 data low, 0xD002 register,
-- 0xD003 bank) while one sound code plays: a reference for a sound-board emulator of our own.
--   QS_CODE (hex), QS_FRAMES, QS_OUT; the packet is sent at frame QS_START (700) as tools/mame/sound_render.lua does.
-- Lines: "seconds register value" for each register write (value = the 16 bits latched), "seconds bank value".
local m = manager.machine
local share = m.memory.shares[":qsound_ram1"]
local prog = m.devices[":maincpu"].spaces["program"]
local z80 = m.devices[":audiocpu"].spaces["program"]
local code = tonumber(os.getenv("QS_CODE") or "0", 16)
local frames = tonumber(os.getenv("QS_FRAMES") or "600")
local start = tonumber(os.getenv("QS_START") or "700")
local out = assert(io.open(assert(os.getenv("QS_OUT")), "w"))
local hi, lo, count = 0, 0, 0
local function now() return m.time:as_double() end
local tap1 = z80:install_write_tap(0xd000, 0xd003, "qsound_trace", function(offset, data, mask)
    if offset == 0xd000 then hi = data & 0xff
    elseif offset == 0xd001 then lo = data & 0xff
    elseif offset == 0xd002 then out:write(string.format("%.6f %02x %04x\n", now(), data & 0xff, hi << 8 | lo)); count = count + 1
    else out:write(string.format("%.6f bank %02x %04x\n", now(), data & 0xff, offset)) end
end)
local tap2
local frame = 0
local keep = emu.register_frame_done(function()
    frame = frame + 1
    tap1:reinstall()
    if frame == start then
        tap2 = prog:install_write_tap(0xf18000, 0xf1801f, "hold", function(offset, data, mask)
            local old = share:read_u8((offset - 0xf18000) >> 1)
            return (data & ~0xff) | old
        end)
        share:write_u8(0, 0xff); share:write_u8(1, 0); share:write_u8(15, 0)
    elseif frame == start + 40 then
        out:write(string.format("%.6f send %04x\n", now(), code))
        share:write_u8(0, code >> 8); share:write_u8(1, code & 0xff)
        for _, i in ipairs({ 3, 4, 6, 8, 9, 10, 11, 12 }) do share:write_u8(i, 0) end
        share:write_u8(7, 0x10)
        local bytes = os.getenv("QS_BYTES")   -- optional: bytes 3 4 6 7 8 9 10 11 12 of the packet, hex
        if bytes then
            local at = { 3, 4, 6, 7, 8, 9, 10, 11, 12 }; local n = 1
            for b in bytes:gmatch("%x+") do share:write_u8(at[n], tonumber(b, 16)); n = n + 1 end
        end
        share:write_u8(15, 0)
    elseif frame == start + 40 + frames then
        out:write(string.format("%.6f end %d\n", now(), count)); out:close(); m:exit()
    end
end)
