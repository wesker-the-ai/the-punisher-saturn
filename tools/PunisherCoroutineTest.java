// Executes compiled SH-2 bytes. Native ABI tests, not arcade differential tests.
import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import java.nio.file.*;
import com.google.gson.*;

public class PunisherCoroutineTest extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/coroutine-test");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var space=h.getDefaultSpace();
        byte[] binary=Files.readAllBytes(out.resolve("test.bin"));
        write(e,space,0x06004000,binary);
        // Linker's BSS is not included in the flat binary.
        long bssStart=0x06004000+binary.length;
        int bssBytes=(int)(sy.get("_test_bss_end").getAsLong()-bssStart);
        write(e,space,bssStart,new byte[bssBytes]);
        int cases=0;
        for(int variant=0;variant<16;variant++) {
            long from=0x060e0000,to=from+64,stop=0x060f1000;
            byte[] ctx=new byte[36];
            for(int i=0;i<8;i++)System.arraycopy(be(i==7?0x060df000:0x12000000L+variant*256+i,4),0,ctx,i*4,4);
            System.arraycopy(be(stop,4),0,ctx,32,4);write(e,space,to,ctx);
            StringBuilder code=new StringBuilder("sr=0;");
            for(int i=0;i<16;i++)code.append("r"+i+"=0;");
            for(int i=8;i<15;i++)code.append(String.format("r%d=0x%x;",i,0x34000000L+variant*256+i));
            code.append(String.format("pc=0x%x;r4=0x%x;r5=0x%x;r15=0x060f0000;pr=0x060f2000;",sy.get("_punisher_coroutine_switch").getAsLong(),from,to));
            init(t,h,code.toString());runTo(t,stop);
            byte[] saved=e.getSharedState().getVar(space,from,36,true,Reason.INSPECT);
            for(int i=0;i<8;i++) {
                long expected=i==7?0x060f0000:0x34000000L+variant*256+i+8;
                long actual=word(t.getState().getVar(h.getRegister("r"+(i+8)),Reason.INSPECT),0);
                if(word(saved,i*4)!=expected || actual!=word(ctx,i*4))throw new IllegalStateException("Saved/restored register mismatch");
            }
            if(word(saved,32)!=0x060f2000)throw new IllegalStateException("PR mismatch");
            cases++;
        }
        // Two compiled C workers, each with its own stack, resume three times
        // and return through the finish trampoline on their fourth dispatch.
        write(e,space,bssStart,new byte[bssBytes]);
        init(t,h,String.format("pc=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_coroutine_test").getAsLong()));
        boolean returned=false;
        for(int n=0;n<50000;n++) {
            if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}
            t.stepInstruction();
        }
        long result=word(e.getSharedState().getVar(space,sy.get("_coroutine_result").getAsLong(),4,true,Reason.INSPECT),0);
        if(!returned || result!=0x600d)throw new IllegalStateException("Cooperative C test failed: "+result+" PC="+t.getCounter());
        cases++;
        Files.writeString(root.resolve("work/lift-test/coroutine_behavior.json"),"{\"passed\":true,\"cases\":"+cases+",\"scope\":\"16 register/stack switch cases and two compiled C workers across eight dispatches. SH-2 p-code only; no Saturn hardware or arcade integration.\"}");
        println("PUNISHER_COROUTINE_PASS cases="+cases);
    }
}
