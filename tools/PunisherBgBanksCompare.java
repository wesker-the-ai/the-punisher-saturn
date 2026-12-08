import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
public class PunisherBgBanksCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;
    byte[] read(String name,int bytes){return at(name,0,bytes);}
    byte[] at(String name,long offset,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong()+offset,bytes,true,Reason.INSPECT);}
    void put(String name,long value){write(e,sp,sy.get(name).getAsLong(),be(value,4));}
    long get(String name){return word(read(name,4),0);}
    void call(String name) throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get(name).getAsLong()));
        for(int i=0;i<12000000;i++){if(t.getCounter().getOffset()==0x060ff100){if(get("_bg_fault")!=0)throw new IllegalStateException("Bus/order guard "+get("_bg_fault"));return;}t.stepInstruction();}throw new IllegalStateException("Bank helper budget "+name);
    }
    void result(long wanted){if(get("_bg_return")!=wanted)throw new IllegalStateException("Bank return "+get("_bg_return")+" expected="+wanted);}
    void same(byte[] a,byte[] b,String label){if(!Arrays.equals(a,b))throw new IllegalStateException(label);}
    int color(byte[] palette,int index){long p=word(palette,index*4);return (int)((p>>19)&31)|(int)((p>>11)&31)<<5|(int)((p>>3)&31)<<10;}
    void loadPalette(Path ref,int pass)throws Exception{write(e,sp,sy.get("_bg_palette").getAsLong(),Files.readAllBytes(ref.resolve("p"+pass+"_latched.raw")));write(e,sp,sy.get("_bg_palette").getAsLong()+6144,be(1,4));}
    void prepare(int bank,int seed)throws Exception{put("_bg_bank",bank);put("_bg_seed",seed);call("_bg_test_prepare");result(0);}
    long stage(int bank,byte[] palette)throws Exception{
        byte[] cram=read("_bg_cram",4096),active=word(read("_bg_banks",20),0)<=1?at("_bg_vram",word(read("_bg_banks",20),0)*0x40000,0x30000):null;
        call("_bg_test_stage");result(0);if(get("_bg_copies")!=33265)throw new IllegalStateException("Stage transfer length");same(cram,read("_bg_cram",4096),"Stage touched CRAM");
        if(active!=null)same(active,at("_bg_vram",word(read("_bg_banks",20),0)*0x40000,0x30000),"Stage touched visible bank");
        same(at("_bg_cache",24596,96),at("_bg_vram",bank*0x40000,96),"Character bytes");same(read("_bg_maps",65536),at("_bg_vram",bank*0x40000+0x20000,65536),"Pattern map bytes");same(read("_bg_lines",896),at("_bg_vram",bank*0x40000+0x10000,896),"Line scroll bytes");
        byte[] back=at("_bg_vram",bank*0x40000+0x107fe,2);if((((back[0]&255)<<8)|(back[1]&255))!=(color(palette,0xbff)|0x8000))throw new IllegalStateException("Back colour");
        return get("_bg_ticket");
    }
    void commit(long ticket,int bank,byte[] palette)throws Exception{
        // Destroy caller source after stage: commit must use its own snapshot.
        write(e,sp,sy.get("_bg_palette").getAsLong(),new byte[6144]);put("_bg_commit_ticket",ticket);call("_bg_test_commit");result(0);
        byte[] state=read("_bg_banks",20);if(word(state,0)!=bank||word(state,4)!=2||get("_bg_selected")!=bank)throw new IllegalStateException("Bank selection");
        byte[] cram=read("_bg_cram",4096);for(int i=0;i<1536;i++){
            int raw=((cram[i*2]&255)<<8)|(cram[i*2+1]&255),source=(32+i/16)*16+(((i&15)+15)&15);
            if(raw!=color(palette,source))throw new IllegalStateException("CRAM remap "+i);
        }
        for(int i=3072;i<4096;i++)if(cram[i]!=(byte)0xa5)throw new IllegalStateException("Unused CRAM guard");
        if(get("_bg_safe")!=get("_bg_selects")||get("_bg_stores")!=get("_bg_safe")*1536)throw new IllegalStateException("Safe-window ordering");
    }
    void rejectedCommit(long ticket)throws Exception{long writes=get("_bg_stores"),safe=get("_bg_safe"),select=get("_bg_selects");put("_bg_commit_ticket",ticket);call("_bg_test_commit");result(0xffffffffL);if(writes!=get("_bg_stores")||safe!=get("_bg_safe")||select!=get("_bg_selects"))throw new IllegalStateException("Stale commit callbacks");}
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/bg-banks-test"),ref=root.resolve("work/palette-bank-reference53");
        sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        call("_bg_test_init");rejectedCommit(0);
        prepare(0,0);loadPalette(ref,0);write(e,sp,sy.get("_bg_palette").getAsLong()+6144,be(0,4));call("_bg_test_stage");result(0xffffffffL);if(get("_bg_copies")!=0)throw new IllegalStateException("Unready palette writes");
        loadPalette(ref,0);byte[] p0=Files.readAllBytes(ref.resolve("p0_latched.pal"));long t0=stage(0,p0);commit(t0,0,p0);println("Bank commit 0 passed");
        prepare(0,1);loadPalette(ref,1);call("_bg_test_stage");result(0xffffffffL);if(get("_bg_copies")!=0)throw new IllegalStateException("Visible bank write");
        prepare(1,1);long last=sy.get("_bg_maps").getAsLong()+65532;write(e,sp,last,be(0xffffffffL,4));call("_bg_test_stage");result(0xffffffffL);if(get("_bg_copies")!=0)throw new IllegalStateException("Late invalid map caused partial upload");prepare(1,1);
        byte[] visible=at("_bg_vram",0,0x30000),cram=read("_bg_cram",4096);put("_bg_fail_at",100);call("_bg_test_stage");result(0xfffffffeL);if(get("_bg_copies")!=100||word(read("_bg_banks",20),4)!=2)throw new IllegalStateException("Failed upload published");same(visible,at("_bg_vram",0,0x30000),"Failed upload changed active VRAM");same(cram,read("_bg_cram",4096),"Failed upload changed palette");put("_bg_fail_at",0);
        byte[] p1=Files.readAllBytes(ref.resolve("p1_latched.pal"));long cancelled=stage(1,p1);put("_bg_commit_ticket",cancelled);call("_bg_test_cancel");result(0);rejectedCommit(cancelled);
        long t1=stage(1,p1);if(t1==cancelled)throw new IllegalStateException("Reused cancelled ticket");call("_bg_test_stage");result(0xffffffffL);if(get("_bg_copies")!=0)throw new IllegalStateException("Pending upload overwritten");rejectedCommit(0);commit(t1,1,p1);println("Bank commit 1 and failure recovery passed");
        prepare(0,2);loadPalette(ref,2);byte[] p2=Files.readAllBytes(ref.resolve("p2_latched.pal"));long t2=stage(0,p2);commit(t2,0,p2);println("Bank commit 0 reuse passed");
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",12);result.addProperty("successful_stages",4);result.addProperty("commits",3);result.addProperty("cancelled_stages",1);result.addProperty("preflight_rejections",4);result.addProperty("copy_failure_injected_after_writes",100);result.addProperty("stale_commits_rejected",3);result.addProperty("halfword_writes_per_complete_stage",33265);result.addProperty("cram_colors_compared",4608);result.addProperty("back_colors_compared",3);result.addProperty("visible_vram_preserved",true);result.addProperty("palette_snapshot_survives_source_mutation",true);result.addProperty("scope","Actual compiled SH-2 inactive-bank uploader and staged CRAM palette conversion versus MAME palette device outputs; instrumented VRAM/CRAM bus, copy failure, cancellation and safe-window callback ordering. Fixed provisional VRAM layout only; callbacks stand in for VDP2 configuration/synchronization. No line-scroll residency proof, GPU rendering, DMA performance, game-loop integration or new Saturn image.");
        Files.writeString(root.resolve("work/lift-test/bg_banks_behavior.json"),result.toString());println("PUNISHER_BG_BANKS_PASS commits=3 colors=4608");
    }
}
