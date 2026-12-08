import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
import java.util.Arrays;
public class PunisherVdp2SelectorCompare extends PunisherCompareSH2 {
    PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
    ghidra.program.model.address.AddressSpace sp;JsonObject sy;Path root,out;
    byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
    void put(String name,long value){write(e,sp,sy.get(name).getAsLong(),be(value,4));}
    long get(String name){return word(read(name,4),0);}
    void call(String name) throws Exception {
        StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get(name).getAsLong()));
        for(int i=0;i<1000000;i++){
            if((i&4095)==0&&get("_sel_fault")!=0)throw new IllegalStateException("Selector/SDK fault "+get("_sel_fault"));
            if(t.getCounter().getOffset()==0x060ff100){if(get("_sel_fault")!=0)throw new IllegalStateException("Selector callback order");return;}t.stepInstruction();
        }throw new IllegalStateException("Selector budget "+name+" fault="+get("_sel_fault"));
    }
    void result(long value){if(get("_sel_return")!=value)throw new IllegalStateException("Selector result "+get("_sel_return")+" expected="+value);}
    void prepare(int frame,int bank,int ticket)throws Exception{
        write(e,sp,sy.get("_sel_plan").getAsLong(),Files.readAllBytes(root.resolve("work/maps-test/f"+frame+".plan")));put("_sel_bank",bank);put("_sel_ticket",ticket);call("_sel_test_prepare");
    }
    void noCallbacks(){if(get("_sel_safe")!=0||get("_sel_stores")!=0||get("_sel_flushes")!=0)throw new IllegalStateException("Rejected selector issued callbacks");}
    protected void run() throws Exception {
        root=Path.of(getScriptArgs()[0]);out=root.resolve("work/vdp2-selector-test");sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
        int n=0;JsonArray fixtures=new JsonArray();
        for(int frame:new int[]{1200,1500,1800,2100,2399}){
            int bank=n%2,ticket=100+n++;prepare(frame,bank,ticket);call("_sel_test_bind");result(0);byte[] binding=read("_sel_binding",52);
            write(e,sp,sy.get("_sel_plan").getAsLong(),new byte[66496]);call("_sel_test_commit");result(0);
            if(get("_sel_safe")!=1||get("_sel_stores")!=1536||get("_sel_flushes")!=1||word(read("_sel_banks",20),0)!=bank||word(read("_sel_banks",20),4)!=2)throw new IllegalStateException("Selector publication");
            if(!Arrays.equals(binding,read("_sel_binding",52)))throw new IllegalStateException("Binding changed after plan destruction");
            Files.write(out.resolve("f"+frame+".regs"),read("_sel_registers",288));Files.write(out.resolve("f"+frame+".binding"),binding);
            JsonObject f=new JsonObject();f.addProperty("frame",frame);f.addProperty("bank",bank);f.addProperty("ticket",ticket);fixtures.add(f);println("Actual libyaul selector committed "+frame+" bank="+bank);
        }
        prepare(1200,1,200);write(e,sp,sy.get("_sel_plan").getAsLong()+8,be(0,4));call("_sel_test_bind");result(0);call("_sel_test_commit");result(0);Files.write(out.resolve("disabled.regs"),read("_sel_registers",288));
        prepare(1200,0,201);write(e,sp,sy.get("_sel_plan").getAsLong(),be(0,4));call("_sel_test_bind");result(0xffffffffL);if(word(read("_sel_binding",52),0)!=0)throw new IllegalStateException("Failed bind left old binding valid");call("_sel_test_commit");result(0xffffffffL);noCallbacks();
        prepare(1200,0,202);call("_sel_test_bind");result(0);write(e,sp,sy.get("_sel_banks").getAsLong()+12,be(203,4));call("_sel_test_commit");result(0xffffffffL);noCallbacks();
        prepare(1200,0,204);call("_sel_test_bind");result(0);write(e,sp,sy.get("_sel_binding").getAsLong()+4,be(2,4));call("_sel_test_commit");result(0xffffffffL);noCallbacks();
        prepare(1200,0,205);call("_sel_test_bind");result(0);write(e,sp,sy.get("_sel_binding").getAsLong()+16,be(1,4));call("_sel_test_commit");result(0xffffffffL);noCallbacks();
        prepare(1200,0,206);call("_sel_test_bind");result(0);write(e,sp,sy.get("_sel_binding").getAsLong()+16,be(0x02000000,4));call("_sel_test_commit");result(0xffffffffL);noCallbacks();
        prepare(1200,0,207);write(e,sp,sy.get("_sel_plan").getAsLong()+8,be(8,4));call("_sel_test_bind");result(0xffffffffL);noCallbacks();
        JsonObject result=new JsonObject();result.addProperty("passed",true);result.addProperty("cases",12);result.addProperty("real_plan_commits",5);result.addProperty("disabled_commit",true);result.addProperty("negative_guards",6);result.addProperty("source_plan_destroyed_after_bind",true);result.addProperty("actual_libyaul_linked",true);result.add("frames",fixtures);result.addProperty("scope","Actual installed libyaul code executes in SH-2 emulator and generates its register shadow through a ticket-bound snapshot. CRAM/safe-window/flush hooks are observed test callbacks; no real GPU scanout or hardware sync is executed. Register decoding is a separate required check. No new Saturn image or game-loop integration.");
        Files.writeString(root.resolve("work/lift-test/vdp2_selector_behavior.json"),result.toString());println("PUNISHER_VDP2_SELECTOR_PASS actual_sdk_plans=5 guards=6");
    }
}
