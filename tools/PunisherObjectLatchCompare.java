import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
public class PunisherObjectLatchCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;
    byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
    void call(String name) throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get(name).getAsLong()));
        for(int i=0;i<200000;i++){if(t.getCounter().getOffset()==0x060ff100)return;t.stepInstruction();}throw new IllegalStateException("Object helper timeout");
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/object-latch-build"),ref=root.resolve("work/object-latch-reference04");
        sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        call("_object_test_init");if(word(read("_object_latched",2056),2052)!=0)throw new IllegalStateException("Object ready before capture");
        for(int pass=0;pass<4;pass++){
            byte[] previous=read("_object_latched",2056);
            for(int bank=0;bank<2;bank++)write(e,sp,sy.get("_object_video").getAsLong()+bank*0x4000,Files.readAllBytes(ref.resolve("p"+pass+"_bank"+bank+".raw")));
            write(e,sp,sy.get("_object_register").getAsLong(),be(pass%2==0?0x9000:0x9040,4));
            if(!Arrays.equals(previous,read("_object_latched",2056)))throw new IllegalStateException("Premature object update");
            call("_object_test_capture");byte[] actual=read("_object_latched",2056),want=Files.readAllBytes(ref.resolve("p"+(pass+1)+"_before.obj"));
            if(word(read("_object_return",4),0)!=0||!Arrays.equals(Arrays.copyOf(actual,2048),want)||word(actual,2048)!=(pass%2==0?0x900000:0x904000)||word(actual,2052)!=pass+1)throw new IllegalStateException("Object MAME buffer mismatch "+pass);
            byte[] dirty=new byte[2048];Arrays.fill(dirty,(byte)0xa5);write(e,sp,sy.get("_object_video").getAsLong()+(pass%2)*0x4000,dirty);
            if(!Arrays.equals(actual,read("_object_latched",2056)))throw new IllegalStateException("Mutable object source leaked");
        }
        byte[] retained=read("_object_latched",2056);call("_object_test_guards");if(word(read("_object_guards",4),0)!=4||!Arrays.equals(retained,read("_object_latched",2056)))throw new IllegalStateException("Object guard corruption");
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",9);result.addProperty("mame_buffer_transfers",4);result.addProperty("bytes_compared",8192);result.addProperty("unsupported_range_and_null_guards",4);result.addProperty("scope","Native SH-2 retained object buffer versus controlled MAME saved item; source mutation and register writes do not alter retained bytes. Caller owns boundary timing. No native scheduler timing or Saturn hardware run.");
        Files.writeString(root.resolve("work/lift-test/object_latch_behavior.json"),result.toString());println("PUNISHER_OBJECT_LATCH_PASS transfers=4");
    }
}
