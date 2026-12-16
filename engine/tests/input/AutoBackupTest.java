import com.motorgrafico.editor.AutoBackup;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.List;

/** Versões automáticas do projeto: guarda de 10 em 10 min se mudou, mantém as 15 mais novas, volta e desfaz. */
public class AutoBackupTest {
    static int fails = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) fails++;
    }

    static void put(File proj, String s) throws Exception {
        Files.write(new File(proj, "project.json").toPath(), s.getBytes(StandardCharsets.UTF_8));
    }

    static String get(File f) throws Exception {
        return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
    }

    public static void main(String[] a) throws Exception {
        File root = Files.createTempDirectory("bk").toFile();
        File proj = new File(root, "projetos/Meu jogo");
        proj.mkdirs();
        File backups = new File(root, "backups");
        long t = 1_800_000_000_000L;
        put(proj, "{\"v\":1}");
        check(AutoBackup.snapshot(backups, proj, t, false) != null, "primeira versão guardada");
        put(proj, "{\"v\":2}");
        check(AutoBackup.snapshot(backups, proj, t + 60_000, false) == null, "não guarda de novo antes de 10 min");
        check(AutoBackup.snapshot(backups, proj, t + 11 * 60_000, false) != null, "guarda depois de 10 min");
        check(AutoBackup.snapshot(backups, proj, t + 30 * 60_000, false) == null, "não guarda se nada mudou");
        for (int i = 3; i < 25; i++) {
            put(proj, "{\"v\":" + i + "}");
            AutoBackup.snapshot(backups, proj, t + i * 20 * 60_000L, false);
        }
        List<File> vs = AutoBackup.list(backups, proj);
        check(vs.size() == AutoBackup.KEEP, "mantém só as " + AutoBackup.KEEP + " mais novas (" + vs.size() + ")");
        check(get(vs.get(0)).equals("{\"v\":24}"), "a primeira da lista é a mais nova");
        File older = vs.get(5);
        String olderText = get(older);
        put(proj, "{\"v\":99}");
        AutoBackup.restore(backups, proj, older, t + 999 * 60_000L);
        check(get(new File(proj, "project.json")).equals(olderText), "voltou para a versão escolhida");
        check(get(AutoBackup.list(backups, proj).get(0)).equals("{\"v\":99}"), "a versão de antes de voltar ficou guardada");
        check(AutoBackup.label(vs.get(0)).matches("\\d\\d/\\d\\d/\\d{4} \\d\\d:\\d\\d"), "rótulo com data e hora: " + AutoBackup.label(vs.get(0)));
        System.out.println(fails == 0 ? "VERSÕES AUTOMÁTICAS: ok" : "VERSÕES AUTOMÁTICAS: " + fails + " falha(s)");
        System.exit(fails == 0 ? 0 : 1);
    }
}
