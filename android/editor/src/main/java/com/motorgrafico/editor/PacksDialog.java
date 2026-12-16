package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.net.Uri;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Pacotes (.mgpack): levar personagens e objetos de um jogo para outro, com as imagens, animações, sons e as
 * regras que falam deles. O núcleo monta/junta a pasta do pacote; aqui só se escolhe e se faz o .zip.
 */
public class PacksDialog {
    public static void show(final EditorActivity act) {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("📤", "Exportar pacote", "Escolha personagens/objetos: vão junto as imagens, sons, "
                + "animações e as regras deles. Salve o arquivo .mgpack ou mande para alguém.", new Runnable() {
            @Override
            public void run() {
                chooseTypes(act);
            }
        }));
        items.add(new Ui.MenuItem("📥", "Importar pacote", "Abra um .mgpack: os objetos e regras entram neste jogo "
                + "(nada que você já tem é apagado; repetidos ganham outro nome).", new Runnable() {
            @Override
            public void run() {
                act.pickFile("*/*", new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        importFrom(act, uri);
                    }
                });
            }
        }));
        Ui.menu(act, "📦 Pacotes", "Reaproveite objetos prontos entre os seus jogos.", items);
    }

    private static void chooseTypes(final EditorActivity act) {
        JSONObject project = act.projectCopy();
        final JSONArray types = project.optJSONArray("objectTypes");
        if (types == null || types.length() == 0) {
            Ui.error(act, "Este jogo ainda não tem personagens ou objetos.");
            return;
        }
        LinearLayout box = Ui.vbox(act);
        int p = Ui.dp(act, 16);
        box.setPadding(p, p, p, p);
        final String[] name = {project.optString("name", "Pacote")};
        box.addView(Ui.textField(act, "Nome do pacote", name[0], new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                name[0] = v.trim();
            }
        }));
        box.addView(Ui.header(act, "O que vai no pacote"));
        final List<CheckBox> checks = new ArrayList<>();
        for (int i = 0; i < types.length(); i++) {
            JSONObject t = types.optJSONObject(i);
            if (t == null) continue;
            CheckBox cb = Ui.check(act, t.optString("name", t.optString("id")), false, new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                }
            });
            cb.setTag(t.optString("id"));
            checks.add(cb);
            box.addView(cb);
        }
        box.addView(Ui.hint(act, "Também vai o que eles usam: outro objeto que um inimigo solta, o poder que o herói usa, "
                + "o diálogo de um personagem... Fases não vão (são do mapa de cada jogo)."));
        ScrollView sv = new ScrollView(act);
        sv.addView(box);
        new AlertDialog.Builder(act)
                .setTitle("📤 Exportar pacote")
                .setView(sv)
                .setPositiveButton("Exportar", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        JSONArray ids = new JSONArray();
                        for (CheckBox cb : checks) if (cb.isChecked()) ids.put(cb.getTag());
                        if (ids.length() == 0) {
                            Ui.error(act, "Marque pelo menos um objeto.");
                            return;
                        }
                        export(act, ids, name[0].isEmpty() ? "Pacote" : name[0]);
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    private static void export(final EditorActivity act, JSONArray ids, String name) {
        final File tmp = new File(act.getCacheDir(), "pacote_saida");
        ProjectFiles.deleteRecursive(tmp);
        JSONObject c = new JSONObject();
        Proj.put(c, "cmd", "exportPack");
        Proj.put(c, "types", ids);
        Proj.put(c, "name", name);
        Proj.put(c, "out", tmp.getAbsolutePath());
        final JSONObject r = act.cmd(c);
        if (!r.optBoolean("ok", false)) {
            Ui.error(act, r.optString("error", "Não foi possível exportar."));
            return;
        }
        String file = name.replaceAll("[^A-Za-z0-9 _-]", "").trim().replace(' ', '_');
        act.createDocument((file.isEmpty() ? "pacote" : file) + ".mgpack", "application/zip", new Ui.Callback<Uri>() {
            @Override
            public void on(Uri uri) {
                try (OutputStream os = act.getContentResolver().openOutputStream(uri)) {
                    if (os == null) throw new java.io.IOException("sem acesso");
                    ProjectFiles.zipDir(tmp, os);
                    Ui.toast(act, "Pacote salvo: " + r.optInt("types") + " objetos, " + r.optInt("rules") + " regras, "
                            + r.optInt("files") + " arquivos.");
                } catch (Exception e) {
                    Ui.error(act, "Não foi possível salvar: " + e.getMessage());
                }
                ProjectFiles.deleteRecursive(tmp);
            }
        });
    }

    private static void importFrom(EditorActivity act, Uri uri) {
        File tmp = new File(act.getCacheDir(), "pacote_entrada");
        ProjectFiles.deleteRecursive(tmp);
        try (InputStream in = act.getContentResolver().openInputStream(uri)) {
            if (in == null) throw new java.io.IOException("sem dados");
            ProjectFiles.unzip(in, tmp);
        } catch (Exception e) {
            Ui.error(act, "Não foi possível abrir o pacote: " + e.getMessage());
            return;
        }
        // Pacote zipado com uma pasta por fora: entra nela.
        File dir = tmp;
        if (!new File(dir, "pack.json").exists()) {
            File[] subs = tmp.listFiles();
            if (subs != null) for (File f : subs) if (f.isDirectory() && new File(f, "pack.json").exists()) dir = f;
        }
        JSONObject c = new JSONObject();
        Proj.put(c, "cmd", "importPack");
        Proj.put(c, "dir", dir.getAbsolutePath());
        JSONObject r = act.cmd(c);
        ProjectFiles.deleteRecursive(tmp);
        act.refreshAfterImport();
        if (!r.optBoolean("ok", false)) {
            Ui.error(act, r.optString("error", "Pacote inválido."));
            return;
        }
        Ui.explain(act, "📥 Pacote \"" + r.optString("name") + "\"", r.optInt("types") + " objetos novos, " + r.optInt("rules")
                + " regras e " + r.optInt("files") + " arquivos entraram no jogo."
                + (r.optInt("renamed") > 0 ? "\n\nAlgumas coisas já existiam diferentes aqui e ganharam outro nome (ex.: \"Slime (2)\")." : "")
                + "\n\nColoque os objetos novos com ➕ Colocar. As regras do pacote valem em todas as fases.");
    }
}
