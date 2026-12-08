import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import ghidra.program.model.address.AddressSpace;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

// ROM MOVEM + trap body / restore + RTS vs compiled SH-2 helpers.
// Trap entry/RTE are not emulated: their saved frame is supplied explicitly.
public class PunisherTaskCallCompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),image=root.resolve("work/coroutine-test");
        JsonObject sy=JsonParser.parseString(Files.readString(image.resolve("symbols.json"))).getAsJsonObject();
        SleighLanguage m=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default"));
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator se=new PcodeEmulator(m),te=new PcodeEmulator(h);
        var s=se.newThread();var t=te.newThread();
        AddressSpace sa=m.getDefaultSpace(),ta=h.getDefaultSpace();
        write(se,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));
        byte[] binary=Files.readAllBytes(image.resolve("test.bin"));write(te,ta,0x06004000,binary);
        long ram=sy.get("_call_ram").getAsLong(),cpu=sy.get("_call_cpu").getAsLong();
        StringBuilder zeros=new StringBuilder();for(int i=0;i<16;i++)zeros.append("r"+i+"=0;");
        init(t,h,zeros.toString());int cases=0;
        int[] delays={0,1,65535,32768};
        for(int kind=0;kind<2;kind++)for(int slot=0;slot<16;slot++)for(int v=0;v<4;v++) {
            byte[] state=new byte[65536],registers=new byte[84];long[] d=new long[8],a=new long[8];
            long sp=0xffff6000L+slot*0x100,returnPC=0x1100+v*2,sr=(slot+v*8)&31;
            for(int i=0;i<8;i++){d[i]=0x12340000L+slot*256+v*16+i;a[i]=0xabcd0000L+slot*256+v*16+i;}
            d[0]=0x87650000L+delays[v];a[5]=0xffff8000L;a[7]=sp;
            for(int i=0;i<8;i++) {
                System.arraycopy(be(d[i],4),0,registers,i*4,4);
                System.arraycopy(be(a[i],4),0,registers,32+i*4,4);
            }
            int off=0x4e00+slot*32;System.arraycopy(be(8,2),0,state,off,2);
            System.arraycopy(be(0xffff4e00L+slot*32,4),0,state,0x5004,4);
            System.arraycopy(be(returnPC,4),0,state,(int)(sp&65535),4);
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cpu,registers);
            StringBuilder source=new StringBuilder(String.format("PC=0x%x;SP=0x%x;XF=0;",kind==0?0xa06:0xa3c,sp));
            for(int i=0;i<8;i++)source.append(String.format("D%d=0x%x;",i,d[i]));
            for(int i=0;i<7;i++)source.append(String.format("A%d=0x%x;",i,a[i]));
            init(s,m,source.toString());runTo(s,kind==0?0xa0a:0xa40);
            long frameSP=word(s.getState().getVar(m.getRegister("SP"),Reason.INSPECT),0);
            byte[] trap=new byte[6];System.arraycopy(be(sr,2),0,trap,0,2);
            System.arraycopy(be(kind==0?0xa0c:0xa42,4),0,trap,2,4);write(se,sa,0xff7000,trap);
            init(s,m,String.format("PC=0x%x;SP=0xff7000;USP=0x%x;A5=0xffff8000;D0=0x%x;XF=0;",kind==0?0xa12:0xa48,frameSP,d[0]));
            runTo(s,kind==0?0xa38:0xa60);
            write(te,ta,0x060f0000,be(kind,4));
            init(t,h,String.format("pc=0x%x;r4=0x%x;r5=%d;r6=0x%x;r7=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_punisher_task_call_save").getAsLong(),ram,slot,cpu,sr));
            runTo(t,0x060f1000);
            byte[] expected=se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
            byte[] actual=te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            if(!Arrays.equals(expected,actual) || word(te.getSharedState().getVar(ta,cpu+60,4,true,Reason.INSPECT),0)!=frameSP)
                throw new IllegalStateException("Save mismatch kind="+kind+" slot="+slot+" variant="+v);
            cases++;
            // Dispatch would set state RUNNING. Compare only the restore body.
            write(te,ta,ram+off,be(8,2));write(se,sa,0xffff0000L+off,be(8,2));
            byte[] poison=new byte[84];Arrays.fill(poison,(byte)0xcd);write(te,ta,cpu,poison);
            init(s,m,String.format("PC=0x%x;SP=0x%x;XF=0;",kind==0?0xa0c:0xa42,frameSP));
            runTo(s,returnPC);
            write(te,ta,0x060f0000,be(0x060e0000,4));
            init(t,h,String.format("pc=0x%x;r4=0x%x;r5=%d;r6=0x%x;r7=0x060e0010;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_punisher_task_call_restore").getAsLong(),ram,slot,cpu));
            runTo(t,0x060f1000);
            byte[] restored=te.getSharedState().getVar(ta,cpu,84,true,Reason.INSPECT);
            for(int i=0;i<8;i++) {
                long dr=word(s.getState().getVar(m.getRegister("D"+i),Reason.INSPECT),0);
                long ar=word(s.getState().getVar(m.getRegister(i==7?"SP":"A"+i),Reason.INSPECT),0);
                if(word(restored,i*4)!=dr || word(restored,32+i*4)!=ar)throw new IllegalStateException("Restored register mismatch");
            }
            byte[] savedSR=te.getSharedState().getVar(ta,0x060e0000,2,true,Reason.INSPECT);
            long resumed=word(te.getSharedState().getVar(ta,0x060e0010,4,true,Reason.INSPECT),0);
            int[] bits={4,8,1,2,16};for(int i=0;i<5;i++)if(word(restored,64+i*4)!=((sr&bits[i])!=0?1:0))throw new IllegalStateException("CCR unpack mismatch");
            if(resumed!=returnPC || (((savedSR[0]&255)<<8)|(savedSR[1]&255))!=sr)throw new IllegalStateException("Return PC/SR mismatch");
            cases++;
        }
        // Integrated shared logical CPU, original frames and native switching.
        long bssEnd=sy.get("_test_bss_end").getAsLong();
        write(te,ta,0x06004000+binary.length,new byte[(int)(bssEnd-0x06004000-binary.length)]);
        init(t,h,String.format("pc=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_task_call_test").getAsLong()));
        boolean returned=false;for(int n=0;n<1500000;n++) {
            if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();
        }
        long result=word(te.getSharedState().getVar(ta,sy.get("_call_result").getAsLong(),4,true,Reason.INSPECT),0);
        if(!returned || result!=0x600d)throw new IllegalStateException("Integrated task call test failed result="+result+" PC="+t.getCounter());
        Files.writeString(root.resolve("work/lift-test/task_call_behavior.json"),"{\"passed\":true,\"cases\":257,\"rom_save_restore_cases\":256,\"native_integration_cases\":1,\"scope\":\"MOVEM/trap-body RAM and MOVEM/RTS registers vs ROM; explicit trap frame, CCR unpack checked against supplied SR. Two synthetic tasks share CPU through real SH-2 stack switches. No game loop/hardware.\"}");
        println("PUNISHER_TASK_CALL_PASS cases=257");
    }
}
