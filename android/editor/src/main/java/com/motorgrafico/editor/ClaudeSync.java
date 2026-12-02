package com.motorgrafico.editor;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.SharedPreferences;
import android.text.InputType;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * "Baixar do Claude" / "Enviar ao Claude": troca projetos com o Claude pela pasta projetos/ do repositório no GitHub.
 * Cada projeto baixado guarda de onde veio em .claude.json (caminho e versão), para atualizar no lugar depois.
 */
final class ClaudeSync {
    static final String ORIGIN_FILE = ".claude.json";
    private static final String PREFS = "claude_sync";

    private ClaudeSync() {}

    static CloudSync client(Activity a) {
        SharedPreferences p = a.getSharedPreferences(PREFS, 0);
        return new CloudSync(p.getString("repo", "wendeldev/motor-grafico"), p.getString("branch", ""), p.getString("token", ""));
    }

    /** De onde o projeto veio: {"path": "projetos/x.zip", "sha": "..."} ou null. */
    static JSONObject origin(File dir) {
        File f = new File(dir, ORIGIN_FILE);
        if (!f.exists()) return null;
        try (InputStream in = new FileInputStream(f)) {
            return new JSONObject(new String(CloudSync.readAll(in), "UTF-8"));
        } catch (Exception e) {
            return null;
        }
    }

    static void writeOrigin(File dir, String path, String sha) throws Exception {
        JSONObject o = new JSONObject();
        o.put("path", path);
        o.put("sha", sha);
        try (OutputStream out = new FileOutputStream(new File(dir, ORIGIN_FILE))) {
            out.write(o.toString().getBytes("UTF-8"));
        }
    }

    static File localFor(Activity a, String path) {
        File[] dirs = ProjectFiles.projectsRoot(a).listFiles();
        if (dirs == null) return null;
        for (File d : dirs) {
            JSONObject o = origin(d);
            if (o != null && path.equals(o.optString("path"))) return d;
        }
        return null;
    }

    interface Done {
        void run();
    }

    /** Tela de configuração + lista dos projetos publicados pelo Claude. */
    static void showDownload(final Activity a, final Done onChanged) {
        final SharedPreferences prefs = a.getSharedPreferences(PREFS, 0);
        LinearLayout box = Ui.vbox(a);
        int pad = Ui.dp(a, 12);
        box.setPadding(pad, pad, pad, pad);
        box.addView(Ui.hint(a, "O Claude publica os projetos na pasta projetos/ do repositório no GitHub. "
                + "Repositório privado precisa de um token (GitHub → Settings → Developer settings → Fine-grained tokens, "
                + "acesso só a este repositório, permissão Contents: leitura; para enviar, leitura e escrita)."));
        final EditText repo = field(a, box, "Repositório (dono/nome)", prefs.getString("repo", "wendeldev/motor-grafico"), false);
        final EditText branch = field(a, box, "Ramo (vazio = principal)", prefs.getString("branch", ""), false);
        final EditText token = field(a, box, "Token do GitHub", prefs.getString("token", ""), true);
        final LinearLayout list = Ui.vbox(a);
        final TextView status = Ui.hint(a, "");
        box.addView(status);
        box.addView(list);
        ScrollView sv = new ScrollView(a);
        sv.addView(box);
        final AlertDialog dlg = new AlertDialog.Builder(a).setTitle("Baixar do Claude").setView(sv)
                .setNegativeButton("Fechar", null).create();
        final Runnable[] search = new Runnable[1];
        search[0] = new Runnable() {
            @Override
            public void run() {
                prefs.edit().putString("repo", repo.getText().toString().trim())
                        .putString("branch", branch.getText().toString().trim())
                        .putString("token", token.getText().toString().trim()).apply();
                final CloudSync cs = client(a);
                status.setText("Procurando…");
                list.removeAllViews();
                new Thread(new Runnable() {
                    @Override
                    public void run() {
                        try {
                            final List<CloudSync.Remote> items = cs.list();
                            a.runOnUiThread(new Runnable() {
                                @Override
                                public void run() {
                                    status.setText(items.isEmpty() ? "Nenhum projeto publicado ainda." : items.size() + " projeto(s):");
                                    for (final CloudSync.Remote r : items) list.addView(row(a, r, dlg, onChanged));
                                }
                            });
                        } catch (final Exception e) {
                            a.runOnUiThread(new Runnable() {
                                @Override
                                public void run() {
                                    status.setText("Não deu: " + e.getMessage());
                                }
                            });
                        }
                    }
                }).start();
            }
        };
        Button go = Ui.button(a, "Procurar projetos", search[0]);
        Ui.setActive(go, true);
        box.addView(go, box.indexOfChild(status));
        dlg.show();
        if (!prefs.getString("repo", "").isEmpty() || !prefs.getString("token", "").isEmpty()) search[0].run();
    }

    private static EditText field(Activity a, LinearLayout box, String label, String value, boolean secret) {
        box.addView(Ui.label(a, label));
        EditText e = new EditText(a);
        e.setText(value);
        e.setSingleLine(true);
        e.setTextColor(Ui.TEXT);
        if (secret) e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        box.addView(e);
        return e;
    }

