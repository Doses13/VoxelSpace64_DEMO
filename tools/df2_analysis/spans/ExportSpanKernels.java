// Read-only headless evidence export. No save or executable patching.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.AddressSet;
import java.nio.file.Files;
import java.nio.file.Path;

public class ExportSpanKernels extends GhidraScript {
    public void run() throws Exception {
        Path output = Path.of(getScriptArgs()[0]);
        Files.createDirectories(output);
        String[][] ranges = {
            {"004902fe", "00490728"}, // Near detail kernel.
            {"00490729", "00490a78"}, // Coarse base kernel.
            {"00490a79", "00490e05"}, // Finest base/material kernel.
            {"00490e06", "00490f06"}  // Patched stepping setup and helper.
        };
        for (String[] range : ranges) {
            var start = toAddr(range[0]);
            if (getInstructionAt(start) == null) disassemble(start);
            StringBuilder text = new StringBuilder();
            var instructions = currentProgram.getListing().getInstructions(
                new AddressSet(start, toAddr(range[1])), true);
            while (instructions.hasNext()) {
                var instruction = instructions.next();
                text.append(instruction.getAddress()).append(' ').append(instruction).append('\n');
            }
            Files.writeString(output.resolve(range[0] + ".asm.txt"), text.toString());
        }
        println("Exported terrain kernel ranges to " + output);
    }
}
