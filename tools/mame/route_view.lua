-- Replay an input route (real ports only, same frame counter as golden.lua) and write snapshots and RAM
-- samples, so a person can see what a recorded route actually plays. It never writes to memory.
--
--   PUNVIEW_ROUTE        route to replay ("frame word" lines)
--   PUNVIEW_BITS         "tag|field;tag|field..." (same order as the capture config)
--   PUNVIEW_LAST         stop frame
--   PUNVIEW_SNAP         snapshot every N frames (0 = none)
--   PUNVIEW_PEEK         "addr:bytes;addr:bytes" sampled every PUNVIEW_PEEK_EVERY frames into PUNVIEW_LOG
local function num(s) return math.tointeger(tonumber(s)) end
local function env(n, d) local v = os.getenv(n); if v == nil or v == "" then return d end; return v end
local prog = manager.machine.devices[":maincpu"].spaces["program"]
local fields = {}
for spec in env("PUNVIEW_BITS", ""):gmatch("[^;]+") do
    local tag, name = spec:match("^(.-)|(.*)$")
    fields[#fields + 1] = assert(manager.machine.ioport.ports[tag].fields[name], spec)
end
local steps = {}
for l in io.lines(env("PUNVIEW_ROUTE")) do
    local a, b = l:match("^(%d+) (%d+)")
    if a then steps[num(a)] = num(b) end
end
local log = env("PUNVIEW_LOG") and assert(io.open(env("PUNVIEW_LOG"), "w"))
local last = num(env("PUNVIEW_LAST", "3000"))
local snap = num(env("PUNVIEW_SNAP", "0"))
local peek_every = num(env("PUNVIEW_PEEK_EVERY", "60"))
local peeks = {}
for a, b in env("PUNVIEW_PEEK", ""):gmatch("(%x+):(%d+)") do peeks[#peeks + 1] = {tonumber(a, 16), num(b)} end

local frame = 0
punview_frames = emu.add_machine_frame_notifier(function()
    frame = frame + 1
    local w = steps[frame]
    if w then
        for i, f in ipairs(fields) do
            if w & (1 << (i - 1)) ~= 0 then f:set_value(1) else f:clear_value() end
        end
    end
    if log and #peeks > 0 and frame % peek_every == 0 then
        local t = {string.format("%6d", frame)}
        for _, p in ipairs(peeks) do
            local s = ""
            for i = 0, p[2] - 1 do s = s .. string.format("%02x", prog:read_u8(p[1] + i)) end
            t[#t + 1] = string.format("%06x=%s", p[1], s)
        end
        log:write(table.concat(t, " "), "\n")
    end
    if snap > 0 and frame % snap == 0 then manager.machine.video:snapshot() end
    if frame == last then
        if log then log:close() end
        manager.machine:exit()
    end
end)
