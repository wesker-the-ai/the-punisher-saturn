import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

// MAME supplies the independent source CPU result for serial EEPROM read 6D48.
public class PunisherSettingsCompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/settings-replay");
        Path reference=getScriptArgs().length>1?Path.of(getScriptArgs()[1]):root.resolve("work/settings-reference-01");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        JsonObject states=JsonParser.parseString(Files.readString(reference.resolve("states.json"))).getAsJsonObject(),before=states.getAsJsonObject("before"),after=states.getAsJsonObject("after");
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var space=h.getDefaultSpace();
        byte[] bin=Files.readAllBytes(out.resolve("test.bin"));write(e,space,0x06004000,bin);write(e,space,0x06004000+bin.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-bin.length)]);
        StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");init(t,h,zero.toString());
        boolean returned=false;
        byte[] seed=Files.readAllBytes(reference.resolve("nvram/punisher/eeprom"));if(seed.length!=128)throw new IllegalStateException("Seed size");
        write(e,space,sy.get("_eeprom_seed").getAsLong(),seed);
        init(t,h,String.format("pc=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_eeprom_seed_device").getAsLong()));
        for(int n=0;n<100000;n++){if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();}
        if(!returned)throw new IllegalStateException("Seed initialization did not return");
        long ram=sy.get("_RAMB").getAsLong(),cpu=sy.get("_decimal_cpu").getAsLong(),rom=sy.get("_decimal_rom0").getAsLong(),page=sy.get("_PAGE").getAsLong();
        write(e,space,ram,Files.readAllBytes(reference.resolve("before.ram")));byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));write(e,space,rom,Arrays.copyOfRange(program,0,65536));
        write(e,space,page,be(rom,4));write(e,space,page+255*4,be(ram,4));write(e,space,sy.get("_OPB").getAsLong(),be(rom,4));
        write(e,space,sy.get("_settings_roma").getAsLong(),Arrays.copyOfRange(program,0xa0000,0xb0000));write(e,space,page+10*4,be(sy.get("_settings_roma").getAsLong(),4));
        byte[] r=new byte[84];for(int i=0;i<8;i++){System.arraycopy(be(before.get("D"+i).getAsLong(),4),0,r,i*4,4);System.arraycopy(be(before.get("A"+i).getAsLong(),4),0,r,32+i*4,4);}
        int sr=before.get("SR").getAsInt();int[] bits={4,8,1,2,16};for(int i=0;i<5;i++)System.arraycopy(be((sr&bits[i])!=0?1:0,4),0,r,64+i*4,4);write(e,space,cpu,r);
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_6bea").getAsLong(),cpu));
        returned=false;for(int n=0;n<5000000;n++){if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();}
        if(!returned)throw new IllegalStateException("Translated 6BEA did not return");
        byte[] actual=e.getSharedState().getVar(space,ram,65536,true,Reason.INSPECT),expected=Files.readAllBytes(reference.resolve("after.ram"));
        Files.write(out.resolve("actual.ram"),actual); Files.write(out.resolve("device.bin"),e.getSharedState().getVar(space,sy.get("_eeprom_device").getAsLong(),140,true,Reason.INSPECT)); Files.write(out.resolve("fault.bin"),e.getSharedState().getVar(space,sy.get("_decimal_fault").getAsLong(),4,true,Reason.INSPECT));
        int ssp=before.get("SSP").getAsInt()&65535;
        // Native A92 preserves CCR directly; it does not materialize TRAP 8 supervisor frames.
        if(ssp<6)throw new IllegalStateException("Unexpected SSP");
        for(int i=ssp-6;i<ssp;i++)actual[i]=expected[i];
        if(!Arrays.equals(actual,expected)){int at=0;while(actual[at]==expected[at])at++;throw new IllegalStateException("MAME RAM mismatch at "+Integer.toHexString(at));}
        byte[] output=e.getSharedState().getVar(space,cpu,84,true,Reason.INSPECT);
        for(int i=0;i<8;i++)if(word(output,i*4)!=after.get("D"+i).getAsLong() || word(output,32+i*4)!=after.get("A"+i).getAsLong())throw new IllegalStateException("MAME register mismatch index="+i);
        int actualCCR=0;for(int i=0;i<5;i++)if(word(output,64+i*4)!=0)actualCCR|=bits[i];int expectedCCR=after.get("SR").getAsInt()&31;
        if(actualCCR!=expectedCCR)throw new IllegalStateException("MAME CCR mismatch");
        if(word(e.getSharedState().getVar(space,sy.get("_punisher_lift_return_pc").getAsLong(),4,true,Reason.INSPECT),0)!=0x6848)throw new IllegalStateException("Logical return mismatch");
        if(word(e.getSharedState().getVar(space,sy.get("_decimal_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("Native I/O fault");
        long sound=word(e.getSharedState().getVar(space,sy.get("_settings_sound_value").getAsLong(),4,true,Reason.INSPECT),0);
        if(sound!=(seed[16]==0?255:0))throw new IllegalStateException("Sound latch");
        byte[] erased=new byte[128];Arrays.fill(erased,(byte)255);write(e,space,sy.get("_eeprom_seed").getAsLong(),erased);
        init(t,h,String.format("pc=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_eeprom_seed_device").getAsLong()));
        boolean resetReturned=false;for(int n=0;n<100000;n++){if(t.getCounter().getOffset()==0x060f1000){resetReturned=true;break;}t.stepInstruction();}if(!resetReturned)throw new IllegalStateException("Reset seed");
        write(e,space,ram,Files.readAllBytes(reference.resolve("before.ram")));write(e,space,cpu,r);
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_6bea").getAsLong(),cpu));
        resetReturned=false;for(int n=0;n<10000000;n++){if(t.getCounter().getOffset()==0x060f1000){resetReturned=true;break;}t.stepInstruction();}
        if(!resetReturned)throw new IllegalStateException("Default settings initialization timed out");
        byte[] defaults=Arrays.copyOfRange(program,0xada72,0xadaf2);
        if(!Arrays.equals(defaults,e.getSharedState().getVar(space,sy.get("_eeprom_device").getAsLong(),128,true,Reason.INSPECT)))throw new IllegalStateException("Default EEPROM mismatch");
        if(!Arrays.equals(defaults,e.getSharedState().getVar(space,ram+0x306,128,true,Reason.INSPECT)))throw new IllegalStateException("Default RAM mismatch");
        int[] from={12,17,19,18,15,13,14,20,16},to={0x5b51,0x5b55,0x5b53,0x5b54,0x5b45,0x5b46,0x5b41,0x5b58,0x5b57};
        for(int i=0;i<from.length;i++)if(e.getSharedState().getVar(space,ram+to[i],1,true,Reason.INSPECT)[0]!=defaults[from[i]])throw new IllegalStateException("Default active field "+i);
        if(word(e.getSharedState().getVar(space,sy.get("_decimal_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("Reset I/O fault");
        JsonObject summary=new JsonObject();summary.addProperty("passed",true);summary.addProperty("cases",2);
        summary.addProperty("mame_routine_ram_match_except_trap_frame",true);summary.addProperty("excluded_supervisor_bytes",6);summary.addProperty("mame_registers_match",true);summary.addProperty("mame_ccr_match",true);
        summary.addProperty("scope","Translated settings loader 6BEA replayed from valid-signature MAME capture; erased-device reset checked separately at zero programming latency. RAM comparison excludes six supervisor TRAP frame bytes because native A92 preserves CCR without exception entry. No write timing, persistent storage or Saturn hardware validation.");
        Files.writeString(root.resolve("work/lift-test/settings_replay.json"),summary.toString());println("PUNISHER_SETTINGS_REPLAY_PASS MAME_6BEA=true default_reset=true");
    }
}
