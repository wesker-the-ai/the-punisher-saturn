import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;

public class PunisherFrameCompare extends PunisherCompareSH2 {
    protected boolean latched(){return false;}
    byte[] hex(String s){return java.util.HexFormat.of().parseHex(s);}
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/frame-test");
        JsonObject sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
        JsonObject suite=JsonParser.parseString(Files.readString(out.resolve("cases.json"))).getAsJsonObject();
        SleighLanguage h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));PcodeEmulator e=new PcodeEmulator(h);var t=e.newThread();var sp=h.getDefaultSpace();
        byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        int resources=suite.getAsJsonArray("codes").size();
        for(int i=0;i<resources;i++){
            write(e,sp,sy.get("_frame_codes").getAsLong()+i*4,be(suite.getAsJsonArray("codes").get(i).getAsLong(),4));
            write(e,sp,sy.get("_frame_blank").getAsLong()+i*4,be(suite.getAsJsonArray("blank").get(i).getAsLong(),4));
        }
        write(e,sp,sy.get("_frame_code_count").getAsLong(),be(resources,4));
        write(e,sp,sy.get("_frame_use_latch").getAsLong(),be(latched()?1:0,4));
        long storage=sy.get("_frame_storage").getAsLong(),commands=storage+32;byte[] dirty=new byte[32+515*32+32];Arrays.fill(dirty,(byte)0xa5);
        int cases=0,scene=0,negative=0,sprites=0;
        for(JsonElement item:suite.getAsJsonArray("cases")){
            JsonObject c=item.getAsJsonObject();String name=c.get("name").getAsString();int reg=c.get("reg").getAsInt(),offset=(reg<<8)&0x3ffff;
            if(latched()&&(c.get("fault").getAsInt()!=0||offset+2048>0x30000))continue;
            if(offset+2048<=0x30000)write(e,sp,sy.get("_frame_video").getAsLong()+offset,hex(c.get("raw").getAsString()));
            String[] keys={"reg","screen","fault","tc","cc"},symbols={"_frame_register","_frame_screen","_frame_fault","_frame_tile_capacity","_frame_command_capacity"};
            for(int i=0;i<keys.length;i++)write(e,sp,sy.get(symbols[i]).getAsLong(),be(c.get(keys[i]).getAsLong(),4));
            write(e,sp,storage,dirty);
            StringBuilder zero=new StringBuilder();for(int i=0;i<16;i++)zero.append("r"+i+"=0;");
            init(t,h,zero+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_frame_test").getAsLong()));
            boolean returned=false;for(int n=0;n<1000000;n++){if(t.getCounter().getOffset()==0x060ff100){returned=true;break;}t.stepInstruction();}
            if(!returned)throw new IllegalStateException("Bridge execution budget "+name);
            long actualReturn=word(e.getSharedState().getVar(sp,sy.get("_frame_return").getAsLong(),4,true,Reason.INSPECT),0);
            if(actualReturn!=c.get("returned").getAsLong())throw new IllegalStateException("Bridge return "+name+" actual="+actualReturn);
            byte[] result=e.getSharedState().getVar(sp,sy.get("_frame_result").getAsLong(),48,true,Reason.INSPECT);
            JsonArray expected=c.getAsJsonArray("result");for(int i=0;i<12;i++)if(word(result,i*4)!=expected.get(i).getAsLong())throw new IllegalStateException("Bridge result "+name+" field="+i+" actual="+word(result,i*4)+" expected="+expected.get(i));
            if(!c.get("commands").isJsonNull()){
                byte[] want=hex(c.get("commands").getAsString()),got=e.getSharedState().getVar(sp,commands,want.length,true,Reason.INSPECT);
                if(!Arrays.equals(got,want)){int at=0;while(got[at]==want[at])at++;throw new IllegalStateException("VDP1 bytes "+name+" at="+at+" actual="+(got[at]&255)+" expected="+(want[at]&255));}
            }
            for(long guard:new long[]{storage,commands+515*32})for(byte value:e.getSharedState().getVar(sp,guard,32,true,Reason.INSPECT))if(value!=(byte)0xa5)throw new IllegalStateException("Command guard "+name);
            int capacity=c.get("cc").getAsInt();if(capacity<515)for(byte value:e.getSharedState().getVar(sp,commands+capacity*32,(515-capacity)*32,true,Reason.INSPECT))if(value!=(byte)0xa5)throw new IllegalStateException("Declared command capacity "+name);
            cases++;if(name.startsWith("scene_"))scene++;if(actualReturn!=0)negative++;sprites+=(int)word(result,32);
            if(cases%100==0)println("Bridge compared "+cases);
        }
        JsonObject summary=new JsonObject();summary.addProperty("passed",true);summary.addProperty("cases",cases);summary.addProperty("scene_cases",scene);summary.addProperty("source_frames",420);summary.addProperty("screen_modes",2);summary.addProperty("negative_cases",negative);summary.addProperty("unique_resource_tiles",resources);summary.addProperty("sprites_including_partial_failure_diagnostics",sprites);summary.addProperty("all_command_bytes_match",true);summary.addProperty("command_guards_preserved",true);
        summary.addProperty("scope","Actual compiled SH-2 bridge checked against independent host geometry/command specification; real native CPS trace, identity mapper and planned residency fixture. No VRAM upload, palette validation, Saturn boot or backgrounds.");
        summary.addProperty("retained_objects_after_source_poison",latched());
        Files.writeString(root.resolve(latched()?"work/lift-test/frame_latched_behavior.json":"work/lift-test/frame_behavior.json"),summary.toString());println("PUNISHER_FRAME_PASS cases="+cases);
    }
}
