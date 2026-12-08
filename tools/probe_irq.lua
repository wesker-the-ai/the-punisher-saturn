local m=manager.machine
local c=m.devices[":maincpu"]
local p=c.spaces["program"]
local frame,hits=0,0
local pcs={}
punisher_irq_probe=p:install_read_tap(0xaa6,0xaa9,"punisher_irq_probe",function(off,data,mask)
    hits=hits+1
    local pc=c.state["PC"].value
    pcs[pc]=(pcs[pc] or 0)+1
    if hits<=12 then print(string.format("HIT off=%x PC=%x SP=%x",off,pc,c.state["SP"].value)) end
end)
punisher_irq_frames=emu.add_machine_frame_notifier(function()
    frame=frame+1
    if frame==600 then
        for pc,n in pairs(pcs) do print(string.format("PC %x HITS %d",pc,n)) end
        print(string.format("TOTAL %d TICK %d",hits,p:read_u16(0xff5ade)))
        m:exit()
    end
end)
