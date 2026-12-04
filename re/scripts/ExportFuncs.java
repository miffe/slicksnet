// Export all functions with decompilation for offline analysis.
// @category Export
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.io.*;
import java.util.*;

public class ExportFuncs extends GhidraScript {
    @Override
    public void run() throws Exception {
        String outDir = getScriptArgs()[0];
        new File(outDir).mkdirs();
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        PrintWriter idx = new PrintWriter(new FileWriter(outDir + "/index.tsv"));
        idx.println("entry\tname\tsize\tncallers\tncallees\tsignature");
        FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
        while (it.hasNext() && !monitor.isCancelled()) {
            Function f = it.next();
            String ep = f.getEntryPoint().toString().replace(":", "_");
            Set<Function> callers = f.getCallingFunctions(monitor);
            Set<Function> callees = f.getCalledFunctions(monitor);
            StringBuilder sb = new StringBuilder();
            sb.append("// ENTRY: ").append(f.getEntryPoint()).append("\n");
            sb.append("// NAME: ").append(f.getName()).append("\n");
            sb.append("// SIGNATURE: ").append(f.getPrototypeString(true, true)).append("\n");
            sb.append("// SIZE: ").append(f.getBody().getNumAddresses()).append("\n");
            sb.append("// CALLERS:");
            for (Function c : callers) sb.append(" ").append(c.getName()).append("@").append(c.getEntryPoint());
            sb.append("\n// CALLEES:");
            for (Function c : callees) sb.append(" ").append(c.getName()).append("@").append(c.getEntryPoint());
            sb.append("\n");
            // string / data refs
            sb.append("// STRINGS:");
            ReferenceManager rm = currentProgram.getReferenceManager();
            Listing lst = currentProgram.getListing();
            for (Address a : f.getBody().getAddresses(true)) {
                for (Reference r : rm.getReferencesFrom(a)) {
                    Data d = lst.getDataAt(r.getToAddress());
                    if (d != null && d.hasStringValue()) {
                        sb.append(" [").append(r.getToAddress()).append("]=").append(String.valueOf(d.getValue()).replace("\n", "\\n"));
                    }
                }
            }
            sb.append("\n");
            DecompileResults res = di.decompileFunction(f, 60, monitor);
            if (res != null && res.decompileCompleted()) {
                sb.append(res.getDecompiledFunction().getC());
            } else {
                sb.append("// DECOMPILE FAILED: ").append(res == null ? "null" : res.getErrorMessage()).append("\n");
            }
            try (PrintWriter pw = new PrintWriter(new FileWriter(outDir + "/" + ep + ".c"))) {
                pw.print(sb);
            }
            idx.println(f.getEntryPoint() + "\t" + f.getName() + "\t" + f.getBody().getNumAddresses() + "\t" + callers.size() + "\t" + callees.size() + "\t" + f.getPrototypeString(false, false));
        }
        idx.close();
        di.dispose();
    }
}
