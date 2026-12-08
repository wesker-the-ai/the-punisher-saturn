import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

public class PunisherCacheCompare extends PunisherCompareSH2 {
    protected boolean presenting(){return false;}
    byte[] hex(String s){return java.util.HexFormat.of().parseHex(s);}
    void execute(ghidra.pcode.emu.PcodeThread<byte[]> t,SleighLanguage h,long entry,int budget){
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");
        init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",entry));
        for(int i=0;i<budget;i++){if(t.getCounter().getOffset()==0x060ff100)return;t.stepInstruction();}
        throw new IllegalStateException("Cache instruction budget at "+t.getCounter());
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve(presenting()?"work/present-test":"work/cache-test");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject(),suite=JsonParser.parseString(Files.readString(out.resolve("cases.json"))).getAsJsonObject();
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var sp=h.getDefaultSpace();
        byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        execute(t,h,sy.get("_cache_palette_test").getAsLong(),20000000);
        byte[] expectedPalette=Files.readAllBytes(out.resolve("palette.expected.bin")),actualPalette=e.getSharedState().getVar(sp,sy.get("_cache_all_colors").getAsLong(),expectedPalette.length,true,Reason.INSPECT);
        if(!Arrays.equals(actualPalette,expectedPalette)){int i=0;while(actualPalette[i]==expectedPalette[i])i++;throw new IllegalStateException("RGB555 mismatch at colour "+i/2);}
        println("Native palette passed all 65536 MAME colours");
        JsonArray codes=suite.getAsJsonArray("codes");for(int i=0;i<codes.size();i++)write(e,sp,sy.get("_cache_codes").getAsLong()+i*4,be(codes.get(i).getAsLong(),4));
        write(e,sp,sy.get("_cache_code_count").getAsLong(),be(codes.size(),4));write(e,sp,sy.get("_cache_payload").getAsLong(),Files.readAllBytes(out.resolve("payload.bin")));
        long storage=sy.get("_cache_commands").getAsLong(),commands=storage+32;byte[] dirty=new byte[32+515*32+32];Arrays.fill(dirty,(byte)0xa5);
        byte[] vram=new byte[0x80000],wantVram=new byte[0x80000];Arrays.fill(vram,(byte)0x5a);Arrays.fill(wantVram,(byte)0x5a);
        if(presenting())write(e,sp,0x25c00000L,vram);
        long textureOffset=word(e.getSharedState().getVar(sp,sy.get("_cache_texture_offset").getAsLong(),4,true,Reason.INSPECT),0),clutOffset=word(e.getSharedState().getVar(sp,sy.get("_cache_clut_offset").getAsLong(),4,true,Reason.INSPECT),0);
        int cases=0,scene=0,negative=0,transfers=0,presented=0;long uploadBytes=0,nativeResourceBytes=0,nativeCommandBytes=0;
        for(JsonElement item:suite.getAsJsonArray("cases")){
            JsonObject c=item.getAsJsonObject();String name=c.get("name").getAsString();int reg=c.get("reg").getAsInt(),fault=c.get("fault").getAsInt();
            write(e,sp,sy.get("_cache_video").getAsLong()+((reg<<8)&0x3ffff),hex(c.get("raw").getAsString()));write(e,sp,sy.get("_cache_video").getAsLong()+0x14000,hex(c.get("palette").getAsString()));
            for(String key:new String[]{"reg","bank","fault"})write(e,sp,sy.get(key.equals("reg")?"_cache_register":"_cache_"+key).getAsLong(),be(c.get(key).getAsLong(),4));
            write(e,sp,storage,dirty);execute(t,h,sy.get("_cache_test").getAsLong(),2000000);
            String[] fields={"_cache_return","_cache_begin_return","_cache_error"},expected={"returned","begin","error"};
            for(int i=0;i<3;i++){long value=word(e.getSharedState().getVar(sp,sy.get(fields[i]).getAsLong(),4,true,Reason.INSPECT),0);if(value!=c.get(expected[i]).getAsLong())throw new IllegalStateException(name+" "+fields[i]+" actual="+value+" expected="+c.get(expected[i]));}
            byte[] expectedCommands=hex(c.get("commands").getAsString()),gotCommands=e.getSharedState().getVar(sp,commands,expectedCommands.length,true,Reason.INSPECT);
            if(!Arrays.equals(gotCommands,expectedCommands)){int i=0;while(gotCommands[i]==expectedCommands[i])i++;throw new IllegalStateException("Cached VDP1 packet "+name+" at "+i);}
            for(long guard:new long[]{storage,commands+515*32})for(byte value:e.getSharedState().getVar(sp,guard,32,true,Reason.INSPECT))if(value!=(byte)0xa5)throw new IllegalStateException("Command guard "+name);
            if(fault==7)for(byte value:e.getSharedState().getVar(sp,commands+96,512*32,true,Reason.INSPECT))if(value!=(byte)0xa5)throw new IllegalStateException("Command capacity "+name);
            JsonArray plans=c.getAsJsonArray("transfers");long planCount=word(e.getSharedState().getVar(sp,sy.get("_cache_upload_count").getAsLong(),4,true,Reason.INSPECT),0);
            if(planCount!=plans.size())throw new IllegalStateException("Transfer count "+name);
            boolean success=c.get("returned").getAsLong()==0;
            long tiles=word(e.getSharedState().getVar(sp,sy.get("_cache_tiles_used").getAsLong(),4,true,Reason.INSPECT),0);
            if(success&&(tiles!=c.get("tiles").getAsLong()||word(e.getSharedState().getVar(sp,sy.get("_cache_palette_used").getAsLong(),4,true,Reason.INSPECT),0)!=c.get("palette_mask").getAsLong()))throw new IllegalStateException("Cache deduplication "+name);
            if((fault==2||fault==7)&&tiles!=1)throw new IllegalStateException("Partial allocation was not exercised "+name);
            for(int i=0;i<plans.size();i++){
                JsonObject plan=plans.get(i).getAsJsonObject();byte[] header=e.getSharedState().getVar(sp,sy.get("_cache_plan").getAsLong()+i*12,12,true,Reason.INSPECT),data=hex(plan.get("data").getAsString());
                long source=word(header,0),destination=word(header,4),length=word(header,8),expectedSource=sy.get("_cache_state").getAsLong()+(plan.get("kind").getAsString().equals("textures")?textureOffset:clutOffset);
                if(source!=expectedSource||destination!=plan.get("destination").getAsLong()||length!=data.length)throw new IllegalStateException("Transfer header "+name);
                byte[] got=e.getSharedState().getVar(sp,source,data.length,true,Reason.INSPECT);if(!Arrays.equals(got,data))throw new IllegalStateException("Transfer payload "+name+" "+plan.get("kind"));
                int at=(int)(destination-0x25c00000L);
                if(!presenting()||fault!=8){System.arraycopy(got,0,vram,at,got.length);System.arraycopy(data,0,wantVram,at,data.length);}
                transfers++;uploadBytes+=data.length;
            }
            if(presenting()){
                boolean submitted=success&&fault!=8;
                String[] names={"_present_return","_present_retry","_present_events","_present_errors","_present_rejections","_present_interval","_present_mode"};
                long[] values={submitted?0:0xffffffffL,0xffffffffL,submitted?123451:0,0,9,0xffffffffL,0};
                for(int i=0;i<names.length;i++)if(word(e.getSharedState().getVar(sp,sy.get(names[i]).getAsLong(),4,true,Reason.INSPECT),0)!=values[i])throw new IllegalStateException("Presenter state "+name+" "+names[i]);
                long state=sy.get("_present_state").getAsLong();
                if(word(e.getSharedState().getVar(sp,state,4,true,Reason.INSPECT),0)!=(submitted?(c.get("bank").getAsInt()^1):c.get("bank").getAsInt())||word(e.getSharedState().getVar(sp,state+8,4,true,Reason.INSPECT),0)!=(submitted?1:0))throw new IllegalStateException("Presenter bank "+name);
                if(submitted){
                    System.arraycopy(expectedCommands,0,wantVram,0,expectedCommands.length);
                    presented++;nativeCommandBytes+=expectedCommands.length;
                    for(JsonElement plan:plans)nativeResourceBytes+=hex(plan.getAsJsonObject().get("data").getAsString()).length;
                }
                vram=e.getSharedState().getVar(sp,0x25c00000L,wantVram.length,true,Reason.INSPECT);
            }
            if(!Arrays.equals(vram,wantVram))throw new IllegalStateException("Simulated VRAM preservation "+name);
            cases++;if(name.startsWith("scene_"))scene++;if(!success)negative++;if(cases%50==0)println("Cached frames compared "+cases);
        }
        JsonObject summary=new JsonObject();summary.addProperty("passed",true);summary.addProperty("cases",cases);summary.addProperty("scene_frames",scene);summary.addProperty("negative_cases",negative);summary.addProperty("palette_words_compared",65536);summary.addProperty("transfers_compared",transfers);summary.addProperty("payload_bytes_compared",uploadBytes);summary.addProperty("command_bytes_match",true);summary.addProperty("staged_texture_and_clut_bytes_match",true);summary.addProperty("failed_frames_publish_no_transfers",true);
        summary.addProperty("scope","Actual compiled SH-2 cache, RGB555 conversion and bridge; MAME palette oracle, real packed graphics and native scene traces. Alternating planned VRAM banks are applied in host memory only. No DMA, physical residency, VBlank, VDP2 or Saturn boot.");
        if(presenting()){
            summary.addProperty("scope","Actual compiled SH-2 volatile VRAM writes and presenter with stubbed libyaul sync/command transfer. Complete emulated VRAM compared. No physical Saturn, real IRQ timing or DMA execution.");
            summary.addProperty("rejection_checks",cases*9);
            summary.addProperty("frames_submitted",presented);summary.addProperty("frames_rejected",cases-presented);
            summary.addProperty("native_resource_bytes_compared",nativeResourceBytes);summary.addProperty("command_transfer_bytes_compared",nativeCommandBytes);
            summary.addProperty("retry_rejected",true);summary.addProperty("sync_call_order",123451);
        }
        Files.writeString(root.resolve(presenting()?"work/lift-test/present_behavior.json":"work/lift-test/cache_behavior.json"),summary.toString());println(presenting()?"PUNISHER_PRESENT_PASS cases="+cases:"PUNISHER_CACHE_PASS cases="+cases);
    }
}
