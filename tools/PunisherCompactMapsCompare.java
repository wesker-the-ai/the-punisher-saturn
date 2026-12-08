import ghidra.app.plugin.processors.sleigh.SleighLanguage;
import ghidra.pcode.emu.PcodeEmulator;
import ghidra.pcode.exec.PcodeExecutorStatePiece.Reason;
import ghidra.program.model.lang.LanguageID;
import com.google.gson.*;
import java.nio.file.*;
public class PunisherCompactMapsCompare extends PunisherCompareSH2 {
 PcodeEmulator e;ghidra.pcode.emu.PcodeThread<byte[]> t;SleighLanguage h;
 ghidra.program.model.address.AddressSpace sp;JsonObject sy;Path root,out;
 byte[] read(String name,int bytes){return e.getSharedState().getVar(sp,sy.get(name).getAsLong(),bytes,true,Reason.INSPECT);}
 void put(String name,long value){write(e,sp,sy.get(name).getAsLong(),be(value,4));}
 long call() throws Exception {
  StringBuilder z=new StringBuilder();for(int i=0;i<16;i++)z.append("r"+i+"=0;");
  init(t,h,z+String.format("pc=0x%x;r15=0x060ff000;pr=0x060ff100;sr=0;",sy.get("_maps_test_build").getAsLong()));
  for(int i=0;i<50000000;i++){if(t.getCounter().getOffset()==0x060ff100)return word(read("_maps_return",4),0);t.stepInstruction();}
  throw new IllegalStateException("Compact map budget");
 }
 protected void run() throws Exception {
  root=Path.of(getScriptArgs()[0]);out=root.resolve("work/maps-compact58");
  sy=JsonParser.parseString(Files.readString(out.resolve("symbols.json"))).getAsJsonObject();
  h=(SleighLanguage)getLanguage(new LanguageID("SuperH:BE:32:SH-2"));e=new PcodeEmulator(h);t=e.newThread();sp=h.getDefaultSpace();
  byte[] image=Files.readAllBytes(out.resolve("test.bin"));write(e,sp,0x06004000,image);
  write(e,sp,0x06004000+image.length,new byte[(int)(sy.get("_test_bss_end").getAsLong()-0x06004000-image.length)]);
  write(e,sp,0x02000000,Files.readAllBytes(root.resolve("work/sprites/sprites.physical.4bpp.bin")));
  byte[] layout=read("_maps_layout",24);int size=(int)word(layout,0),pixelsOffset=(int)word(layout,20);
  Files.write(out.resolve("layout.bin"),layout);JsonArray samples=new JsonArray();int bank=0;
  for(int frame:new int[]{1200,1500,1800}){
   Path base=root.resolve(String.format("work/hud-two-players58/f%05d",frame));
   write(e,sp,sy.get("_maps_video").getAsLong(),Files.readAllBytes(Path.of(base+".video")));
   write(e,sp,sy.get("_maps_regs").getAsLong(),Files.readAllBytes(Path.of(base+".regs")));
   put("_maps_capacity",2048);put("_maps_bank",bank);long rc=call();
   byte[] plan=read("_maps_plan",size),cache=read("_maps_cache",20);
   if(rc!=0||word(plan,0)!=1)throw new IllegalStateException("Compact map error "+word(plan,4));
   int count=(int)word(cache,4);Path prefix=out.resolve("f"+frame);
   Files.write(Path.of(prefix+".plan"),plan);
   Files.write(Path.of(prefix+".pixels"),e.getSharedState().getVar(sp,sy.get("_maps_cache").getAsLong()+pixelsOffset,count*32,true,Reason.INSPECT));
   JsonObject sample=new JsonObject();sample.addProperty("frame",frame);sample.addProperty("char_base",word(cache,8));sample.addProperty("cached_cells",count);samples.add(sample);
   println("Compact 2P planned frame="+frame+" cells="+count);bank^=1;
  }
  put("_maps_capacity",1);if(call()!=0xfffffffbL)throw new IllegalStateException("Cache guard failed");
  put("_maps_capacity",2048);write(e,sp,sy.get("_maps_regs").getAsLong()+12,be(1,2));
  if(call()!=0xfffffff9L)throw new IllegalStateException("HUD alignment guard failed");
  JsonObject result=new JsonObject();result.addProperty("passed",true);result.add("frames",samples);result.addProperty("guards",2);
  Files.writeString(out.resolve("behavior.json"),result.toString());println("PUNISHER_COMPACT_MAPS_PASS");
 }
}
