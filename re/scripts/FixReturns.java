// Ghidra's x86-16 __cdecl16far prototype has no DX:AX output, so 4-byte returns
// (long / far pointers) get a fake __return_storage_ptr__. Convert such functions to
// custom storage: return in DX:AX, params on the stack at their real offsets.
// @category Repair
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.*;
import ghidra.program.model.listing.Function.FunctionUpdateType;
import ghidra.program.model.symbol.*;
import ghidra.program.model.lang.*;
import ghidra.program.model.data.*;
import java.util.*;

public class FixReturns extends GhidraScript {
    @Override
    public void run() throws Exception {
        Register dx = currentProgram.getRegister("DX");
        Register ax = currentProgram.getRegister("AX");
        int n = 0;
        for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
            DataType rt = f.getReturn().getFormalDataType();
            boolean hasAuto = false;
            for (Parameter p : f.getParameters()) if (p.isAutoParameter()) hasAuto = true;
            if (!hasAuto || rt.getLength() < 3 || rt.getLength() > 4) continue;
            String conv = f.getCallingConventionName();
            int off = conv.contains("far") ? 4 : 2;
            List<Variable> ps = new ArrayList<>();
            for (Parameter p : f.getParameters()) {
                if (p.isAutoParameter()) continue;
                int sz = p.getDataType().getLength();
                VariableStorage vs = new VariableStorage(currentProgram, off, sz);
                ps.add(new ParameterImpl(p.getName(), p.getDataType(), vs, currentProgram));
                off += (sz + 1) & ~1;
            }
            VariableStorage rs = new VariableStorage(currentProgram, dx, ax);
            ReturnParameterImpl ret = new ReturnParameterImpl(rt, rs, currentProgram);
            f.updateFunction(conv, ret, ps, FunctionUpdateType.CUSTOM_STORAGE, true, SourceType.USER_DEFINED);
            println("fixed " + f.getName() + " -> " + f.getPrototypeString(false, false));
            n++;
        }
        println("FIXRETURNS DONE " + n);
    }
}
