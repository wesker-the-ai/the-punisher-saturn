// Strict translated calls and the bounded real task 6770 -> 67A2.
import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import ghidra.program.model.address.AddressSpace;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

public class PunisherCallABICompare extends PunisherCompareSH2 {
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/call-abi-test");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        SleighLanguage m=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default"));
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator se=new PcodeEmulator(m),te=new PcodeEmulator(h);
        var s=se.newThread();var t=te.newThread();
        AddressSpace sa=m.getDefaultSpace(),ta=h.getDefaultSpace();
        byte[] binary=Files.readAllBytes(out.resolve("test.bin"));write(te,ta,0x06004000,binary);
        long bss=0x06004000+binary.length,end=sy.get("_test_bss_end").getAsLong();
        write(te,ta,bss,new byte[(int)(end-bss)]);
        long ram=sy.get("_RAMB").getAsLong(),cpu=sy.get("_abi_cpu").getAsLong();
        write(te,ta,sy.get("_PAGE").getAsLong()+255*4,be(ram,4));
        write(se,sa,0,Files.readAllBytes(out.resolve("fixture.bin")));
        StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");init(t,h,zero.toString());
        int cases=0;String[] flags={"ZF","NF","CF","VF","XF"};int[] flagBits={4,8,1,2,16};
        int[] entries={0x100,0x120,0x140};long[] values={0,0xffffffffL,0x7fffffffL,0x80000000L};
        for(int kind=0;kind<3;kind++)for(int f=0;f<32;f++)for(int alignment=0;alignment<2;alignment++)for(int v=0;v<(kind==2?4:1);v++) {
            long sp=0xffff6000L+alignment*2;
            byte[] state=new byte[65536],regs=new byte[84];
            System.arraycopy(be(0x1000,4),0,state,(int)(sp&65535),4);
            System.arraycopy(be(values[v],4),0,regs,0,4);
            System.arraycopy(be(0x160,4),0,regs,32,4);System.arraycopy(be(sp,4),0,regs,60,4);
            for(int i=0;i<5;i++)System.arraycopy(be((f&flagBits[i])!=0?1:0,4),0,regs,64+i*4,4);
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cpu,regs);
            write(te,ta,sy.get("_abi_fault").getAsLong(),be(0,4));
            StringBuilder source=new StringBuilder(String.format("PC=0x%x;SP=0x%x;",entries[kind],sp));
            for(int i=0;i<8;i++)source.append(String.format("D%d=0x%x;",i,i==0?values[v]:0));
            for(int i=0;i<7;i++)source.append(String.format("A%d=0x%x;",i,i==0?0x160:0));
            for(int i=0;i<5;i++)source.append(flags[i]+"="+((f&flagBits[i])!=0?1:0)+";");
            init(s,m,source.toString());
            init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_"+Integer.toHexString(entries[kind])).getAsLong(),cpu));
            runTo(s,0x1000);runTo(t,0x060f1000);
            byte[] a=se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),b=te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
            byte[] actual=te.getSharedState().getVar(ta,cpu,84,true,Reason.INSPECT);
            if(!Arrays.equals(a,b))throw new IllegalStateException("Call stack RAM mismatch kind="+kind+" alignment="+alignment);
            for(int i=0;i<8;i++) {
                long dr=word(s.getState().getVar(m.getRegister("D"+i),Reason.INSPECT),0);
                long ar=word(s.getState().getVar(m.getRegister(i==7?"SP":"A"+i),Reason.INSPECT),0);
                if(word(actual,i*4)!=dr || word(actual,32+i*4)!=ar)throw new IllegalStateException("Call register mismatch");
            }
            for(int i=0;i<5;i++) {
                int value=s.getState().getVar(m.getRegister(flags[i]),Reason.INSPECT)[0]&1;
                if(word(actual,64+i*4)!=value)throw new IllegalStateException("CCR mismatch kind="+kind+" flag="+flags[i]);
            }
            if(word(te.getSharedState().getVar(ta,sy.get("_abi_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("Call boundary fault");
            cases++;
        }
        // A modified nested return cannot be represented as an ordinary C
        // return. Verify a diagnostic rather than an incorrect continuation.
        byte[] modified=new byte[65536],modifiedCPU=new byte[84];
        System.arraycopy(be(0x1000,4),0,modified,0x6000,4);
        System.arraycopy(be(0xffff6000L,4),0,modifiedCPU,60,4);
        write(se,sa,0xffff0000L,modified);write(te,ta,ram,modified);write(te,ta,cpu,modifiedCPU);
        write(te,ta,sy.get("_abi_fault").getAsLong(),be(0,4));
        init(s,m,"PC=0x200;SP=0xffff6000;XF=0;NF=0;ZF=0;VF=0;CF=0;");
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_f_200").getAsLong(),cpu));
        runTo(s,0x220);runTo(t,0x060f1000);
        long fault=word(te.getSharedState().getVar(ta,sy.get("_abi_fault").getAsLong(),4,true,Reason.INSPECT),0);
        if(fault!=0x220)throw new IllegalStateException("Modified nested return was not diagnosed");
        // Execute the actual translated first task with a native wait gate.
        write(te,ta,bss,new byte[(int)(end-bss)]);
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060f0000;pr=0x060f1000;sr=0;",sy.get("_first_task_test").getAsLong(),cpu));
        boolean returned=false;for(int n=0;n<3000000;n++) {
            if(t.getCounter().getOffset()==0x060f1000){returned=true;break;}t.stepInstruction();
        }
        long result=word(te.getSharedState().getVar(ta,sy.get("_abi_result").getAsLong(),4,true,Reason.INSPECT),0);
        if(!returned || result!=0x600d)throw new IllegalStateException("First task integration failed result="+result+" PC="+t.getCounter());
        write(se,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));
        byte[] initial=new byte[65536];System.arraycopy(be(8,2),0,initial,0x4e20,2);
        System.arraycopy(be(0x6770,4),0,initial,0x4e26,4);System.arraycopy(be(0xffff4e20L,4),0,initial,0x5004,4);
        write(se,sa,0xffff0000L,initial);
        // Ghidra's 32-bit memory space does not mirror the board's 24-bit
        // work RAM. User USP is 00FFxxxx while A5 addresses FFFFxxxx.
        write(se,sa,0x00ff0000L,initial);
        StringBuilder source=new StringBuilder("PC=0x6770;SP=0xff51ea;XF=0;NF=0;ZF=0;VF=0;CF=0;");
        for(int i=0;i<8;i++)source.append("D"+i+"=0;");for(int i=0;i<7;i++)source.append("A"+i+"=0;");
        init(s,m,source.toString());runTo(s,0xa0a);
        long frameSP=word(s.getState().getVar(m.getRegister("SP"),Reason.INSPECT),0);
        byte[] frameBytes=se.getSharedState().getVar(sa,frameSP,64,true,Reason.INSPECT);
        write(se,sa,0xffff0000L+(frameSP&65535),frameBytes);
        byte[] trap=new byte[6];System.arraycopy(be(0xa0c,4),0,trap,2,4);write(se,sa,0xff7000,trap);
        init(s,m,String.format("PC=0xa12;SP=0xff7000;USP=0x%x;A5=0xffff8000;D0=1;XF=0;",frameSP));runTo(s,0xa38);
        byte[] expectedPause=se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
        byte[] pause=te.getSharedState().getVar(ta,sy.get("_abi_paused_ram").getAsLong(),65536,true,Reason.INSPECT);
        if(!Arrays.equals(expectedPause,pause))throw new IllegalStateException("Real first task pause RAM mismatch");
        // One tick makes WAIT(1) READY; dispatch marks it RUNNING.
        write(se,sa,0xffff4e20L,be(8,2));write(se,sa,0xffff4e22L,be(0,2));
        init(s,m,String.format("PC=0xa0c;SP=0x%x;XF=0;NF=0;ZF=0;VF=0;CF=0;",frameSP));runTo(s,0x67a2);
        byte[] expectedFinal=se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT);
        byte[] finalRAM=te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT);
        if(!Arrays.equals(expectedFinal,finalRAM))throw new IllegalStateException("Real first task final RAM mismatch");
        byte[] finalCPU=te.getSharedState().getVar(ta,cpu,84,true,Reason.INSPECT);
        for(int i=0;i<8;i++) {
            long dr=word(s.getState().getVar(m.getRegister("D"+i),Reason.INSPECT),0);
            long ar=word(s.getState().getVar(m.getRegister(i==7?"SP":"A"+i),Reason.INSPECT),0);
            if(word(finalCPU,i*4)!=dr || word(finalCPU,32+i*4)!=ar)throw new IllegalStateException("Real task final registers mismatch");
        }
        Files.writeString(root.resolve("work/lift-test/call_abi_behavior.json"),"{\"passed\":true,\"cases\":"+(cases+2)+",\"fixture_cases\":"+cases+",\"modified_return_diagnosed\":true,\"real_first_task_segment\":\"6770 -> A06 sleep(1) -> 67A2\",\"pause_ram_match\":true,\"final_ram_and_registers_match\":true,\"scope\":\"Strict translated calls/returns and all CCR flags in synthetic fixtures. Real task prefix through one native suspend/resume; trap frame explicit; 67A2 stop hook. No whole boot or Saturn hardware.\"}");
        println("PUNISHER_CALL_ABI_PASS fixtures="+cases+" real_first_task_segment=true");
    }
}
