// Host-only checks of native task-record transitions against the ROM handlers.
import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import ghidra.program.model.address.AddressSpace;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

public class PunisherTaskCompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]);
        JsonObject symbols=JsonParser.parseString(Files.readString(root.resolve("work/lift-test/symbols.json"))).getAsJsonObject();
        SleighLanguage m68=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default"));
        SleighLanguage sh=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator source=new PcodeEmulator(m68),target=new PcodeEmulator(sh);
        var s=source.newThread();var t=target.newThread();
        AddressSpace sa=m68.getDefaultSpace(),ta=sh.getDefaultSpace();
        write(source,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));
        write(target,ta,symbols.get("image_base").getAsLong(),Files.readAllBytes(root.resolve("work/lift-test/test.bin")));
        long ram=symbols.get("_RAMB").getAsLong();
        String[] names={"create","cancel","hold","wake","sleep","yield"};
        int[] starts={0x9ce,0x9fa,0xa6c,0xa82,0xa12,0xa48},stops={0x9de,0xa04,0xa78,0xa90,0xa38,0xa60};
        int[] values={0,1,65535,0x8000};
        int cases=0;
        for(int op=0;op<names.length;op++)for(int slot=0;slot<16;slot++)for(int variant=0;variant<4;variant++) {
            byte[] state=new byte[65536];
            for(int i=0;i<0x200;i++)state[0x4e00+i]=(byte)(i*13+slot+variant*37);
            long slotPointer=0xffff4e00L+slot*32;
            System.arraycopy(be(slotPointer,4),0,state,0x5004,4);
            write(source,sa,0xffff0000L,state);write(target,ta,ram,state);
            long pc=0x6770+variant*2,arg=op==0?pc:values[variant];
            long userSP=0xff5aaa-slot*0xa0,savedSR=0x2000+variant*4;
            byte[] context=new byte[12];
            System.arraycopy(be(pc,4),0,context,0,4);
            System.arraycopy(be(userSP,4),0,context,4,4);
            System.arraycopy(be(savedSR,2),0,context,8,2);
            write(target,ta,0x060e0000,context);
            byte[] trapFrame=new byte[6];
            System.arraycopy(be(savedSR,2),0,trapFrame,0,2);
            System.arraycopy(be(pc,4),0,trapFrame,2,4);
            write(source,sa,0xff7000,trapFrame);
            if(op>=4)arg=0x060e0000;
            long d0=op==4?values[variant]:slot*32;
            init(s,m68,String.format("PC=0x%x; A5=0xffff8000; SP=0xff7000; USP=0x%x; D0=0x%x; D1=0x%x; A0=0x%x; XF=0;",starts[op],userSP,d0,values[variant],pc));
            StringBuilder initTarget=new StringBuilder();
            for(int reg=0;reg<16;reg++)initTarget.append("r"+reg+"=0; ");
            initTarget.append(String.format("pc=0x%x; r4=0x%x; r5=%d; r6=0x%x; r7=0x%x; r15=0x060f0000; pr=0x060f1000; sr=0;",
                symbols.get("_punisher_task_"+names[op]).getAsLong(),ram,slot,arg,values[variant]));
            init(t,sh,initTarget.toString());
            runTo(s,stops[op]);runTo(t,0x060f1000);
            byte[] a=source.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
            byte[] b=target.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            if(!Arrays.equals(a,b))throw new IllegalStateException("Task mismatch: "+names[op]+" slot="+slot+" variant="+variant);
            cases++;
        }
        int[] states={0,1,4,8,12,16};
        for(int pattern=0;pattern<24;pattern++) {
            byte[] state=new byte[65536];
            for(int slot=0;slot<16;slot++) {
                int off=0x4e00+slot*32;
                System.arraycopy(be(states[(slot+pattern)%states.length],2),0,state,off,2);
                System.arraycopy(be(values[(slot/6+pattern)%4],2),0,state,off+2,2);
            }
            write(source,sa,0xffff0000L,state);write(target,ta,ram,state);
            init(s,m68,"PC=0xb6a; A5=0xffff8000; SP=0xff7000; D0=0; A0=0; XF=0;");
            StringBuilder initTarget=new StringBuilder();
            for(int reg=0;reg<16;reg++)initTarget.append("r"+reg+"=0; ");
            initTarget.append(String.format("pc=0x%x; r4=0x%x; r15=0x060f0000; pr=0x060f1000; sr=0;",symbols.get("_punisher_tasks_tick").getAsLong(),ram));
            init(t,sh,initTarget.toString());runTo(s,0xb92);runTo(t,0x060f1000);
            byte[] a=source.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
            byte[] b=target.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            if(!Arrays.equals(a,b))throw new IllegalStateException("Timer mismatch: pattern="+pattern);
            cases++;
        }
        int[] resumeStates={4,8,12},resumeStarts={0x954,0x95a,0x96a},resumeStops={0x968,0x968,0x97e};
        for(int kind=0;kind<3;kind++)for(int slot=0;slot<16;slot++)for(int variant=0;variant<4;variant++) {
            byte[] state=new byte[65536];int off=0x4e00+slot*32;
            long pc=0x6770+variant*2,userSP=0xff5700+variant*16,savedSR=0x2300+variant*2;
            System.arraycopy(be(resumeStates[kind],2),0,state,off,2);
            System.arraycopy(be(savedSR,2),0,state,off+4,2);
            System.arraycopy(be(pc,4),0,state,off+6,4);
            System.arraycopy(be(userSP,4),0,state,off+10,4);
            write(source,sa,0xffff0000L,state);write(target,ta,ram,state);
            write(target,ta,0x060e0000,new byte[12]);
            init(s,m68,String.format("PC=0x%x; A5=0xffff8000; A0=0x%x; SP=0xff7000; USP=0; D0=%d; XF=0;",resumeStarts[kind],0xffff4e00L+slot*32,15-slot));
            StringBuilder initTarget=new StringBuilder();
            for(int reg=0;reg<16;reg++)initTarget.append("r"+reg+"=0; ");
            initTarget.append(String.format("pc=0x%x; r4=0x%x; r5=%d; r6=0x060e0000; r15=0x060f0000; pr=0x060f1000; sr=0;",symbols.get("_punisher_task_resume").getAsLong(),ram,slot));
            init(t,sh,initTarget.toString());runTo(s,resumeStops[kind]);runTo(t,0x060f1000);
            byte[] a=source.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
            byte[] b=target.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            byte[] context=target.getSharedState().getVar(ta,0x060e0000,12,true,Reason.INSPECT);
            long expectedUSP=word(s.getState().getVar(m68.getRegister("USP"),Reason.INSPECT),0);
            long expectedPC,expectedSR;
            if(kind==2) {expectedPC=word(s.getState().getVar(m68.getRegister("A1"),Reason.INSPECT),0);expectedSR=0;}
            else {
                long sp=word(s.getState().getVar(m68.getRegister("SP"),Reason.INSPECT),0);
                byte[] frame=source.getSharedState().getVar(sa,sp,6,true,Reason.INSPECT);
                expectedSR=((frame[0]&255)<<8)|(frame[1]&255);expectedPC=word(frame,2);
            }
            long sr=((context[8]&255)<<8)|(context[9]&255);
            if(!Arrays.equals(a,b)||word(context,0)!=expectedPC||word(context,4)!=expectedUSP||sr!=expectedSR)
                throw new IllegalStateException("Resume mismatch: kind="+kind+" slot="+slot+" variant="+variant);
            cases++;
        }
        Files.writeString(root.resolve("work/lift-test/task_behavior.json"),
            "{\"cases\":"+cases+",\"operations\":[\"create\",\"cancel\",\"hold\",\"wake\",\"sleep\",\"yield\",\"tick\",\"resume\"],\"passed\":true,\"scope\":\"Full work RAM and prepared resume PC/USP/SR; handler bodies vs compiled SH-2 helpers. Actual context switching, timer gates and CCR excluded.\"}");
        println("PUNISHER_TASK_DIFFERENTIAL_PASS cases="+cases);
    }
}
