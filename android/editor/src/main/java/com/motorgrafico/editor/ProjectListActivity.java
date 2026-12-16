package com.motorgrafico.editor;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.NativeBridge;
import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * Tela inicial: "Criar novo jogo" (a partir de um modelo já jogável), lista dos seus jogos em cartões
 * (tocar abre; ⋮ mostra renomear, duplicar, backup, excluir) e, em "Mais", importar backup e trocar com o Claude.
 */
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
        int p = Ui.dp(this, 20);
        root.setPadding(p, Ui.dp(this, 12), p, 0);

        LinearLayout head = Ui.hbox(this);
        LinearLayout titles = Ui.vbox(this);
        TextView t = Ui.header(this, "🎮 Motor Gráfico");
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        titles.addView(t);
        titles.addView(Ui.hint(this, "Crie seus jogos tocando na tela — sem programar."));
        head.addView(titles, Ui.weight(1));
        head.addView(Ui.button(this, "❓ Ajuda", new Runnable() {
            @Override
            public void run() {
                Ui.explain(ProjectListActivity.this, "Como começar", HelpTexts.START);
            }
        }));
        head.addView(Ui.button(this, "⋯ Mais", new Runnable() {
            @Override
            public void run() {
                moreMenu();
            }
        }));
        root.addView(head);

        Button novo = Ui.button(this, "＋  Criar novo jogo", new Runnable() {
            @Override
            public void run() {
                newGameWizard();
            }
        });
        novo.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        novo.setTypeface(Typeface.DEFAULT_BOLD);
        novo.setBackground(Ui.rounded(this, Ui.ACCENT, 14));
        novo.setTextColor(0xFFFFFFFF);
        LinearLayout.LayoutParams nl = new LinearLayout.LayoutParams(-1, Ui.dp(this, 64));
        nl.topMargin = Ui.dp(this, 12);
        nl.bottomMargin = Ui.dp(this, 8);
        root.addView(novo, nl);

        root.addView(Ui.header(this, "Meus jogos"));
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

    // ------------------------------------------------------------------ lista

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
        SimpleDateFormat fmt = new SimpleDateFormat("dd/MM 'às' HH:mm", Locale.getDefault());
        int count = 0;
        for (final File d : dirs) {
            File pj = new File(d, "project.json");
            if (!pj.exists()) continue;
            count++;
            LinearLayout row = Ui.card(this, "🕹", d.getName(), "Editado em " + fmt.format(new Date(pj.lastModified())));
            row.setClickable(true);
            row.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    open(d);
                }
            });
            Button openBtn = Ui.button(this, "Abrir", new Runnable() {
                @Override
                public void run() {
                    open(d);
                }
            });
            Ui.setActive(openBtn, true);
            row.addView(openBtn);
            row.addView(Ui.button(this, "⋮", new Runnable() {
                @Override
                public void run() {
                    projectMenu(d);
                }
            }), new LinearLayout.LayoutParams(Ui.dp(this, 52), Ui.dp(this, 48)));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.bottomMargin = Ui.dp(this, 8);
            list.addView(row, lp);
        }
        if (count == 0) {
            TextView empty = Ui.label(this, "Você ainda não tem nenhum jogo.\n\nToque em \"＋ Criar novo jogo\" e escolha um "
                    + "modelo: ele já vem com personagem, inimigos, moedas e fases prontas para você jogar e mudar do seu jeito.");
            empty.setGravity(Gravity.CENTER);
            empty.setPadding(Ui.dp(this, 24), Ui.dp(this, 32), Ui.dp(this, 24), 0);
            list.addView(empty);
        }
        View spacer = new View(this);
        list.addView(spacer, new LinearLayout.LayoutParams(1, Ui.dp(this, 40)));
    }

    /** Lista as versões automáticas (AutoBackup) e volta para a escolhida, guardando antes a atual. */
    private void versions(final File d) {
        final File root = new File(ProjectFiles.projectsRoot(this).getParentFile(), "backups");
        final java.util.List<File> vs = AutoBackup.list(root, d);
        if (vs.isEmpty()) {
            Ui.explain(this, "Versões anteriores", "Ainda não há versões guardadas deste jogo. Elas aparecem enquanto você "
                    + "edita (uma a cada 10 minutos).");
            return;
        }
        java.util.List<String> labels = new java.util.ArrayList<>();
        for (File f : vs) labels.add("🕘 " + AutoBackup.label(f));
        Ui.pick(this, "Voltar para qual versão?", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(final Integer i) {
                Ui.confirm(ProjectListActivity.this, "Voltar versão", "Voltar o jogo para " + AutoBackup.label(vs.get(i))
                        + "? A versão atual também fica guardada, então dá para desfazer.", new Runnable() {
                    @Override
                    public void run() {
                        try {
                            AutoBackup.restore(root, d, vs.get(i), System.currentTimeMillis());
                            Ui.toast(ProjectListActivity.this, "Pronto: voltou para " + AutoBackup.label(vs.get(i)));
                            refresh();
                        } catch (Exception e) {
                            Ui.error(ProjectListActivity.this, "Não deu para voltar: " + e.getMessage());
                        }
                    }
                });
            }
        });
    }

    private void projectMenu(final File d) {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("✏️", "Renomear", "Muda o nome do jogo.", new Runnable() {
            @Override
            public void run() {
                rename(d);
            }
        }));
        items.add(new Ui.MenuItem("📄", "Duplicar", "Faz uma cópia para testar ideias sem mexer no original.", new Runnable() {
            @Override
            public void run() {
                duplicate(d);
            }
        }));
        items.add(new Ui.MenuItem("💾", "Salvar cópia de segurança (.zip)",
                "Guarda o jogo inteiro num arquivo (Drive, pasta Downloads...). Faça antes de desinstalar o app.", new Runnable() {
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
        items.add(new Ui.MenuItem("🕘", "Versões anteriores", "O editor guarda sozinho uma versão a cada 10 minutos de "
                + "trabalho (as 15 últimas). Volte a uma delas se algo deu errado.", new Runnable() {
            @Override
            public void run() {
                versions(d);
            }
        }));
        items.add(new Ui.MenuItem("☁️", "Enviar ao Claude", "Manda o projeto para o assistente Claude continuar editando.",
                new Runnable() {
                    @Override
                    public void run() {
                        ClaudeSync.upload(ProjectListActivity.this, d, new ClaudeSync.Done() {
                            @Override
                            public void run() {
                                refresh();
                            }
                        });
                    }
                }).advanced());
        items.add(new Ui.MenuItem("🗑", "Excluir", "Apaga o jogo e todos os arquivos dele. Não dá para desfazer.", new Runnable() {
            @Override
            public void run() {
                Ui.confirm(ProjectListActivity.this, "Excluir jogo",
                        "Excluir \"" + d.getName() + "\" e todos os seus arquivos? Isso não pode ser desfeito.", new Runnable() {
                            @Override
                            public void run() {
                                ProjectFiles.deleteRecursive(d);
                                refresh();
                            }
                        });
            }
        }));
        Ui.menu(this, d.getName(), null, items);
    }

    private void moreMenu() {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("📥", "Abrir cópia de segurança (.zip)", "Traz de volta um jogo salvo com \"Salvar cópia de segurança\".",
                new Runnable() {
                    @Override
                    public void run() {
                        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        i.addCategory(Intent.CATEGORY_OPENABLE);
                        i.setType("application/zip");
                        startActivityForResult(i, REQ_IMPORT_ZIP);
                    }
                }));
        items.add(new Ui.MenuItem("☁️", "Baixar do Claude", "Recebe um projeto que o assistente Claude criou ou editou.",
                new Runnable() {
                    @Override
                    public void run() {
                        ClaudeSync.showDownload(ProjectListActivity.this, new ClaudeSync.Done() {
                            @Override
                            public void run() {
                                refresh();
                            }
                        });
                    }
                }).advanced());
        final boolean simple = Ui.simpleMode(this);
        items.add(new Ui.MenuItem(simple ? "🧰" : "🌱", simple ? "Mostrar opções avançadas" : "Voltar ao modo simples",
                simple ? "Mostra tudo: RPG, poderes, scripts, caminhos, relevo, troca com o Claude..."
                        : "Esconde as opções avançadas para deixar as telas mais limpas.", new Runnable() {
            @Override
            public void run() {
                Ui.setSimpleMode(ProjectListActivity.this, !simple);
                Ui.toast(ProjectListActivity.this, simple ? "Opções avançadas visíveis" : "Modo simples ligado");
            }
        }));
        items.add(new Ui.MenuItem("📂", "Onde ficam os arquivos",
                "Onde o app guarda os seus jogos no aparelho.", new Runnable() {
            @Override
            public void run() {
                Ui.explain(ProjectListActivity.this, "Onde ficam os arquivos", "Pasta dos jogos:\n"
                        + ProjectFiles.projectsRoot(ProjectListActivity.this).getAbsolutePath()
                        + "\n\nDesinstalar o app apaga essa pasta: salve uma cópia de segurança (.zip) antes.");
            }
        }).advanced());
        Ui.menu(this, "Mais opções", null, items);
    }

    // ------------------------------------------------------------------ novo jogo

    /** Passo 1: escolher o estilo de jogo. Passo 2: dar um nome. O jogo abre já pronto para jogar. */
    private void newGameWizard() {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("✨", "Descrever o jogo (assistente)",
                "Escreva o que você quer, ex.: \"uma fase em uma floresta com zumbis à noite\". O assistente monta tudo.",
                new Runnable() {
                    @Override
                    public void run() {
                        describeGame("");
                    }
                }));
        // Modalidades: 2D (de lado), 2,5D (vista de cima/isométrica), 3D (câmera de fora) e 3D em primeira pessoa.
        items.add(template("🏃", "2D · Plataforma", "Correr, pular e pegar moedas, visto de lado (2 fases).", "platform"));
        items.add(template("🗺", "2,5D · Aventura vista de cima", "Explorar o mapa em 8 direções, fugir de inimigos (isométrico).",
                "topdown"));
        items.add(template("🧊", "3D · Mundo 3D", "Blocos, luzes e sombras em 3D, com morros e vales (2 fases).", "3d"));
        items.add(template("🎯", "3D · Tiro em primeira pessoa", "Você vê pelos olhos do herói: arraste para olhar, toque 🔫 "
                + "para atirar nos inimigos (2 fases).", "fps"));
        items.add(template("⭐", "Exemplo completo", "Todas as fases de demonstração juntas: ótimo para aprender.", "demo"));
        items.add(new Ui.MenuItem("📄", "Em branco", "Mapa vazio, para quem já sabe usar o editor.", new Runnable() {
            @Override
            public void run() {
                askName("blank");
            }
        }));
        Ui.menu(this, "Que tipo de jogo você quer criar?",
                "Escolha um modelo: ele já vem jogável. Depois é só trocar o que quiser.", items);
    }

    // ------------------------------------------------------------------ assistente (frase -> jogo pronto)

    private static final String[][] EXAMPLES = {
            {"🌲", "Uma fase em uma floresta com zumbis à noite"},
            {"🎯", "Tiro em primeira pessoa no deserto com 8 esqueletos"},
            {"❄", "Jogo de plataforma 2D na neve com fantasmas"},
            {"🪦", "Aventura vista de cima num cemitério com zumbis e um baú"},
            {"🦇", "Caverna 3D com morcegos e um lago"}};

    /** Passo 1: escrever (ou tocar num exemplo). Funciona sem internet: o motor lê as palavras-chave da frase. */
    private void describeGame(String initial) {
        LinearLayout box = Ui.vbox(this);
        int pad = Ui.dp(this, 16);
        box.setPadding(pad, Ui.dp(this, 8), pad, 0);
        final android.widget.EditText e = new android.widget.EditText(this);
        e.setText(initial);
        e.setHint("Ex.: uma fase em uma floresta com zumbis à noite");
        e.setMinLines(2);
        e.setMaxLines(5);
        e.setInputType(android.text.InputType.TYPE_CLASS_TEXT | android.text.InputType.TYPE_TEXT_FLAG_MULTI_LINE
                | android.text.InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        box.addView(e);
        box.addView(Ui.hint(this, "Diga o estilo (2D, vista de cima, 3D, primeira pessoa), o lugar (floresta, caverna, "
                + "castelo, neve, deserto, cemitério), os inimigos e quantos, dia ou noite, se tem lago, neblina ou baú. "
                + "Dica: o microfone do teclado também funciona."));
        for (final String[] ex : EXAMPLES) {
            box.addView(Ui.button(this, ex[0] + "  " + ex[1], new Runnable() {
                @Override
                public void run() {
                    e.setText(ex[1]);
                    e.setSelection(e.getText().length());
                }
            }));
        }
        ScrollView sv = new ScrollView(this);
        sv.addView(box);
        new android.app.AlertDialog.Builder(this)
                .setTitle("✨ Descreva o seu jogo")
                .setView(sv)
                .setPositiveButton("Continuar", new android.content.DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(android.content.DialogInterface d, int w) {
                        String text = e.getText().toString().trim();
                        if (text.isEmpty()) {
                            Ui.toast(ProjectListActivity.this, "Escreva o que você quer criar.");
                            describeGame("");
                            return;
                        }
                        confirmPlan(text);
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    /** Passo 2: mostra o que entendeu antes de criar (dá para voltar e mudar a frase). */
    private void confirmPlan(final String text) {
        final String plan = NativeBridge.assistantPlan(text, "");
        String summary;
        try {
            summary = new JSONObject(plan).optString("summary");
        } catch (Exception ex) {
            Ui.error(this, "O assistente não entendeu: " + ex.getMessage());
            return;
        }
        new android.app.AlertDialog.Builder(this)
                .setTitle("Entendi assim")
                .setMessage(summary + "\n\nO jogo já vem jogável: herói, inimigos, moedas, luz e a regra de vitória. "
                        + "Depois você muda o que quiser no editor.")
                .setPositiveButton("Criar o jogo", new android.content.DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(android.content.DialogInterface d, int w) {
                        Ui.prompt(ProjectListActivity.this, "Nome do seu jogo", "Meu jogo", new Ui.Callback<String>() {
                            @Override
                            public void on(String name) {
                                createFromPlan(plan, name.isEmpty() ? "Meu jogo" : name);
                            }
                        });
                    }
                })
                .setNegativeButton("Mudar a frase", new android.content.DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(android.content.DialogInterface d, int w) {
                        describeGame(text);
                    }
                })
                .show();
    }

    private void createFromPlan(String plan, String name) {
        File d = uniqueDir(name);
        try {
            ProjectFiles.copyAssetDir(getAssets(), "demo/images", new File(d, "images"));
            ProjectFiles.copyAssetDir(getAssets(), "demo/sounds", new File(d, "sounds"));
            ProjectFiles.copyAssetDir(getAssets(), "demo/models", new File(d, "models"));
            org.json.JSONArray files = new JSONObject(plan).optJSONArray("files");
            for (int i = 0; files != null && i < files.length(); i++) {
                JSONObject f = files.getJSONObject(i);
                ProjectFiles.copyAssetDir(getAssets(), "biblioteca/" + f.getString("from"), new File(d, f.getString("to")));
            }
        } catch (Exception e) {
            ProjectFiles.deleteRecursive(d);
            Ui.error(this, "Falha ao copiar a arte do jogo: " + e.getMessage());
            return;
        }
        String err = NativeBridge.createAssistant(d.getAbsolutePath(), plan, name);
        if (!err.isEmpty()) {
            ProjectFiles.deleteRecursive(d);
            Ui.error(this, err);
            return;
        }
        open(d);
    }

    private Ui.MenuItem template(String icon, String title, String desc, final String kind) {
        return new Ui.MenuItem(icon, title, desc, new Runnable() {
            @Override
            public void run() {
                askName(kind);
            }
        });
    }

    private void askName(final String kind) {
        Ui.prompt(this, "Nome do seu jogo", "Meu jogo", new Ui.Callback<String>() {
            @Override
            public void on(String name) {
                createGame(kind, name.isEmpty() ? "Meu jogo" : name);
            }
        });
    }

    private void createGame(String kind, String name) {
        File d = uniqueDir(name);
        String err;
        if (kind.equals("blank")) {
            err = NativeBridge.createProject(d.getAbsolutePath(), name);
        } else {
            try {
                ProjectFiles.copyAssetDir(getAssets(), "demo/images", new File(d, "images"));
                ProjectFiles.copyAssetDir(getAssets(), "demo/sounds", new File(d, "sounds"));
                ProjectFiles.copyAssetDir(getAssets(), "demo/models", new File(d, "models"));
            } catch (Exception e) {
                ProjectFiles.deleteRecursive(d);
                Ui.error(this, "Falha ao copiar os arquivos do modelo: " + e.getMessage());
                return;
            }
            err = kind.equals("demo") ? NativeBridge.createDemo(d.getAbsolutePath())
                    : NativeBridge.createTemplate(d.getAbsolutePath(), kind, name);
        }
        if (!err.isEmpty()) {
            ProjectFiles.deleteRecursive(d);
            Ui.error(this, err);
            return;
        }
        open(d);
    }

    private File uniqueDir(String name) {
        String clean = name.replaceAll("[\\\\/:*?\"<>|]", "_").trim();
        if (clean.isEmpty()) clean = "Projeto";
        File root = ProjectFiles.projectsRoot(this);
        File d = new File(root, clean);
        for (int n = 2; d.exists(); n++) d = new File(root, clean + " " + n);
        return d;
    }

    // ------------------------------------------------------------------ renomear e duplicar

    private void rename(final File d) {
        Ui.prompt(this, "Novo nome", d.getName(), new Ui.Callback<String>() {
            @Override
            public void on(String name) {
                if (name.isEmpty() || name.equals(d.getName())) return;
                File to = uniqueDir(name);
                if (!d.renameTo(to)) {
                    Ui.error(ProjectListActivity.this, "Não foi possível renomear.");
                    return;
                }
                setProjectName(to, name);
                refresh();
            }
        });
    }

    private void duplicate(File d) {
        File to = uniqueDir(d.getName() + " (cópia)");
        try {
            copyDir(d, to);
        } catch (Exception e) {
            ProjectFiles.deleteRecursive(to);
            Ui.error(this, "Falha ao duplicar: " + e.getMessage());
            return;
        }
        setProjectName(to, to.getName());
        Ui.toast(this, "Cópia criada: " + to.getName());
        refresh();
    }

    /** Troca o nome guardado no project.json (é o que aparece no editor e no jogo exportado). */
    private void setProjectName(File dir, String name) {
        File pj = new File(dir, "project.json");
        try {
            JSONObject o = new JSONObject(new String(readAll(pj), "UTF-8"));
            o.put("name", name);
            try (OutputStream os = new FileOutputStream(pj)) {
                os.write(o.toString().getBytes("UTF-8"));
            }
        } catch (Exception ignored) {
            // o nome da pasta já mudou; o do arquivo fica como estava
        }
    }

    private static byte[] readAll(File f) throws java.io.IOException {
        try (InputStream in = new FileInputStream(f)) {
            java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream();
            ProjectFiles.copy(in, bo);
            return bo.toByteArray();
        }
    }

    private static void copyDir(File from, File to) throws java.io.IOException {
        if (!to.mkdirs() && !to.isDirectory()) throw new java.io.IOException("sem permissão para criar " + to);
        File[] fs = from.listFiles();
        if (fs == null) return;
        for (File f : fs) {
            File o = new File(to, f.getName());
            if (f.isDirectory()) copyDir(f, o);
            else try (InputStream in = new FileInputStream(f); OutputStream os = new FileOutputStream(o)) {
                ProjectFiles.copy(in, os);
            }
        }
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
                Ui.toast(this, "Cópia de segurança salva");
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
                Ui.error(this, "Esse .zip não é uma cópia de segurança deste app (falta o project.json).");
                return;
            }
            refresh();
        }
    }
}
