// Create structures, type globals, retype params/returns from JSON files.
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
import java.util.regex.*;

public class ApplyStructs extends GhidraScript {
    DataTypeManager dtm;
    CategoryPath cat = new CategoryPath("/Slicks");
    Map<String, DataType> structs = new HashMap<>();
    int warn = 0;

    void w(String s) { println("WARN " + s); warn++; }

    DataType base(String s) {
        DataType b = base0(s);
        // bind built-ins to the program's data organization (int = 2 bytes here)
        return (b == null || structs.containsKey(s)) ? b : b.clone(dtm);
    }

    DataType base0(String s) {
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
        return structs.get(s);
    }

    DataType parse(String t) {
        if (t == null) return null;
        t = t.trim();
        List<Integer> dims = new ArrayList<>();
        Matcher m = Pattern.compile("\\[(\\d+)\\]\\s*$").matcher(t);
        while (m.find()) {
            dims.add(0, Integer.parseInt(m.group(1)));
            t = t.substring(0, m.start()).trim();
            m = Pattern.compile("\\[(\\d+)\\]\\s*$").matcher(t);
        }
        t = t.replace("*", " * ").replaceAll("\\s+", " ").trim();
        String[] tok = t.split(" ");
        int i = 0;
        StringBuilder b = new StringBuilder();
        while (i < tok.length && !tok[i].equals("*") && !tok[i].equals("far") && !tok[i].equals("near")) {
            if (b.length() > 0) b.append(" ");
            b.append(tok[i++]);
        }
        String bs = b.toString().replace("const ", "").replace("struct ", "")
            .replace("unsigned char", "uchar").replace("unsigned int", "uint")
            .replace("unsigned short", "ushort").replace("unsigned long", "ulong");
        DataType dt = base(bs);
        if (dt == null) return null;
        boolean far = false;
        for (; i < tok.length; i++) {
            if (tok[i].equals("far")) far = true;
            else if (tok[i].equals("near")) far = false;
            else if (tok[i].equals("*")) { dt = new PointerDataType(dt, far ? 4 : 2, dtm); far = false; }
            else return null;
        }
        // int[4][13] -> array of 4 of (array of 13 of int)
        for (int k = dims.size() - 1; k >= 0; k--) {
            dt = new ArrayDataType(dt, dims.get(k), dt.getLength(), dtm);
        }
        return dt;
    }

    String str(JsonObject o, String k) { return o.has(k) && !o.get(k).isJsonNull() ? o.get(k).getAsString() : null; }

