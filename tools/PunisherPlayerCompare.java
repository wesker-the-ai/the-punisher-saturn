import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
public class PunisherPlayerCompare extends PunisherCompareSH2 {
    boolean windowMode(){return false;}
    boolean chainMode(){return false;}
    boolean frameMode(){return false;}
    boolean irqMode(){return false;}
    boolean auxMode(){return false;}
    boolean cycleMode(){return false;}
    boolean roundMode(){return false;}
    boolean schedulerStepMode(){return false;}
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve(schedulerStepMode()?"work/scheduler-step-build":roundMode()?"work/task-round-build":cycleMode()?"work/aux-cycle-build":auxMode()?"work/aux-task-build":irqMode()?"work/irq-body-build":windowMode()?"work/player-window-build":"work/player-build");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject(),suite=JsonParser.parseString(Files.readString(out.resolve(chainMode()?"chain-cases.json":"cases.json"))).getAsJsonObject();
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var sp=h.getDefaultSpace();
        byte[] image=Files.readAllBytes(out.resolve("test.bin")),program=Files.readAllBytes(root.resolve("work/roms/world.program.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        long rom=0x02000000,ram=sy.get("_RAMB").getAsLong(),video=sy.get("_player_video").getAsLong(),page=sy.get("_PAGE").getAsLong(),cpu=sy.get("_player_cpu").getAsLong();
        write(e,sp,rom,program);for(int i=0;i<24;i++)write(e,sp,page+i*4,be(rom+i*65536,4));write(e,sp,page+255*4,be(ram,4));for(int i=0;i<3;i++)write(e,sp,page+(0x90+i)*4,be(video+i*65536,4));
        long busReads=0,busWrites=0,nativeRoundCycles=0;JsonObject roundMasks=new JsonObject();
        int[] masks={4,8,1,2,16};int cases=0,playerCases=0,renderCases=0,carriedCalls=0,changedRenderCalls=0;long replayedBytes=0,changedVideoBytes=0,changedObjectBytes=0;java.util.Set<Integer> pagesUsed=new java.util.TreeSet<>();
        JsonObject entryCounts=new JsonObject(),cycleSlots=new JsonObject();
        long[] irqExpectedWords=new long[64],irqExpectedSound=new long[32];boolean[] irqExpectedValid=new boolean[64],irqExpectedSoundValid=new boolean[32];long irqExpectedCoin=0;
        String priorGroup="";int priorIndex=-1;byte[] priorRam=null,priorVideo=null;
        java.util.List<JsonElement> orderedCases=new java.util.ArrayList<>();for(JsonElement item:suite.getAsJsonArray("cases"))orderedCases.add(item);
        orderedCases.sort(java.util.Comparator.comparingInt(item->item.getAsJsonObject().getAsJsonObject("before").get("PC").getAsLong()==0x7cf8?0:1));
        for(JsonElement item:orderedCases){
            JsonObject c=item.getAsJsonObject(),before=c.getAsJsonObject("before"),after=c.getAsJsonObject("after");String name=c.get("name").getAsString();Path folder=Path.of(c.get("path").getAsString());
            if(frameMode()&&before.get("PC").getAsLong()!=0x7cf8)continue;
            String group=c.has("group")?c.get("group").getAsString():"";int index=c.has("index")?c.get("index").getAsInt():-1;
            boolean carry=windowMode()&&!group.isEmpty()&&group.equals(priorGroup)&&index==priorIndex+1;
            for(String suffix:new String[]{"ram","video"}){
                byte[] beforeMemory=Files.readAllBytes(folder.resolve("before."+suffix));long base=suffix.equals("ram")?ram:video;
                if(carry){
                    byte[] previous=suffix.equals("ram")?priorRam:priorVideo,nativeMemory=e.getSharedState().getVar(sp,base,beforeMemory.length,true,Reason.INSPECT);
                    for(int i=0;i<nativeMemory.length;i++)if(previous[i]!=beforeMemory[i]){nativeMemory[i]=beforeMemory[i];replayedBytes++;}
                    if(!Arrays.equals(nativeMemory,beforeMemory))throw new IllegalStateException("Unpatched native carry mismatch "+name);
                    write(e,sp,base,nativeMemory);
                }else write(e,sp,base,beforeMemory);
            }
            if(carry)carriedCalls++;
            int busCount=0;
            if(irqMode()){
                JsonArray events=JsonParser.parseString(Files.readString(folder.resolve("io.json"))).getAsJsonArray();busCount=events.size();if(busCount>2048)throw new IllegalStateException("Bus capacity");
                byte[] bus=new byte[busCount*16];int n=0;
                for(JsonElement event:events){JsonObject ev=event.getAsJsonObject();for(String key:new String[]{"kind","width","address","value"}){System.arraycopy(be(ev.get(key).getAsLong(),4),0,bus,n,4);n+=4;}if(ev.get("kind").getAsInt()==1)busReads++;else busWrites++;}
                long[] inputs={-1,-1,-1,-1};
                for(JsonElement event:events){JsonObject ev=event.getAsJsonObject();if(ev.get("kind").getAsInt()!=1)continue;int addr=ev.get("address").getAsInt(),slot=addr==0x800018?0:addr==0x800000?1:addr==0x80001e?2:addr==0xf1801f?3:-1;if(slot<0)throw new IllegalStateException("Unknown IRQ read");long value=ev.get("value").getAsLong();if(inputs[slot]>=0&&inputs[slot]!=value)throw new IllegalStateException("IRQ input varied inside body");inputs[slot]=value;}
                for(int i=0;i<4;i++){if(inputs[i]<0){if(!auxMode()&&i!=3)throw new IllegalStateException("Missing IRQ latch");inputs[i]=i==1?65535:i==3?0:255;}write(e,sp,sy.get("_irq_inputs").getAsLong()+i*4,be(inputs[i],4));}
                write(e,sp,sy.get("_irq_io_preserve").getAsLong(),be(carry?1:0,4));
                write(e,sp,sy.get("_irq_bus_events").getAsLong(),bus);write(e,sp,sy.get("_irq_bus_count").getAsLong(),be(busCount,4));write(e,sp,sy.get("_irq_bus_cursor").getAsLong(),be(0,4));
            }
            byte[] r=new byte[84];for(int i=0;i<8;i++){System.arraycopy(be(before.get("D"+i).getAsLong(),4),0,r,i*4,4);System.arraycopy(be(before.get("A"+i).getAsLong(),4),0,r,32+i*4,4);}int sr=before.get("SR").getAsInt();for(int i=0;i<5;i++)System.arraycopy(be((sr&masks[i])!=0?1:0,4),0,r,64+i*4,4);if(schedulerStepMode()){
                byte[] original=Files.readAllBytes(folder.resolve("before.ram"));int at=before.get("SP").getAsInt()&65535;
                long oldPc=word(original,at+2);int oldSr=((original[at]&255)<<8)|(original[at+1]&255);
                System.arraycopy(be(before.get("SP").getAsLong()+6,4),0,r,60,4);for(int i=0;i<5;i++)System.arraycopy(be((oldSr&masks[i])!=0?1:0,4),0,r,64+i*4,4);
                write(e,sp,sy.get("_player_scheduler_sr").getAsLong(),be(oldSr,4));
                write(e,sp,ram+at,new byte[]{(byte)0xa5,(byte)0xa5,(byte)0xa5,(byte)0xa5,(byte)0xa5,(byte)0xa5});
                write(e,sp,sy.get("_player_entry").getAsLong(),be(oldPc,4));
            }
            write(e,sp,cpu,r);
            if(cycleMode()&&!roundMode())write(e,sp,sy.get("_player_cycle_slot").getAsLong(),be(((before.get("A0").getAsLong()&65535)-0x4e00)/32,4));
            write(e,sp,sy.get("_player_chain").getAsLong(),be(chainMode()?1:0,4));
            if(!schedulerStepMode())write(e,sp,sy.get("_player_entry").getAsLong(),be(before.get("PC").getAsLong(),4));
            StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r14=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_player_test_run").getAsLong(),cpu));
            boolean returned=false;for(int n=0;n<1000000;n++){if(t.getCounter().getOffset()==0x060ff100){returned=true;break;}t.stepInstruction();}
            long fault=word(e.getSharedState().getVar(sp,sy.get("_player_fault").getAsLong(),4,true,Reason.INSPECT),0);
            if(!returned||fault!=0)throw new IllegalStateException(name+" fault "+Long.toHexString(fault)+" pc "+t.getCounter());
            if(irqMode()&&word(e.getSharedState().getVar(sp,sy.get("_irq_bus_cursor").getAsLong(),4,true,Reason.INSPECT),0)!=busCount)throw new IllegalStateException(name+" unconsumed bus events");
            if(irqMode()){
                if(!carry){irqExpectedWords=new long[64];irqExpectedSound=new long[32];irqExpectedValid=new boolean[64];irqExpectedSoundValid=new boolean[32];irqExpectedCoin=0;}
                long[] words=irqExpectedWords;boolean[] valid=irqExpectedValid;long coin=irqExpectedCoin;
                JsonArray events=JsonParser.parseString(Files.readString(folder.resolve("io.json"))).getAsJsonArray();
                for(JsonElement event:events){JsonObject ev=event.getAsJsonObject();if(ev.get("kind").getAsInt()!=2)continue;int addr=ev.get("address").getAsInt();long value=ev.get("value").getAsLong();if(addr>=0xf18000&&addr<0xf18020){irqExpectedSound[addr-0xf18000]=value;irqExpectedSoundValid[addr-0xf18000]=true;}else if(addr==0x800030)coin=value;else{int at=(addr-0x800100)/2;if(at<0||at>=64||(addr&1)!=0)throw new IllegalStateException("Unexpected video register");valid[at]=true;words[at]=value;}}
                byte[] actualWords=e.getSharedState().getVar(sp,sy.get("_irq_output_words").getAsLong(),256,true,Reason.INSPECT),actualValid=e.getSharedState().getVar(sp,sy.get("_irq_output_valid").getAsLong(),256,true,Reason.INSPECT);
                for(int i=0;i<64;i++)if(word(actualWords,i*4)!=words[i]||word(actualValid,i*4)!=(valid[i]?1:0))throw new IllegalStateException(name+" IRQ register shadow "+i);
                irqExpectedCoin=coin;
                byte[] soundWords=e.getSharedState().getVar(sp,sy.get("_irq_sound_words").getAsLong(),128,true,Reason.INSPECT),soundValid=e.getSharedState().getVar(sp,sy.get("_irq_sound_valid").getAsLong(),128,true,Reason.INSPECT);
                for(int i=0;i<32;i++)if(word(soundWords,i*4)!=irqExpectedSound[i]||word(soundValid,i*4)!=(irqExpectedSoundValid[i]?1:0))throw new IllegalStateException(name+" sound mailbox "+i);
                if(word(e.getSharedState().getVar(sp,sy.get("_irq_coin_output").getAsLong(),4,true,Reason.INSPECT),0)!=coin)throw new IllegalStateException(name+" coin output");
            }
            if(roundMode()){
                java.util.regex.Matcher trace=java.util.regex.Pattern.compile("(?m)^([0-9A-Fa-f]+):").matcher(Files.readString(folder.resolve("trace.log")));long previous=0;int expectedMask=0,selected=0;
                while(trace.find()){long at=Long.parseLong(trace.group(1),16);if(previous==0xa10||previous==0xa46){int slot=switch((int)at){case 0xa802->2;case 0x7b6e->4;case 0x9bdb4->5;case 0x4a82->8;case 0xaed90->12;case 0x9cad0->13;case 0xada70->14;case 0x9ca4c->15;default->-1;};if(slot<0||(expectedMask&(1<<slot))!=0)throw new IllegalStateException("Unexpected round dispatch "+Long.toHexString(at));expectedMask|=1<<slot;selected++;}previous=at;}
                long actualMask=word(e.getSharedState().getVar(sp,sy.get("_player_round_mask").getAsLong(),4,true,Reason.INSPECT),0);if(actualMask!=expectedMask)throw new IllegalStateException(name+" selected task mask");
                nativeRoundCycles+=selected;String key=Long.toHexString(actualMask);roundMasks.addProperty(key,roundMasks.has(key)?roundMasks.get(key).getAsInt()+1:1);
            }
            if(schedulerStepMode()&&word(e.getSharedState().getVar(sp,sy.get("_player_scheduler_sr").getAsLong(),4,true,Reason.INSPECT),0)!=after.get("SR").getAsLong())throw new IllegalStateException(name+" full scheduler SR");
            for(String suffix:new String[]{"ram","video"}){
                byte[] actual=e.getSharedState().getVar(sp,suffix.equals("ram")?ram:video,suffix.equals("ram")?65536:0x30000,true,Reason.INSPECT),expected=Files.readAllBytes(folder.resolve("after."+suffix));
                if(!Arrays.equals(actual,expected)){Files.write(out.resolve("failed-"+name+"."+suffix),actual);Files.write(out.resolve("failed-"+name+".cpu"),e.getSharedState().getVar(sp,cpu,84,true,Reason.INSPECT));int at=0;while(actual[at]==expected[at])at++;throw new IllegalStateException(name+" "+suffix+" mismatch at "+Integer.toHexString(at)+" actual="+(actual[at]&255)+" expected="+(expected[at]&255));}
            }
            byte[] actual=e.getSharedState().getVar(sp,cpu,84,true,Reason.INSPECT);
            for(int i=0;i<8;i++)if(word(actual,i*4)!=after.get("D"+i).getAsLong()||word(actual,32+i*4)!=after.get("A"+i).getAsLong())throw new IllegalStateException(name+" register "+i);
            int ccr=0;for(int i=0;i<5;i++)if(word(actual,64+i*4)!=0)ccr|=masks[i];if(ccr!=(after.get("SR").getAsInt()&31))throw new IllegalStateException(name+" CCR actual="+ccr+" expected="+(after.get("SR").getAsInt()&31));
            if(word(e.getSharedState().getVar(sp,sy.get("_punisher_lift_return_pc").getAsLong(),4,true,Reason.INSPECT),0)!=after.get("PC").getAsLong())throw new IllegalStateException(name+" logical return");
            byte[] touched=e.getSharedState().getVar(sp,sy.get("_player_pages_used").getAsLong(),256,true,Reason.INSPECT);for(int i=0;i<256;i++)if(touched[i]!=0)pagesUsed.add(i);
            if(before.get("PC").getAsLong()==0x17216)playerCases++;else if(before.get("PC").getAsLong()==0x14c2e){
                renderCases++;byte[] v0=Files.readAllBytes(folder.resolve("before.video")),v1=Files.readAllBytes(folder.resolve("after.video"));boolean changed=false;
                for(int i=0;i<v0.length;i++)if(v0[i]!=v1[i]){changed=true;changedVideoBytes++;if(i<0x800||(i>=0x4000&&i<0x4800))changedObjectBytes++;}
                if(changed)changedRenderCalls++;
            }
            priorGroup=group;priorIndex=index;priorRam=Files.readAllBytes(folder.resolve("after.ram"));priorVideo=Files.readAllBytes(folder.resolve("after.video"));
            if(cycleMode()&&!roundMode()){String key=Long.toString(((before.get("A0").getAsLong()&65535)-0x4e00)/32);cycleSlots.addProperty(key,cycleSlots.has(key)?cycleSlots.get(key).getAsInt()+1:1);}
            String entryKey=Integer.toHexString(before.get("PC").getAsInt());entryCounts.addProperty(entryKey,entryCounts.has(entryKey)?entryCounts.get(entryKey).getAsInt()+1:1);
            cases++;if(!windowMode()||cases%16==0)println("Player MAME comparison passed "+name);
        }
        JsonObject summary=new JsonObject();summary.addProperty("passed",true);summary.addProperty("native_four_call_chain",chainMode());summary.addProperty("cases",cases);summary.addProperty("functions",suite.get("functions").getAsInt());summary.addProperty("instructions",suite.get("instructions").getAsInt());summary.addProperty("unseen_gates",suite.getAsJsonArray("unseen_gates").size());summary.addProperty("ram_bytes_per_case",65536);summary.addProperty("video_bytes_per_case",0x30000);summary.addProperty("registers_and_ccr_match",true);
        summary.addProperty("scope","Bounded observed paths of player update 17216, compiled SH-2 versus independent MAME captures. ROM mapped in host emulator memory; not a linked Saturn game or full controller coverage.");
        JsonArray pages=new JsonArray();for(int n:pagesUsed)pages.add(n);summary.add("logical_pages_accessed",pages);
        if(windowMode()){
            summary.add("calls_by_entry",entryCounts);summary.addProperty("task_frame_calls",entryCounts.has("7cf8")?entryCounts.get("7cf8").getAsInt():0);summary.addProperty("player_calls",playerCases);summary.addProperty("render_calls",renderCases);summary.addProperty("carried_calls",carriedCalls);summary.addProperty("replayed_interstitial_bytes",replayedBytes);
            summary.addProperty("render_calls_changing_video",changedRenderCalls);summary.addProperty("native_changed_video_bytes",changedVideoBytes);summary.addProperty("native_changed_object_bytes",changedObjectBytes);
            summary.addProperty("scope","Consecutive native observed task-frame, actor, service and render calls versus MAME; after every fully compared call, intervening arcade RAM/video deltas and caller registers are replayed before the next call. Coverage remains bounded to captures; no complete scheduler, bootable Saturn game or live controls.");
        }
        if(chainMode()){summary.addProperty("calls_per_chain",4);summary.addProperty("scope","Native four-call chain 16DB8 -> 8FBB0 -> 9620A -> 14C2E; RAM, video and logical registers remain native inside each chain. Only JSR return addresses are pushed. External arcade changes and caller context are replayed between frames; not a complete scheduler or bootable Saturn game.");}
        if(frameMode()){summary.addProperty("native_task_frame",true);summary.addProperty("scope","Observed active task-state 7CF8 through logical return 7B64 executes natively, including input latch, timers, actors, services and object generation. External changes and caller context are still replayed between frames; IRQ is masked within each measured frame. Not a complete scheduler or bootable Saturn game.");}
        if(irqMode()){summary.addProperty("hardware_reads_verified_from_latches",busReads);summary.addProperty("register_shadow_verified",true);summary.addProperty("qsound_mailbox_verified",true);summary.addProperty("io_shadow_carried_between_calls",true);summary.addProperty("hardware_writes_verified",busWrites);summary.addProperty("scope","Observed IRQ body AAE through checkpoint B92 compiled to SH-2. All game RAM/video/registers/CCR compared; hardware reads supplied by per-body input/status latches; ordered writes and register shadow verified. Original IRQ prologue, MOVEM restore and RTE are outside this measured body; no Saturn IRQ/device implementation.");}
        if(auxMode())summary.addProperty("scope","Observed auxiliary task slices 2,5,8,12,13,14,15 compiled to SH-2 between resume and pre-wait checkpoints. External work and caller context still replayed between slices; no complete native scheduler or Saturn game loop.");
        if(cycleMode()){summary.add("cycles_by_slot",cycleSlots);summary.addProperty("scope","Native scheduler cycles 924 -> 94A for observed slots 2,4,5,8,12,13,14,15, including gameplay state 8: dispatch, restore, translated body, logical JSR and sleep/yield save. Full RAM/video/registers/CCR compared; no state replay inside each cycle. IRQ and scan/control work remain external between cycles; not a complete native scheduler or Saturn game loop.");}
        if(roundMode()){summary.addProperty("native_scan_round",true);summary.addProperty("native_task_cycles",nativeRoundCycles);summary.add("selected_masks",roundMasks);summary.addProperty("scope","Native cooperative scan 888 -> 8CE selects tasks from original records and executes dispatch/restore/body/wait/kernel return without memory or CPU replay inside a round. IRQ and outer control remain external between rounds; no bootable Saturn game or complete scheduler coverage.");}
        if(schedulerStepMode()){summary.addProperty("native_irq_plus_round",true);summary.addProperty("scope","Cooperative IRQ delivery, original IRQ body, register restore/RTE semantics and native ready-task scan in one call. Full RAM/video/registers/CCR/SR compared with MAME; original exception frame is poisoned before native delivery. IRQs returning to supported normal-play kernel tails only; external context/work still replayed between calls, not an autonomous Saturn game loop.");}
        Files.writeString(root.resolve(schedulerStepMode()?"work/lift-test/scheduler_step_behavior.json":roundMode()?"work/lift-test/task_round_behavior.json":cycleMode()?"work/lift-test/aux_cycle_behavior.json":auxMode()?"work/lift-test/aux_task_behavior.json":irqMode()?"work/lift-test/irq_body_behavior.json":frameMode()?"work/lift-test/player_taskframe_behavior.json":chainMode()?"work/lift-test/player_chain_behavior.json":windowMode()?"work/lift-test/player_window_behavior.json":"work/lift-test/player_behavior.json"),summary.toString());println("PUNISHER_PLAYER_PASS cases="+cases);
    }
}
