-- Play sound codes one at a time on the real sound board, for recording with -wavwrite.
--
-- The 68000 sends a 16-byte packet through the shared RAM (0xF18001..1F, odd bytes; share
-- :qsound_ram1 offsets 0..15) and writes byte 15 last. From SND_START on, the game's own
-- packets are swallowed and this script writes the ones in SND_LIST instead:
--   lines "code frames b3 b4 b6 b7 b8 b9 b10 b11 b12" (hex code, decimal frames, hex bytes)
-- Before each one it sends FF00 (stop) and waits SND_GAP frames, unless the code has a "+" in front. SND_MARKS gets
-- "code seconds_at_send seconds_at_end taken" per line (machine time; taken: frames until
-- the sound CPU marked the packet as read, -1 if it never did).
local m = manager.machine
local share = m.memory.shares[":qsound_ram1"]
local prog = m.devices[":maincpu"].spaces["program"]
local start = tonumber(os.getenv("SND_START") or "700")
local gap = tonumber(os.getenv("SND_GAP") or "40")
local marks = assert(io.open(assert(os.getenv("SND_MARKS")), "w"))
local list = {}
for line in io.lines(assert(os.getenv("SND_LIST"))) do
    local w = {}
    for x in line:gmatch("%S+") do w[#w + 1] = x end
    if #w >= 11 then
        local keep_on = w[1]:sub(1, 1) == "+"
        local e = { code = tonumber((w[1]:gsub("^%+", "")), 16), frames = tonumber(w[2]), b = {}, keep_on = keep_on }
        for i = 3, 11 do e.b[#e.b + 1] = tonumber(w[i], 16) end
        list[#list + 1] = e
    end
end

local function send(code, b)
    share:write_u8(0, code >> 8); share:write_u8(1, code & 0xff)
    local at = { 3, 4, 6, 7, 8, 9, 10, 11, 12 }
    for i = 1, 9 do share:write_u8(at[i], b and b[i] or 0) end
    share:write_u8(15, 0)
end

local tap
local frame, index, phase, wait, sent_at, taken = 0, 0, "boot", 0, 0, -1
local function now() return m.time:as_double() end
local keep = emu.register_frame_done(function()
    frame = frame + 1
    if phase == "boot" then
        if frame < start then return end
        -- Writes from the game leave the byte as it was.
        tap = prog:install_write_tap(0xf18000, 0xf1801f, "sound_render", function(offset, data, mask)
            local old = share:read_u8((offset - 0xf18000) >> 1)
            return (data & ~0xff) | old
        end)
        phase = "next"
    end
    if phase == "next" then
        index = index + 1
        if index > #list then marks:close(); m:exit(); phase = "done"; return end
        if list[index].keep_on then wait = 1 else send(0xff00, nil); wait = gap end
        phase = "gap"; return
    end
    if phase == "gap" then
        wait = wait - 1
        if wait > 0 then return end
        send(list[index].code, list[index].b); sent_at = now(); taken = -1; wait = 0; phase = "play"; return
    end
    if phase == "play" then
        wait = wait + 1
        if taken < 0 and share:read_u8(15) ~= 0 then taken = wait end
        if wait >= list[index].frames then
            marks:write(string.format("%04x %.6f %.6f %d\n", list[index].code, sent_at, now(), taken)); marks:flush()
            phase = "next"
        end
    end
end)
