import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
public class PunisherScrollCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;
    byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
    void put(String name,byte[] bytes){write(e,sp,sy.get(name).getAsLong(),bytes);}
    void call(String name) throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get(name).getAsLong()));
        for(int i=0;i<2000000;i++){if(t.getCounter().getOffset()==0x060ff100){if(word(read("_scroll_return",4),0)!=0)throw new IllegalStateException("Scroll error "+word(read("_scroll_return",4),0));return;}t.stepInstruction();}throw new IllegalStateException("Scroll helper budget");
    }
    void compare(String name,byte[] wanted,byte[] actual) {
        if(!Arrays.equals(wanted,actual)){int at=0;while(at<wanted.length&&wanted[at]==actual[at])at++;throw new IllegalStateException(name+" byte="+at+" actual="+(actual[at]&255)+" expected="+(wanted[at]&255));}
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/scroll-test");
        sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        write(e,sp,0x02000000,Files.readAllBytes(root.resolve("work/sprites/sprites.physical.4bpp.bin")));
        JsonArray cases=JsonParser.parseString(Files.readString(out.resolve("cases.json"))).getAsJsonObject().getAsJsonArray("cases");int count=0,captured=0,spans=0;
        for(JsonElement item:cases){JsonObject c=item.getAsJsonObject();Path folder=Path.of(c.get("path").getAsString());String name=c.get("name").getAsString();
            put("_scroll_video",Files.readAllBytes(folder.resolve("video.bin")));put("_scroll_regs",Files.readAllBytes(folder.resolve("regs.bin")));put("_scroll_y",be(c.get("y").getAsLong(),4));put("_scroll_unmap_odd",be(c.get("unmap_odd").getAsBoolean()?1:0,4));
            call("_scroll_test_background");compare(name+" background",Files.readAllBytes(folder.resolve("background.bin")),read("_scroll_background",768));compare(name+" front",Files.readAllBytes(folder.resolve("front.bin")),read("_scroll_front",384));
            for(int layer=0;layer<3;layer++){
                put("_scroll_layer",be(layer,4));call("_scroll_test_layer");compare(name+" layer "+layer,Files.readAllBytes(folder.resolve("layer"+layer+".bin")),read("_scroll_pixels",768));
                byte[] line=read("_scroll_line_result",792);int n=(int)word(line,0),enabled=(int)word(line,4),length=0;if(n>49||(enabled==0&&n!=0))throw new IllegalStateException("Span count");
                for(int i=0;i<n;i++){int at=8+i*16;int x=((line[at+4]&255)<<8)|(line[at+5]&255);if(x!=length)throw new IllegalStateException("Span gap");length+=((line[at+6]&255)<<8)|(line[at+7]&255);}
                if(enabled!=0&&length!=384)throw new IllegalStateException("Span coverage");spans+=n;
            }
            count++;if(!c.get("synthetic").getAsBoolean())captured++;if(count%5==0)println("Scroll compared "+count+"/"+cases.size());
        }
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",count);result.addProperty("captured_scene_lines",captured);result.addProperty("synthetic_lines",count-captured);result.addProperty("layers_per_line",3);result.addProperty("width",384);result.addProperty("background_indices_compared",count*384);result.addProperty("occlusion_pixels_compared",count*384);result.addProperty("layer_pixels_compared",count*384*3);result.addProperty("spans_checked",spans);result.addProperty("scope","Compiled SH-2 map/span decoder and CPU diagnostic compositor versus independent supplied-kit Python renderer. 15 lines from five previously MAME-verified scene captures plus synthetic scroll/order/priority/flip/unmapped cases. Not full-frame native rendering, not integrated autonomous game backgrounds, no VDP2 upload or measured Saturn performance.");
        Files.writeString(root.resolve("work/lift-test/scroll_behavior.json"),result.toString());println("PUNISHER_SCROLL_PASS cases="+count);
    }
}
