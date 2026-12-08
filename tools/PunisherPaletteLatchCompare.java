import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
public class PunisherPaletteLatchCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;
    byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
    void call(String name) throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get(name).getAsLong()));
        for(int i=0;i<2500000;i++){if(t.getCounter().getOffset()==0x060ff100){if(word(read("_test_fault",4),0)!=0)throw new IllegalStateException("Palette helper fault");return;}t.stepInstruction();}throw new IllegalStateException("Palette helper timeout");
    }
    int compareColors(Path palette) throws Exception {
        byte[] expected=Files.readAllBytes(palette),actual=read("_test_colors",6144);
        for(int i=0;i<3072;i++){long rgb=word(expected,i*4);int wanted=0x8000|(int)((rgb>>19)&31)|(int)((rgb>>11)&31)<<5|(int)((rgb>>3)&31)<<10;int got=((actual[i*2]&255)<<8)|(actual[i*2+1]&255);if(got!=wanted)throw new IllegalStateException("Palette color "+i+" "+palette);}
        return 3072;
    }
    protected void run() throws Exception {
        Path root=Path.of(getScriptArgs()[0]),out=root.resolve("work/palette-latch-build"),ref=root.resolve("work/palette-latch-reference01");
        sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        int seeds=0,colors=0;for(int n:new int[]{1200,1500,1800,2100,2399}){byte[] regs=Files.readAllBytes(root.resolve(String.format("work/video-start-01/scene/frames/f%05d.regs",n)));write(e,sp,sy.get("_test_register_seed").getAsLong(),regs);call("_palette_test_init");seeds++;}
        byte[] last=Files.readAllBytes(ref.resolve("initial.pal"));
        for(int pass=0;pass<3;pass++){
            byte[] written=Files.readAllBytes(ref.resolve("p"+pass+"_written.pal"));if(!Arrays.equals(last,written))throw new IllegalStateException("MAME palette changed without DMA");
            byte[] raw=Files.readAllBytes(ref.resolve("p"+pass+"_written.raw"));write(e,sp,sy.get("_test_raw").getAsLong(),raw);call("_palette_test_write");
            if(pass>0)colors+=compareColors(ref.resolve("p"+pass+"_written.pal"));
            call("_palette_test_trigger");if(!Arrays.equals(read("_test_palette",6144),raw))throw new IllegalStateException("Latched raw palette");colors+=compareColors(ref.resolve("p"+pass+"_latched.pal"));last=Files.readAllBytes(ref.resolve("p"+pass+"_latched.pal"));
        }
        byte[] retained=read("_test_palette",6148);call("_palette_test_guards");if(word(read("_test_guards",4),0)!=2||!Arrays.equals(retained,read("_test_palette",6148)))throw new IllegalStateException("Unsupported DMA corrupted palette");
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",12);result.addProperty("real_register_snapshots",seeds);result.addProperty("seed_register_words_verified",seeds*64);result.addProperty("palette_transfers",3);result.addProperty("native_rgb555_words_compared",colors);result.addProperty("unsupported_configuration_guards",2);result.addProperty("scope","Native SH-2 I/O-bound palette latch and existing RGB555 conversion versus MAME palette device. RAM writes preserve presented palette; register trigger copies all six pages. Only Punisher IRQ base 9140/control 3F supported. Five real register banks seed unwritten values. No sprite latch, dynamic VDP2 renderer or new Saturn image.");
        Files.writeString(root.resolve("work/lift-test/palette_latch_behavior.json"),result.toString());println("PUNISHER_PALETTE_LATCH_PASS colors="+colors);
    }
}
