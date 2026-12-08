// Host-only: actual ROM scan/dispatch versus the compiled native helpers.
import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import ghidra.program.model.address.AddressSpace;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

public class PunisherDispatchCompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]);
        Path image=root.resolve("work/dispatch-test");
        JsonObject sy=JsonParser.parseString(Files.readString(image.resolve("symbols.json"))).getAsJsonObject();
        SleighLanguage m=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default"));
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator se=new PcodeEmulator(m),te=new PcodeEmulator(h);
        var s=se.newThread();var t=te.newThread();
        init(t,h,"r0=0;r1=0;r2=0;r3=0;r4=0;r5=0;r6=0;r7=0;r8=0;r9=0;r10=0;r11=0;r12=0;r13=0;r14=0;r15=0;");
        AddressSpace sa=m.getDefaultSpace(),ta=h.getDefaultSpace();
        write(se,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));
        write(te,ta,sy.get("image_base").getAsLong(),Files.readAllBytes(image.resolve("test.bin")));
        long ram=sy.get("_RAMB").getAsLong();int cases=0;
        int[] states={0,1,4,8,12,16,3,65535};
        for(int pattern=0;pattern<40;pattern++)for(int first=0;first<=16;first++) {
            byte[] state=new byte[65536];
            for(int slot=0;slot<16;slot++) {
                int value=pattern<16?(slot==pattern?4:1):pattern==16?0:states[(slot*7+pattern)%states.length];
                System.arraycopy(be(value,2),0,state,0x4e00+slot*32,2);
            }
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);
            int expected=16;
            if(first<16) {
                init(s,m,String.format("PC=0x8b8; A5=0xffff8000; A0=0x%x; D0=%d; SP=0xff7000; XF=0;",0xffff4e00L+first*32,15-first));
                boolean stopped=false;
                for(int n=0;n<1000;n++) {
                    long pc=s.getCounter().getOffset();
                    if(pc==0x924 || pc==0x8ce) {
                        if(pc==0x924)expected=(int)((word(s.getState().getVar(m.getRegister("A0"),Reason.INSPECT),0)-0xffff4e00L)/32);
                        stopped=true;break;
                    }
                    s.stepInstruction();
                }
                if(!stopped)throw new IllegalStateException("ROM scan did not stop");
            }
            init(t,h,String.format("pc=0x%x; r4=0x%x; r5=%d; r15=0x060f0000; pr=0x060f1000; sr=0;",sy.get("_punisher_tasks_find_dispatch").getAsLong(),ram,first));
            runTo(t,0x060f1000);
            long result=word(t.getState().getVar(h.getRegister("r0"),Reason.INSPECT),0);
            if(result!=expected || !Arrays.equals(state,te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT)))
                throw new IllegalStateException("Selection mismatch first="+first+" pattern="+pattern);
            cases++;
        }
        int[] status={4,8,12,16},stops={0x968,0x968,0x97e,0x94a};
        for(int kind=0;kind<4;kind++)for(int slot=0;slot<16;slot++) {
            byte[] state=new byte[65536];int off=0x4e00+slot*32;
            System.arraycopy(be(status[kind],2),0,state,off,2);
            System.arraycopy(be(0x1234,2),0,state,off+4,2);
            System.arraycopy(be(0x6770+slot*2,4),0,state,off+6,4);
            System.arraycopy(be(0xff5700+slot*16,4),0,state,off+10,4);
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);
            byte[] context=new byte[12];Arrays.fill(context,(byte)0xa5);write(te,ta,0x060e0000,context);
            init(s,m,String.format("PC=0x930; A5=0xffff8000; A0=0x%x; D1=%d; D0=%d; SP=0xff7000; USP=0; XF=0;",0xffff4e00L+slot*32,status[kind],15-slot));
            init(t,h,String.format("pc=0x%x; r4=0x%x; r5=%d; r6=0x060e0000; r15=0x060f0000; pr=0x060f1000; sr=0;",sy.get("_punisher_task_dispatch").getAsLong(),ram,slot));
            runTo(s,stops[kind]);runTo(t,0x060f1000);
            byte[] a=se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
            byte[] b=te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            byte[] out=te.getSharedState().getVar(ta,0x060e0000,12,true,Reason.INSPECT);
            if(!Arrays.equals(a,b))throw new IllegalStateException("Dispatch RAM mismatch kind="+kind+" slot="+slot);
            if(kind==3) {
                if(!Arrays.equals(context,out))throw new IllegalStateException("Held task changed context");
            } else {
                long pc,sr;
                if(kind==2){pc=word(s.getState().getVar(m.getRegister("A1"),Reason.INSPECT),0);sr=0;}
                else {
                    long sp=word(s.getState().getVar(m.getRegister("SP"),Reason.INSPECT),0);
                    byte[] frame=se.getSharedState().getVar(sa,sp,6,true,Reason.INSPECT);
                    pc=word(frame,2);sr=((frame[0]&255)<<8)|(frame[1]&255);
                }
                long usp=word(s.getState().getVar(m.getRegister("USP"),Reason.INSPECT),0);
                if(word(out,0)!=pc || word(out,4)!=usp || (((out[8]&255)<<8)|(out[9]&255))!=sr)
                    throw new IllegalStateException("Dispatch context mismatch");
            }
            cases++;
        }
        Files.writeString(root.resolve("work/lift-test/dispatch_behavior.json"),"{\"passed\":true,\"cases\":"+cases+",\"scope\":\"ROM selection and dispatch publication/context vs compiled SH-2. No live coroutine switch, interrupt gates or frame scheduling.\"}");
        println("PUNISHER_DISPATCH_PASS cases="+cases);
    }
}
