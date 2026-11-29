package com.motorgrafico.editor;

import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import com.motorgrafico.runtime.NativeBridge;
import com.motorgrafico.runtime.ProjectFiles;

import java.io.File;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.Comparator;

/** Tela inicial: lista de projetos, criar novo, projeto de exemplo, backup/restauração em .zip, troca com o Claude. */
public class ProjectListActivity extends Activity {
    private static final int REQ_EXPORT_ZIP = 10;
    private static final int REQ_IMPORT_ZIP = 11;

    private LinearLayout list;
    private File exporting;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        LinearLayout root = Ui.vbox(this);
        root.setBackgroundColor(Ui.BG);
        int p = Ui.dp(this, 16);
        root.setPadding(p, p, p, p);
        root.addView(Ui.header(this, "Motor Gráfico — projetos"));
        root.addView(Ui.hint(this, "Pasta: " + ProjectFiles.projectsRoot(this).getAbsolutePath()));
        LinearLayout actions = Ui.hbox(this);
        Button novo = Ui.button(this, "+ Novo projeto", new Runnable() {
            @Override
            public void run() {
                newProject();
            }
        });
        Ui.setActive(novo, true);
        actions.addView(novo);
        actions.addView(Ui.button(this, "Criar projeto de exemplo", new Runnable() {
            @Override
            public void run() {
                createDemo();
            }
        }));
        actions.addView(Ui.button(this, "Importar .zip", new Runnable() {
            @Override
            public void run() {
                Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                i.addCategory(Intent.CATEGORY_OPENABLE);
                i.setType("application/zip");
                startActivityForResult(i, REQ_IMPORT_ZIP);
            }
        }));
        Button claude = Ui.button(this, "Baixar do Claude", new Runnable() {
            @Override
            public void run() {
                ClaudeSync.showDownload(ProjectListActivity.this, new ClaudeSync.Done() {
                    @Override
                    public void run() {
                        refresh();
                    }
                });
            }
        });
        actions.addView(claude);
        root.addView(actions);
        ScrollView sv = new ScrollView(this);
        list = Ui.vbox(this);
        sv.addView(list);
        root.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(root);
    }

    @Override
    protected void onResume() {
        super.onResume();
        refresh();
    }

    private void refresh() {
        list.removeAllViews();
        File[] dirs = ProjectFiles.projectsRoot(this).listFiles();
        if (dirs == null) dirs = new File[0];
        Arrays.sort(dirs, new Comparator<File>() {
            @Override
            public int compare(File a, File b) {
                return Long.compare(new File(b, "project.json").lastModified(), new File(a, "project.json").lastModified());
            }
        });
        int count = 0;
        for (final File d : dirs) {
            if (!new File(d, "project.json").exists()) continue;
            count++;
            LinearLayout row = Ui.hbox(this);
            Button open = Ui.button(this, d.getName(), new Runnable() {
                @Override
                public void run() {
                    open(d);
                }
            });
            open.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
            row.addView(open, Ui.weight(1));
            row.addView(Ui.button(this, "Backup .zip", new Runnable() {
                @Override
                public void run() {
                    exporting = d;
                    Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    i.addCategory(Intent.CATEGORY_OPENABLE);
                    i.setType("application/zip");
                    i.putExtra(Intent.EXTRA_TITLE, d.getName() + ".zip");
                    startActivityForResult(i, REQ_EXPORT_ZIP);
                }
            }));
            row.addView(Ui.button(this, "Enviar ao Claude", new Runnable() {
                @Override
                public void run() {
                    ClaudeSync.upload(ProjectListActivity.this, d, new ClaudeSync.Done() {
                        @Override
                        public void run() {
                            refresh();
                        }
                    });
                }
            }));
            row.addView(Ui.button(this, "Excluir", new Runnable() {
                @Override
                public void run() {
                    Ui.confirm(ProjectListActivity.this, "Excluir projeto",
                            "Excluir \"" + d.getName() + "\" e todos os seus arquivos? Isso não pode ser desfeito.", new Runnable() {
                                @Override
                                public void run() {
                                    ProjectFiles.deleteRecursive(d);
                                    refresh();
                                }
                            });
                }
            }));
            list.addView(row);
        }
        if (count == 0) {
            list.addView(Ui.hint(this, "Nenhum projeto. Crie um novo ou toque em \"Criar projeto de exemplo\" "
                    + "para ver uma fase pronta com personagem, inimigos, moedas e regras."));
        }
        View spacer = new View(this);
        list.addView(spacer, new LinearLayout.LayoutParams(1, Ui.dp(this, 40)));
    }

    private File uniqueDir(String name) {
        String clean = name.replaceAll("[\\\\/:*?\"<>|]", "_").trim();
        if (clean.isEmpty()) clean = "Projeto";
        File root = ProjectFiles.projectsRoot(this);
        File d = new File(root, clean);
        for (int n = 2; d.exists(); n++) d = new File(root, clean + " " + n);
        return d;
    }

    private void newProject() {
        Ui.prompt(this, "Nome do projeto", "Meu jogo", new Ui.Callback<String>() {
            @Override
            public void on(String name) {
                File d = uniqueDir(name);
                String err = NativeBridge.createProject(d.getAbsolutePath(), name.isEmpty() ? d.getName() : name);
                if (!err.isEmpty()) {
                    Ui.error(ProjectListActivity.this, err);
                    return;
                }
                open(d);
            }
        });
    }

    private void createDemo() {
        File d = uniqueDir("Exemplo");
        try {
            ProjectFiles.copyAssetDir(getAssets(), "demo/images", new File(d, "images"));
            ProjectFiles.copyAssetDir(getAssets(), "demo/sounds", new File(d, "sounds"));
            ProjectFiles.copyAssetDir(getAssets(), "demo/models", new File(d, "models"));
        } catch (Exception e) {
            Ui.error(this, "Falha ao copiar arquivos de exemplo: " + e.getMessage());
            return;
        }
        String err = NativeBridge.createDemo(d.getAbsolutePath());
        if (!err.isEmpty()) {
            Ui.error(this, err);
            return;
        }
        open(d);
    }

    private void open(File d) {
        Intent i = new Intent(this, EditorActivity.class);
        i.putExtra(EditorActivity.EXTRA_DIR, d.getAbsolutePath());
        startActivity(i);
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (res != RESULT_OK || data == null || data.getData() == null) return;
        Uri uri = data.getData();
        if (req == REQ_EXPORT_ZIP && exporting != null) {
            try (OutputStream out = getContentResolver().openOutputStream(uri)) {
                ProjectFiles.zipDir(exporting, out);
                Ui.toast(this, "Backup salvo");
            } catch (Exception e) {
                Ui.error(this, "Falha no backup: " + e.getMessage());
            }
        } else if (req == REQ_IMPORT_ZIP) {
            File d = uniqueDir("Importado");
            try (InputStream in = getContentResolver().openInputStream(uri)) {
                ProjectFiles.unzip(in, d);
            } catch (Exception e) {
                ProjectFiles.deleteRecursive(d);
                Ui.error(this, "Falha ao importar: " + e.getMessage());
                return;
            }
            if (!new File(d, "project.json").exists()) {
                ProjectFiles.deleteRecursive(d);
                Ui.error(this, "O .zip não contém um project.json na raiz (use um backup feito por este app).");
                return;
            }
            refresh();
        }
    }
}
