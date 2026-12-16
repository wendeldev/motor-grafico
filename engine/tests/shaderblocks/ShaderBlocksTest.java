import com.motorgrafico.editor.ShaderBlocks;

import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;

/** Gera um shader com TODOS os blocos (e um vazio) para o teste do OpenGL compilar (gl_render_test). */
public class ShaderBlocksTest {
    public static void main(String[] a) throws Exception {
        java.util.List<ShaderBlocks.Block> all = new java.util.ArrayList<>();
        for (Object[] k : ShaderBlocks.KINDS) all.add(new ShaderBlocks.Block((String) k[0], (Double) k[6], "#ff8040", true));
        String code = ShaderBlocks.generate(all);
        String empty = ShaderBlocks.generate(new java.util.ArrayList<ShaderBlocks.Block>());
        int fails = 0;
        if (!code.contains("vec4 efeito(vec2 uv)") || !empty.contains("cena(uv)")) fails++;
        if (code.split("\n").length < ShaderBlocks.KINDS.length) fails++;
        Files.write(Paths.get(a[0]), code.getBytes(StandardCharsets.UTF_8));
        System.out.println(fails == 0 ? "BLOCOS DE SHADER: " + ShaderBlocks.KINDS.length + " blocos, código gerado em " + a[0]
                : "BLOCOS DE SHADER: falhou");
        System.exit(fails == 0 ? 0 : 1);
    }
}
