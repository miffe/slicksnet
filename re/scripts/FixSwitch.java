// Resolve computed jumps Ghidra could not follow (e.g. Borland value-table switches).
// Args: one or more "SEG:JMPOFF=t1,t2,..." (targets are offsets in the same segment).
// Disassembles targets, adds COMPUTED_JUMP refs, writes a decompiler jump-table override
// and re-computes the containing function's body.
// @category Repair
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.pcode.JumpTable;
import java.util.*;

public class FixSwitch extends GhidraScript {
    @Override
    public void run() throws Exception {
        AddressFactory af = currentProgram.getAddressFactory();
        for (String arg : getScriptArgs()) {
            String[] p = arg.split("=");
            Address jmp = af.getAddress(p[0]);
            String seg = p[0].split(":")[0];
            ArrayList<Address> targets = new ArrayList<>();
            for (String t : p[1].split(",")) {
                Address a = af.getAddress(seg + ":" + t);
                if (!targets.contains(a)) targets.add(a);
            }
            // Ghidra sometimes computes CS-relative tables with the wrong segment and leaves a bogus
            // reference on the jump (e.g. into another segment); following it would swallow foreign
            // code into the function body. Drop all existing flow references from the jump first.
            for (Reference old : currentProgram.getReferenceManager().getReferencesFrom(jmp)) {
                if (old.getReferenceType().isFlow() || old.getReferenceType().isData()) {
                    currentProgram.getReferenceManager().delete(old);
                }
            }
            for (Address a : targets) {
                if (getInstructionAt(a) == null) new DisassembleCommand(a, null, true).applyTo(currentProgram, monitor);
                currentProgram.getReferenceManager().addMemoryReference(jmp, a, RefType.COMPUTED_JUMP, SourceType.USER_DEFINED, 0);
            }
            Function f = getFunctionContaining(jmp);
            if (f == null) { println("WARN no function at " + jmp); continue; }
            new JumpTable(jmp, targets, true, targets.size()).writeOverride(f);
            CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
            println("FIXSWITCH " + f.getName() + " @" + jmp + " -> " + targets.size() + " targets, body=" + f.getBody().getNumAddresses());
        }
    }
}
