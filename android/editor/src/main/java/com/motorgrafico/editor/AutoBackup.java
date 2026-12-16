package com.motorgrafico.editor;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * Cópias automáticas do project.json (versões anteriores do jogo). Depois de cada salvamento automático, guarda uma
 * cópia em backups/auto/&lt;pasta do jogo&gt;/AAAAMMDD-HHMMSS.json se a última tiver mais de `minMinutes` minutos e o
 * conteúdo mudou. Ficam as `keep` mais novas. Voltar a uma versão guarda antes a versão atual (dá para desfazer).
 * Só o project.json: imagens, sons e modelos não mudam ao editar fases e regras (e ocupariam muito espaço).
 * Java puro (sem Android) para ser testado no computador (engine/tests/input/AutoBackupTest.java).
 */
public final class AutoBackup {
    private AutoBackup() {
    }

    public static final int KEEP = 15;
    public static final int MIN_MINUTES = 10;

    public static File folder(File backupsRoot, File projectDir) {
        return new File(new File(backupsRoot, "auto"), projectDir.getName());
    }

    /** Versões guardadas, da mais nova para a mais velha. */
    public static List<File> list(File backupsRoot, File projectDir) {
        File[] f = folder(backupsRoot, projectDir).listFiles();
        List<File> out = new ArrayList<>();
        if (f == null) return out;
        for (File x : f) if (x.getName().endsWith(".json")) out.add(x);
        Collections.sort(out);
        Collections.reverse(out);   // o nome é a data: ordem alfabética = ordem de tempo
        return out;
    }

    /** Guarda uma versão se for hora (ou se `force`). Devolve o arquivo criado ou null. */
    public static File snapshot(File backupsRoot, File projectDir, long nowMillis, boolean force) throws IOException {
        File src = new File(projectDir, "project.json");
        if (!src.isFile()) return null;
        List<File> old = list(backupsRoot, projectDir);
        byte[] cur = read(src);
        if (!old.isEmpty()) {
            File last = old.get(0);
            if (!force && nowMillis - last.lastModified() < MIN_MINUTES * 60_000L) return null;
            if (Arrays.equals(read(last), cur)) return null;
        }
        File dir = folder(backupsRoot, projectDir);
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("não criou " + dir);
        String name = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date(nowMillis));
        File out = new File(dir, name + ".json");
        for (int k = 2; out.exists(); k++) out = new File(dir, name + "-" + k + ".json");
        write(out, cur);
        out.setLastModified(nowMillis);
        List<File> all = list(backupsRoot, projectDir);
        for (int i = KEEP; i < all.size(); i++) //noinspection ResultOfMethodCallIgnored
            all.get(i).delete();
        return out;
    }

    /** Volta o project.json para a versão `version`, guardando antes a atual. */
    public static void restore(File backupsRoot, File projectDir, File version, long nowMillis) throws IOException {
        byte[] data = read(version);
        snapshot(backupsRoot, projectDir, nowMillis, true);
        write(new File(projectDir, "project.json"), data);
    }

    /** "16/12/2026 14:05" a partir do nome do arquivo. */
    public static String label(File version) {
        String n = version.getName();
        if (n.length() < 15) return n;
        return n.substring(6, 8) + "/" + n.substring(4, 6) + "/" + n.substring(0, 4) + " " + n.substring(9, 11) + ":" + n.substring(11, 13);
    }

    static byte[] read(File f) throws IOException {
        try (InputStream in = new FileInputStream(f)) {
            byte[] b = new byte[(int) f.length()];
            int n = 0;
            while (n < b.length) {
                int r = in.read(b, n, b.length - n);
                if (r < 0) break;
                n += r;
            }
            return b;
        }
    }

    static void write(File f, byte[] data) throws IOException {
        File tmp = new File(f.getPath() + ".tmp");
        try (OutputStream o = new FileOutputStream(tmp)) {
            o.write(data);
        }
        if (!tmp.renameTo(f)) {
            //noinspection ResultOfMethodCallIgnored
            f.delete();
            if (!tmp.renameTo(f)) throw new IOException("não gravou " + f);
        }
    }
}
