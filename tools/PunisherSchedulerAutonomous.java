import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.HexFormat;
public class PunisherSchedulerAutonomous extends PunisherCompareSH2 {
    long read32(PcodeEmulator e,ghidra.program.model.address.AddressSpace sp,long address){return word(e.getSharedState().getVar(sp,address,4,true,Reason.INSPECT),0);}
    int u16(byte[] b,int at){return ((b[at]&255)<<8)|(b[at+1]&255);}
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/scheduler-step-build");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        JsonObject seed=JsonParser.parseString(Files.readString(out.resolve("cases.json"))).getAsJsonObject().getAsJsonArray("cases").get(0).getAsJsonObject(),before=seed.getAsJsonObject("before");Path folder=Path.of(seed.get("path").getAsString());
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var sp=h.getDefaultSpace();
        byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        long rom=0x02000000,ram=sy.get("_RAMB").getAsLong(),video=sy.get("_player_video").getAsLong(),page=sy.get("_PAGE").getAsLong(),cpu=sy.get("_player_cpu").getAsLong();
        write(e,sp,rom,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));for(int i=0;i<24;i++)write(e,sp,page+i*4,be(rom+i*65536,4));write(e,sp,page+255*4,be(ram,4));for(int i=0;i<3;i++)write(e,sp,page+(0x90+i)*4,be(video+i*65536,4));
        byte[] initial=Files.readAllBytes(folder.resolve("before.ram")),r=new byte[84];int at=before.get("SP").getAsInt()&65535,sr=u16(initial,at);long pc=word(initial,at+2);int[] masks={4,8,1,2,16};
        for(int i=0;i<8;i++){System.arraycopy(be(before.get("D"+i).getAsLong(),4),0,r,i*4,4);System.arraycopy(be(before.get("A"+i).getAsLong(),4),0,r,32+i*4,4);}System.arraycopy(be(before.get("SP").getAsLong()+6,4),0,r,60,4);for(int i=0;i<5;i++)System.arraycopy(be((sr&masks[i])!=0?1:0,4),0,r,64+i*4,4);
        // Single seed only. No game RAM, video or logical CPU writes below.
        for(int i=0;i<6;i++)initial[at+i]=(byte)0xa5;
        byte[] previousVideo=Files.readAllBytes(folder.resolve("before.video"));
        write(e,sp,ram,initial);write(e,sp,video,previousVideo);write(e,sp,cpu,r);
        write(e,sp,sy.get("_irq_enable_palette").getAsLong(),be(1,4));write(e,sp,sy.get("_irq_enable_register_seed").getAsLong(),be(1,4));
        write(e,sp,sy.get("_irq_enable_objects").getAsLong(),be(1,4));
        write(e,sp,0x02400000,Files.readAllBytes(root.resolve("work/sprites/sprites.physical.4bpp.bin")));
        write(e,sp,sy.get("_irq_enable_scroll").getAsLong(),be(1,4));write(e,sp,sy.get("_irq_scroll_y").getAsLong(),be(111,4));write(e,sp,sy.get("_irq_scroll_gfx").getAsLong(),be(0x02400000,4));
        Path scrollReference=root.resolve("work/autonomous-scroll-reference51");
        Path objectReference=root.resolve("work/game-objects-reference01");
        int firstFrame=before.get("FRAME").getAsInt();
        byte[] registerSeed=Files.readAllBytes(objectReference.resolve(String.format("f%05d.regs",firstFrame)));write(e,sp,sy.get("_irq_register_seed").getAsLong(),registerSeed);
        if(!java.util.Arrays.equals(previousVideo,Files.readAllBytes(objectReference.resolve(String.format("f%05d.video",firstFrame)))))throw new IllegalStateException("Object reference seed timing");
        write(e,sp,sy.get("_player_entry").getAsLong(),be(pc,4));write(e,sp,sy.get("_player_scheduler_sr").getAsLong(),be(sr,4));write(e,sp,sy.get("_irq_verify_bus").getAsLong(),be(0,4));
        Path frames=root.resolve("work/scheduler-autonomous-frames");Files.createDirectories(frames);
        JsonArray samples=new JsonArray();int xInitial=(int)word(initial,0x8e88)>>16,xAtMove=0,xAfterMove=0;byte[] previous=initial,current=null;
        for(int tick=0;tick<32;tick++){
            // Observed board encoding: active-low P1 Left = FFFD.
            long[] inputs={255,tick>=8?0xfffd:0xffff,255,255};for(int i=0;i<4;i++)write(e,sp,sy.get("_irq_inputs").getAsLong()+i*4,be(inputs[i],4));
            write(e,sp,sy.get("_irq_io_preserve").getAsLong(),be(tick>0?1:0,4));write(e,sp,sy.get("_player_chain").getAsLong(),be(0,4));
            StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_player_test_run").getAsLong(),cpu));
            boolean returned=false;for(int n=0;n<1000000;n++){if(t.getCounter().getOffset()==0x060ff100){returned=true;break;}t.stepInstruction();}
            long fault=read32(e,sp,sy.get("_player_fault").getAsLong());if(!returned||fault!=0)throw new IllegalStateException("Autonomous tick "+tick+" fault "+Long.toHexString(fault)+" pc "+t.getCounter());
            pc=read32(e,sp,sy.get("_punisher_lift_return_pc").getAsLong());if(pc!=0x8ce||read32(e,sp,sy.get("_player_scheduler_sr").getAsLong())!=0x2000||read32(e,sp,sy.get("_player_round_mask").getAsLong())!=0xf134)throw new IllegalStateException("Autonomous scheduler boundary");
            current=e.getSharedState().getVar(sp,ram,65536,true,Reason.INSPECT);for(int counter:new int[]{0x5ade,0x5ae0,0x5bd0})if(u16(current,counter)!=((u16(previous,counter)+1)&65535))throw new IllegalStateException("Autonomous counter "+Integer.toHexString(counter));
            byte[] latched=e.getSharedState().getVar(sp,sy.get("_irq_palette").getAsLong(),6144,true,Reason.INSPECT);
            if(!java.util.Arrays.equals(latched,java.util.Arrays.copyOfRange(previousVideo,0x14000,0x15800))||read32(e,sp,sy.get("_irq_palette").getAsLong()+6144)!=tick+1)throw new IllegalStateException("Palette not latched at IRQ");
            previousVideo=e.getSharedState().getVar(sp,video,196608,true,Reason.INSPECT);
            byte[] objects=e.getSharedState().getVar(sp,sy.get("_irq_objects").getAsLong(),2056,true,Reason.INSPECT);
            byte[] wantedObjects=Files.readAllBytes(objectReference.resolve(String.format("f%05d.obj",firstFrame+tick)));
            if(!java.util.Arrays.equals(java.util.Arrays.copyOf(objects,2048),wantedObjects)||word(objects,2052)!=tick+1)throw new IllegalStateException("Buffered objects differ from MAME at tick "+tick);
            byte[] valid=e.getSharedState().getVar(sp,sy.get("_irq_output_valid").getAsLong(),256,true,Reason.INSPECT);for(int i=0;i<64;i++)if(word(valid,i*4)!=1)throw new IllegalStateException("Missing seeded register");
            byte[] bg=e.getSharedState().getVar(sp,sy.get("_irq_background").getAsLong(),768,true,Reason.INSPECT),front=e.getSharedState().getVar(sp,sy.get("_irq_front").getAsLong(),384,true,Reason.INSPECT);
            byte[] words=e.getSharedState().getVar(sp,sy.get("_irq_output_words").getAsLong(),256,true,Reason.INSPECT),regs=new byte[128];for(int i=0;i<64;i++)System.arraycopy(words,i*4+2,regs,i*2,2);
            if(tick<31&&(!java.util.Arrays.equals(bg,Files.readAllBytes(scrollReference.resolve(String.format("%04d.background",tick))))||!java.util.Arrays.equals(front,Files.readAllBytes(scrollReference.resolve(String.format("%04d.front",tick))))||!java.util.Arrays.equals(regs,Files.readAllBytes(scrollReference.resolve(String.format("%04d.regs",tick))))))throw new IllegalStateException("Autonomous scroll or register mismatch at tick "+tick);
            Files.write(frames.resolve(String.format("%04d.background",tick)),bg);Files.write(frames.resolve(String.format("%04d.front",tick)),front);Files.write(frames.resolve(String.format("%04d.regs",tick)),regs);
            Files.write(frames.resolve(String.format("%04d.ram",tick)),current);Files.write(frames.resolve(String.format("%04d.video",tick)),previousVideo);
            int x=(int)word(current,0x8e88)>>16;if(tick==7)xAtMove=x;if(tick==31)xAfterMove=x;
            if(tick==0||tick==7||tick==15||tick==23||tick==31){JsonObject sample=new JsonObject();sample.addProperty("tick",tick+1);sample.addProperty("x",x);sample.addProperty("input_history",u16(current,0x5bb2));samples.add(sample);}
            if((tick+1)%8==0)println("Autonomous progress ticks="+(tick+1)+" x="+x);
            previous=current;write(e,sp,sy.get("_player_entry").getAsLong(),be(pc,4));
        }
        if(xAfterMove>=xAtMove)throw new IllegalStateException("Left input did not move player");
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",32);result.addProperty("native_task_cycles",256);result.addProperty("palette_latched_at_irq",true);result.addProperty("palette_transfers",32);result.addProperty("initial_registers_seeded",true);result.addProperty("ram_video_reloaded_after_seed",false);result.addProperty("cpu_reloaded_after_seed",false);result.addProperty("x_initial",xInitial);result.addProperty("x_before_left",xAtMove);result.addProperty("x_final",xAfterMove);result.add("samples",samples);
        result.addProperty("object_transfers",32);result.addProperty("object_bytes_match_mame",65536);result.addProperty("register_seed_frame",firstFrame);
        result.addProperty("background_rows_executed",32);result.addProperty("background_rows_compared",31);result.addProperty("background_y",111);result.addProperty("background_pixels_compared",31*384);result.addProperty("background_register_words_compared",31*64);
        result.addProperty("hardware_reads",read32(e,sp,sy.get("_irq_bus_reads_total").getAsLong()));result.addProperty("hardware_writes",read32(e,sp,sy.get("_irq_bus_writes_total").getAsLong()));result.addProperty("final_ram_sha256",HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256").digest(current)));result.addProperty("scope","32 native cooperative IRQ+scan steps from one MAME seed. Eight idle ticks then 24 ticks with simulated active-low Left; simulated VBlank/status and always-ready QSound mailbox. Object buffers checked against MAME; one CPU diagnostic background row computed each step, 31 rows and register banks compared read-only with independent natural MAME state. No full-frame VDP2 renderer, audio or Saturn hardware run.");
        Files.writeString(root.resolve("work/lift-test/scheduler_autonomous_behavior.json"),result.toString());println("PUNISHER_AUTONOMOUS_PASS ticks=32 x="+xInitial+"->"+xAfterMove);
    }
}
