package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Diálogos com NPC: falas em sequência (quem fala + texto) e, opcionalmente, escolhas no fim.
 * Use a ação "Mostrar diálogo" e o gatilho "Quando escolher no diálogo" nas regras.
 */
public class DialogsDialog extends EditDialog {
    public DialogsDialog(EditorActivity act) {
        super(act, "Diálogos");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "dialogs");
    }

    @Override
    protected String itemLabel(JSONObject d, int i) {
        return d.optString("name") + "  (" + Proj.list(d, "lines").length() + " falas)";
    }

    @Override
    protected String emptyHint() {
        return "Exemplo: regra \"Quando apertar Ação 1\" + condição \"Está tocando em Velho\" → ação \"Mostrar diálogo\". "
                + "As escolhas disparam \"Quando escolher no diálogo\" e também ficam na variável global escolha_<id>.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo diálogo", new Runnable() {
            @Override
            public void run() {
                JSONObject d = new JSONObject();
                Proj.put(d, "id", Proj.nextId(project, "dlg"));
                Proj.put(d, "name", "Diálogo " + (items().length() + 1));
                JSONArray lines = new JSONArray();
                JSONObject l = new JSONObject();
                Proj.put(l, "speaker", "NPC");
                Proj.put(l, "text", "Olá!");
                lines.put(l);
                Proj.put(d, "lines", lines);
                Proj.put(d, "choices", new JSONArray());
                items().put(d);
                select(items().length() - 1);
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject d, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", d.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(d, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.hint(ctx, "Identificador: " + d.optString("id")));
        into.addView(Ui.header(ctx, "Falas (toque para avançar no jogo)"));
        final JSONArray lines = Proj.list(d, "lines");
        for (int i = 0; i < lines.length(); i++) {
            final int li = i;
            final JSONObject l = lines.optJSONObject(i);
            LinearLayout box = Ui.vbox(ctx);
            box.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 6);
            box.setPadding(p, p, p, p);
            LinearLayout head = Ui.hbox(ctx);
            head.addView(Ui.label(ctx, (i + 1) + "."), Ui.weight(1));
            head.addView(Ui.button(ctx, "▲", new Runnable() {
                @Override
                public void run() {
                    Proj.move(lines, li, li - 1);
                    select(selected);
                }
            }));
            head.addView(Ui.button(ctx, "▼", new Runnable() {
                @Override
                public void run() {
                    Proj.move(lines, li, li + 1);
                    select(selected);
                }
            }));
            head.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(lines, li);
                    select(selected);
                }
            }));
            box.addView(head);
            box.addView(Ui.textField(ctx, "Quem fala", l.optString("speaker"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(l, "speaker", v);
                }
            }));
            box.addView(Ui.textField(ctx, "Texto", l.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(l, "text", v);
                }
            }));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 4);
            into.addView(box, lp);
        }
        into.addView(Ui.button(ctx, "+ Fala", new Runnable() {
            @Override
            public void run() {
                JSONObject l = new JSONObject();
                Proj.put(l, "speaker", lines.length() > 0 ? lines.optJSONObject(lines.length() - 1).optString("speaker") : "");
                Proj.put(l, "text", "");
                lines.put(l);
                select(selected);
            }
        }));

        into.addView(Ui.header(ctx, "Escolhas no final (opcional)"));
        into.addView(Ui.hint(ctx, "Sem escolhas, o diálogo fecha após a última fala. A escolha 1 é a primeira da lista."));
        final JSONArray choices = Proj.list(d, "choices");
        for (int i = 0; i < choices.length(); i++) {
            final int ci = i;
            LinearLayout row = Ui.hbox(ctx);
            row.addView(Ui.textField(ctx, "Escolha " + (i + 1), choices.optString(i), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    try {
                        choices.put(ci, v);
                    } catch (Exception ignored) {
                    }
                }
            }), Ui.weight(1));
            row.addView(Ui.button(ctx, "✕", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(choices, ci);
                    select(selected);
                }
            }));
            into.addView(row);
        }
        if (choices.length() < 4) {
            into.addView(Ui.button(ctx, "+ Escolha", new Runnable() {
                @Override
                public void run() {
                    choices.put(choices.length() == 0 ? "Sim" : choices.length() == 1 ? "Não" : "Opção " + (choices.length() + 1));
                    select(selected);
                }
            }));
        }
        into.addView(Ui.divider(ctx));
        addDuplicateButton(into, "dlg");
        addDeleteButton(into, "diálogo");
    }
}