    private static LinearLayout row(final Activity a, final CloudSync.Remote r, final AlertDialog dlg, final Done onChanged) {
        LinearLayout row = Ui.hbox(a);
        final File local = localFor(a, r.path);
        JSONObject o = local == null ? null : origin(local);
        String state = local == null ? "novo" : r.sha.equals(o == null ? "" : o.optString("sha")) ? "você já tem esta versão"
                : "versão nova (o seu: " + local.getName() + ")";
        row.addView(Ui.label(a, r.name + "  ·  " + kb(r.size) + "  ·  " + state), Ui.weight(1));
        row.addView(Ui.button(a, local == null ? "Baixar" : "Atualizar", new Runnable() {
            @Override
            public void run() {
                if (local == null) {
                    download(a, r, null, dlg, onChanged);
                    return;
                }
                Ui.confirm(a, "Atualizar \"" + local.getName() + "\"",
                        "Trocar o projeto do tablet pela versão do Claude? A versão atual fica guardada em backups "
                                + "(Android/data/…/files/backups).", new Runnable() {
                            @Override
                            public void run() {
                                download(a, r, local, dlg, onChanged);
                            }
                        });
            }
        }));
        return row;
    }

    private static String kb(long bytes) {
        return bytes >= 1024 * 1024 ? String.format(Locale.US, "%.1f MB", bytes / 1048576.0) : (bytes / 1024 + 1) + " KB";
    }

    private static void download(final Activity a, final CloudSync.Remote r, final File replace, final AlertDialog dlg,
                                 final Done onChanged) {
        final CloudSync cs = client(a);
        Ui.toast(a, "Baixando " + r.name + "…");
        new Thread(new Runnable() {
            @Override
            public void run() {
                File tmp = new File(a.getCacheDir(), "claude-download.zip");
                File staging = new File(a.getCacheDir(), "claude-projeto");
                try {
                    try (OutputStream out = new FileOutputStream(tmp)) {
                        cs.download(r.path, out);
                    }
                    ProjectFiles.deleteRecursive(staging);
                    try (InputStream in = new FileInputStream(tmp)) {
                        ProjectFiles.unzip(in, staging);
                    }
                    if (!new File(staging, "project.json").exists()) throw new Exception("o .zip não tem project.json");
                    writeOrigin(staging, r.path, r.sha);
                    File dest;
                    if (replace != null) {
                        File backups = new File(ProjectFiles.projectsRoot(a).getParentFile(), "backups");
                        //noinspection ResultOfMethodCallIgnored
                        backups.mkdirs();
                        String stamp = new SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(new Date());
                        File old = new File(backups, replace.getName() + " " + stamp);
                        if (!replace.renameTo(old)) {
                            copyDir(replace, old);
                            ProjectFiles.deleteRecursive(replace);
                        }
                        dest = replace;
                    } else {
                        dest = uniqueDir(a, r.name);
                    }
                    if (!staging.renameTo(dest)) {
                        copyDir(staging, dest);
                        ProjectFiles.deleteRecursive(staging);
                    }
                    final File done = dest;
                    a.runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            Ui.toast(a, "Pronto: " + done.getName());
                            dlg.dismiss();
                            onChanged.run();
                        }
                    });
                } catch (final Exception e) {
                    a.runOnUiThread(new Runnable() {
                        @Override
                        public void run() {
                            Ui.error(a, "Falha ao baixar " + r.name + ": " + e.getMessage());
                        }
                    });
                } finally {
                    //noinspection ResultOfMethodCallIgnored
                    tmp.delete();
                }
            }
        }).start();
    }

    /** Envia o projeto do tablet para projetos/&lt;nome&gt;.zip (o Claude continua a partir dele). */
    static void upload(final Activity a, final File dir, final Done onChanged) {
        final CloudSync cs = client(a);
        if (cs.token.isEmpty()) {
            Ui.error(a, "Para enviar, configure um token com permissão de escrita (Contents: leitura e escrita) em "
                    + "\"Baixar do Claude\".");
            return;
        }
        JSONObject o = origin(dir);
        final String path = o != null ? o.optString("path") : CloudSync.FOLDER + "/" + CloudSync.slug(dir.getName()) + ".zip";
        Ui.confirm(a, "Enviar ao Claude", "Enviar \"" + dir.getName() + "\" para " + path + " no GitHub"
                + (cs.branch.isEmpty() ? "" : " (ramo " + cs.branch + ")") + "? Depois é só pedir para o Claude continuar.",
                new Runnable() {
                    @Override
                    public void run() {
                        Ui.toast(a, "Enviando…");
                        new Thread(new Runnable() {
                            @Override
                            public void run() {
                                try {
                                    ByteArrayOutputStream zip = new ByteArrayOutputStream();
                                    ProjectFiles.zipDir(dir, zip);
                                    String sha = cs.upload(path, zip.toByteArray(), "Projeto enviado pelo editor do tablet: " + dir.getName());
                                    writeOrigin(dir, path, sha);
                                    a.runOnUiThread(new Runnable() {
                                        @Override
                                        public void run() {
                                            Ui.toast(a, "Enviado: " + path);
                                            onChanged.run();
                                        }
                                    });
                                } catch (final Exception e) {
                                    a.runOnUiThread(new Runnable() {
                                        @Override
                                        public void run() {
                                            Ui.error(a, "Falha ao enviar: " + e.getMessage());
                                        }
                                    });
                                }
                            }
                        }).start();
                    }
                });
    }

    private static File uniqueDir(Activity a, String name) {
        File root = ProjectFiles.projectsRoot(a);
        File d = new File(root, name);
        for (int n = 2; d.exists(); n++) d = new File(root, name + " " + n);
        return d;
    }

    private static void copyDir(File from, File to) throws Exception {
        File[] children = from.listFiles();
        //noinspection ResultOfMethodCallIgnored
        to.mkdirs();
        if (children == null) return;
        for (File c : children) {
            if (c.isDirectory()) copyDir(c, new File(to, c.getName()));
            else ProjectFiles.copyFile(c, new File(to, c.getName()));
        }
    }
}
