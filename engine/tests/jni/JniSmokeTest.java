import com.motorgrafico.runtime.NativeBridge;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.nio.file.StandardCopyOption;

/**
 * Teste da ponte JNI numa JVM de desktop: carrega libmotorgrafico.so (compilada para Linux)
 * e chama exatamente a mesma classe NativeBridge usada pelo app Android.
 * Uso: java -Djava.library.path=<build> -cp <classes> JniSmokeTest <repo> <pasta-temp>
 */
public class JniSmokeTest {
    static int fails = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) fails++;
    }

    public static void main(String[] args) throws Exception {
        Path repo = Paths.get(args[0]);
        Path dir = Paths.get(args[1], "jni_demo");
        Path demo = repo.resolve("android/editor/src/main/assets/demo");
        for (String sub : new String[]{"images", "sounds"}) {
            Files.createDirectories(dir.resolve(sub));
            try (var s = Files.list(demo.resolve(sub))) {
                for (Path f : (Iterable<Path>) s::iterator)
                    Files.copy(f, dir.resolve(sub).resolve(f.getFileName()), StandardCopyOption.REPLACE_EXISTING);
            }
        }
        check(NativeBridge.createDemo(dir.toString()).isEmpty(), "createDemo");
        check(NativeBridge.catalog().contains("\"platformer\""), "catalog");
        String bpc = NativeBridge.blueprintCatalog();
        check(bpc.contains("\"action:addItem\"") && bpc.contains("\"categories\""), "blueprintCatalog");
        String bex = NativeBridge.blueprintExamples();
        check(bex.contains("\"moeda\"") && bex.contains("\"nodes\""), "blueprintExamples");
        check(NativeBridge.blueprintCheck("{\"nodes\":[{\"id\":\"n1\",\"type\":\"xyz\"}],\"links\":[]}", "[]")
              .contains("Bloco desconhecido"), "blueprintCheck acha erro");
        check(NativeBridge.blueprintRepair("{\"nodes\":[{\"id\":\"n1\",\"type\":\"xyz\"}],\"links\":[]}")
              .contains("removido"), "blueprintRepair conserta");
        String proj = NativeBridge.getProject();
        check(proj.contains("Fase 1") && proj.contains("Herói"), "getProject (UTF-8: 'Herói')");
        String lite = NativeBridge.getProjectLite();
        check(lite.contains("\"__lite\":true") && lite.length() < proj.length(), "getProjectLite (sem tiles)");

        // Edição pelo "painel": renomeia com emoji e devolve.
        String renamed = proj.replace("\"Exemplo de plataforma\"", "\"Meu jogo 🎮\"");
        check(NativeBridge.setProject(renamed).isEmpty(), "setProject");
        check(NativeBridge.getProject().contains("Meu jogo 🎮"), "emoji preservado no ida-e-volta JNI");
        check(!NativeBridge.setProject("{quebrado").isEmpty(), "setProject recusa JSON inválido");

        // Toques: pintar com a ferramenta paint.
        NativeBridge.surfaceChanged(1280, 800, 2f);
        String st = NativeBridge.command("{\"cmd\":\"setTool\",\"tool\":\"paint\"}");
        check(st.contains("\"tool\":\"paint\""), "command setTool");
        NativeBridge.command("{\"cmd\":\"setLayer\",\"layer\":3}");
        NativeBridge.command("{\"cmd\":\"centerView\"}");
        NativeBridge.touch(NativeBridge.TOUCH_DOWN, 0, 100, 100);
        NativeBridge.touch(NativeBridge.TOUCH_MOVE, 0, 300, 100);
        NativeBridge.touch(NativeBridge.TOUCH_UP, 0, 300, 100);
        st = NativeBridge.command("{\"cmd\":\"state\"}");
        check(st.contains("\"canUndo\":true") && st.contains("\"unsaved\":true"), "toque pintou (desfazer disponível)");

        check(NativeBridge.command("{\"cmd\":\"scriptCheck\",\"code\":\"x = = 1\",\"name\":\"s\"}").contains("s:1:")
              && NativeBridge.command("{\"cmd\":\"scriptCheck\",\"code\":\"x = 1\"}").contains("\"ok\":true"),
              "verificar script Lua");

        // Jogar.
        check(NativeBridge.gameCommand("{\"cmd\":\"graphics\",\"quality\":0}").contains("\"quality\":0"), "qualidade gráfica baixa");
        check(NativeBridge.gameCommand("{\"cmd\":\"graphics\",\"quality\":9}").contains("\"quality\":2"), "qualidade limitada a alta");
        check(NativeBridge.startPlay("").isEmpty(), "startPlay");
        NativeBridge.setInput("right", true);
        NativeBridge.setAxis(0.6f, -0.4f);
        NativeBridge.setAxis(Float.NaN, 0);
        NativeBridge.setAxis(0, 0);
        check(true, "setAxis (joystick analógico)");
        String g = NativeBridge.pollGame();
        check(g.contains("\"playing\":true") && g.contains("\"maxHealth\":3"), "pollGame (HUD)");
        check(g.contains("\"vibrate\":[") && g.contains("\"transition\":{") && g.contains("\"minimap\":{") && g.contains("\"pops\":["),
              "pollGame (vibrar, transição, minimapa)");
        check(NativeBridge.gameCommand("{\"cmd\":\"minimap\",\"explored\":true}").contains("\"grid\":"), "grade do minimapa");
        check(NativeBridge.gameCommand("{\"cmd\":\"restart\"}").contains("\"ok\":true"), "gameCommand (restart)");
        NativeBridge.gameCommand("{\"cmd\":\"pause\",\"on\":true}");
        check(NativeBridge.pollGame().contains("\"paused\":true"), "pausa");
        NativeBridge.gameCommand("{\"cmd\":\"pause\",\"on\":false}");
        check(NativeBridge.pollGame().contains("\"paused\":false"), "continuar");
        String pg = NativeBridge.pollGame();
        check(pg.contains("\"cutscene\":false") && pg.contains("\"fade\":0"), "estado de cutscene no pollGame");
        check(NativeBridge.gameCommand("{\"cmd\":\"skipCutscene\"}").contains("\"ok\":true"), "pular cutscene (sem cutscene)");
        check(NativeBridge.gameCommand("{\"cmd\":\"useItem\",\"item\":\"pocao\"}").contains("\"ok\":false"), "usar item que não tem");
        String dbg = NativeBridge.gameCommand("{\"cmd\":\"debug\"}");
        check(dbg.contains("\"log\"") && dbg.contains("\"player\""), "depurador (debug)");
        check(dbg.contains("\"prof\"") && dbg.contains("\"Física\""), "medidor de desempenho");
        String lst = NativeBridge.gameCommand("{\"cmd\":\"inspectList\"}");
        java.util.regex.Matcher um = java.util.regex.Pattern.compile("\"uid\":(\\d+)").matcher(lst);
        check(um.find(), "lista de objetos para inspecionar");
        String uidS = um.group(1);
        String set = NativeBridge.gameCommand("{\"cmd\":\"setObject\",\"uid\":" + uidS + ",\"field\":\"hp\",\"value\":42}");
        check(set.contains("\"ok\":true") && set.contains("\"hp\":42"), "mudar objeto com o jogo rodando");
        check(NativeBridge.gameCommand("{\"cmd\":\"inspect\",\"uid\":" + uidS + "}").contains("\"hp\":42"), "inspecionar objeto");
        check(NativeBridge.gameCommand("{\"cmd\":\"inspect\",\"uid\":987654}").contains("\"ok\":false"), "objeto inexistente");
        NativeBridge.stopPlay();
        check(NativeBridge.pollGame().contains("\"playing\":false"), "stopPlay");

        check(NativeBridge.saveProject().isEmpty(), "saveProject");
        check(NativeBridge.openProject(dir.toString()).isEmpty(), "openProject (reabrir)");
        check(NativeBridge.getProject().contains("Meu jogo 🎮"), "reaberto com as alterações");
        check(NativeBridge.imageInfo(dir.resolve("images/tiles.png").toString()).contains("\"w\":128"), "imageInfo");
        // Modelo de jogo (tela "Criar novo jogo"): mesmos arquivos do exemplo, só as fases 3D.
        Path tpl = Paths.get(args[1], "jni_modelo");
        for (String sub : new String[]{"images", "sounds"}) {
            Files.createDirectories(tpl.resolve(sub));
            try (var s = Files.list(demo.resolve(sub))) {
                for (Path f : (Iterable<Path>) s::iterator)
                    Files.copy(f, tpl.resolve(sub).resolve(f.getFileName()), StandardCopyOption.REPLACE_EXISTING);
            }
        }
        check(NativeBridge.createTemplate(tpl.toString(), "3d", "Meu mundo").isEmpty(), "createTemplate (3D)");
        check(NativeBridge.getProjectLite().contains("Meu mundo"), "modelo aberto no editor");
        // Assistente (tela "Descrever o jogo"): plano -> copiar arquivos da biblioteca -> criar e abrir.
        String plan = NativeBridge.assistantPlan("Quero criar uma fase em uma floresta com zumbis à noite", "");
        check(plan.contains("\"theme\":\"floresta\"") && plan.contains("zumbi") && plan.contains("\"time\":\"night\""),
                "assistantPlan entende a frase");
        Path ast = Paths.get(args[1], "jni_assistente");
        for (String sub : new String[]{"images", "sounds", "models"}) {
            Files.createDirectories(ast.resolve(sub));
            if (!Files.isDirectory(demo.resolve(sub))) continue;
            try (var s = Files.list(demo.resolve(sub))) {
                for (Path f : (Iterable<Path>) s::iterator)
                    Files.copy(f, ast.resolve(sub).resolve(f.getFileName()), StandardCopyOption.REPLACE_EXISTING);
            }
        }
        Path lib = demo.getParent().resolve("biblioteca");
        java.util.regex.Matcher m = java.util.regex.Pattern.compile("\\{\"from\":\"([^\"]+)\",\"to\":\"([^\"]+)\"\\}").matcher(plan);
        int copied = 0;
        while (m.find()) { Files.copy(lib.resolve(m.group(1)), ast.resolve(m.group(2)), StandardCopyOption.REPLACE_EXISTING); copied++; }
        check(copied >= 2, "plano lista arquivos da biblioteca");
        check(NativeBridge.createAssistant(ast.toString(), plan, "Floresta").isEmpty(), "createAssistant");
        check(NativeBridge.getProjectLite().contains("Zumbi"), "jogo do assistente aberto no editor");
        System.out.println(fails == 0 ? "JNI: tudo ok" : "JNI: " + fails + " falhas");
        System.exit(fails == 0 ? 0 : 1);
    }
}
