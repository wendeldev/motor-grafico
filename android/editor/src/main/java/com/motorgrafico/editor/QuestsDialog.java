package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/** Missões: iniciadas e concluídas por ações de eventos; aparecem no HUD. */
public class QuestsDialog extends EditDialog {
    public QuestsDialog(EditorActivity act) {
        super(act, "Missões");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "quests");
    }

    @Override
    protected String itemLabel(JSONObject q, int i) {
        return q.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Use as ações 'Iniciar missão' e 'Concluir missão' e a condição 'Estado da missão' nas regras.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Nova missão", new Runnable() {
            @Override
            public void run() {
                JSONObject q = new JSONObject();
                Proj.put(q, "id", Proj.nextId(project, "q"));
                Proj.put(q, "name", "Missão " + (items().length() + 1));
                Proj.put(q, "description", "");
                items().put(q);
                select(items().length() - 1);
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject q, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", q.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(q, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.textField(ctx, "Descrição", q.optString("description"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(q, "description", v);
            }
        }));
        into.addView(Ui.hint(ctx, "Identificador: " + q.optString("id") + " (variável quest:" + q.optString("id")
                + " = 0 não iniciada, 1 em andamento, 2 concluída)"));

        // ---- Objetivos
        into.addView(Ui.header(ctx, "Objetivos (contador na tela)"));
        into.addView(Ui.hint(ctx, "Cada objetivo olha uma variável: item:moeda (quantidade do item), uma variável global "
                + "(ex.: inimigos_derrotados) ou quest:outra (2 = concluída). Quando todos chegam no alvo, a missão "
                + "se conclui sozinha (se marcado) e dá as recompensas."));
        final JSONArray obs = Proj.list(q, "objectives");
        for (int i = 0; i < obs.length(); i++) {
            final int oi = i;
            final JSONObject o = obs.optJSONObject(i);
            LinearLayout box = Ui.vbox(ctx);
            box.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 6);
            box.setPadding(p, p, p, p);
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.textField(ctx, "Texto", o.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(o, "text", v);
                }
            }), Ui.weight(1));
            h.addView(Ui.button(ctx, "✕", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(obs, oi);
                    select(selected);
                }
            }));
            box.addView(h);
            box.addView(Ui.textField(ctx, "Variável", o.optString("var"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(o, "var", v.trim());
                }
            }));
            box.addView(Ui.stepper(ctx, "Alvo", o.optDouble("target", 1), 1, 1e6, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(o, "target", v);
                }
            }));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 4);
            into.addView(box, lp);
        }
        into.addView(Ui.button(ctx, "+ Objetivo", new Runnable() {
            @Override
            public void run() {
                JSONObject o = new JSONObject();
                Proj.put(o, "text", "Moedas");
                Proj.put(o, "var", "item:moeda");
                Proj.put(o, "target", 10);
                obs.put(o);
                select(selected);
            }
        }));
        into.addView(Ui.check(ctx, "Concluir sozinha quando cumprir os objetivos", q.optBoolean("autoComplete", true),
                new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(q, "autoComplete", v);
                    }
                }));

        // ---- Recompensas
        into.addView(Ui.header(ctx, "Recompensas (ao concluir)"));
        final JSONArray rw = Proj.list(q, "rewards");
        for (int i = 0; i < rw.length(); i++) {
            final int ri = i;
            LinearLayout box = Ui.vbox(ctx);
            box.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 6);
            box.setPadding(p, p, p, p);
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.label(ctx, "● " + Proj.label("actions", rw.optJSONObject(i).optString("type"))), Ui.weight(1));
            h.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(rw, ri);
                    select(selected);
                }
            }));
            box.addView(h);
            Proj.buildForm(ctx, box, project, "actions", rw.optJSONObject(i));
            into.addView(box);
        }
        into.addView(Ui.button(ctx, "+ Recompensa…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Recompensa (ex.: adicionar item, somar variável)", "actions", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        rw.put(Proj.newBlock("actions", type));
                        select(selected);
                    }
                });
            }
        }));
        into.addView(Ui.hint(ctx, "Nas regras, \"Quando concluir missão\" também dispara."));
        addDeleteButton(into, "missão");
    }
}
