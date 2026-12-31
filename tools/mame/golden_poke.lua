-- The kit's golden.lua with writes to memory at chosen interrupts, for scenes no recorded route reaches (the ending
-- without a continue, for one). The write is made on entry to that interrupt, just before its record, so the record
-- holds it; punisher_host makes the same writes at the same point (PUNISHER_GOLD_POKE, same format).
--   CPS2SAT_KIT_GOLDEN   the kit's tools/mame/golden.lua
--   CPS2SAT_POKE         "irq:address:hexbytes[,...]" (address in hexadecimal, in the work RAM: FF0000 + 16 bits)
--   CPS2SAT_SNAP         a snapshot every N frames (0 = none)
local file = assert(io.open(os.getenv("CPS2SAT_KIT_GOLDEN")))
local text = file:read("a"); file:close()
local before = "    if irq < maxirq then\n"
local at = assert(text:find(before, 1, true), "golden.lua is not the one expected")
text = text:sub(1, at - 1) .. "    cps2sat_poke(irq)\n" .. text:sub(at)
local list = {}
for q, a, h in (os.getenv("CPS2SAT_POKE") or ""):gmatch("(%d+):(%x+):(%x+)") do
    local n = math.tointeger(tonumber(q)); list[n] = list[n] or {}
    table.insert(list[n], {tonumber(a, 16) & 0xffff, h})
end
local prog = manager.machine.devices[":maincpu"].spaces["program"]
function cps2sat_poke(irq)
    for _, p in ipairs(list[irq] or {}) do
        for i = 1, #p[2], 2 do prog:write_u8(0xff0000 + p[1] + (i - 1) // 2, tonumber(p[2]:sub(i, i + 1), 16)) end
    end
end
local snap, frame = math.tointeger(tonumber(os.getenv("CPS2SAT_SNAP") or "0")), 0
if snap > 0 then
    cps2sat_snaps = emu.add_machine_frame_notifier(function()
        frame = frame + 1
        if frame % snap == 0 then manager.machine.video:snapshot() end
    end)
end
assert(load(text, "golden.lua", "t", _ENV))()     -- in this script's own environment, or it would not see cps2sat_poke
