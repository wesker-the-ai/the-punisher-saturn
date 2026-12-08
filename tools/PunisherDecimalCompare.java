import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

// MAME supplies the independent source CPU result for 6936 (including SBCD).
public class PunisherDecimalCompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/decimal-test");
        Path reference=getScriptArgs().length>1?Path.of(getScriptArgs()[1]):root.resolve("work/decimal-reference-05");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        JsonObject states=JsonParser.parseString(Files.readString(reference.resolve("states.json"))).getAsJsonObject(),before=states.getAsJsonObject("before"),after=states.getAsJsonObject("after");
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var space=h.getDefaultSpace();
        byte[] bin=Files.readAllBytes(out.resolve("test.bin"));write(e,space,0x06004000,bin);write(e,space,0x06004000+bin.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-bin.length)]);
        StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");init(t,h,zero.toString());
        init(t,h,String.format("pc=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_decimal_test").getAsLong()));
        boolean returned=false;for(int n=0;n<10000000;n++){if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();}
        long result=word(e.getSharedState().getVar(space,sy.get("_decimal_test_result").getAsLong(),4,true,Reason.INSPECT),0),cases=word(e.getSharedState().getVar(space,sy.get("_decimal_test_cases").getAsLong(),4,true,Reason.INSPECT),0);
        if(!returned||result!=0x600d||cases!=40000)throw new IllegalStateException("Decimal arithmetic test failed cases="+cases+" result="+result);
        long ram=sy.get("_RAMB").getAsLong(),cpu=sy.get("_decimal_cpu").getAsLong(),rom=sy.get("_decimal_rom0").getAsLong(),page=sy.get("_PAGE").getAsLong();
        write(e,space,ram,Files.readAllBytes(reference.resolve("before.ram")));byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));write(e,space,rom,Arrays.copyOfRange(program,0,65536));
        write(e,space,page,be(rom,4));write(e,space,page+255*4,be(ram,4));write(e,space,sy.get("_OPB").getAsLong(),be(rom,4));
        byte[] r=new byte[84];for(int i=0;i<8;i++){System.arraycopy(be(before.get("D"+i).getAsLong(),4),0,r,i*4,4);System.arraycopy(be(before.get("A"+i).getAsLong(),4),0,r,32+i*4,4);}
        int sr=before.get("SR").getAsInt();int[] bits={4,8,1,2,16};for(int i=0;i<5;i++)System.arraycopy(be((sr&bits[i])!=0?1:0,4),0,r,64+i*4,4);write(e,space,cpu,r);
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_6936").getAsLong(),cpu));
        returned=false;for(int n=0;n<200000;n++){if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();}
        if(!returned)throw new IllegalStateException("Translated 6936 did not return");
        byte[] actual=e.getSharedState().getVar(space,ram,65536,true,Reason.INSPECT),expected=Files.readAllBytes(reference.resolve("after.ram"));
        if(!Arrays.equals(actual,expected)){int at=0;while(actual[at]==expected[at])at++;throw new IllegalStateException("MAME RAM mismatch at "+Integer.toHexString(at));}
        byte[] output=e.getSharedState().getVar(space,cpu,84,true,Reason.INSPECT);
        for(int i=0;i<8;i++)if(word(output,i*4)!=after.get("D"+i).getAsLong() || word(output,32+i*4)!=after.get("A"+i).getAsLong())throw new IllegalStateException("MAME register mismatch index="+i);
        int actualCCR=0;for(int i=0;i<5;i++)if(word(output,64+i*4)!=0)actualCCR|=bits[i];int expectedCCR=after.get("SR").getAsInt()&31;
        if((actualCCR&0x15)!=(expectedCCR&0x15))throw new IllegalStateException("MAME defined SBCD flags mismatch");
        if(word(e.getSharedState().getVar(space,sy.get("_punisher_lift_return_pc").getAsLong(),4,true,Reason.INSPECT),0)!=0x6836)throw new IllegalStateException("Logical return mismatch");
        JsonObject summary=new JsonObject();summary.addProperty("passed",true);summary.addProperty("cases",40001);summary.addProperty("sbcd_cases",20000);summary.addProperty("abcd_cases",20000);summary.addProperty("valid_bcd_cases",40000);summary.addProperty("mame_routine_ram_match",true);summary.addProperty("mame_registers_match",true);summary.addProperty("mame_czx_match",true);summary.addProperty("undefined_nv_also_match",(actualCCR&10)==(expectedCCR&10));summary.addProperty("scope","Native SH-2 arithmetic exhaustively checked for valid packed BCD; translated routine 6936 replayed from MAME breakpoint snapshots with main CPU interrupts masked. No invalid BCD digits or Saturn hardware.");
        Files.writeString(root.resolve("work/lift-test/decimal_behavior.json"),summary.toString());println("PUNISHER_DECIMAL_PASS valid_bcd=40000 MAME_6936=true");
    }
}
