import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.program.model.lang.LanguageID;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

public class PunisherInputCompare extends PunisherStartupCompare {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/input-test"),reference=getScriptArgs().length>1?Path.of(getScriptArgs()[1]):root.resolve("work/input-reference-02");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        SleighLanguage m=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default")),h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator se=new PcodeEmulator(m),te=new PcodeEmulator(h);var s=se.newThread();var t=te.newThread();var sa=m.getDefaultSpace();var ta=h.getDefaultSpace();
        write(se,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));byte[] bin=Files.readAllBytes(out.resolve("test.bin"));write(te,ta,0x06004000,bin);
        write(te,ta,0x06004000+bin.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-bin.length)]);
        long ram=sy.get("_RAMB").getAsLong(),cr=sy.get("_decimal_cpu").getAsLong(),page=sy.get("_PAGE").getAsLong(),latch=sy.get("_input_latches").getAsLong();
        write(te,ta,page+255*4,be(ram,4));StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");init(t,h,zero.toString());
        int[] players={0xffff,0,0xfffe,0xfffd,0xfffb,0xfff7,0xffef,0xffdf,0xfeff,0xfdff,0xfbff,0xf7ff,0xefff,0xdfff,0xcfcf,0x3f3f},systems={255,0,254,253,251,247,223,191};int cases=0;
        for(int p:players)for(int sys:systems)for(int v=0;v<8;v++){
            byte[] state=new byte[65536],r=new byte[84];for(int i=0x5b00;i<0x5c00;i++)state[i]=(byte)(i*13+v*17);
            state[0x5b40]=(byte)(v&1);state[0x5b4e]=(byte)((v>>1)&1);state[0x5b3d]=(byte)((v>>1)&3);state[0x5b3c]=(byte)((v>>2)&1);state[0x5b27]=(byte)((v&1)*128);
            long sp=0xffff6000L+(v&1)*2;System.arraycopy(be(0x1000,4),0,state,(int)(sp&65535),4);
            for(int i=0;i<8;i++){System.arraycopy(be(0x12340000L+v*256+i,4),0,r,i*4,4);System.arraycopy(be(0xabcd0000L+v*256+i,4),0,r,32+i*4,4);}
            System.arraycopy(be(0xffff8000L,4),0,r,52,4);System.arraycopy(be(sp,4),0,r,60,4);for(int i=0;i<5;i++)System.arraycopy(be(((v*5)&flagMasks[i])!=0?1:0,4),0,r,64+i*4,4);
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cr,r);write(se,sa,0x800000,be(p,2));write(se,sa,0x800018,be(sys,1));setCPU(s,m,r,0xc3a);
            init(t,h,String.format("pc=0x%x;r4=0x%x;r5=%d;r6=%d;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_punisher_inputs_latch").getAsLong(),latch,sys,p));runTo(t,0x060f1000);
            for(String n:new String[]{"_input_reads8","_input_reads16","_decimal_fault"})write(te,ta,sy.get(n).getAsLong(),be(0,4));
            init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_c3a").getAsLong(),cr));runTo(s,0x1000);runLong(t,0x060f1000,5000);
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Input RAM");equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Input CPU");
            if(word(te.getSharedState().getVar(ta,sy.get("_decimal_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("Unexpected input port");
            for(String n:new String[]{"_input_reads8","_input_reads16"})if(word(te.getSharedState().getVar(ta,sy.get(n).getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Unexpected input read count");cases++;
        }
        JsonObject states=JsonParser.parseString(Files.readString(reference.resolve("states.json"))).getAsJsonObject(),before=states.getAsJsonObject("before"),after=states.getAsJsonObject("after");
        byte[] input=new byte[84];for(int i=0;i<8;i++){System.arraycopy(be(before.get("D"+i).getAsLong(),4),0,input,i*4,4);System.arraycopy(be(before.get("A"+i).getAsLong(),4),0,input,32+i*4,4);}int sr=before.get("SR").getAsInt();for(int i=0;i<5;i++)System.arraycopy(be((sr&flagMasks[i])!=0?1:0,4),0,input,64+i*4,4);
        write(te,ta,ram,Files.readAllBytes(reference.resolve("before.ram")));write(te,ta,cr,input);
        init(t,h,String.format("pc=0x%x;r4=0x%x;r5=%d;r6=%d;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_punisher_inputs_latch").getAsLong(),latch,before.get("PORT_SYSTEM").getAsInt(),before.get("PORT_PLAYERS").getAsInt()));runTo(t,0x060f1000);
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_c3a").getAsLong(),cr));runLong(t,0x060f1000,5000);
        equal(Files.readAllBytes(reference.resolve("after.ram")),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"MAME input RAM");byte[] output=te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT);
        for(int i=0;i<8;i++)if(word(output,i*4)!=after.get("D"+i).getAsLong()||word(output,32+i*4)!=after.get("A"+i).getAsLong())throw new IllegalStateException("MAME input register mismatch");
        for(int i=0;i<5;i++)if(word(output,64+i*4)!=((after.get("SR").getAsInt()&flagMasks[i])!=0?1:0))throw new IllegalStateException("MAME input CCR mismatch");
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",cases+1);result.addProperty("matrix_cases",cases);result.addProperty("mame_replay",true);result.addProperty("scope","Translated C3A vs original bytes for raw input patterns/flags; full MAME replay. Raw board latches, no Saturn pad driver or hardware test.");
        Files.writeString(root.resolve("work/lift-test/input_behavior.json"),result.toString());println("PUNISHER_INPUT_PASS matrix="+cases+" MAME=true");
    }
}
