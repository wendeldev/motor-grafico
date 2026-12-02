package com.motorgrafico.export;

import com.android.apksig.ApkSigner;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Enumeration;
import java.util.List;
import java.util.regex.Pattern;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/**
 * Exportação para APK independente, feita no próprio tablet e sem compilar código:
 * o jogo é só dados (project.json, imagens, sons), e o código já existe no APK modelo do
 * app "player". O exportador:
 *   1. copia o APK modelo, removendo a assinatura antiga e o jogo de exemplo;
 *   2. troca, no AndroidManifest binário, o identificador do pacote, o nome e a versão;
 *   3. troca o ícone (opcional) e coloca os arquivos do projeto em assets/game/;
 *   4. assina com a chave do usuário (apksig: esquemas v1 + v2).
 * Java puro (sem APIs do Android): roda no tablet e nos testes da JVM.
 */
public final class ApkExporter {
    /** Textos "reserva" gravados no APK modelo (ver android/player/build.gradle). */
    public static final String PACKAGE_PLACEHOLDER = "com.motorgrafico.jogo.pzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz";
    public static final String LABEL_PLACEHOLDER = "MGJOGO_____________________________________________________";
    public static final String VERSION_PLACEHOLDER = "0.0.0-modelo________";

    private static final Pattern PACKAGE = Pattern.compile("^[a-zA-Z][a-zA-Z0-9_]*(\\.[a-zA-Z][a-zA-Z0-9_]*)+$");

    public static final class Options {
        public String packageName;
        public String label;
        public int versionCode = 1;
        public String versionName = "1.0";
        /** PNG do ícone (substitui os ícones ic_launcher do modelo) ou null. */
        public byte[] iconPng;
    }

    public interface Progress {
        void on(String step);
    }

    /** Retorna null se ok, ou a mensagem do problema. */
    public static String validate(Options o) {
        if (o.packageName == null || !PACKAGE.matcher(o.packageName).matches())
            return "Identificador inválido. Use letras, números e _ separados por pontos, ex.: com.meunome.meujogo";
        if (o.packageName.length() > PACKAGE_PLACEHOLDER.length())
            return "Identificador longo demais (máx. " + PACKAGE_PLACEHOLDER.length() + " caracteres).";
        if (o.packageName.startsWith("com.motorgrafico.editor") || o.packageName.equals("com.motorgrafico.player"))
            return "Esse identificador é reservado. Escolha outro, ex.: com.meunome.meujogo";
        if (o.label == null || o.label.trim().isEmpty()) return "Dê um nome ao jogo.";
        if (o.label.getBytes(java.nio.charset.StandardCharsets.UTF_8).length > LABEL_PLACEHOLDER.length())
            return "Nome longo demais (máx. " + LABEL_PLACEHOLDER.length() + " letras sem acento).";
        if (o.versionName == null || o.versionName.isEmpty() || o.versionName.length() > VERSION_PLACEHOLDER.length())
            return "Versão inválida (máx. " + VERSION_PLACEHOLDER.length() + " caracteres).";
        if (o.versionCode < 1) return "O número da versão deve ser 1 ou maior.";
        return null;
    }

