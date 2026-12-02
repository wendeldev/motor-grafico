package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Cutscenes: uma lista de passos em ordem (esperar, diálogo, texto, câmera, mover, escurecer) e qualquer ação
 * do catálogo. Toque uma com a ação "Tocar cutscene" numa regra (ex.: Quando a fase começar).
 */
public class CutscenesDialog extends EditDialog {
    public CutscenesDialog(EditorActivity act) {
        super(act, "Cutscenes");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "cutscenes");
    }

    @Override
    protected String itemLabel(JSONObject c, int i) {
        return c.optString("name") + "  (" + Proj.list(c, "steps").length() + " passos)";
    }

    @Override
    protected String emptyHint() {
        return "Uma cutscene é uma sequência de passos que acontece sozinha: a câmera vai até um lugar, alguém fala, um "
                + "objeto anda, a tela escurece... O jogador fica sem controle até ela acabar. Depois, numa regra, use a "
                + "ação \"Tocar cutscene\".";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Nova cutscene", new Runnable() {
            @Override
            public void run() {
                JSONObject c = new JSONObject();
                Proj.put(c, "id", Proj.nextId(project, "cutscene"));
                Proj.put(c, "name", "Cutscene " + (items().length() + 1));
                Proj.put(c, "skippable", true);
                JSONArray steps = new JSONArray();
                steps.put(Proj.newBlock("steps", "csCamera"));
                steps.put(Proj.newBlock("steps", "wait"));
                JSONObject back = Proj.newBlock("steps", "csCamera");
                Proj.put(back, "target", "back");
                steps.put(back);
                Proj.put(c, "steps", steps);
                items().put(c);
                select(items().length() - 1);
            }
        }));
    }

    /** Grupo do catálogo de um passo: passos próprios de cutscene ou ações. */
    private static String groupOf(JSONObject step) {
        return Proj.catalogEntry("steps", step.optString("type")) != null ? "steps" : "actions";
    }

    @Override
    protected void buildDetail(final JSONObject c, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", c.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(c, "name", v);
            }
        }));
        into.addView(Ui.check(ctx, "Pode pular (botão \"Pular\")", c.optBoolean("skippable", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(c, "skippable", v);
            }
        }));
        into.addView(Ui.header(ctx, "Passos (na ordem)"));
        final JSONArray steps = Proj.list(c, "steps");
        if (steps.length() == 0) into.addView(Ui.hint(ctx, "Sem passos ainda."));
        for (int i = 0; i < steps.length(); i++) {
            final int si = i;
            JSONObject s = steps.optJSONObject(i);
            String group = groupOf(s);
            LinearLayout box = Ui.vbox(ctx);
            box.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 8);
            box.setPadding(p, p, p, p);
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.label(ctx, (i + 1) + ". " + Proj.label(group, s.optString("type"))), Ui.weight(1));
            h.addView(Ui.button(ctx, "▲", new Runnable() {
                @Override
                public void run() {
                    Proj.move(steps, si, si - 1);
                    select(selected);
                }
            }));
            h.addView(Ui.button(ctx, "▼", new Runnable() {
                @Override
                public void run() {
                    Proj.move(steps, si, si + 1);
                    select(selected);
                }
            }));
            h.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(steps, si);
                    select(selected);
                }
            }));
            box.addView(h);
            Proj.buildForm(ctx, box, project, group, s);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 6);
            into.addView(box, lp);
        }
        LinearLayout add = Ui.hbox(ctx);
        add.addView(Ui.button(ctx, "+ Passo…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Passo da cutscene", "steps", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        steps.put(Proj.newBlock("steps", type));
                        select(selected);
                    }
                });
            }
        }));
        add.addView(Ui.button(ctx, "+ Ação…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Ação (som, criar objeto, animação, variável...)", "actions", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        steps.put(Proj.newBlock("actions", type));
                        select(selected);
                    }
                });
            }
        }));
        into.addView(add);
        into.addView(Ui.hint(ctx, "Para tocar: em Regras, use a ação \"Tocar cutscene\" (ex.: Quando a fase começar, ou "
                + "Quando o jogador entrar numa área)."));
        into.addView(Ui.divider(ctx));
        addDuplicateButton(into, "cutscene");
        addDeleteButton(into, "cutscene");
    }
}