    @Override
    public void run() throws Exception {
        dtm = currentProgram.getDataTypeManager();
        List<JsonObject> docs = new ArrayList<>();
        for (String p : getScriptArgs()) docs.add(JsonParser.parseReader(new FileReader(p)).getAsJsonObject());

        // Phase 1: create empty structs with correct size
        for (JsonObject d : docs) {
            if (!d.has("structs")) continue;
            for (JsonElement e : d.getAsJsonArray("structs")) {
                JsonObject s = e.getAsJsonObject();
                String name = str(s, "name");
                int size = s.get("size").getAsInt();
                StructureDataType sdt = new StructureDataType(cat, name, size, dtm);
                if (str(s, "comment") != null) sdt.setDescription(str(s, "comment"));
                DataType res = dtm.addDataType(sdt, DataTypeConflictHandler.REPLACE_HANDLER);
                structs.put(name, res);
            }
        }
        // Phase 2: fill fields
        int nf = 0;
        for (JsonObject d : docs) {
            if (!d.has("structs")) continue;
            for (JsonElement e : d.getAsJsonArray("structs")) {
                JsonObject s = e.getAsJsonObject();
                Structure st = (Structure) structs.get(str(s, "name"));
                for (JsonElement fe : s.getAsJsonArray("fields")) {
                    JsonObject f = fe.getAsJsonObject();
                    int off = f.get("offset").getAsInt();
                    DataType ft = parse(str(f, "type"));
                    if (ft == null) { w("bad field type '" + str(f, "type") + "' in " + st.getName()); continue; }
                    try {
                        if (off + ft.getLength() > st.getLength()) { w("field " + str(f, "name") + " overflows " + st.getName()); continue; }
                        st.replaceAtOffset(off, ft, ft.getLength(), str(f, "name"), str(f, "comment"));
                        nf++;
                    } catch (Exception ex) { w("field " + st.getName() + "." + str(f, "name") + ": " + ex.getMessage()); }
                }
            }
        }
        println("structs=" + structs.size() + " fields=" + nf);

        // Globals
        Listing lst = currentProgram.getListing();
        SymbolTable symt = currentProgram.getSymbolTable();
        AddressFactory af = currentProgram.getAddressFactory();
        int ng = 0;
        for (JsonObject d : docs) {
            if (!d.has("globals")) continue;
            for (JsonElement e : d.getAsJsonArray("globals")) {
                JsonObject g = e.getAsJsonObject();
                String as = str(g, "address");
                Address a = af.getAddress(as);
                if (a == null) { w("bad address " + as); continue; }
                DataType dt = str(g, "type") == null ? null : parse(str(g, "type"));
                try {
                    if (dt != null) {
                        lst.clearCodeUnits(a, a.add(dt.getLength() - 1), false);
                        lst.createData(a, dt);
                    } else if (str(g, "type") != null) w("bad global type '" + str(g, "type") + "' at " + as);
                    String n = str(g, "name");
                    if (n != null) {
                        Symbol ps = symt.getPrimarySymbol(a);
                        if (ps != null && ps.getSource() != SourceType.DEFAULT) {
                            ps.setName(n, SourceType.USER_DEFINED);
                        } else {
                            Symbol ns = symt.createLabel(a, n, SourceType.USER_DEFINED);
                            ns.setPrimary();
                        }
                    }
                    if (str(g, "comment") != null) lst.setComment(a, CommentType.PLATE, str(g, "comment"));
                    ng++;
                } catch (Exception ex) { w("global " + as + " " + str(g, "name") + ": " + ex.getMessage()); }
            }
        }
        println("globals=" + ng);

        // Params / returns
        FunctionManager fm = currentProgram.getFunctionManager();
        int np = 0, nr = 0;
        for (JsonObject d : docs) {
            if (d.has("params")) for (JsonElement e : d.getAsJsonArray("params")) {
                JsonObject p = e.getAsJsonObject();
                Function f = fm.getFunctionAt(af.getAddress(str(p, "entry")));
                if (f == null) { w("no function " + str(p, "entry")); continue; }
                int idx = p.get("index").getAsInt();
                DataType dt = parse(str(p, "type"));
                if (dt == null) { w("bad param type '" + str(p, "type") + "' at " + str(p, "entry")); continue; }
                List<Parameter> curL = new ArrayList<>();
                for (Parameter pp : f.getParameters()) if (!pp.isAutoParameter()) curL.add(pp);
                Parameter[] cur = curL.toArray(new Parameter[0]);
                if (idx < 0 || idx >= cur.length) { w("param index " + idx + " out of range at " + f.getName()); continue; }
                try {
                    List<Variable> ps = new ArrayList<>();
                    for (int k = 0; k < cur.length; k++) {
                        String pn = cur[k].getName();
                        DataType pt = cur[k].getDataType();
                        if (k == idx) {
                            pt = dt;
                            if (str(p, "name") != null) pn = str(p, "name");
                        }
                        ps.add(new ParameterImpl(pn, pt, currentProgram));
                    }
                    f.updateFunction(f.getCallingConventionName(), f.getReturn(), ps,
                        FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SourceType.USER_DEFINED);
                    np++;
                } catch (Exception ex) { w("param " + f.getName() + "[" + idx + "]: " + ex.getMessage()); }
            }
            if (d.has("returns")) for (JsonElement e : d.getAsJsonArray("returns")) {
                JsonObject r = e.getAsJsonObject();
                Function f = fm.getFunctionAt(af.getAddress(str(r, "entry")));
                if (f == null) { w("no function " + str(r, "entry")); continue; }
                DataType dt = parse(str(r, "type"));
                if (dt == null) { w("bad return type '" + str(r, "type") + "' at " + str(r, "entry")); continue; }
                try { f.setReturnType(dt, SourceType.USER_DEFINED); nr++; }
                catch (Exception ex) { w("return " + f.getName() + ": " + ex.getMessage()); }
            }
        }
        println("APPLY STRUCTS DONE structs=" + structs.size() + " fields=" + nf + " globals=" + ng + " params=" + np + " returns=" + nr + " warnings=" + warn);
    }
}
