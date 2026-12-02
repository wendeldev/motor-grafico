package com.motorgrafico.runtime;

import android.content.Context;
import android.content.res.AssetManager;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import java.util.zip.ZipOutputStream;

/** Utilidades de arquivos: pasta de projetos, cópia de assets e zip (backup/exportação). */
public final class ProjectFiles {
    private ProjectFiles() {}

    /** Pasta onde ficam os projetos: Android/data/<app>/files/projetos (sem permissão extra). */
    public static File projectsRoot(Context ctx) {
        File base = ctx.getExternalFilesDir(null);
        if (base == null) base = ctx.getFilesDir();
        File root = new File(base, "projetos");
        //noinspection ResultOfMethodCallIgnored
        root.mkdirs();
        return root;
    }

    public static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buf = new byte[64 * 1024];
        int n;
        while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
    }

    public static void copyFile(File from, File to) throws IOException {
        //noinspection ResultOfMethodCallIgnored
        to.getParentFile().mkdirs();
        try (InputStream in = new FileInputStream(from); OutputStream out = new FileOutputStream(to)) {
            copy(in, out);
        }
    }

    /** Copia recursivamente uma pasta de assets (ex.: "demo") para o disco. */
    public static void copyAssetDir(AssetManager am, String assetDir, File dest) throws IOException {
        String[] list = am.list(assetDir);
        if (list == null || list.length == 0) {
            //noinspection ResultOfMethodCallIgnored
            dest.getParentFile().mkdirs();
            try (InputStream in = am.open(assetDir); OutputStream out = new FileOutputStream(dest)) {
                copy(in, out);
            }
            return;
        }
        //noinspection ResultOfMethodCallIgnored
        dest.mkdirs();
        for (String name : list) copyAssetDir(am, assetDir + "/" + name, new File(dest, name));
    }

    public static boolean deleteRecursive(File f) {
        File[] children = f.listFiles();
        if (children != null) for (File c : children) deleteRecursive(c);
        return f.delete();
    }

    /** Compacta uma pasta de projeto (para backup ou para enviar ao exportador). */
    public static void zipDir(File dir, OutputStream out) throws IOException {
        try (ZipOutputStream zip = new ZipOutputStream(out)) {
            zipRec(dir, "", zip);
        }
    }

    private static void zipRec(File f, String prefix, ZipOutputStream zip) throws IOException {
        File[] children = f.listFiles();
        if (children == null) return;
        for (File c : children) {
            String name = prefix + c.getName();
            if (c.isDirectory()) {
                zipRec(c, name + "/", zip);
            } else if (!c.getName().endsWith(".tmp")) {
                zip.putNextEntry(new ZipEntry(name));
                try (InputStream in = new FileInputStream(c)) {
                    copy(in, zip);
                }
                zip.closeEntry();
            }
        }
    }

    /** Descompacta um zip de projeto em dest (protege contra caminhos "../"). */
    public static void unzip(InputStream in, File dest) throws IOException {
        String root = dest.getCanonicalPath() + File.separator;
        try (ZipInputStream zip = new ZipInputStream(in)) {
            ZipEntry e;
            while ((e = zip.getNextEntry()) != null) {
                File out = new File(dest, e.getName());
                if (!out.getCanonicalPath().startsWith(root)) throw new IOException("Entrada inválida no zip: " + e.getName());
                if (e.isDirectory()) {
                    //noinspection ResultOfMethodCallIgnored
                    out.mkdirs();
                    continue;
                }
                //noinspection ResultOfMethodCallIgnored
                out.getParentFile().mkdirs();
                try (OutputStream os = new FileOutputStream(out)) {
                    copy(zip, os);
                }
            }
        }
    }
}