    public static void export(File template, File projectDir, Options o, SigningKey key, File out, File workDir,
                              Progress progress) throws Exception {
        String problem = validate(o);
        if (problem != null) throw new IllegalArgumentException(problem);
        if (!new File(projectDir, "project.json").exists()) throw new IOException("Projeto sem project.json");
        //noinspection ResultOfMethodCallIgnored
        workDir.mkdirs();
        File unsigned = new File(workDir, "nao-assinado.apk");
        progress.on("Preparando o APK…");
        try (ZipFile zip = new ZipFile(template); ZipWriter w = new ZipWriter(unsigned.getPath())) {
            List<? extends ZipEntry> entries = Collections.list((Enumeration<? extends ZipEntry>) zip.entries());
            boolean manifestDone = false;
            int icons = 0;
            for (ZipEntry e : entries) {
                String name = e.getName();
                if (e.isDirectory() || name.startsWith("META-INF/") || name.startsWith("assets/game/")) continue;
                byte[] content = read(zip.getInputStream(e));
                boolean compress = e.getMethod() == ZipEntry.DEFLATED;
                if (name.equals("AndroidManifest.xml")) {
                    content = patchManifest(content, o);
                    manifestDone = true;
                } else if (o.iconPng != null && name.startsWith("res/") && name.contains("ic_launcher") && name.endsWith(".png")) {
                    content = o.iconPng;
                    compress = false;
                    icons++;
                }
                w.add(name, content, compress);
            }
            if (!manifestDone) throw new IOException("APK modelo sem AndroidManifest.xml");
            if (o.iconPng != null && icons == 0) progress.on("Aviso: ícone do modelo não encontrado; usando o padrão.");
            progress.on("Adicionando o jogo…");
            addDir(w, projectDir, "assets/game/");
        }
        progress.on("Assinando…");
        List<java.security.cert.X509Certificate> certs = new ArrayList<>();
        certs.add(key.certificate);
        ApkSigner.SignerConfig sc = new ApkSigner.SignerConfig.Builder("MOTORG", key.privateKey, certs).build();
        List<ApkSigner.SignerConfig> configs = new ArrayList<>();
        configs.add(sc);
        if (out.exists()) //noinspection ResultOfMethodCallIgnored
            out.delete();
        new ApkSigner.Builder(configs)
                .setInputApk(unsigned)
                .setOutputApk(out)
                .setV1SigningEnabled(true)
                .setV2SigningEnabled(true)
                .setV3SigningEnabled(false)
                .setDebuggableApkPermitted(true)
                .setCreatedBy("Motor Grafico")
                .build()
                .sign();
        //noinspection ResultOfMethodCallIgnored
        unsigned.delete();
        progress.on("Pronto");
    }

    static byte[] patchManifest(byte[] axml, Options o) {
        BinaryXml x = new BinaryXml(axml);
        if (x.replaceInStrings(PACKAGE_PLACEHOLDER, o.packageName) == 0)
            throw new IllegalStateException("O APK modelo não tem o identificador reserva (gere com o flavor 'template').");
        if (x.replaceInStrings(LABEL_PLACEHOLDER, o.label.trim()) == 0)
            throw new IllegalStateException("O APK modelo não tem o nome reserva.");
        x.replaceInStrings(VERSION_PLACEHOLDER, o.versionName);
        x.setIntAttribute("manifest", "versionCode", o.versionCode);
        return x.bytes();
    }

    private static void addDir(ZipWriter w, File dir, String prefix) throws IOException {
        File[] files = dir.listFiles();
        if (files == null) return;
        java.util.Arrays.sort(files);
        for (File f : files) {
            if (f.isDirectory()) {
                addDir(w, f, prefix + f.getName() + "/");
            } else if (!f.getName().endsWith(".tmp")) {
                w.add(prefix + f.getName(), readFile(f), true);
            }
        }
    }

    /** Lê um arquivo inteiro (java.nio.file só existe a partir do Android 8). */
    public static byte[] readFile(File f) throws IOException {
        return read(new java.io.FileInputStream(f));
    }

    private static byte[] read(InputStream in) throws IOException {
        try (InputStream i = in) {
            ByteArrayOutputStream o = new ByteArrayOutputStream();
            byte[] b = new byte[65536];
            int n;
            while ((n = i.read(b)) > 0) o.write(b, 0, n);
            return o.toByteArray();
        }
    }

    /** Sugestão de identificador a partir do nome do jogo: com.meujogo.<nome>. */
    public static String suggestPackage(String gameName) {
        String s = java.text.Normalizer.normalize(gameName.toLowerCase(java.util.Locale.ROOT), java.text.Normalizer.Form.NFD)
                .replaceAll("\\p{M}", "").replaceAll("[^a-z0-9]+", "");
        if (s.isEmpty() || !Character.isLetter(s.charAt(0))) s = "jogo" + s;
        if (s.length() > 30) s = s.substring(0, 30);
        return "com.meusjogos." + s;
    }
}
