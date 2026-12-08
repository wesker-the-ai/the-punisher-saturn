// Bounded static bootstrap analysis. Ghidra's available 68k language is a 68040
// superset: output must be reviewed for 68000 validity, not used as a translator.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Instruction;
import java.io.PrintWriter;
import java.io.File;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.program.model.listing.Function;

public class PunisherBootstrap extends GhidraScript {
    public void run() throws Exception {
        File folder = new File(getScriptArgs()[0]);
        folder.mkdirs();
        if (currentProgram.getMemory().getBlock("work_ram") == null)
            currentProgram.getMemory().createUninitializedBlock("work_ram", toAddr(0xff0000), 0x10000, false);
        // 0x61a is the A4 continuation set by LEA at 0x612; other roots are
        // direct call targets observed in IRQ2, not guessed gameplay handlers.
        int[] roots = {0x578, 0x61a, 0xaa6, 0xb98, 0xd00, 0x4db4, 0x9be76, 0x6b94};
        for (int entry : roots) {
            disassemble(toAddr(entry));
            if (getFunctionAt(toAddr(entry)) == null)
                createFunction(toAddr(entry), "source_" + Integer.toHexString(entry));
        }
        DecompInterface decompiler = new DecompInterface();
        try {
            decompiler.openProgram(currentProgram);
            try (PrintWriter out = new PrintWriter(new File(folder, "world.bootstrap.pseudocode.c"), "UTF-8")) {
                out.println("/* ANALYSIS ONLY: Ghidra output, unvalidated, not target runtime code. */");
                for (int entry : roots) {
                    Function f = getFunctionAt(toAddr(entry));
                    if (f == null) continue;
                    DecompileResults result = decompiler.decompileFunction(f, 20, monitor);
                    out.println("\n/* source 0x" + Integer.toHexString(entry) + " */");
                    if (result.decompileCompleted()) out.println(result.getDecompiledFunction().getC());
                    else out.println("/* not recovered: " + result.getErrorMessage() + " */");
                }
            }
        } finally { decompiler.dispose(); }
        try (PrintWriter out = new PrintWriter(new File(folder, "world.bootstrap.ghidra.txt"), "UTF-8")) {
            out.println("STATIC; Ghidra 68040 language superset; review every instruction for 68000 validity.");
            out.println("Disassembly reached from reset and IRQ2 only. No gameplay equivalence claim.");
            for (Instruction ins : currentProgram.getListing().getInstructions(true)) {
                long at = ins.getAddress().getOffset();
                if (at >= 0x10000) continue;
                out.println(ins.getAddress() + "  " + ins);
            }
        }
        println("PUNISHER_BOOTSTRAP_EXPORTED " + folder);
    }
}
