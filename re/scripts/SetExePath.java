// Update the program's stored "executable location" metadata.
// Args: <new absolute path to the original binary>
// @category Repair
import ghidra.app.script.GhidraScript;

public class SetExePath extends GhidraScript {
    @Override
    public void run() throws Exception {
        String old = currentProgram.getExecutablePath();
        currentProgram.setExecutablePath(getScriptArgs()[0]);
        println("EXEPATH " + currentProgram.getName() + ": " + old + " -> " + currentProgram.getExecutablePath());
    }
}
