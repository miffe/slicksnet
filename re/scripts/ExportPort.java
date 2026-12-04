// Export everything needed for the source port:
//   <out>/c/<seg>_<off>.c     decompiled C (header with name/prototype/callers/callees)
//   <out>/asm/<seg>_<off>.asm disassembly listing of the function body
//   <out>/protos.tsv          entry \t name \t convention \t C prototype (Watcom large model syntax)
//   <out>/dsrefs.tsv          DS data address \t label \t datatype \t length \t referencing function entries
// Args: <outdir>
// @category Export
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import java.io.*;
import java.util.*;

public class ExportPort extends GhidraScript {

    String ctype(DataType dt) {
        if (dt instanceof Pointer p) {
            DataType inner = p.getDataType();
            String in = inner == null ? "void" : ctype(inner);
            return in + (p.getLength() == 2 ? " __near *" : " *");
        }
        if (dt instanceof TypeDef td) return td.getName();
        if (dt instanceof Array a) return ctype(a.getDataType()) + "[" + a.getNumElements() + "]";
        String n = dt.getName();
        switch (n) {
            case "undefined": return "undefined2";
            case "unsigned char": return "uchar";
            case "unsigned int": return "uint";
            case "unsigned short": return "ushort";
            case "unsigned long": return "ulong";
            case "uchar": case "byte": case "char": case "int": case "uint": case "long": case "ulong":
            case "short": case "ushort": case "void": case "word": case "dword": case "bool": case "float":
            case "double": case "undefined1": case "undefined2": case "undefined4":
                return n;
        }
        if (dt instanceof Structure) return n;
        return n;
    }

    String proto(Function f) {
        StringBuilder sb = new StringBuilder();
        sb.append(ctype(f.getReturn().getFormalDataType())).append(" ");
        sb.append(f.getName()).append("(");
        Parameter[] ps = f.getParameters();
        int k = 0;
        for (Parameter p : ps) {
            if (p.isAutoParameter()) continue;
            if (k++ > 0) sb.append(", ");
            sb.append(ctype(p.getDataType())).append(" ").append(p.getName());
        }
        if (f.hasVarArgs()) sb.append(k > 0 ? ", ..." : "...");
        if (k == 0 && !f.hasVarArgs()) sb.append("void");
        sb.append(")");
        return sb.toString();
    }

    @Override
    public void run() throws Exception {
        String out = getScriptArgs()[0];
        new File(out + "/c").mkdirs();
        new File(out + "/asm").mkdirs();
        DecompInterface di = new DecompInterface();
        DecompileOptions dopt = new DecompileOptions(); dopt.grabFromProgram(currentProgram); dopt.setMaxInstructions(1000000); dopt.setMaxPayloadMBytes(500); di.setOptions(dopt); di.openProgram(currentProgram);
        Listing lst = currentProgram.getListing();
        ReferenceManager rm = currentProgram.getReferenceManager();
        AddressSpace ram = currentProgram.getAddressFactory().getDefaultAddressSpace();
        long dsBase = 0x31080L;
        Map<Long, Set<String>> dsrefs = new TreeMap<>();
        PrintWriter pt = new PrintWriter(new FileWriter(out + "/protos.tsv"));
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            String ep = f.getEntryPoint().toString();
            String fn = ep.replace(":", "_");
            pt.println(ep + "\t" + f.getName() + "\t" + f.getCallingConventionName() + "\t" + proto(f));
            // asm listing
            try (PrintWriter pw = new PrintWriter(new FileWriter(out + "/asm/" + fn + ".asm"))) {
                pw.println("; " + f.getName() + "  " + proto(f) + "  [" + f.getCallingConventionName() + "]");
                InstructionIterator ii = lst.getInstructions(f.getBody(), true);
                while (ii.hasNext()) {
                    Instruction ins = ii.next();
                    Symbol s = currentProgram.getSymbolTable().getPrimarySymbol(ins.getAddress());
                    if (s != null && !s.getName().equals(f.getName())) pw.println(s.getName() + ":");
                    StringBuilder line = new StringBuilder();
                    line.append(ins.getAddress()).append("  ").append(ins.toString());
                    for (Reference r : ins.getReferencesFrom()) {
                        Address to = r.getToAddress();
                        Symbol ts = currentProgram.getSymbolTable().getPrimarySymbol(to);
                        if (ts != null) line.append("   ; ").append(ts.getName());
                        Function tf = getFunctionAt(to);
                        if (tf != null && ts == null) line.append("   ; ").append(tf.getName());
                    }
                    pw.println(line);
                }
            }
            // DS references
            for (Address a : f.getBody().getAddresses(true)) {
                for (Reference r : rm.getReferencesFrom(a)) {
                    Address to = r.getToAddress();
                    if (!to.isMemoryAddress()) continue;
                    long lin = to.getOffset();
                    if (to instanceof SegmentedAddress sa) lin = sa.getSegment() * 16L + sa.getSegmentOffset();
                    if (lin >= dsBase && lin < dsBase + 0x10000) {
                        Data d = lst.getDataContaining(to);
                        long key = d != null ? toLin(d.getAddress()) : lin;
                        dsrefs.computeIfAbsent(key, x -> new TreeSet<>()).add(ep);
                    }
                }
            }
            // decompiled C
            StringBuilder sb = new StringBuilder();
            sb.append("// ENTRY: ").append(ep).append("\n// NAME: ").append(f.getName()).append("\n");
            sb.append("// PROTO: ").append(proto(f)).append("  [").append(f.getCallingConventionName()).append("]\n");
            sb.append("// CALLERS:");
            for (Function c : f.getCallingFunctions(monitor)) sb.append(" ").append(c.getName()).append("@").append(c.getEntryPoint());
            sb.append("\n// CALLEES:");
            for (Function c : f.getCalledFunctions(monitor)) sb.append(" ").append(c.getName()).append("@").append(c.getEntryPoint());
            sb.append("\n");
            if (f.getComment() != null) sb.append("/* ").append(f.getComment().replace("*/", "*_/")).append(" */\n");
            DecompileResults res = di.decompileFunction(f, 600, monitor);
            if (res != null && res.decompileCompleted()) sb.append(res.getDecompiledFunction().getC());
            else sb.append("// DECOMPILE FAILED: ").append(res == null ? "null" : res.getErrorMessage()).append("\n// see asm/").append(fn).append(".asm\n");
            try (PrintWriter pw = new PrintWriter(new FileWriter(out + "/c/" + fn + ".c"))) { pw.print(sb); }
        }
        pt.close();
        try (PrintWriter pw = new PrintWriter(new FileWriter(out + "/dsrefs.tsv"))) {
            pw.println("dsoff\tlabel\ttype\tlength\tfunctions");
            for (Map.Entry<Long, Set<String>> e : dsrefs.entrySet()) {
                long off = e.getKey() - dsBase;
                Address a = currentProgram.getAddressFactory().getAddress(String.format("3108:%04x", off));
                Data d = a == null ? null : lst.getDataAt(a);
                Symbol s = a == null ? null : currentProgram.getSymbolTable().getPrimarySymbol(a);
                pw.println(String.format("%04x", off) + "\t" + (s == null ? "" : s.getName()) + "\t"
                    + (d == null ? "" : ctype(d.getDataType())) + "\t" + (d == null ? "" : d.getLength()) + "\t"
                    + String.join(",", e.getValue()));
            }
        }
        di.dispose();
    }

    long toLin(Address a) {
        if (a instanceof SegmentedAddress sa) return sa.getSegment() * 16L + sa.getSegmentOffset();
        return a.getOffset();
    }
}
