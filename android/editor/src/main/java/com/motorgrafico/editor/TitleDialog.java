package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import org.json.JSONObject;

import java.util.Arrays;

/**
 * Tela de título do jogo exportado (project.settings.title): nome, subtítulo e cor de fundo,
 * com os botões "Jogar" e "Continuar" (quando há progresso salvo). A tela de fim é mostrada
 * pela ação "Mostrar tela de fim" nas regras.
 */
public class TitleDialog {
    public static void show(final EditorActivity act) {
        final JSONObject project = act.projectCopy();
        final JSONObject t = Proj.obj(Proj.obj(project, "settings"), "title");
        if (!t.has("title")) Proj.put(t, "title", project.optString("name"));
        LinearLayout box = Ui.vbox(act);
        int p = Ui.dp(act, 16);
        box.setPadding(p, p, p, p);
        box.addView(Ui.check(act, "Mostrar tela de título ao abrir o jogo exportado", t.optBoolean("enabled", false),
                new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(t, "enabled", v);
                    }
                }));
        box.addView(Ui.textField(act, "Título", t.optString("title"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(t, "title", v);
            }
        }));
        box.addView(Ui.textField(act, "Subtítulo", t.optString("subtitle"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(t, "subtitle", v);
            }
        }));
        box.addView(Ui.choice(act, "Cor de fundo", Arrays.asList("#1e3a5f", "#2b2350", "#000000", "#3a6b35", "#7a2e2e"),
                Arrays.asList("Azul escuro", "Roxo", "Preto", "Verde", "Vermelho"), t.optString("bgColor", "#1e3a5f"),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(t, "bgColor", v);
                    }
                }));
        box.addView(Ui.hint(act, "\"Continuar\" aparece quando o jogador já salvou (ação \"Salvar progresso\"). "
                + "No editor, o botão Jogar começa direto na fase aberta, sem a tela de título."));
        // Transição entre fases (padrão do jogo; cada ação "Ir para a fase" pode escolher outra).
        final JSONObject tr = Proj.obj(Proj.obj(project, "settings"), "transition");
        box.addView(Ui.divider(act));
        box.addView(Ui.header(act, "Transição entre fases"));
        box.addView(Ui.choice(act, "Tipo", Arrays.asList("none", "fade", "wipe", "circle"),
                Arrays.asList("Nenhuma (corte seco)", "Escurecer", "Cortina", "Círculo no jogador"),
                tr.optString("type", "none"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(tr, "type", v);
                    }
                }));
        box.addView(Ui.stepper(act, "Duração (s)", tr.optDouble("seconds", 0.8), 0.1, 4, 0.1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(tr, "seconds", v);
            }
        }));
        box.addView(Ui.choice(act, "Cor", Arrays.asList("#000000", "#ffffff", "#1e3a5f", "#7a2e2e"),
                Arrays.asList("Preto", "Branco", "Azul escuro", "Vermelho"), tr.optString("color", "#000000"),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(tr, "color", v);
                    }
                }));
        box.addView(Ui.hint(act, "Vale ao trocar de fase e ao reiniciar (ex.: quando o herói cai). Cada ação "
                + "\"Ir para a fase\" ou \"Reiniciar a fase\" pode usar outra transição."));
        ScrollView sv = new ScrollView(act);
        sv.addView(box);
        new AlertDialog.Builder(act)
                .setTitle("Tela de título e transições")
                .setView(sv)
                .setPositiveButton("Concluir", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        act.applyProject(project);
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }
}
