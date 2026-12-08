import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
public class PunisherMapsCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;Path root,out;
    byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
    void put(String name,long value){write(e,sp,sy.get(name).getAsLong(),be(value,4));}
    void reg(int index,int value){write(e,sp,sy.get("_maps_regs").getAsLong()+index*2,be(value,2));}
    int getreg(int index){byte[] b=e.getSharedState().getVar(sp,sy.get("_maps_regs").getAsLong()+index*2,2,true,Reason.INSPECT);return ((b[0]&255)<<8)|(b[1]&255);}
    long call() throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_maps_test_build").getAsLong()));
        for(int i=0;i<15000000;i++){if(t.getCounter().getOffset()==0x060ff100)return word(read("_maps_return",4),0);t.stepInstruction();}throw new IllegalStateException("Map planner budget");
    }
    void load(int frame,int bank)throws Exception{
        Path base=root.resolve(String.format("work/video-start-01/scene/frames/f%05d",frame));write(e,sp,sy.get("_maps_video").getAsLong(),Files.readAllBytes(Path.of(base+".gfx")));write(e,sp,sy.get("_maps_regs").getAsLong(),Files.readAllBytes(Path.of(base+".regs")));put("_maps_capacity",2048);put("_maps_bank",bank);
    }
    void reject(int code)throws Exception{long returned=call();byte[] head=read("_maps_plan",32);if(returned!=(0x100000000L-code)||word(head,0)!=0||word(head,4)!=code)throw new IllegalStateException("Expected planner rejection "+code+" actual="+returned);}
    protected void run() throws Exception {
        root=Path.of(getScriptArgs()[0]);out=root.resolve("work/maps-test");sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        write(e,sp,0x02000000,Files.readAllBytes(root.resolve("work/sprites/sprites.physical.4bpp.bin")));byte[] layout=read("_maps_layout",24);int size=(int)word(layout,0),pixelsOffset=(int)word(layout,20);Files.write(out.resolve("layout.bin"),layout);JsonArray samples=new JsonArray();int n=0;
        for(int frame:new int[]{1200,1500,1800,2100,2399}){
            load(frame,n++%2);long rc=call();byte[] plan=read("_maps_plan",size),cache=read("_maps_cache",20);
            if(rc!=0||word(plan,0)!=1)throw new IllegalStateException("Real map frame "+frame+" error="+word(plan,4)+" cells="+word(cache,4)+" collision_layer="+word(plan,24)+" slot="+word(plan,28));
            int count=(int)word(cache,4);Path prefix=out.resolve("f"+frame);Files.write(Path.of(prefix+".plan"),plan);Files.write(Path.of(prefix+".pixels"),e.getSharedState().getVar(sp,sy.get("_maps_cache").getAsLong()+pixelsOffset,count*32,true,Reason.INSPECT));
            JsonObject sample=new JsonObject();sample.addProperty("frame",frame);sample.addProperty("char_base",word(cache,8));sample.addProperty("cached_cells",count);sample.addProperty("scroll1_cells",word(plan,12));sample.addProperty("scroll2_cells",word(plan,16));sample.addProperty("scroll3_cells",word(plan,20));samples.add(sample);println("Map frame planned "+frame+" cached_cells="+count);
        }
        load(1800,0);reg(41,getreg(41)^0x40);reject(2);
        load(1800,0);reg(17,getreg(17)|0x8000);reject(2);
        load(1800,0);reg(42,0x8000);reject(3);
        load(1800,0);reg(4,0x9200);reg(16,0);byte[] rows=new byte[2048];for(int i=0;i<1024;i++)System.arraycopy(be((i&1)*512,2),0,rows,i*2,2);write(e,sp,sy.get("_maps_video").getAsLong()+0x20000,rows);reject(4);if(word(read("_maps_plan",32),24)!=1)throw new IllegalStateException("Collision was not scroll2");
        load(1800,0);put("_maps_capacity",1);reject(5);
        load(1800,0);reg(4,0x9300);reject(6);
        load(1800,0);reg(41,getreg(41)&~0x26);if(call()!=0||word(read("_maps_plan",32),8)!=0||word(read("_maps_cache",20),4)!=1)throw new IllegalStateException("Disabled plan");
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",12);result.addProperty("real_full_frame_plans",5);result.addProperty("negative_guards",6);result.addProperty("disabled_frame",true);result.addProperty("alias_rejection_verified",true);result.add("frames",samples);result.addProperty("scope","Compiled SH-2 row residency and four-plane cached name generation for five real first-level scene states. Crop352x224; known layer order only, conservative alias detection. Pixel reconstruction and MAME comparison are a separate required host check. No GPU configuration, upload, game-loop link or new Saturn image.");
        Files.writeString(root.resolve("work/lift-test/maps_behavior.json"),result.toString());println("PUNISHER_MAPS_PASS frames=5 guards=6");
    }
}
