import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;

public class PunisherEepromTest extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/eeprom-test");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var space=h.getDefaultSpace();
        byte[] bin=Files.readAllBytes(out.resolve("test.bin"));write(e,space,0x06004000,bin);
        write(e,space,0x06004000+bin.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-bin.length)]);
        StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");init(t,h,zero.toString());
        init(t,h,String.format("pc=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_eeprom_test").getAsLong()));
        boolean returned=false;for(int n=0;n<10000000;n++){if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();}
        long result=word(e.getSharedState().getVar(space,sy.get("_eeprom_test_result").getAsLong(),4,true,Reason.INSPECT),0);
        long cases=word(e.getSharedState().getVar(space,sy.get("_eeprom_test_cases").getAsLong(),4,true,Reason.INSPECT),0);
        if(!returned||result!=0x600d||cases!=389)throw new IllegalStateException("EEPROM failed cases="+cases+" result="+result);
        JsonObject report=new JsonObject();report.addProperty("passed",true);report.addProperty("cases",cases);
        report.addProperty("scope","SH-2 logical serial protocol tests: patterned reads, write protection, per-address writes/erase, aborted write and sequential wrap. No MAME comparison, programming latency, persistent storage or Saturn hardware validation.");
        Files.writeString(root.resolve("work/lift-test/eeprom_behavior.json"),report.toString());println("PUNISHER_EEPROM_PASS cases="+cases);
    }
}
