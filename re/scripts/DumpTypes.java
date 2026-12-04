// Dump /Slicks structs and some globals for verification
// @category Export
import ghidra.app.script.GhidraScript;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;

public class DumpTypes extends GhidraScript {
    @Override
    public void run() throws Exception {
        DataTypeManager dtm = currentProgram.getDataTypeManager();
        Category c = dtm.getCategory(new CategoryPath("/Slicks"));
        if (c != null) for (DataType dt : c.getDataTypes()) {
            if (dt instanceof Structure s) {
                println("STRUCT " + s.getName() + " len=" + s.getLength());
                for (DataTypeComponent d : s.getDefinedComponents())
                    println("   +" + Integer.toHexString(d.getOffset()) + " " + d.getDataType().getDisplayName() + " " + d.getFieldName() + " len=" + d.getLength());
            }
        }
        for (String a : getScriptArgs()) {
            Data d = currentProgram.getListing().getDataAt(currentProgram.getAddressFactory().getAddress(a));
            println("GLOBAL " + a + " " + (d == null ? "none" : d.getDataType().getDisplayName() + " len=" + d.getLength() + " label=" + d.getLabel()));
        }
    }
}
