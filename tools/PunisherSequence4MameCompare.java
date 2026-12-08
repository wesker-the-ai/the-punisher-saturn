import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

// Independent MAME replay includes the complete graphics RAM, RAM and CPU.
public class PunisherSequence4MameCompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/sequence-test");
        Path reference=getScriptArgs().length>1?Path.of(getScriptArgs()[1]):root.resolve("work/sequence-offset-reference-01");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        JsonObject states=JsonParser.parseString(Files.readString(reference.resolve("states.json"))).getAsJsonObject(),before=states.getAsJsonObject("before"),after=states.getAsJsonObject("after");
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var space=h.getDefaultSpace();
        byte[] bin=Files.readAllBytes(out.resolve("test.bin"));write(e,space,0x06004000,bin);write(e,space,0x06004000+bin.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-bin.length)]);
        StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");init(t,h,zero.toString());
        boolean returned=false;
        long ram=sy.get("_RAMB").getAsLong(),cpu=sy.get("_startup_cpu").getAsLong(),rom=sy.get("_startup_rom0").getAsLong(),page=sy.get("_PAGE").getAsLong();
        write(e,space,ram,Files.readAllBytes(reference.resolve("before.ram")));byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));write(e,space,rom,Arrays.copyOfRange(program,0,65536));
        write(e,space,page,be(rom,4));write(e,space,page+255*4,be(ram,4));write(e,space,sy.get("_OPB").getAsLong(),be(rom,4));
        long rom10=sy.get("_startup_rom10").getAsLong(),video=sy.get("_startup_video").getAsLong();
        write(e,space,rom10,Arrays.copyOfRange(program,0x100000,0x110000));write(e,space,page+16*4,be(rom10,4));
        write(e,space,rom+0x2698,Arrays.copyOfRange(program,0x12698,0x12a98));write(e,space,page+4,be(rom,4));
        write(e,space,video,Files.readAllBytes(reference.resolve("before.video")));
        for(int i=0;i<3;i++)write(e,space,page+(0x90+i)*4,be(video+i*65536,4));
        long romf=sy.get("_startup_romf").getAsLong();write(e,space,romf,Arrays.copyOfRange(program,0xf0000,0x100000));write(e,space,page+15*4,be(romf,4));
        write(e,space,page+10*4,be(rom10,4));write(e,space,rom10+0xdcde,Arrays.copyOfRange(program,0xadcde,0xadcee));
        write(e,space,sy.get("_startup_actor_rom2").getAsLong(),Arrays.copyOfRange(program,0x20000,0x30000));write(e,space,sy.get("_startup_actor_rom10").getAsLong(),Arrays.copyOfRange(program,0x100000,0x110000));
        long rom1=sy.get("_startup_render_rom1").getAsLong();write(e,space,rom1,Arrays.copyOfRange(program,0x10000,0x20000));write(e,space,page+4,be(rom1,4));write(e,space,page+16*4,be(sy.get("_startup_actor_rom10").getAsLong(),4));
        long rom11=sy.get("_startup_sequence_rom11").getAsLong();write(e,space,rom11,Arrays.copyOfRange(program,0x110000,0x120000));write(e,space,page+17*4,be(rom11,4));
        byte[] r=new byte[84];for(int i=0;i<8;i++){System.arraycopy(be(before.get("D"+i).getAsLong(),4),0,r,i*4,4);System.arraycopy(be(before.get("A"+i).getAsLong(),4),0,r,32+i*4,4);}
        int sr=before.get("SR").getAsInt();int[] bits={4,8,1,2,16};for(int i=0;i<5;i++)System.arraycopy(be((sr&bits[i])!=0?1:0,4),0,r,64+i*4,4);write(e,space,cpu,r);
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_f_15206").getAsLong(),cpu));
        returned=false;for(int n=0;n<1000000;n++){if(t.getCounter().getOffset()==0x060ff100){returned=true;break;}t.stepInstruction();}
        if(!returned)throw new IllegalStateException("Translated 15206 did not return");
        byte[] actual=e.getSharedState().getVar(space,ram,65536,true,Reason.INSPECT),expected=Files.readAllBytes(reference.resolve("after.ram"));
        if(!Arrays.equals(actual,expected)){int at=0;while(actual[at]==expected[at])at++;throw new IllegalStateException("MAME RAM mismatch at "+Integer.toHexString(at));}
        byte[] output=e.getSharedState().getVar(space,cpu,84,true,Reason.INSPECT);
        for(int i=0;i<8;i++)if(word(output,i*4)!=after.get("D"+i).getAsLong() || word(output,32+i*4)!=after.get("A"+i).getAsLong())throw new IllegalStateException("MAME register mismatch index="+i);
        int actualCCR=0;for(int i=0;i<5;i++)if(word(output,64+i*4)!=0)actualCCR|=bits[i];int expectedCCR=after.get("SR").getAsInt()&31;
        if(actualCCR!=expectedCCR)throw new IllegalStateException("MAME CCR mismatch");
        if(word(e.getSharedState().getVar(space,sy.get("_punisher_lift_return_pc").getAsLong(),4,true,Reason.INSPECT),0)!=0x14df6)throw new IllegalStateException("Logical return mismatch");
        if(!Arrays.equals(Files.readAllBytes(reference.resolve("after.video")),e.getSharedState().getVar(space,video,0x30000,true,Reason.INSPECT)))throw new IllegalStateException("MAME graphics RAM mismatch");
        if(word(e.getSharedState().getVar(space,sy.get("_startup_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("State replay fault");
        JsonObject summary=new JsonObject();summary.addProperty("mame_video_bytes_compared",0x30000);summary.addProperty("passed",true);summary.addProperty("cases",1);summary.addProperty("mame_ram_match",true);summary.addProperty("mame_registers_match",true);summary.addProperty("mame_ccr_match",true);summary.addProperty("mame_extend",(expectedCCR&16)!=0);
        summary.addProperty("scope","Translated sprite format 04 routine 15206 replayed from MAME 0.289 initial service capture, full RAM/graphics RAM/register/CCR comparison. No Saturn hardware.");
        Files.writeString(root.resolve("work/lift-test/sequence4_mame_behavior.json"),summary.toString());println("PUNISHER_SEQUENCE_04_PASS MAME_15206=true X="+((expectedCCR&16)!=0));
    }
}
