// Apply function names / signatures / comments from JSON files.
// Args: <json file>...
// @category Import
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.listing.Function.FunctionUpdateType;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import com.google.gson.*;
import java.io.*;
import java.util.*;

public class ApplyNames extends GhidraScript {
    DataTypeManager dtm;

    DataType base(String s) {
        switch (s) {
            case "void": return VoidDataType.dataType;
            case "char": return CharDataType.dataType;
            case "uchar": return UnsignedCharDataType.dataType;
            case "byte": return ByteDataType.dataType;
            case "short": return ShortDataType.dataType;
            case "ushort": return UnsignedShortDataType.dataType;
            case "int": return IntegerDataType.dataType;
            case "uint": return UnsignedIntegerDataType.dataType;
            case "long": return LongDataType.dataType;
            case "ulong": return UnsignedLongDataType.dataType;
            case "word": return WordDataType.dataType;
            case "dword": return DWordDataType.dataType;
            case "bool": return BooleanDataType.dataType;
            case "float": return FloatDataType.dataType;
            case "double": return DoubleDataType.dataType;
            case "undefined": case "undefined2": return Undefined2DataType.dataType;
            case "undefined1": return Undefined1DataType.dataType;
            case "undefined4": return Undefined4DataType.dataType;
        }
        return null;
    }

    DataType parse(String t) {
        if (t == null) return null;
        t = t.trim().replaceAll("\\s+", " ").replace("*", " * ").replaceAll("\\s+", " ").trim();
        String[] tok = t.split(" ");
        int i = 0;
        StringBuilder b = new StringBuilder();
        // base may be multiword like "unsigned int"
        while (i < tok.length && !tok[i].equals("*") && !tok[i].equals("far") && !tok[i].equals("near")) {
            if (b.length() > 0) b.append(" ");
            b.append(tok[i++]);
        }
        String bs = b.toString().replace("unsigned char", "uchar").replace("unsigned int", "uint")
            .replace("unsigned short", "ushort").replace("unsigned long", "ulong").replace("const ", "");
        if (bs.equals("unsigned")) bs = "uint";
        DataType dt = base(bs);
        if (dt == null) return null;
        boolean far = false;
        for (; i < tok.length; i++) {
            if (tok[i].equals("far")) far = true;
            else if (tok[i].equals("near")) far = false;
            else if (tok[i].equals("*")) {
                dt = new PointerDataType(dt, far ? 4 : 2, dtm);
                far = false;
            } else return null;
        }
        return dt;
    }

    @Override
    public void run() throws Exception {
        dtm = currentProgram.getDataTypeManager();
        FunctionManager fm = currentProgram.getFunctionManager();
        SymbolTable st = currentProgram.getSymbolTable();
        int ok = 0, warn = 0;
        Set<String> used = new HashSet<>();
        for (String path : getScriptArgs()) {
            JsonArray arr = JsonParser.parseReader(new FileReader(path)).getAsJsonArray();
            for (JsonElement e : arr) {
                JsonObject o = e.getAsJsonObject();
                String entry = o.get("entry").getAsString();
                Address a = currentProgram.getAddressFactory().getAddress(entry);
                Function f = a == null ? null : fm.getFunctionAt(a);
                if (o.has("delete") && o.get("delete").getAsBoolean()) {
                    if (f != null) { fm.removeFunction(a); println("DELETED " + entry); ok++; }
                    continue;
                }
                if (f == null && o.has("create") && o.get("create").getAsBoolean()) {
                    if (getInstructionAt(a) == null) {
                        new ghidra.app.cmd.disassemble.DisassembleCommand(a, null, true).applyTo(currentProgram, monitor);
                    }
                    // an address inside an existing (wrong) function body: create anyway as its own function
                    f = createFunction(a, null);
                    if (f == null) {
                        Function parent = fm.getFunctionContaining(a);
                        if (parent != null) {
                            println("NOTE " + entry + " was inside " + parent.getName() + "; splitting");
                            new ghidra.app.cmd.function.CreateFunctionCmd(null, a, null, SourceType.USER_DEFINED, false, true)
                                .applyTo(currentProgram, monitor);
                            f = fm.getFunctionAt(a);
                        }
                    }
                    if (f != null) println("CREATED " + entry);
                }
                if (f == null) { println("WARN no function at " + entry); warn++; continue; }
                String name = o.has("name") ? o.get("name").getAsString().trim() : null;
                try {
                    if (name != null && !name.isEmpty() && !name.equals(f.getName())) {
                        String n = name; int k = 2;
                        while (used.contains(n) || !st.getGlobalSymbols(n).isEmpty()) n = name + "_" + (k++);
                        if (!n.equals(name)) { println("WARN dup name " + name + " -> " + n + " at " + entry); warn++; }
                        f.setName(n, SourceType.USER_DEFINED);
                        used.add(n);
                    }
                    String conv = o.has("convention") ? o.get("convention").getAsString() : f.getCallingConventionName();
                    String rts = o.has("return") ? o.get("return").getAsString() : "undefined";
                    DataType rt = parse(rts);
                    if (rt == null) { println("WARN bad return type '" + rts + "' at " + entry); warn++; rt = Undefined2DataType.dataType; }
                    List<Variable> params = new ArrayList<>();
                    boolean bad = false;
                    Set<String> pnames = new HashSet<>();
                    if (o.has("params")) {
                        int idx = 1;
                        for (JsonElement pe : o.getAsJsonArray("params")) {
                            JsonObject p = pe.getAsJsonObject();
                            String pt = p.get("type").getAsString();
                            DataType pdt = parse(pt);
                            if (pdt == null) { println("WARN bad param type '" + pt + "' at " + entry); warn++; pdt = Undefined2DataType.dataType; }
                            String pn = p.has("name") ? p.get("name").getAsString() : "param_" + idx;
                            if (pdt instanceof VoidDataType) continue;
                            String pn2 = pn; int k = 2;
                            while (pnames.contains(pn2)) pn2 = pn + "_" + (k++);
                            pnames.add(pn2);
                            params.add(new ParameterImpl(pn2, pdt, currentProgram));
                            idx++;
                        }
                    }
                    if (!f.getName().equals("entry")) {
                        f.updateFunction(conv, new ReturnParameterImpl(rt, currentProgram), params,
                            FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.USER_DEFINED);
                    }
                    if (o.has("comment")) {
                        String c = o.get("comment").getAsString();
                        if (o.has("confidence")) c += "\n[confidence: " + o.get("confidence").getAsString() + "]";
                        f.setComment(c);
                    }
                    ok++;
                } catch (Exception ex) {
                    println("WARN failed at " + entry + ": " + ex);
                    warn++;
                }
            }
        }
        println("APPLY DONE ok=" + ok + " warnings=" + warn);
    }
}
