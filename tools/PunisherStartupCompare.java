// Bounded startup of four real tasks; no substituted gameplay routines.
import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.emu.PcodeThread;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import ghidra.program.model.address.AddressSpace;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

public class PunisherStartupCompare extends PunisherCompareSH2 {
    boolean seedOnly(){return false;}
    boolean videoMode(){return false;}
    boolean paletteMode(){return false;}
    boolean decimalMode(){return false;}
    boolean inputMode(){return false;}
    boolean settingsMode(){return false;}
    boolean bootstrapMode(){return false;}
    boolean presentationMode(){return false;}
    boolean handoffMode(){return false;}
    boolean sceneMode(){return false;}
    boolean indexedMode(){return false;}
    boolean recordsMode(){return false;}
    boolean rollMode(){return false;}
    boolean panelsMode(){return false;}
    boolean sequenceMode(){return false;}
    int walkLimit(){return sequenceMode()?420:52;}
    int walkPauseLimit(){return sequenceMode()?422:52;}
    boolean walkMode(){return false;}
    boolean sourceWalkDone;int sourceWalkEntries,sourceRenderCalls;
    final java.util.List<byte[]> walkVideoFrames=new java.util.ArrayList<>(),walkRamFrames=new java.util.ArrayList<>();
    boolean renderMode(){return false;}
    byte[] expectedRenderEntry;boolean observedRenderEntry;int sourceRenderEntryTicks;
    boolean listsMode(){return false;}
    byte[] expectedListsEntry;boolean observedListsEntry;
    boolean actorMode(){return false;}
    byte[] expectedActorEntry;boolean observedActorEntry;
    boolean demoMode(){return false;}
    byte[] expectedDemoEntry;boolean observedDemoEntry;int sourceDemoEntryTicks;
    boolean interludeMode(){return false;}
    byte[] expectedInterludeEntry;boolean observedInterludeEntry;int sourceInterludeEntryTicks;
    boolean sharedMode(){return false;}
    byte[] expectedSharedEntry;boolean observedSharedEntry;int sourceSharedEntryTicks;
    boolean finaleMode(){return false;}
    byte[] expectedFinaleEntry;boolean observedFinaleEntry;int sourceFinaleEntryTicks;
    boolean motionMode(){return false;}
    byte[] expectedMotionEntry;boolean observedMotionEntry;int sourceMotionEntryTicks;
    final int[] motionDelays={2,120,240,17,10,2,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,120,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,120,1,2,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,1,2,60,1,2,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,1,2,20,1};
    boolean worldMode(){return false;}
    byte[] expectedWorldHeader,expectedWorldLayout;boolean observedWorldHeader,observedWorldLayout;int sourceWorldEntryTicks;
    byte[] expectedPanelEntry;boolean observedPanelEntry;int sourceTickCursor,sourcePanelEntryTicks;
    final Set<Long> referenceCmpAddresses=new HashSet<>();
    void runLong(PcodeThread<byte[]> thread,long stop,int budget){
        for(int i=0;i<budget;i++){if(thread.getCounter().getOffset()==stop)return;thread.stepInstruction();}
        throw new IllegalStateException("Execution budget exceeded at "+thread.getCounter());
    }
    void runRecordSource(PcodeThread<byte[]> thread,SleighLanguage language,long stop,int budget){
        for(int i=0;i<budget;i++){
            long pc=thread.getCounter().getOffset();if(pc==stop||(rollMode()&&pc==(sequenceMode()?0x82f4:walkMode()?0xffffffffL:renderMode()?0xa750:listsMode()?0xa73c:actorMode()?0xa736:demoMode()?0xa72c:interludeMode()?0x82f0:sharedMode()?0x82ec:finaleMode()?0x9140:motionMode()?0x9c9c:worldMode()?0x9966:panelsMode()?0x82e8:0x82e4)))return;
            if(panelsMode()&&pc==0x8464&&!observedPanelEntry){equal(cpu(thread,language),expectedPanelEntry,"Panel entry CPU");observedPanelEntry=true;sourcePanelEntryTicks=sourceTickCursor;}
            if(worldMode()&&pc==0x8666&&!observedWorldHeader){equal(cpu(thread,language),expectedWorldHeader,"World header CPU");observedWorldHeader=true;sourceWorldEntryTicks=sourceTickCursor;}
            if(worldMode()&&pc==0x96aa&&!observedWorldLayout){equal(cpu(thread,language),expectedWorldLayout,"World selected route CPU");observedWorldLayout=true;}
            if(motionMode()&&pc==0x9966&&!observedMotionEntry){equal(cpu(thread,language),expectedMotionEntry,"World motion entry CPU");observedMotionEntry=true;sourceMotionEntryTicks=sourceTickCursor;}
            if(finaleMode()&&pc==0x9c9c&&!observedFinaleEntry){equal(cpu(thread,language),expectedFinaleEntry,"World finale entry CPU");observedFinaleEntry=true;sourceFinaleEntryTicks=sourceTickCursor;}
            if(sharedMode()&&pc==0x9140&&!observedSharedEntry){equal(cpu(thread,language),expectedSharedEntry,"World shared entry CPU");observedSharedEntry=true;sourceSharedEntryTicks=sourceTickCursor;}
            if(interludeMode()&&pc==0xa0d4&&!observedInterludeEntry){equal(cpu(thread,language),expectedInterludeEntry,"Interlude entry CPU");observedInterludeEntry=true;sourceInterludeEntryTicks=sourceTickCursor;}
            if(interludeMode()&&pc==0x9c4){createTrap(thread,language);continue;}
            if(interludeMode()&&pc==0x9f2){cancelTrap(thread,language);continue;}
            if(demoMode()&&pc==0xa4e4&&!observedDemoEntry){equal(cpu(thread,language),expectedDemoEntry,"Demo entry CPU");observedDemoEntry=true;sourceDemoEntryTicks=sourceTickCursor;}
            if(walkMode()&&pc==0x24bfc){sourceWalkEntries++;if(!sequenceMode()&&sourceWalkEntries==53){sourceWalkDone=true;return;}}
            if(actorMode()&&pc==0x24bfc&&!observedActorEntry){equal(cpu(thread,language),expectedActorEntry,"Actor entry CPU");observedActorEntry=true;}
            if(listsMode()&&pc==0x8fbfe&&!observedListsEntry){equal(cpu(thread,language),expectedListsEntry,"Lists entry CPU");observedListsEntry=true;}
            if(renderMode()&&pc==0x14c2e){if(!observedRenderEntry){equal(cpu(thread,language),expectedRenderEntry,"Graphics entry CPU");observedRenderEntry=true;sourceRenderEntryTicks=sourceTickCursor;}sourceRenderCalls++;thread.getState().setVar(language.getDefaultSpace(),0xffff5b49L,1,true,new byte[]{(byte)255});thread.getState().setVar(language.getDefaultSpace(),0xff5b49L,1,true,new byte[]{(byte)255});}
            if(pc==0x128c0){
                // Ghidra's ABCD uses an unimplemented bcdAdjust userop.
                // Model valid packed BCD here; the complete service is also replayed against MAME.
                long d0=reg(thread,language,"D0"),d1=reg(thread,language,"D1");int f=ccr(thread,language);
                int a=(int)(d0&255),b=(int)(d1&255);
                if((a&15)>9||(a>>>4)>9||(b&15)>9||(b>>>4)>9)throw new IllegalStateException("Invalid source BCD digit");
                int sum=(a>>>4)*10+(a&15)+(b>>>4)*10+(b&15)+((f&16)!=0?1:0),value=sum%100,packed=(value/10)*16+value%10,carry=sum>=100?1:0;
                init(thread,language,String.format("PC=0x128c2;D0=0x%x;XF=%d;CF=%d;ZF=%d;",(d0&0xffffff00L)|packed,carry,carry,(f&4)!=0&&packed==0?1:0));
            }else {int savedX=referenceCmpAddresses.contains(pc)?ccr(thread,language)&16:-1;thread.stepInstruction();if(savedX>=0)init(thread,language,"XF="+(savedX!=0?1:0)+";");}
        }
        throw new IllegalStateException("Record source budget exceeded at "+thread.getCounter());
    }
    final String[] flagNames={"ZF","NF","CF","VF","XF"};
    final int[] flagMasks={4,8,1,2,16};
    long reg(PcodeThread<byte[]> t,SleighLanguage l,String r){return word(t.getState().getVar(l.getRegister(r),Reason.INSPECT),0);}
    int ccr(PcodeThread<byte[]> t,SleighLanguage l){int v=0;for(int i=0;i<5;i++)if((t.getState().getVar(l.getRegister(flagNames[i]),Reason.INSPECT)[0]&1)!=0)v|=flagMasks[i];return v;}
    String flags(int sr){StringBuilder x=new StringBuilder();for(int i=0;i<5;i++)x.append(flagNames[i]+"="+((sr&flagMasks[i])!=0?1:0)+";");return x.toString();}
    byte[] cpu(PcodeThread<byte[]> t,SleighLanguage l){byte[] r=new byte[84];for(int i=0;i<8;i++){
        System.arraycopy(be(reg(t,l,"D"+i),4),0,r,i*4,4);System.arraycopy(be(reg(t,l,i==7?"SP":"A"+i),4),0,r,32+i*4,4);
        }int f=ccr(t,l);for(int i=0;i<5;i++)System.arraycopy(be((f&flagMasks[i])!=0?1:0,4),0,r,64+i*4,4);return r;}
    void setCPU(PcodeThread<byte[]> t,SleighLanguage l,byte[] r,long pc){StringBuilder x=new StringBuilder("PC=0x"+Long.toHexString(pc)+";");for(int i=0;i<8;i++){
        x.append(String.format("D%d=0x%x;",i,word(r,i*4)));x.append(String.format("%s=0x%x;",i==7?"SP":"A"+i,word(r,32+i*4)));
        }int f=0;for(int i=0;i<5;i++)if(word(r,64+i*4)!=0)f|=flagMasks[i];init(t,l,x+flags(f));}
    void equal(byte[] a,byte[] b,String message){if(!Arrays.equals(a,b)){int i=0;while(i<a.length&&a[i]==b[i])i++;throw new IllegalStateException(message+" byte="+Integer.toHexString(i)+" source="+(a[i]&255)+" target="+(b[i]&255));}}
    // Expose the board's 24-bit stack alias in Ghidra's 32-bit memory model.
    void mirrorStack(PcodeEmulator e,AddressSpace sp,long top){long start=top-128;write(e,sp,0xffff0000L+(start&65535),e.getSharedState().getVar(sp,start,128,true,Reason.INSPECT));}
    long newTask(PcodeThread<byte[]> s,SleighLanguage m,int slot,long entry){
        long d0=(reg(s,m,"D0")&0xffff0000L)|(15-slot),d1=(reg(s,m,"D1")&0xffff0000L)|12;
        init(s,m,String.format("PC=0x930;SP=0xff7000;A0=0x%x;D0=0x%x;D1=0x%x;",0xffff4e00L+slot*32,d0,d1));runTo(s,0x97e);
        long usp=reg(s,m,"USP");init(s,m,String.format("PC=0x%x;SP=0x%x;",entry,usp)+flags(0));return usp;
    }
    void sleep(PcodeThread<byte[]> s,SleighLanguage m,PcodeEmulator e,AddressSpace sa,int kind,long top){
        runTo(s,kind==0?0xa0a:0xa40);long usp=reg(s,m,"SP");int sr=ccr(s,m);
        mirrorStack(e,sa,top);byte[] frame=new byte[6];System.arraycopy(be(sr,2),0,frame,0,2);System.arraycopy(be(kind==0?0xa0c:0xa42,4),0,frame,2,4);write(e,sa,0xff7000,frame);
        init(s,m,String.format("PC=0x%x;SP=0xff7000;USP=0x%x;",kind==0?0xa12:0xa48,usp));runTo(s,kind==0?0xa38:0xa60);
    }
    void createTrap(PcodeThread<byte[]> s,SleighLanguage m){
        runTo(s,0x9c6);long usp=reg(s,m,"SP");int f=ccr(s,m);
        init(s,m,"PC=0x9ce;SP=0xff7000;");runTo(s,0x9de);
        init(s,m,String.format("PC=0x9c8;SP=0x%x;",usp)+flags(f));
    }
    void cancelTrap(PcodeThread<byte[]> s,SleighLanguage m){
        runTo(s,0x9f4);long usp=reg(s,m,"SP");int f=ccr(s,m);
        init(s,m,"PC=0x9fa;SP=0xff7000;");runTo(s,0xa04);
        init(s,m,String.format("PC=0x9f6;SP=0x%x;",usp)+flags(f));
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve(sequenceMode()?"work/sequence-test":walkMode()?"work/walk-test":renderMode()?"work/render-test":listsMode()?"work/lists-test":actorMode()?"work/actor-test":demoMode()?"work/demo-test":interludeMode()?"work/interlude-test":sharedMode()?"work/shared-test":finaleMode()?"work/finale-test":motionMode()?"work/motion-test":worldMode()?"work/world-test":panelsMode()?"work/panels-test":rollMode()?"work/roll-test":recordsMode()?"work/records-test":indexedMode()?"work/indexed-test":sceneMode()?"work/scene-test":handoffMode()?"work/handoff-test":presentationMode()?"work/presentation-test":bootstrapMode()?"work/bootstrap-test":settingsMode()?"work/settings-startup-test":inputMode()?"work/input-startup-test":decimalMode()?"work/decimal-startup-test":paletteMode()?"work/palette-startup-test":videoMode()?"work/video-startup-test":"work/startup-test");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        if(rollMode())for(JsonElement address:JsonParser.parseString(Files.readString(out.resolve("reference_cmp_addresses.json"))).getAsJsonArray())referenceCmpAddresses.add(address.getAsLong());
        if(rollMode()&&!referenceCmpAddresses.contains(0x12734L))throw new IllegalStateException("Missing scroll comparison metadata");
        SleighLanguage m=(SleighLanguage)getLanguage(new LanguageID("68000:BE:32:default")),h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));
        PcodeEmulator se=new PcodeEmulator(m),te=new PcodeEmulator(h);var s=se.newThread();var t=te.newThread();var sa=m.getDefaultSpace();var ta=h.getDefaultSpace();
        write(se,sa,0,Files.readAllBytes(root.resolve("work/roms/world.program.bin")));
        byte[] bin=Files.readAllBytes(out.resolve("test.bin"));write(te,ta,0x06004000,bin);
        long bss=0x06004000+bin.length,end=sy.get("_test_bss_end").getAsLong(),ram=sy.get("_RAMB").getAsLong(),cr=sy.get("_startup_cpu").getAsLong();
        if(sy.get("_startup_frames").getAsLong()==0x00200000L)write(te,ta,0x00200000,new byte[6*65536]);
        long scratch=(end+255)&~255L;
        if(scratch+256>=0x060fd000L)throw new IllegalStateException("Test scratch overlaps native stack guard");
        write(te,ta,bss,new byte[(int)(end-bss)]);StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z.toString());
        int dispatchCases=0,createCases=0,queueCases=0,paletteCases=0,pageCases=0,indexedCases=0;
        if(indexedMode()){
            byte[] fixture=Files.readAllBytes(out.resolve("fixture.bin")),program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));
            write(se,sa,0x300,Arrays.copyOfRange(fixture,0x300,0x338));write(te,ta,sy.get("_PAGE").getAsLong()+255*4,be(ram,4));
            for(int branch=0;branch<6;branch++)for(int align=0;align<2;align++)for(int variant=0;variant<8;variant++){
                byte[] memory=new byte[65536],r=new byte[84];long sp=0xffff6000L+align*2;int f=variant*5&31;
                for(int i=0;i<8;i++){System.arraycopy(be(0xa5a50000L+i,4),0,r,i*4,4);System.arraycopy(be(0xabcd0000L+i,4),0,r,32+i*4,4);}
                System.arraycopy(be(0xa5a50000L+branch*4,4),0,r,0,4);System.arraycopy(be(sp,4),0,r,60,4);System.arraycopy(be(0x1000,4),0,memory,(int)(sp&65535),4);
                for(int i=0;i<5;i++)System.arraycopy(be((f&flagMasks[i])!=0?1:0,4),0,r,64+i*4,4);
                write(se,sa,0xffff0000L,memory);write(te,ta,ram,memory);write(te,ta,cr,r);write(te,ta,sy.get("_startup_fault").getAsLong(),be(0,4));setCPU(s,m,r,0x300);
                init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_f_300").getAsLong(),cr));runLong(s,0x1000,1000);runLong(t,0x060ff100,10000);
                equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Indexed fixture CPU");equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Indexed fixture RAM");
                if(word(te.getSharedState().getVar(ta,sy.get("_startup_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("Indexed fixture fault");indexedCases++;
            }
            for(int index:new int[]{0xfffc,0x8000}){
                byte[] memory=new byte[65536],r=new byte[84];System.arraycopy(be(0xa5a50000L|index,4),0,r,0,4);System.arraycopy(be(0xffff6000L,4),0,r,60,4);System.arraycopy(be(0x1000,4),0,memory,0x6000,4);
                write(te,ta,ram,memory);write(te,ta,cr,r);write(te,ta,sy.get("_startup_fault").getAsLong(),be(0,4));write(te,ta,sy.get("_punisher_lift_return_pc").getAsLong(),be(0,4));
                init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_f_300").getAsLong(),cr));runLong(t,0x060ff100,10000);
                long expected=(0x320L+(short)index)&0xffffffffL;
                if(word(te.getSharedState().getVar(ta,sy.get("_startup_dispatch_target").getAsLong(),4,true,Reason.INSPECT),0)!=expected||word(te.getSharedState().getVar(ta,sy.get("_startup_fault").getAsLong(),4,true,Reason.INSPECT),0)==0)throw new IllegalStateException("Signed index guard");indexedCases++;
            }
            write(se,sa,0x300,Arrays.copyOfRange(program,0x300,0x338));
        }
        int[] states={4,8,12},starts={0x954,0x95a,0x96a},stops={0x968,0x968,0x97e};
        for(int kind=0;kind<3;kind++)for(int slot=0;slot<16;slot++)for(int v=0;v<2;v++){
            byte[] state=new byte[65536],r=new byte[84];int off=0x4e00+slot*32,sr=(slot+v*16)&31;
            System.arraycopy(be(states[kind],2),0,state,off,2);System.arraycopy(be(sr,2),0,state,off+4,2);
            System.arraycopy(be(0x6770+v*2,4),0,state,off+6,4);System.arraycopy(be(0xff6000+v*16,4),0,state,off+10,4);
            for(int i=0;i<8;i++){System.arraycopy(be(0x12340000L+i+v*256,4),0,r,i*4,4);System.arraycopy(be(0xabcd0000L+i+v*256,4),0,r,32+i*4,4);}
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cr,r);setCPU(s,m,r,starts[kind]);
            // Source begins immediately after the common current-pointer store.
            write(se,sa,0xffff5004L,be(0xffff4e00L+slot*32,4));
            init(s,m,String.format("SP=0xff7000;A0=0x%x;D0=0x%x;D1=0x%x;",0xffff4e00L+slot*32,(word(r,0)&0xffff0000L)|(15-slot),(word(r,4)&0xffff0000L)|states[kind]));runTo(s,stops[kind]);
            int finalSR=kind==2?0:sr;init(s,m,String.format("SP=0x%x;",reg(s,m,"USP"))+flags(finalSR));
            init(t,h,String.format("pc=0x%x;r4=0x%x;r5=%d;r6=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_punisher_task_dispatch_cpu").getAsLong(),ram,slot,cr));runTo(t,0x060ff100);
            equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Dispatch CPU");
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Dispatch RAM");dispatchCases++;
        }
        long[] a4s={0,1,0x80000000L,0xffff0000L};
        for(int slot=0;slot<16;slot++)for(int v=0;v<4;v++)for(int align=0;align<2;align++){
            byte[] state=new byte[65536],r=new byte[84];long sp=0xffff6000L+align*2;int f=(slot+v*8)&31;
            System.arraycopy(be(0x1000,4),0,state,(int)(sp&65535),4);
            System.arraycopy(be(0x87650000L+slot*32,4),0,r,0,4);System.arraycopy(be(0x6770+slot*2,4),0,r,32,4);
            System.arraycopy(be(a4s[v],4),0,r,48,4);System.arraycopy(be(0xffff8000L,4),0,r,52,4);System.arraycopy(be(sp,4),0,r,60,4);
            for(int i=0;i<5;i++)System.arraycopy(be((f&flagMasks[i])!=0?1:0,4),0,r,64+i*4,4);
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cr,r);setCPU(s,m,r,0x9c4);
            createTrap(s,m);runTo(s,0x1000);
            init(t,h,String.format("pc=0x%x;r4=0x%x;r5=0x%x;r6=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_punisher_task_create_call").getAsLong(),ram,cr,scratch));runTo(t,0x060ff100);
            equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Create CPU");
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Create RAM");
            if(word(te.getSharedState().getVar(ta,scratch,4,true,Reason.INSPECT),0)!=0x1000)throw new IllegalStateException("Create return PC");createCases++;
        }
        int cancelCases=0;
        if(interludeMode()){
        for(int slot=0;slot<16;slot++)for(int v=0;v<4;v++)for(int align=0;align<2;align++){
            byte[] state=new byte[65536],r=new byte[84];long sp=0xffff6000L+align*2;int f=(slot+v*8)&31;
            System.arraycopy(be(0x1000,4),0,state,(int)(sp&65535),4);
            System.arraycopy(be(0x87650000L+slot*32,4),0,r,0,4);System.arraycopy(be(0x6770+slot*2,4),0,r,32,4);
            System.arraycopy(be(a4s[v],4),0,r,48,4);System.arraycopy(be(0xffff8000L,4),0,r,52,4);System.arraycopy(be(sp,4),0,r,60,4);
            for(int i=0;i<5;i++)System.arraycopy(be((f&flagMasks[i])!=0?1:0,4),0,r,64+i*4,4);
            state[0x4e00+slot*32+1]=(byte)(4+v*4);state[0x4e00+slot*32+2]=(byte)0xa5;
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cr,r);setCPU(s,m,r,0x9f2);
            cancelTrap(s,m);runTo(s,0x1000);
            init(t,h,String.format("pc=0x%x;r4=0x%x;r5=0x%x;r6=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_punisher_task_cancel_call").getAsLong(),ram,cr,scratch));runTo(t,0x060ff100);
            equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Cancel CPU");
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Cancel RAM");
            if(word(te.getSharedState().getVar(ta,scratch,4,true,Reason.INSPECT),0)!=0x1000)throw new IllegalStateException("Cancel return PC");cancelCases++;
        }
        }
        write(te,ta,sy.get("_PAGE").getAsLong()+255*4,be(ram,4));
        int[] tails={0,0x10,0x100,0xff0};
        for(int tail:tails)for(int full=0;full<2;full++)for(int align=0;align<2;align++)for(int variant=0;variant<4;variant++){
            byte[] state=new byte[65536],r=new byte[84];long sp=0xffff6000L+align*2;int next=(tail+16)&0xfff,head=full==1?next:(next+16)&0xfff;
            System.arraycopy(be(head,2),0,state,0x5ae8,2);System.arraycopy(be(tail,2),0,state,0x5ae6,2);System.arraycopy(be(0x1000,4),0,state,(int)(sp&65535),4);
            System.arraycopy(be(0x87650000L+variant*16,4),0,r,24,4);System.arraycopy(be(0xffff4e20L,4),0,r,32,4);System.arraycopy(be(0xffff8000L,4),0,r,52,4);System.arraycopy(be(sp,4),0,r,60,4);
            for(int i=0;i<5;i++)System.arraycopy(be(((variant*9)&flagMasks[i])!=0?1:0,4),0,r,64+i*4,4);
            write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cr,r);write(te,ta,sy.get("_startup_fault").getAsLong(),be(0,4));setCPU(s,m,r,0x4f28);
            init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_f_4f28").getAsLong(),cr));runTo(s,0x1000);runTo(t,0x060ff100);
            equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Queue CPU full="+full);
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Queue RAM full="+full);
            if(word(te.getSharedState().getVar(ta,sy.get("_startup_fault").getAsLong(),4,true,Reason.INSPECT),0)!=0)throw new IllegalStateException("Queue early return diagnosed incorrectly");queueCases++;
        }
        if(paletteMode()){
            byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));long video=sy.get("_startup_video").getAsLong(),page=sy.get("_PAGE").getAsLong();
            // Reverse the second/third physical pages to expose assumptions
            // that adjacent logical pages must have adjacent host pointers.
            write(te,ta,page+0x90*4,be(video,4));write(te,ta,page+0x91*4,be(video+0x20000,4));
            int[] offsets={0,2,0xfffc,0xfffe};long[] testValues={0,0xffffffffL,0x11223344L,0x80000001L,0xaabbccddL,0x01020304,0x12340000,0xffff0000L};
            for(int offset:offsets)for(long value:testValues){
                byte[] expected=new byte[0x30000];Arrays.fill(expected,(byte)0xa5);write(te,ta,video,expected);
                for(int k=0;k<4;k++){int logical=offset+k;int physical=logical<65536?logical:0x20000+(logical&65535);expected[physical]=(byte)(value>>>(24-k*8));}
                init(t,h,String.format("pc=0x%x;r4=0x%x;r5=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_punisher_probe_write32").getAsLong(),0x900000+offset,value));runTo(t,0x060ff100);
                equal(expected,te.getSharedState().getVar(ta,video,0x30000,true,Reason.INSPECT),"Paged write32");
                init(t,h,String.format("pc=0x%x;r4=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_punisher_probe_read32").getAsLong(),0x900000+offset));runTo(t,0x060ff100);
                if(reg(t,h,"r0")!=value)throw new IllegalStateException("Paged read32");pageCases++;
            }
            write(te,ta,page+0x90*4,be(video,4));write(te,ta,page+0x91*4,be(video+0x10000,4));write(te,ta,page+0x92*4,be(video+0x20000,4));
            write(te,ta,sy.get("_startup_rom0").getAsLong(),Arrays.copyOfRange(program,0,65536));
            write(te,ta,sy.get("_startup_romf").getAsLong(),Arrays.copyOfRange(program,0xf0000,0x100000));
            write(te,ta,sy.get("_startup_rom10").getAsLong(),Arrays.copyOfRange(program,0x100000,0x110000));
            write(te,ta,page,be(sy.get("_startup_rom0").getAsLong(),4));write(te,ta,page+0xf*4,be(sy.get("_startup_romf").getAsLong(),4));write(te,ta,page+0x10*4,be(sy.get("_startup_rom10").getAsLong(),4));
            for(int selector=0;selector<10;selector++)for(int align=0;align<2;align++){
                byte[] state=new byte[65536],r0=new byte[84],vram=new byte[0x30000];Arrays.fill(vram,(byte)0xa5);long sp=0xffff6000L+align*2;
                state[0x5bb9]=(byte)selector;System.arraycopy(be(0x1000,4),0,state,(int)(sp&65535),4);
                for(int i=0;i<8;i++){System.arraycopy(be(0x12340000L+selector*256+i,4),0,r0,i*4,4);System.arraycopy(be(0xabcd0000L+selector*256+i,4),0,r0,32+i*4,4);}
                System.arraycopy(be(0xffff8000L,4),0,r0,52,4);System.arraycopy(be(sp,4),0,r0,60,4);
                write(se,sa,0xffff0000L,state);write(te,ta,ram,state);write(te,ta,cr,r0);write(se,sa,0x900000,vram);write(te,ta,video,vram);setCPU(s,m,r0,0x4c14);
                init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_f_4c14").getAsLong(),cr));runLong(s,0x1000,20000);runLong(t,0x060ff100,100000);
                equal(cpu(s,m),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT),"Palette registers");equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Palette stack");
                equal(se.getSharedState().getVar(sa,0x900000,0x30000,true,Reason.INSPECT),te.getSharedState().getVar(ta,video,0x30000,true,Reason.INSPECT),"Palette video selector="+selector);paletteCases++;
            }
        }
        write(te,ta,bss,new byte[(int)(end-bss)]);
        if(videoMode()){
            byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));
            write(te,ta,sy.get("_startup_rom10").getAsLong(),Arrays.copyOfRange(program,0x100000,0x110000));
            if(paletteMode()){
                write(te,ta,sy.get("_startup_rom0").getAsLong(),Arrays.copyOfRange(program,0,65536));
                write(te,ta,sy.get("_startup_romf").getAsLong(),Arrays.copyOfRange(program,0xf0000,0x100000));
            }
        }
        if(settingsMode())write(te,ta,sy.get("_startup_eeprom_seed").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0xada72,0xadaf2));
        if(bootstrapMode())write(te,ta,sy.get("_startup_graphics_descriptor").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0xadb5e,0xadb68));
        if(presentationMode())write(te,ta,sy.get("_startup_palette_reload").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0xfef8a,0xff38a));
        if(handoffMode()){
            byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin")),tables=new byte[9];
            System.arraycopy(program,0x9bdb6,tables,0,6);System.arraycopy(program,0x9be10,tables,6,3);write(te,ta,sy.get("_startup_coin_tables").getAsLong(),tables);
        }
        if(sceneMode()){
            byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin")),indices=Arrays.copyOfRange(program,0xd653a,0xd663a),tiles=new byte[2048];
            for(int i=0;i<128;i++){int offset=(short)(((indices[i*2]&255)<<8)|(indices[i*2+1]&255));System.arraycopy(program,0xe563a+offset,tiles,i*16,16);}
            write(te,ta,sy.get("_startup_scene_indices").getAsLong(),indices);write(te,ta,sy.get("_startup_scene_tiles").getAsLong(),tiles);
        }
        if(indexedMode())write(te,ta,sy.get("_startup_state_table").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0x12698,0x126a4));
        if(recordsMode())write(te,ta,sy.get("_startup_record_tables").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0x12698,0x12a98));
        if(worldMode())write(te,ta,sy.get("_startup_world_patches").getAsLong(),Files.readAllBytes(out.resolve("world-patches.bin")));
        if(motionMode())write(te,ta,sy.get("_startup_motion_sound_table").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0xadcde,0xadce1));
        if(finaleMode())write(te,ta,sy.get("_startup_finale_sound_table").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0xadcde,0xadce9));
        if(actorMode()){byte[] program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));write(te,ta,sy.get("_startup_actor_rom2").getAsLong(),Arrays.copyOfRange(program,0x20000,0x30000));write(te,ta,sy.get("_startup_actor_rom10").getAsLong(),Arrays.copyOfRange(program,0x100000,0x110000));}
        if(renderMode())write(te,ta,sy.get("_startup_render_rom1").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0x10000,0x20000));
        if(sequenceMode())write(te,ta,sy.get("_startup_sequence_rom11").getAsLong(),Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0x110000,0x120000));
        init(t,h,String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_startup_test").getAsLong(),cr));
        boolean returned=false;for(int n=0;n<(walkMode()?30000000:15000000);n++){if(t.getCounter().getOffset()==0x060ff100){returned=true;break;}
              if(seedOnly()&&t.getCounter().getOffset()==sy.get("_f_a4e4").getAsLong()){
                  Path live=root.resolve("work/live-build");Files.createDirectories(live);
                  String[] names={"_startup_rom0","_startup_romf","_startup_rom10","_startup_actor_rom2","_startup_actor_rom10","_startup_render_rom1","_startup_sequence_rom11"};
                  java.io.ByteArrayOutputStream pages=new java.io.ByteArrayOutputStream();long[] bases=new long[names.length];
                  for(int i=0;i<names.length;i++){bases[i]=sy.get(names[i]).getAsLong();pages.write(te.getSharedState().getVar(ta,bases[i],65536,true,Reason.INSPECT));}
                  byte[] tags=new byte[256];Arrays.fill(tags,(byte)255);long video=sy.get("_startup_video").getAsLong();
                  byte[] pointers=te.getSharedState().getVar(ta,sy.get("_PAGE").getAsLong(),1024,true,Reason.INSPECT);
                  for(int i=0;i<256;i++){long v=word(pointers,i*4);if(v==0)continue;boolean found=false;
                      for(int j=0;j<bases.length;j++)if(v==bases[j]){tags[i]=(byte)j;found=true;break;}
                      if(v==ram){tags[i]=(byte)254;found=true;}
                      if(v>=video&&v<video+0x30000&&(v-video)%65536==0){tags[i]=(byte)(240+(v-video)/65536);found=true;}
                      if(!found)throw new IllegalStateException("Unknown seed page "+i+" pointer "+Long.toHexString(v));
                  }
                  Files.write(live.resolve("seed-pages.bin"),pages.toByteArray());Files.write(live.resolve("seed-page-map.bin"),tags);
                  Files.write(live.resolve("seed-ram.bin"),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT));
                  Files.write(live.resolve("seed-video.bin"),te.getSharedState().getVar(ta,video,0x30000,true,Reason.INSPECT));
                  Files.write(live.resolve("seed-cpu.bin"),te.getSharedState().getVar(ta,cr,84,true,Reason.INSPECT));
                  long fault=word(te.getSharedState().getVar(ta,sy.get("_startup_fault").getAsLong(),4,true,Reason.INSPECT),0);
                  if(fault!=0)throw new IllegalStateException("Seed startup fault "+fault);
                  Files.writeString(root.resolve("work/lift-test/live_seed.json"),"{\"passed\":true,\"cases\":1,\"scope\":\"Exported entry state of previously verified bounded native startup at A4E4; this export does not repeat the 68000 differential comparison\"}");
                  println("PUNISHER_LIVE_SEED_PASS");return;
              }
            if(walkMode()&&t.getCounter().getOffset()==sy.get("_f_a06").getAsLong()&&word(te.getSharedState().getVar(ta,sy.get("_startup_render_started").getAsLong(),4,true,Reason.INSPECT),0)>0){
                walkVideoFrames.add(te.getSharedState().getVar(ta,sy.get("_startup_video").getAsLong(),0x30000,true,Reason.INSPECT));walkRamFrames.add(te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT));if(walkVideoFrames.size()%50==0)println("Captured graphics waits "+walkVideoFrames.size());}
            t.stepInstruction();}
        long result=word(te.getSharedState().getVar(ta,sy.get("_startup_result").getAsLong(),4,true,Reason.INSPECT),0),fault=word(te.getSharedState().getVar(ta,sy.get("_startup_fault").getAsLong(),4,true,Reason.INSPECT),0);
        if(!returned||result!=0x600d)throw new IllegalStateException("Startup result="+result+" fault="+Long.toHexString(fault)+" finish="+word(te.getSharedState().getVar(ta,sy.get("_startup_finish_slot").getAsLong(),4,true,Reason.INSPECT),0)+" logical_return="+Long.toHexString(word(te.getSharedState().getVar(ta,sy.get("_punisher_lift_return_pc").getAsLong(),4,true,Reason.INSPECT),0))+" PC="+t.getCounter());
        byte[] initial=new byte[65536],r=new byte[84];System.arraycopy(be(12,2),0,initial,0x4e20,2);System.arraycopy(be(0x6770,4),0,initial,0x4e26,4);System.arraycopy(be(0xffff8000L,4),0,r,52,4);
        write(se,sa,0xffff0000L,initial);write(se,sa,0x00ff0000L,initial);
        if(videoMode()){byte[] video=new byte[0x30000];Arrays.fill(video,(byte)0xa5);write(se,sa,0x900000,video);}
        setCPU(s,m,r,0x930);
        int[] slots={1,12,14,15};long[] entries={0x6770,0xaed66,0xada34,0x9ca42};
        long snapshots=sy.get("_startup_frames").getAsLong(),entrySnapshots=sy.get("_startup_entries").getAsLong();
        long top=newTask(s,m,1,0x6770);equal(cpu(s,m),te.getSharedState().getVar(ta,entrySnapshots,84,true,Reason.INSPECT),"Task1 entry");sleep(s,m,se,sa,0,top);
        equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,snapshots,65536,true,Reason.INSPECT),"First pause");
        write(se,sa,0xffff4e20L,be(4,2));write(se,sa,0xffff4e22L,be(0,2));
        init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e20;D0=14;D1=4;");runTo(s,0x968);
        long usp=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",usp)+flags(0));
        for(int i=0;i<3;i++)createTrap(s,m);
        if(videoMode()){
            runLong(s,0xa06,200000);
            equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_boundary_cpu").getAsLong(),84,true,Reason.INSPECT),"Video preparation CPU");
            sleep(s,m,se,sa,0,top);
        } else {runTo(s,0x67d8);mirrorStack(se,sa,top);}
        equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,snapshots+65536,65536,true,Reason.INSPECT),"Three creations");
        if(!videoMode())equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_boundary_cpu").getAsLong(),84,true,Reason.INSPECT),"Task1 boundary CPU");
        for(int i=1;i<4;i++){
            top=newTask(s,m,slots[i],entries[i]);equal(cpu(s,m),te.getSharedState().getVar(ta,entrySnapshots+i*84,84,true,Reason.INSPECT),"Child entry "+slots[i]);
            sleep(s,m,se,sa,i==3?1:0,top);
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,snapshots+(i+1)*65536,65536,true,Reason.INSPECT),"Child pause "+slots[i]);
        }
        if(paletteMode()){
            for(int tick=0;tick<10;tick++){init(s,m,"PC=0xb6a;SP=0xff7000;");runTo(s,0xb92);}
            init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e20;D0=14;D1=4;");runTo(s,0x968);
            long resumeSP=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",resumeSP)+flags(0));runLong(s,decimalMode()?0x6936:0x6832,200000);mirrorStack(se,sa,0xff51ea);
            equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get(decimalMode()?"_startup_decimal_input_cpu":"_startup_palette_cpu").getAsLong(),84,true,Reason.INSPECT),"Integrated palette registers");
            equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,snapshots+5*65536,65536,true,Reason.INSPECT),"Integrated palette RAM");
        }
        JsonObject summary=new JsonObject();summary.addProperty("passed",true);summary.addProperty("cancel_cases",cancelCases);summary.addProperty("cases",cancelCases+dispatchCases+createCases+queueCases+paletteCases+pageCases+1);
        summary.addProperty("dispatch_cases",dispatchCases);summary.addProperty("create_cases",createCases);summary.addProperty("queue_cases",queueCases);summary.addProperty("integrated_tasks",4);summary.addProperty("ram_checkpoints",5);
        if(indexedMode()){summary.addProperty("cases",cancelCases+dispatchCases+createCases+queueCases+paletteCases+pageCases+1+indexedCases);summary.addProperty("indexed_call_cases",indexedCases);}
        if(paletteMode()){summary.addProperty("palette_cases",paletteCases);summary.addProperty("page_boundary_cases",pageCases);summary.addProperty("palette_bytes",4096);summary.addProperty("ram_checkpoints",6);summary.addProperty("main_resume_pc","6832");}
        if(decimalMode()){
            byte[] live=te.getSharedState().getVar(ta,inputMode()?sy.get("_startup_romf").getAsLong():ram,65536,true,Reason.INSPECT),prior=te.getSharedState().getVar(ta,snapshots+5*65536,65536,true,Reason.INSPECT);
            if(worldMode()){
                byte[] patches=Files.readAllBytes(out.resolve("world-patches.bin"));int size=JsonParser.parseString(Files.readString(out.resolve("world-assets.json"))).getAsJsonObject().get("shadow_bytes").getAsInt();
                byte[] shadow=te.getSharedState().getVar(ta,sy.get("_startup_world_shadow").getAsLong(),size,true,Reason.INSPECT);int pos=0,used=0;
                while(pos<patches.length){int buffer=patches[pos]&255,off=((patches[pos+1]&255)<<8)|(patches[pos+2]&255),count=((patches[pos+3]&255)<<8)|(patches[pos+4]&255);pos+=5;
                    if(buffer==2){System.arraycopy(shadow,used,live,off,count);used+=count;}pos+=count;}
                if(used!=shadow.length)throw new IllegalStateException("World snapshot reconstruction");
            }
            if(presentationMode())System.arraycopy(te.getSharedState().getVar(ta,sy.get("_startup_input_saved_palette").getAsLong(),1024,true,Reason.INSPECT),0,live,0xef8a,1024);
            byte[] inputCPU=inputMode()?te.getSharedState().getVar(ta,sy.get("_startup_input_cpu").getAsLong(),84,true,Reason.INSPECT):null;
            int inputReturn=inputMode()?(int)(word(inputCPU,60)&65535):-8;
            Path decimalReference=getScriptArgs().length>1?Path.of(getScriptArgs()[1]):root.resolve("work/decimal-reference-05");
            byte[] mame=Files.readAllBytes(decimalReference.resolve("after.ram"));
            equal(Arrays.copyOfRange(live,0x7896,0x7aee),Arrays.copyOfRange(mame,0x7896,0x7aee),"Integrated decimal table vs MAME");
            equal(Arrays.copyOfRange(live,0x5b92,0x5b96),Arrays.copyOfRange(mame,0x5b92,0x5b96),"Integrated decimal controls vs MAME");
            for(int i=0;i<65536;i++)if(!(i>=0x7896&&i<0x7aee)&&!(i>=0x5b92&&i<0x5b96)&&!(inputMode()&&i>=inputReturn&&i<inputReturn+4)&&live[i]!=prior[i])throw new IllegalStateException("Unexpected decimal RAM write "+Integer.toHexString(i));
            summary.addProperty("decimal_table_records",50);summary.addProperty("decimal_table_mame_match",true);summary.addProperty("main_resume_pc","6836");
            summary.addProperty("last_prefix_ram_checkpoint","before 6936 body");summary.addProperty("decimal_other_ram_unchanged",true);
            if(inputMode()){
                if(word(live,inputReturn)!=0x683a)throw new IllegalStateException("Input caller return word");
                write(se,sa,0xffff0000L,live);write(se,sa,0x00ff0000L,live);write(se,sa,0x800018,be(255,1));write(se,sa,0x800000,be(65535,2));setCPU(s,m,inputCPU,0xc3a);runTo(s,0x683a);
                equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get(settingsMode()?"_startup_after_input_cpu":"_startup_palette_cpu").getAsLong(),84,true,Reason.INSPECT),"Integrated input registers");
                if(!bootstrapMode())equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,settingsMode()?sy.get("_startup_rom0").getAsLong():ram,65536,true,Reason.INSPECT),"Integrated input RAM");
                summary.addProperty("main_resume_pc","683a");summary.addProperty("input_scenario","raw ports released FF/FFFF");summary.addProperty("input_ram_and_registers_match",true);summary.addProperty("following_jsr_return_word",true);
                if(settingsMode()){
                    byte[] seed=Arrays.copyOfRange(Files.readAllBytes(root.resolve("work/roms/world.program.bin")),0xada72,0xadaf2);
                    // Peripheral fixture feeds the source's 1024 bit reads from a known image.
                    // A92 changes interrupt masking only; native target has no M68K exception frame.
                    write(se,sa,0xa92,new byte[]{0x4e,0x75});
                    int reads=0,presentationWaits=0,presentationCreates=0;boolean complete=false;
                    for(int n=0;n<300000;n++){
                        long pc=s.getCounter().getOffset();if(pc==(handoffMode()?0x9e0:presentationMode()?0x6910:bootstrapMode()?0x6856:0x6848)){complete=true;break;}
                        if(presentationMode()&&pc==0x9c4){createTrap(s,m);presentationCreates++;continue;}
                        if(presentationMode()&&pc==0xa06){
                            int[] delays={180,1,1,180,10};int delay=(int)(reg(s,m,"D0")&65535);
                            if(presentationWaits>=delays.length||delay!=delays[presentationWaits])throw new IllegalStateException("Unexpected presentation delay "+delay);
                            sleep(s,m,se,sa,0,0xff51ea);
                            for(int tick=0;tick<delay;tick++){init(s,m,"PC=0xb6a;SP=0xff7000;");runTo(s,0xb92);}
                            int savedSR=(int)(word(se.getSharedState().getVar(sa,0xffff4e24L,4,true,Reason.INSPECT),0)>>>16);
                            init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e20;D0=14;D1=4;");runTo(s,0x968);
                            long savedSP=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",savedSP)+flags(savedSR));
                            presentationWaits++;continue;
                        }
                        if(pc==0x6d78){if(reads>=1024)throw new IllegalStateException("EEPROM source excess reads");int value=(seed[reads/8]>>>(7-(reads&7)))&1;write(se,sa,0xf1c006,be(value,2));reads++;}
                        s.stepInstruction();
                    }
                    if(!complete||reads!=1024)throw new IllegalStateException("EEPROM source did not finish: reads="+reads+" pc="+s.getCounter());
                    mirrorStack(se,sa,0xff51ea);
                    if(presentationMode())write(se,sa,0xffff02e6L,se.getSharedState().getVar(sa,0xff02e6,28,true,Reason.INSPECT));
                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_palette_cpu").getAsLong(),84,true,Reason.INSPECT),"Integrated settings CPU");
                    if(handoffMode()){
                        // TRAP 1 discards its six-byte supervisor frame and frees the current task.
                        init(s,m,"PC=0x9e2;SP=0xff6ffa;");runTo(s,0x94a);
                        int[] nextSlots={3,5,13};long[] nextEntries={0x827c,0x9bd60,0x9cac0};int waits=0,creates=0;
                        for(int next=0;next<3;next++){
                            long taskTop=newTask(s,m,nextSlots[next],nextEntries[next]);
                            equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_handoff_entries").getAsLong()+next*84,84,true,Reason.INSPECT),"Handoff entry "+nextSlots[next]);
                            int pauses=next==0?2:1;
                            for(int pause=0;pause<pauses;pause++){
                                boolean stopped=false;
                                for(int ins=0;ins<10000;ins++){
                                    long pc=s.getCounter().getOffset();if(pc==0xa06){stopped=true;break;}
                                    if(pc==0x9c4){createTrap(s,m);creates++;continue;}
                                    // Ghidra 12.2 cmpi calls subflags(), which also changes XF.
                                    // Real CMP preserves X; independently checked against MAME for 9BDBC.
                                    int preservedX=(pc==0x9bdc6||pc==0x9be24)?(ccr(s,m)&16):-1;
                                    s.stepInstruction();if(preservedX>=0)init(s,m,"XF="+(preservedX!=0?1:0)+";");
                                }
                                if(!stopped)throw new IllegalStateException("Handoff task failed to pause "+nextSlots[next]+" pc="+s.getCounter());
                                equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_handoff_waits").getAsLong()+waits*84,84,true,Reason.INSPECT),"Handoff pause "+waits);waits++;
                                sleep(s,m,se,sa,0,taskTop);
                                if(next==0&&pause==0){
                                    init(s,m,"PC=0xb6a;SP=0xff7000;");runTo(s,0xb92);
                                    int savedSR=(int)(word(se.getSharedState().getVar(sa,0xffff4e64L,4,true,Reason.INSPECT),0)>>>16);
                                    init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e60;D0=12;D1=4;");runTo(s,0x968);
                                    long savedSP=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",savedSP)+flags(savedSR));
                                }
                            }
                        }
                        if(sceneMode()){
                            int[] ticks={1,10,2},delays={10,2,1};
                            for(int phase=0;phase<3;phase++){
                                for(int tick=0;tick<ticks[phase];tick++){init(s,m,"PC=0xb6a;SP=0xff7000;");runTo(s,0xb92);}
                                int savedSR=(int)(word(se.getSharedState().getVar(sa,0xffff4e64L,4,true,Reason.INSPECT),0)>>>16);
                                init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e60;D0=12;D1=4;");runTo(s,0x968);
                                long savedSP=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",savedSP)+flags(savedSR));
                                runLong(s,0xa06,100000);
                                if((reg(s,m,"D0")&65535)!=delays[phase])throw new IllegalStateException("Scene delay "+phase);
                                equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_handoff_waits").getAsLong()+waits*84,84,true,Reason.INSPECT),"Scene pause "+phase);waits++;
                                mirrorStack(se,sa,0xff532a);sleep(s,m,se,sa,0,0xff5326);
                            }
                            summary.addProperty("scene_pauses",3);summary.addProperty("scene_timer_ticks",13);summary.addProperty("scene_palette_bytes",1024);summary.addProperty("scene_map_write_bytes",2048);summary.addProperty("scene_wait_return","a2ce");
                        }
                        if(indexedMode()&&!rollMode()){
                            for(int phase=0;phase<(recordsMode()?3:2);phase++){
                                init(s,m,"PC=0xb6a;SP=0xff7000;");runTo(s,0xb92);
                                int savedSR=(int)(word(se.getSharedState().getVar(sa,0xffff4e64L,4,true,Reason.INSPECT),0)>>>16);
                                init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e60;D0=12;D1=4;");runTo(s,0x968);
                                long savedSP=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",savedSP)+flags(savedSR));
                                long stopPC=phase<(recordsMode()?2:1)?0xa06:recordsMode()?0x12712:0x126dc;
                                if(recordsMode())runRecordSource(s,m,stopPC,300000);else runLong(s,stopPC,200000);
                                if(phase<(recordsMode()?2:1)){equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_handoff_waits").getAsLong()+waits*84,84,true,Reason.INSPECT),"State initialization pause");waits++;mirrorStack(se,sa,0xff532a);sleep(s,m,se,sa,0,0xff5326);}
                                else {equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_state_boundary_cpu").getAsLong(),84,true,Reason.INSPECT),"Second indexed state entry");mirrorStack(se,sa,0xff532a);}
                            }
                            if(word(te.getSharedState().getVar(ta,sy.get("_startup_state_boundary").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Indexed boundary count");
                            summary.addProperty("state_zero_executed",true);summary.addProperty("state_boundary",recordsMode()?"12712":"126dc");summary.addProperty("next_state_body_executed",false);summary.addProperty("state_one_executed",recordsMode());summary.addProperty("records_drawn",recordsMode()?14:0);summary.addProperty("indexed_palette_bytes",1024);summary.remove("scene_wait_return");
                        }
                        if(rollMode()){
                            int passes=0,ticks=0,panelPauses=0,worldPauses=0,motionPauses=0,finalePauses=0,sharedPauses=0,interludePauses=0,demoPauses=0,renderPauses=0;boolean finished=false;
                            if(panelsMode())expectedPanelEntry=te.getSharedState().getVar(ta,sy.get("_startup_roll_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(worldMode()){expectedWorldHeader=te.getSharedState().getVar(ta,sy.get("_startup_panels_cpu").getAsLong(),84,true,Reason.INSPECT);expectedWorldLayout=te.getSharedState().getVar(ta,sy.get("_startup_world_entry_cpu").getAsLong(),84,true,Reason.INSPECT);}
                            if(motionMode())expectedMotionEntry=te.getSharedState().getVar(ta,sy.get("_startup_world_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(finaleMode())expectedFinaleEntry=te.getSharedState().getVar(ta,sy.get("_startup_motion_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(sharedMode())expectedSharedEntry=te.getSharedState().getVar(ta,sy.get("_startup_finale_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(interludeMode())expectedInterludeEntry=te.getSharedState().getVar(ta,sy.get("_startup_interlude_entry_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(demoMode())expectedDemoEntry=te.getSharedState().getVar(ta,sy.get("_startup_demo_entry_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(actorMode())expectedActorEntry=te.getSharedState().getVar(ta,sy.get("_startup_actor_entry_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(listsMode())expectedListsEntry=te.getSharedState().getVar(ta,sy.get("_startup_lists_entry_cpu").getAsLong(),84,true,Reason.INSPECT);
                            if(renderMode())expectedRenderEntry=te.getSharedState().getVar(ta,sy.get("_startup_render_entry_cpu").getAsLong(),84,true,Reason.INSPECT);
                            while(passes<2048){
                                int delay=(int)(word(se.getSharedState().getVar(sa,0xffff4e62L,4,true,Reason.INSPECT),0)>>>16);
                                if(delay==0)throw new IllegalStateException("Unexpected held roll task");
                                for(int tick=0;tick<delay;tick++){init(s,m,"PC=0xb6a;SP=0xff7000;");runTo(s,0xb92);}ticks+=delay;
                                int savedSR=(int)(word(se.getSharedState().getVar(sa,0xffff4e64L,4,true,Reason.INSPECT),0)>>>16);
                                init(s,m,"PC=0x930;SP=0xff7000;A0=0xffff4e60;D0=12;D1=4;");runTo(s,0x968);
                                long savedSP=reg(s,m,"USP");init(s,m,String.format("PC=0xa0c;SP=0x%x;",savedSP)+flags(savedSR));
                                sourceTickCursor=ticks;runRecordSource(s,m,0xa06,500000);passes++;
                                if((walkMode()&&sourceWalkDone)||s.getCounter().getOffset()==(sequenceMode()?0x82f4:walkMode()?0xffffffffL:renderMode()?0xa750:listsMode()?0xa73c:actorMode()?0xa736:demoMode()?0xa72c:interludeMode()?0x82f0:sharedMode()?0x82ec:finaleMode()?0x9140:motionMode()?0x9c9c:worldMode()?0x9966:panelsMode()?0x82e8:0x82e4)){finished=true;break;}
                                if(panelsMode()&&observedPanelEntry&&!observedWorldHeader){
                                    int[] delays={1,60,1,120,17,20,10,2,180,17,10,10};
                                    if(panelPauses>=12||(reg(s,m,"D0")&65535)!=delays[panelPauses])throw new IllegalStateException("Panel source delay");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_panels_pauses").getAsLong()+panelPauses*84,84,true,Reason.INSPECT),"Panel pause "+panelPauses);panelPauses++;
                                }
                                if(worldMode()&&observedWorldHeader&&!observedMotionEntry){
                                    int[] delays={1,60,1};if(worldPauses>=3||(reg(s,m,"D0")&65535)!=delays[worldPauses])throw new IllegalStateException("World source delay");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_world_pauses").getAsLong()+worldPauses*84,84,true,Reason.INSPECT),"World pause "+worldPauses);worldPauses++;
                                }
                                if(motionMode()&&observedMotionEntry&&!observedFinaleEntry){
                                    if(motionPauses>=motionDelays.length||(reg(s,m,"D0")&65535)!=motionDelays[motionPauses])throw new IllegalStateException("World motion source delay index="+motionPauses);
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_motion_pauses").getAsLong()+motionPauses*84,84,true,Reason.INSPECT),"World motion pause "+motionPauses);motionPauses++;
                                }
                                if(finaleMode()&&observedFinaleEntry&&!observedSharedEntry){
                                    if(finalePauses>=600)throw new IllegalStateException("World finale pause limit");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_finale_pauses").getAsLong()+finalePauses*84,84,true,Reason.INSPECT),"World finale pause "+finalePauses);finalePauses++;
                                }
                                if(sharedMode()&&observedSharedEntry&&!observedInterludeEntry){
                                    if(sharedPauses>=23)throw new IllegalStateException("World shared pause limit");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_shared_pauses").getAsLong()+sharedPauses*84,84,true,Reason.INSPECT),"World shared pause "+sharedPauses);sharedPauses++;
                                }
                                if(interludeMode()&&observedInterludeEntry&&!observedDemoEntry){
                                    if(interludePauses>=43)throw new IllegalStateException("Interlude pause limit");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_interlude_pauses").getAsLong()+interludePauses*84,84,true,Reason.INSPECT),"Interlude pause "+interludePauses);interludePauses++;
                                }
                                if(demoMode()&&observedDemoEntry&&!observedRenderEntry){
                                    if(demoPauses>=2)throw new IllegalStateException("Demo pause limit");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_demo_pauses").getAsLong()+demoPauses*84,84,true,Reason.INSPECT),"Demo pause "+demoPauses);demoPauses++;
                                }
                                if(renderMode()&&observedRenderEntry){
                                    if(renderPauses>=(walkMode()?walkPauseLimit():1)||(reg(s,m,"D0")&65535)!=(sequenceMode()&&renderPauses>=420?(renderPauses==420?17:30):1))throw new IllegalStateException("Graphics pause");
                                    equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get(walkMode()?"_startup_walk_pauses":"_startup_render_pause_cpu").getAsLong()+(walkMode()?renderPauses*84:0),84,true,Reason.INSPECT),"Graphics pause CPU "+renderPauses);
                                    if(walkMode()){mirrorStack(se,sa,0xff532a);equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),walkRamFrames.get(renderPauses),"Walk RAM frame "+renderPauses);equal(se.getSharedState().getVar(sa,0x900000,0x30000,true,Reason.INSPECT),walkVideoFrames.get(renderPauses),"Walk video frame "+renderPauses);if((renderPauses+1)%50==0)println("Compared graphics waits "+(renderPauses+1));}renderPauses++;
                                }
                                if(waits<9)equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get("_startup_handoff_waits").getAsLong()+waits*84,84,true,Reason.INSPECT),"Roll initial pause");waits++;
                                mirrorStack(se,sa,0xff532a);sleep(s,m,se,sa,0,0xff5326);
                            }
                            if(!finished)throw new IllegalStateException("Roll source did not finish");mirrorStack(se,sa,0xff532a);
                            equal(cpu(s,m),te.getSharedState().getVar(ta,sy.get(walkMode()?"_startup_walk_cpu":renderMode()?"_startup_render_cpu":listsMode()?"_startup_lists_cpu":actorMode()?"_startup_actor_cpu":demoMode()?"_startup_demo_cpu":interludeMode()?"_startup_interlude_cpu":sharedMode()?"_startup_shared_cpu":finaleMode()?"_startup_finale_cpu":motionMode()?"_startup_motion_cpu":worldMode()?"_startup_world_cpu":panelsMode()?"_startup_panels_cpu":"_startup_roll_cpu").getAsLong(),84,true,Reason.INSPECT),"Sequence return CPU");
                            if(word(te.getSharedState().getVar(ta,sy.get("_startup_roll_ticks").getAsLong(),4,true,Reason.INSPECT),0)!=ticks||word(te.getSharedState().getVar(ta,sy.get("_startup_roll_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Roll completion counters");
                            summary.addProperty("roll_completed",true);summary.addProperty("roll_return",sequenceMode()?"82f4":walkMode()?"24bfc before iteration 53":renderMode()?"a750":listsMode()?"a73c":actorMode()?"a736":demoMode()?"a72c":interludeMode()?"82f0":sharedMode()?"82ec":finaleMode()?"9140":motionMode()?"9c9c":worldMode()?"9966":panelsMode()?"82e8":"82e4");summary.addProperty("roll_dispatches",passes);summary.addProperty("roll_ticks",ticks);summary.addProperty("records_drawn",50);summary.remove("scene_wait_return");
                            if(panelsMode()){
                                if(!observedPanelEntry||panelPauses!=12||word(te.getSharedState().getVar(ta,sy.get("_startup_panels_begin_ticks").getAsLong(),4,true,Reason.INSPECT),0)!=sourcePanelEntryTicks||word(te.getSharedState().getVar(ta,sy.get("_startup_panels_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Panel completion");
                                summary.addProperty("panels_completed",true);summary.addProperty("panels_pauses",panelPauses);summary.addProperty("panels_ticks",(worldMode()?sourceWorldEntryTicks:ticks)-sourcePanelEntryTicks);summary.addProperty("records_ticks",sourcePanelEntryTicks);summary.addProperty("final_return","82e8");
                            }
                            if(worldMode()){
                                if(!observedWorldHeader||!observedWorldLayout||worldPauses!=3||word(te.getSharedState().getVar(ta,sy.get("_startup_world_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("World completion");
                                summary.addProperty("world_layout_completed",true);summary.addProperty("world_pauses",worldPauses);summary.addProperty("world_ticks",(motionMode()?sourceMotionEntryTicks:ticks)-sourceWorldEntryTicks);summary.addProperty("world_large_copies",24);summary.addProperty("world_small_copies",12);summary.addProperty("world_copy_bytes",27648);summary.addProperty("world_fill_bytes",384);summary.addProperty("final_return","9966");
                            }
                        if(motionMode()){
                            if(!observedMotionEntry||motionPauses!=motionDelays.length||word(te.getSharedState().getVar(ta,sy.get("_startup_motion_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("World motion completion");
                            summary.addProperty("world_motion_completed",true);summary.addProperty("world_motion_pauses",motionPauses);summary.addProperty("world_motion_ticks",(finaleMode()?sourceFinaleEntryTicks:ticks)-sourceMotionEntryTicks);summary.addProperty("final_return","9c9c");
                        }
                            if(finaleMode()){
                                if(!observedFinaleEntry||word(te.getSharedState().getVar(ta,sy.get("_startup_finale_wait_count").getAsLong(),4,true,Reason.INSPECT),0)!=finalePauses||word(te.getSharedState().getVar(ta,sy.get("_startup_finale_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("World finale completion");
                                summary.addProperty("world_finale_completed",true);summary.addProperty("world_finale_pauses",finalePauses);summary.addProperty("world_finale_ticks",(sharedMode()?sourceSharedEntryTicks:ticks)-sourceFinaleEntryTicks);summary.addProperty("final_return","9140");
                            }
                            if(sharedMode()){
                                if(!observedSharedEntry||sharedPauses!=23||word(te.getSharedState().getVar(ta,sy.get("_startup_shared_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("World shared completion");
                                summary.addProperty("world_shared_completed",true);summary.addProperty("world_shared_pauses",sharedPauses);summary.addProperty("world_shared_ticks",(interludeMode()?sourceInterludeEntryTicks:ticks)-sourceSharedEntryTicks);summary.addProperty("world_shared_map_bytes",2048);summary.addProperty("world_call_8666_returned",true);summary.addProperty("final_return","82ec");
                            }
                            if(interludeMode()){
                                if(!observedInterludeEntry||interludePauses!=43||word(te.getSharedState().getVar(ta,sy.get("_startup_interlude_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Interlude completion");
                                summary.addProperty("interlude_completed",true);summary.addProperty("interlude_pauses",interludePauses);summary.addProperty("interlude_ticks",(demoMode()?sourceDemoEntryTicks:ticks)-sourceInterludeEntryTicks);summary.addProperty("interlude_child_executed",false);summary.addProperty("final_return","82f0");
                            }
                            if(demoMode()){
                                if(!observedDemoEntry||demoPauses!=2||word(te.getSharedState().getVar(ta,sy.get("_startup_demo_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Demo setup completion");
                                summary.addProperty("demo_setup_completed",true);summary.addProperty("demo_pauses",demoPauses);summary.addProperty("demo_ticks",(renderMode()?sourceRenderEntryTicks:ticks)-sourceDemoEntryTicks);summary.addProperty("demo_update_loop_executed",false);summary.addProperty("final_return","a72c");
                            }
                            if(actorMode()){
                                if(!observedActorEntry||word(te.getSharedState().getVar(ta,sy.get("_startup_actor_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Actor initial call completion");
                                summary.addProperty("actor_initial_call_completed",true);summary.addProperty("demo_update_iteration_completed",false);summary.addProperty("final_return","a736");
                            }
                            if(listsMode()){
                                if(!observedListsEntry||word(te.getSharedState().getVar(ta,sy.get("_startup_lists_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Lists call completion");
                                summary.addProperty("lists_call_completed",true);summary.addProperty("final_return","a73c");
                            }
                            if(renderMode()){
                                if(!observedRenderEntry||renderPauses!=(walkMode()?walkPauseLimit():1)||word(te.getSharedState().getVar(ta,sy.get("_startup_render_done").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Graphics call completion");
                                summary.addProperty("graphics_call_completed",true);summary.addProperty("graphics_ready_event_supplied",true);summary.addProperty("graphics_budget_used",word(te.getSharedState().getVar(ta,sy.get("_startup_render_budget_used").getAsLong(),4,true,Reason.INSPECT),0));summary.addProperty("graphics_output_bytes",word(te.getSharedState().getVar(ta,sy.get("_startup_render_bytes").getAsLong(),4,true,Reason.INSPECT),0));summary.addProperty("demo_update_loop_executed",true);summary.addProperty("demo_update_iteration_completed",true);summary.addProperty("demo_update_iterations",walkMode()?walkLimit():1);summary.addProperty("graphics_wait_ticks",ticks-sourceRenderEntryTicks);summary.addProperty("final_return",sequenceMode()?"82f4":walkMode()?"24bfc before iteration 53":"a750");
                            }
                            if(walkMode()){
                                if((!sequenceMode()&&!sourceWalkDone)||sourceWalkEntries!=(sequenceMode()?420:53)||sourceRenderCalls!=walkLimit()||walkVideoFrames.size()!=walkPauseLimit()||walkRamFrames.size()!=walkPauseLimit())throw new IllegalStateException("Walk trace count");
                                summary.addProperty("walk_completed_iterations",walkLimit());summary.addProperty("walk_video_frames_compared",walkPauseLimit());summary.addProperty("walk_ram_frames_compared",walkPauseLimit());summary.addProperty("walk_visible_iterations",word(te.getSharedState().getVar(ta,sy.get("_startup_walk_visible").getAsLong(),4,true,Reason.INSPECT),0));summary.addProperty("walk_sprite_pieces",word(te.getSharedState().getVar(ta,sy.get("_startup_walk_pieces").getAsLong(),4,true,Reason.INSPECT),0));summary.addProperty("walk_final_x",299);summary.addProperty("demo_a4e4_returned",sequenceMode());summary.addProperty("walk_final_substate",sequenceMode()?14:4);
                            }
                        }
                        if((!rollMode()&&waits!=(recordsMode()?9:indexedMode()?8:sceneMode()?7:4))||creates!=1||word(te.getSharedState().getVar(ta,sy.get("_startup_main_terminated").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Handoff counts");
                        summary.addProperty("main_task_terminated",true);summary.addProperty("handoff_entries",3);summary.addProperty("handoff_pauses",rollMode()?waits:recordsMode()?9:indexedMode()?8:sceneMode()?7:4);summary.addProperty("handoff_timer_ticks",1);summary.addProperty("nested_tasks_created",1);summary.addProperty("nested_task_entry_executed",false);summary.addProperty("integrated_tasks",7);
                    }
                    equal(se.getSharedState().getVar(sa,0xffff0000L,65536,true,Reason.INSPECT),te.getSharedState().getVar(ta,ram,65536,true,Reason.INSPECT),"Integrated settings RAM");
                    equal(seed,te.getSharedState().getVar(ta,ram+0x306,128,true,Reason.INSPECT),"Integrated EEPROM image");
                    if(word(te.getSharedState().getVar(ta,sy.get("_startup_sound_writes").getAsLong(),4,true,Reason.INSPECT),0)!=1)throw new IllegalStateException("Sound latch write count");
                    long sound=word(te.getSharedState().getVar(ta,sy.get("_startup_sound_value").getAsLong(),4,true,Reason.INSPECT),0);
                    if(sound!=(se.getSharedState().getVar(sa,0xf19ffd,1,true,Reason.INSPECT)[0]&255))throw new IllegalStateException("Sound latch mismatch");
                    summary.addProperty("main_resume_pc","6848");summary.addProperty("settings_ram_and_registers_match",true);summary.addProperty("eeprom_bytes",128);summary.addProperty("source_serial_bit_reads",reads);summary.addProperty("settings_scenario","valid default EEPROM; A92 mapped to RTS, source DO reads supplied from known seed");
                    if(bootstrapMode()){summary.addProperty("main_resume_pc","6856");summary.addProperty("configuration_applied",true);summary.addProperty("graphics_descriptor_bytes",10);summary.addProperty("graphics_commands_added",2);summary.remove("input_ram_and_registers_match");summary.addProperty("input_cpu_checkpoint_match",true);summary.addProperty("input_ram_compared_as_part_of_final_state",true);}
                    if(presentationMode()){
                        if(presentationWaits!=5||presentationCreates!=3||word(te.getSharedState().getVar(ta,sy.get("_startup_presentation_waits").getAsLong(),4,true,Reason.INSPECT),0)!=5)throw new IllegalStateException("Presentation waits/creates incomplete");
                        summary.addProperty("main_resume_pc","6910");summary.addProperty("additional_wait_ticks",372);summary.addProperty("additional_waits",5);summary.addProperty("additional_palette_bytes",4096);summary.addProperty("graphics_commands_added",5);summary.addProperty("child_services_rescheduled_during_added_waits",false);summary.addProperty("additional_tasks_created",3);summary.addProperty("additional_task_entries_executed",false);summary.addProperty("next_table_bytes",28);
                        if(handoffMode()){summary.addProperty("main_resume_pc","terminated via 9e0");summary.addProperty("additional_task_entries_executed",true);}
                    }
                }
            }
        }
        if(videoMode()){
            equal(se.getSharedState().getVar(sa,0x900000,0x30000,true,Reason.INSPECT),te.getSharedState().getVar(ta,sy.get("_startup_video").getAsLong(),0x30000,true,Reason.INSPECT),"Video RAM");
            summary.addProperty("video_ram_compared",0x30000);summary.addProperty("rle_output_bytes",0x4000);summary.addProperty("main_wait_ticks",10);
        }
        if(sequenceMode()){
            java.io.ByteArrayOutputStream trace=new java.io.ByteArrayOutputStream();trace.write(be(0x46523336L,4));trace.write(be(420,4));
            for(int i=0;i<420;i++){byte[] memory=walkRamFrames.get(i),v=walkVideoFrames.get(i);int reg=((memory[0x5b88]&255)<<8)|(memory[0x5b89]&255),offset=(reg<<8)&0x3ffff;if(offset+2048>v.length)throw new IllegalStateException("Object trace range");trace.write(be(reg,2));trace.write(v,offset,2048);}
            Files.write(root.resolve("work/sequence-test/frame-bridge-trace.bin"),trace.toByteArray());
            java.io.ByteArrayOutputStream resources=new java.io.ByteArrayOutputStream();resources.write(be(0x46523337L,4));resources.write(be(420,4));
            for(int i=0;i<420;i++){byte[] memory=walkRamFrames.get(i),v=walkVideoFrames.get(i);int reg=((memory[0x5b88]&255)<<8)|(memory[0x5b89]&255),offset=(reg<<8)&0x3ffff;resources.write(be(reg,2));resources.write(v,offset,2048);resources.write(v,0x14000,1024);}
            Files.write(root.resolve("work/sequence-test/resource-frame-trace.bin"),resources.toByteArray());
        }
        summary.addProperty("scope","Bounded translated startup; explicit trap frames and 24-bit stack aliases; controlled RAM. No full IRQ/game loop or Saturn hardware.");
        Files.writeString(root.resolve(sequenceMode()?"work/lift-test/sequence_behavior.json":walkMode()?"work/lift-test/walk_behavior.json":renderMode()?"work/lift-test/render_behavior.json":listsMode()?"work/lift-test/lists_behavior.json":actorMode()?"work/lift-test/actor_behavior.json":demoMode()?"work/lift-test/demo_behavior.json":interludeMode()?"work/lift-test/interlude_behavior.json":sharedMode()?"work/lift-test/shared_behavior.json":finaleMode()?"work/lift-test/finale_behavior.json":motionMode()?"work/lift-test/motion_behavior.json":worldMode()?"work/lift-test/world_behavior.json":panelsMode()?"work/lift-test/panels_behavior.json":rollMode()?"work/lift-test/roll_behavior.json":recordsMode()?"work/lift-test/records_behavior.json":indexedMode()?"work/lift-test/indexed_behavior.json":sceneMode()?"work/lift-test/scene_behavior.json":handoffMode()?"work/lift-test/handoff_behavior.json":presentationMode()?"work/lift-test/presentation_behavior.json":bootstrapMode()?"work/lift-test/bootstrap_behavior.json":settingsMode()?"work/lift-test/settings_startup_behavior.json":inputMode()?"work/lift-test/input_startup_behavior.json":decimalMode()?"work/lift-test/decimal_startup_behavior.json":paletteMode()?"work/lift-test/palette_startup_behavior.json":videoMode()?"work/lift-test/video_startup_behavior.json":"work/lift-test/startup_behavior.json"),summary.toString());
        println("PUNISHER_STARTUP_PASS tasks=4 ram_checkpoints="+(paletteMode()?6:5));
    }
}
