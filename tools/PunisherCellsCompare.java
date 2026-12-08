import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
public class PunisherCellsCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;
    byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
    void put(String name,long value){write(e,sp,sy.get(name).getAsLong(),be(value,4));}
    void call(String name) throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get(name).getAsLong()));
        for(int i=0;i<1000000;i++){if(t.getCounter().getOffset()==0x060ff100){if(!name.equals("_cells_test_guards")&&word(read("_cells_return",4),0)!=0)throw new IllegalStateException("Cell helper error "+word(read("_cells_return",4),0));return;}t.stepInstruction();}throw new IllegalStateException("Cell helper budget");
    }
    void verify(JsonObject expected,long pattern,String label){
        if((pattern&0xffff8000L)!=expected.get("attributes").getAsLong())throw new IllegalStateException("PND attributes "+label);
        int slot=(int)(pattern&0x7fff)-0x800,count=(int)word(read("_cells_cache",20),4);if(slot<0||slot>=count)throw new IllegalStateException("PND character address "+label);
        long pixels=sy.get("_cells_cache").getAsLong()+20+4096*2+2048*8+slot*32;
        byte[] raw=e.getSharedState().getVar(sp,pixels,32,true,Reason.INSPECT);JsonArray wanted=expected.getAsJsonArray("pixels");
        for(int y=0;y<8;y++)for(int x=0;x<8;x++){
            int sx=(pattern&0x40000000L)!=0?7-x:x,sy=(pattern&0x80000000L)!=0?7-y:y;
            int value=raw[sy*4+sx/2]&255,nibble=(sx&1)!=0?value&15:value>>4;
            int got=512+(int)((pattern>>16)&127)*16+((nibble+15)&15);
            if(got!=wanted.get(y*8+x).getAsInt())throw new IllegalStateException("Cell pixel "+label+" "+x+","+y+" actual="+got+" expected="+wanted.get(y*8+x));
        }
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/cells-test");
        sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        write(e,sp,0x02000000,Files.readAllBytes(root.resolve("work/sprites/sprites.physical.4bpp.bin")));call("_cells_test_init");
        JsonArray fixtures=JsonParser.parseString(Files.readString(out.resolve("cases.json"))).getAsJsonObject().getAsJsonArray("fixtures");int cells=0,repeats=0,rectangles=0;
        for(JsonElement f:fixtures){JsonObject fixture=f.getAsJsonObject();String name=fixture.get("name").getAsString();Path folder=Path.of(fixture.get("path").getAsString());
            write(e,sp,sy.get("_cells_video").getAsLong(),Files.readAllBytes(folder.resolve("video.bin")));write(e,sp,sy.get("_cells_regs").getAsLong(),Files.readAllBytes(folder.resolve("regs.bin")));put("_cells_unmap",fixture.get("unmap").getAsBoolean()?1:0);put("_cells_front",fixture.get("front").getAsBoolean()?1:0);
            long before=word(read("_cells_cache",20),16);
            for(JsonElement request:fixture.getAsJsonArray("requests")){JsonObject c=request.getAsJsonObject();put("_cells_layer",c.get("layer").getAsLong());put("_cells_col",c.get("col").getAsLong());put("_cells_row",c.get("row").getAsLong());call("_cells_test_one");long pattern=word(read("_cells_pattern",4),0);verify(c,pattern,name);cells++;
                long misses=word(read("_cells_cache",20),16),count=word(read("_cells_cache",20),4);call("_cells_test_one");if(pattern!=word(read("_cells_pattern",4),0)||misses!=word(read("_cells_cache",20),16)||count!=word(read("_cells_cache",20),4))throw new IllegalStateException("Cache hit allocated or changed PND");repeats++;
            }
            for(JsonElement rectangle:fixture.getAsJsonArray("rects")){JsonObject c=rectangle.getAsJsonObject();put("_cells_layer",c.get("layer").getAsLong());put("_cells_col",c.get("col").getAsLong());put("_cells_row",c.get("row").getAsLong());call("_cells_test_rect");byte[] names=read("_cells_names",72);
                for(int y=0;y<3;y++)for(int x=0;x<6;x++){long pattern=word(names,(y*6+x)*4);if(x<4){verify(c.getAsJsonArray("cells").get(y*4+x).getAsJsonObject(),pattern,name+" rect");cells++;}else if(pattern!=0xa5a5a5a5L)throw new IllegalStateException("Rectangle stride guard");}rectangles++;
            }
            if(name.equals("palette")&&before!=word(read("_cells_cache",20),16))throw new IllegalStateException("Palette-only change allocated graphics");
            println("Cells compared fixture "+name+" cells="+cells);
        }
        byte[] stats=read("_cells_cache",20);call("_cells_test_guards");if(word(read("_cells_guards",4),0)!=9)throw new IllegalStateException("Cell guard failure "+word(read("_cells_guards",4),0));
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",fixtures.size());result.addProperty("cells_compared",cells);result.addProperty("pixels_compared",cells*64);result.addProperty("repeat_hits_checked",repeats);result.addProperty("rectangles_checked",rectangles);result.addProperty("guard_checks",9);result.addProperty("cached_cells_including_blank",word(stats,4));result.addProperty("cache_hits",word(stats,12));result.addProperty("cache_misses",word(stats,16));result.addProperty("palette_only_change_allocations",0);result.addProperty("scope","Actual compiled SH-2 CPS cell subdivision, filtered physical-4bpp cache and libyaul 2-word PND creation. Host reconstructs 8x8 cells from cache bytes and PND flips/palettes versus independent planar CPS renderer. Includes wrapped world coordinates, rectangles with stride, repeat hits, exhaustion and transparent-pen-mask rejection. No VDP2 upload, bank swap, eviction policy, row-scroll residency planner, new ISO or Saturn hardware run.");
        Files.writeString(root.resolve("work/lift-test/cells_behavior.json"),result.toString());println("PUNISHER_CELLS_PASS cells="+cells);
    }
}
