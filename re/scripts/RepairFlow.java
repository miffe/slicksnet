// Disassemble code that Ghidra left undefined after fall-through / jump instructions (e.g. after
// switch fixes or in newly created functions), then recompute all function bodies.
// Skips the Borland CRT segment 1000. Args: none.
// @category Repair
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.util.*;

public class RepairFlow extends GhidraScript {
    boolean undefinedAt(Address a) {
        if (a == null || !currentProgram.getMemory().contains(a)) return false;
        if (currentProgram.getListing().getInstructionContaining(a) != null) return false;
        Data d = currentProgram.getListing().getDefinedDataContaining(a);
        return d == null || isJunk(d);
    }

    /** auto-created undefinedN data (from bogus segment-confused references) blocking code */
    boolean isJunk(Data d) {
        if (!d.getDataType().getName().startsWith("undefined")) return false;
        Symbol s = currentProgram.getSymbolTable().getPrimarySymbol(d.getAddress());
        return s == null || s.getSource() == SourceType.DEFAULT;
    }

    /** clear junk data in the next 64 bytes (stop at the first instruction or real data) */
    void clearJunk(Address a) throws Exception {
        Listing lst = currentProgram.getListing();
        Address end = a.add(64);
        Address x = a;
        while (x.compareTo(end) < 0) {
            if (lst.getInstructionContaining(x) != null) break;
            Data d = lst.getDefinedDataContaining(x);
            if (d != null) {
                if (!isJunk(d)) break;
                lst.clearCodeUnits(d.getAddress(), d.getMaxAddress(), false);
            }
            x = x.add(1);
        }
    }

    @Override
    public void run() throws Exception {
        Listing lst = currentProgram.getListing();
        int fixed = 0;
        for (int pass = 0; pass < 20; pass++) {
            Set<Address> todo = new LinkedHashSet<>();
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                if (f.getEntryPoint().toString().startsWith("1000:")) continue;
                InstructionIterator it = lst.getInstructions(f.getBody(), true);
                while (it.hasNext()) {
                    Instruction i = it.next();
                    Address ft = i.getFallThrough();
                    if (undefinedAt(ft)) todo.add(ft);
                    for (Reference r : i.getReferencesFrom()) {
                        if (r.getReferenceType().isJump() && undefinedAt(r.getToAddress())
                                && r.getToAddress().toString().substring(0, 4).equals(ft == null ? i.getAddress().toString().substring(0, 4) : ft.toString().substring(0, 4))) {
                            todo.add(r.getToAddress());
                        }
                    }
                }
            }
            if (todo.isEmpty()) break;
            int progress = 0;
            for (Address a : todo) {
                clearJunk(a);
                currentProgram.getBookmarkManager().removeBookmarks(new AddressSet(a, a.add(1)), monitor);
                new DisassembleCommand(a, null, true).applyTo(currentProgram, monitor);
                if (currentProgram.getListing().getInstructionAt(a) != null) progress++;
                else println("REPAIRFLOW could not disassemble at " + a);
                fixed++;
            }
            if (progress == 0) break;
            for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
                if (f.getEntryPoint().toString().startsWith("1000:")) continue;
                CreateFunctionCmd.fixupFunctionBody(currentProgram, f, monitor);
            }
            println("REPAIRFLOW pass " + pass + ": disassembled at " + todo.size() + " places");
        }
        println("REPAIRFLOW DONE " + fixed);
    }
}
