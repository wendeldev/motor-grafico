import com.android.apksig.ApkVerifier;
import com.motorgrafico.export.ApkExporter;
import com.motorgrafico.export.BinaryXml;
import com.motorgrafico.export.SigningKey;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.util.Collections;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Teste do exportador de APK numa JVM: exporta um projeto usando um APK modelo e confere
 * assinatura (apksig), manifesto, conteúdo, alinhamento e reaproveitamento da chave.
 * Uso: java -cp <classes>:apksig.jar ExportTest <modelo.apk> <pasta-do-projeto> <pasta-de-saida>
 */
public class ExportTest {
    static int fails = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) fails++;
    }

    static BinaryXml manifest(File apk) throws Exception {
        try (ZipFile z = new ZipFile(apk)) {
            return new BinaryXml(z.getInputStream(z.getEntry("AndroidManifest.xml")).readAllBytes());
        }
    }

    /** Offset dos dados de uma entrada (lendo o cabeçalho local). */
    static long dataOffset(File apk, String name) throws Exception {
        try (RandomAccessFile f = new RandomAccessFile(apk, "r"); ZipFile z = new ZipFile(apk)) {
            // procura o cabeçalho local varrendo o arquivo (APKs de teste são pequenos)
            byte[] all = new byte[(int) f.length()];
            f.readFully(all);
            byte[] nb = name.getBytes("UTF-8");
            for (int i = 0; i + 30 + nb.length < all.length; i++) {
                if (all[i] != 0x50 || all[i + 1] != 0x4b || all[i + 2] != 3 || all[i + 3] != 4) continue;
                int nl = (all[i + 26] & 0xff) | (all[i + 27] & 0xff) << 8;
                int el = (all[i + 28] & 0xff) | (all[i + 29] & 0xff) << 8;
                if (nl != nb.length) continue;
                boolean eq = true;
                for (int k = 0; k < nl && eq; k++) eq = all[i + 30 + k] == nb[k];
                if (eq) return i + 30 + nl + el;
            }
        }
        return -1;
    }

    public static void main(String[] a) throws Exception {
        File template = new File(a[0]), project = new File(a[1]), out = new File(a[2]);
        out.mkdirs();
        check(ApkExporter.PACKAGE_PLACEHOLDER.length() == 64, "identificador reserva com 64 caracteres");
        BinaryXml tm = manifest(template);
        check(ApkExporter.PACKAGE_PLACEHOLDER.equals(tm.stringAttribute("manifest", "package")), "modelo tem o identificador reserva");

        File keyDir = new File(out, "chave");
        for (File f : new File[]{SigningKey.keyFile(keyDir), SigningKey.certFile(keyDir)}) f.delete();
        SigningKey key = SigningKey.loadOrCreate(keyDir);
        SigningKey again = SigningKey.loadOrCreate(keyDir);
        check(key.certificate.equals(again.certificate), "chave criada e recarregada igual");

        ApkExporter.Options o = new ApkExporter.Options();
        o.packageName = "com.meusjogos.aventura";
        o.label = "Aventura do Herói";
        o.versionCode = 7;
        o.versionName = "1.2";
        o.iconPng = Files.readAllBytes(new File(project, "images/coin.png").toPath());
        File apk = new File(out, "aventura.apk");
        ApkExporter.export(template, project, o, key, apk, new File(out, "trabalho"), s -> System.out.println("   … " + s));
        check(apk.length() > 0, "APK gerado (" + apk.length() / 1024 + " KB)");

        ApkVerifier.Result r = new ApkVerifier.Builder(apk).build().verify();
        for (ApkVerifier.IssueWithParams e : r.getErrors()) System.out.println("   erro: " + e);
        check(r.isVerified(), "assinatura válida (apksig)");
        // Com minSdk >= 24 o Android só confere a v2 (a v1 é ignorada pelo verificador).
        check(r.isVerifiedUsingV2Scheme(), "esquema v2 (v1: " + r.isVerifiedUsingV1Scheme() + ")");
        check(r.getSignerCertificates().get(0).equals(key.certificate), "assinado com a chave do usuário");

        BinaryXml m = manifest(apk);
        check("com.meusjogos.aventura".equals(m.stringAttribute("manifest", "package")), "identificador trocado");
        boolean labelOk = false;
        for (int i = 0; i < m.stringCount(); i++) labelOk |= m.string(i).equals("Aventura do Herói");
        check(labelOk, "nome do app trocado (com acento)");
        check(Integer.valueOf(7).equals(m.intAttribute("manifest", "versionCode")), "versionCode = 7");
        check("1.2".equals(m.stringAttribute("manifest", "versionName")), "versionName = 1.2");

        try (ZipFile z = new ZipFile(apk)) {
            byte[] pj = z.getInputStream(z.getEntry("assets/game/project.json")).readAllBytes();
            check(java.util.Arrays.equals(pj, Files.readAllBytes(new File(project, "project.json").toPath())), "project.json embutido");
            check(z.getEntry("assets/game/images/player.png") != null && z.getEntry("assets/game/sounds/coin.wav") != null,
                    "imagens e sons embutidos");
            check(z.getEntry("assets/game/LEIA-ME.txt") == null, "conteúdo de exemplo do modelo removido");
            boolean iconOk = false;
            try (ZipFile t = new ZipFile(template)) {
                for (ZipEntry e : Collections.list(t.entries()))
                    if (e.getName().startsWith("res/") && e.getName().endsWith(".png")) System.out.println("   recurso png no modelo: " + e.getName());
            }
            for (ZipEntry e : Collections.list(z.entries()))
                if (e.getName().contains("ic_launcher") && e.getName().endsWith(".png"))
                    iconOk = java.util.Arrays.equals(z.getInputStream(e).readAllBytes(), o.iconPng);
            check(iconOk, "ícone trocado");
            ZipEntry arsc = z.getEntry("resources.arsc");
            check(arsc.getMethod() == ZipEntry.STORED && dataOffset(apk, "resources.arsc") % 4 == 0, "resources.arsc sem compressão e alinhado");
            for (ZipEntry e : Collections.list(z.entries())) {
                if (!e.getName().endsWith(".so")) continue;
                long off = dataOffset(apk, e.getName());
                check(e.getMethod() == ZipEntry.STORED && off % 4096 == 0, ".so alinhada em página: " + e.getName() + " @" + off);
            }
        }

        // Atualização: mesma chave, versão maior.
        o.versionCode = 8;
        File apk2 = new File(out, "aventura-v8.apk");
        ApkExporter.export(template, project, o, SigningKey.loadOrCreate(keyDir), apk2, new File(out, "trabalho"), s -> {});
        ApkVerifier.Result r2 = new ApkVerifier.Builder(apk2).build().verify();
        check(r2.isVerified() && r2.getSignerCertificates().get(0).equals(key.certificate), "atualização assinada com a mesma chave");

        ApkExporter.Options bad = new ApkExporter.Options();
        bad.label = "x";
        bad.packageName = "meujogo";
        check(ApkExporter.validate(bad) != null, "recusa identificador sem ponto");
        bad.packageName = "com.motorgrafico.editor";
        check(ApkExporter.validate(bad) != null, "recusa identificador reservado");
        bad.packageName = "com.a." + "b".repeat(70);
        check(ApkExporter.validate(bad) != null, "recusa identificador longo demais");
        bad.packageName = "com.ok.jogo";
        bad.label = "x".repeat(80);
        check(ApkExporter.validate(bad) != null, "recusa nome longo demais");
        check(ApkExporter.suggestPackage("Aventura do Herói!").equals("com.meusjogos.aventuradoheroi"), "sugestão de identificador");
        System.out.println(fails == 0 ? "EXPORTAÇÃO: tudo ok" : "EXPORTAÇÃO: " + fails + " falhas");
        System.exit(fails == 0 ? 0 : 1);
    }
}
