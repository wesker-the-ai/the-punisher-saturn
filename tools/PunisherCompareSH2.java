// Host-only differential test: original 68k routine vs actual compiled SH-2.
// The p-code engines are testing tools; no interpreter is part of the Saturn target.
import ghidra.app.script.GhidraScript;
import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.emu.PcodeThread;
import ghidra.pcode.exec.SleighProgramCompiler;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import ghidra.program.model.address.AddressSpace;
import com.google.gson.*;
import java.nio.file.*;
import java.io.PrintWriter;
import java.util.Arrays;

public class PunisherCompareSH2 extends GhidraScript {
    byte[] be(long value, int size) {
        byte[] out=new byte[size];
        for(int i=0;i<size;i++) out[size-1-i]=(byte)(value >>> (i*8));
        return out;
    }
    long word(byte[] b,int offset) {
        long value=0;for(int i=0;i<4;i++) value=(value<<8)|(b[offset+i]&255);return value;
    }
    void write(PcodeEmulator emu, AddressSpace space,long address,byte[] data) {
        emu.getSharedState().setVar(space,address,data.length,true,data);
    }
    void init(PcodeThread<byte[]> thread,SleighLanguage lang,String source) {
        var lib=thread.getUseropLibrary();
        thread.getExecutor().execute(SleighProgramCompiler.compileProgram(lang,"case",source,lib),lib);
        thread.overrideContextWithDefault();thread.reInitialize();
    }
    void runTo(PcodeThread<byte[]> thread,long stop) {
        for(int i=0;i<1000;i++) {
            if(thread.getCounter().getOffset()==stop)return;
            thread.stepInstruction();
        }
        throw new IllegalStateException("Function did not return: "+thread.getCounter());
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]);
        JsonObject symbols=JsonParser.parseString(Files.readString(root.resolve("work/lift-test/symbols.json"))).getAsJsonObject();
        long ram=symbols.get("_RAMB").getAsLong(),cpu=symbols.get("_test_cpu").getAsLong();
        long page=symbols.get("_PAGE").getAsLong(),entry=symbols.get("entry").getAsLong();
        long io=symbols.get("_unexpected_io").getAsLong();
        SleighLanguage m68=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default"));
        SleighLanguage sh=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator source=new PcodeEmulator(m68),target=new PcodeEmulator(sh);
        var s=source.newThread();var t=target.newThread();
        AddressSpace sa=m68.getDefaultSpace(),ta=sh.getDefaultSpace();
        write(source,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));
        write(target,ta,symbols.get("image_base").getAsLong(),Files.readAllBytes(root.resolve("work/lift-test/test.bin")));
        write(target,ta,page+255*4,be(ram,4));
        int cases=0;
        for(int mode=0;mode<2;mode++)for(int value=0;value<256;value++) {
            byte[] state=new byte[65536];
            state[0x5b29]=(byte)value;state[0x5b26]=(byte)(mode*128);
            state[0x5b42]=(byte)(value^0xa5);state[0x5b41]=(byte)0x5a;
            write(source,sa,0xffff0000L,state);write(target,ta,ram,state);
            write(source,sa,0xff7000,be(0x1000,4));
            byte[] context=new byte[84];
            System.arraycopy(be(0x12345678,4),0,context,0,4);
            System.arraycopy(be(0x87654321L,4),0,context,4,4);
            System.arraycopy(be(0xffff8000L,4),0,context,32+5*4,4);
            write(target,ta,cpu,context);write(target,ta,io,be(0,4));
            init(s,m68,"PC=0x6b94; A5=0xffff8000; SP=0xff7000; D0=0x12345678; D1=0x87654321; SR=0x2000; XF=0;");
            StringBuilder shInit=new StringBuilder();
            for(int reg=0;reg<14;reg++)shInit.append("r"+reg+"=0; ");
            shInit.append(String.format("pc=0x%x; r14=0x%x; r15=0x060f0000; pr=0x060f1000; sr=0;",entry,cpu));
            init(t,sh,shInit.toString());
            runTo(s,0x1000);runTo(t,0x060f1000);
            byte[] a=source.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
            byte[] b=target.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            byte[] regs=target.getSharedState().getVar(ta,cpu,84,true,Reason.INSPECT);
            long d0=word(s.getState().getVar(m68.getRegister("D0"),Reason.INSPECT),0);
            long d1=word(s.getState().getVar(m68.getRegister("D1"),Reason.INSPECT),0);
            byte[] faults=target.getSharedState().getVar(ta,io,4,true,Reason.INSPECT);
            if(!Arrays.equals(a,b)||word(regs,0)!=d0||word(regs,4)!=d1||word(faults,0)!=0)
                throw new IllegalStateException("Mismatch at mode="+mode+" value="+value);
            cases++;
        }
        Path out=root.resolve("work/lift-test/behavior.json");
        Files.writeString(out,"{\"routine\":\"0x6b94\",\"cases\":"+cases+",\"passed\":true,\"scope\":\"RAM and D0/D1; CCR not compared; p-code engines, not Saturn hardware\"}");
        println("PUNISHER_SH2_DIFFERENTIAL_PASS cases="+cases);
    }
}
