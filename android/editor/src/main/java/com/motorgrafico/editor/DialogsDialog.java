package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Diálogos com NPC: falas em sequência (quem fala + texto), escolhas no fim ou em qualquer fala (cada uma levando a
 * outra fala pelo rótulo), falas que só aparecem com uma condição e variáveis mudadas ao mostrar/escolher.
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

    private final java.util.Set<Integer> openBranches = new java.util.HashSet<>();

    private void buildBranches(LinearLayout box, final JSONObject l, final JSONArray lines) {
        box.addView(Ui.textField(ctx, "Rótulo desta fala (para pular para cá)", l.optString("id"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                if (v.trim().isEmpty()) l.remove("id"); else Proj.put(l, "id", v.trim());
            }
        }));
        box.addView(BranchUi.condition(ctx, l, "if", "Só mostrar esta fala se:"));
        box.addView(BranchUi.sets(ctx, l, "Ao mostrar, mudar a variável:"));
        final JSONArray ch = Proj.list(l, "choices");
        if (ch.length() == 0) box.addView(BranchUi.gotoChoice(ctx, l, lines, "Depois desta fala"));
        box.addView(Ui.label(ctx, "Escolhas desta fala"));
        for (int k = 0; k < ch.length(); k++) {
            final int ki = k;
            if (!(ch.opt(k) instanceof JSONObject)) {   // escolha antiga só com texto
                JSONObject o = new JSONObject();
                Proj.put(o, "text", ch.optString(k));
                Proj.put(ch, k, o);
            }
            final JSONObject c = ch.optJSONObject(k);
            LinearLayout cb = Ui.vbox(ctx);
            cb.setBackgroundColor(0xFF33363F);
            int p = Ui.dp(ctx, 6);
            cb.setPadding(p, p, p, p);
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.textField(ctx, "Escolha " + (k + 1), c.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(c, "text", v);
                }
            }), Ui.weight(1));
            h.addView(Ui.button(ctx, "✕", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(ch, ki);
                    select(selected);
                }
            }));
            cb.addView(h);
            cb.addView(BranchUi.gotoChoice(ctx, c, lines, "Ir para"));
            cb.addView(BranchUi.condition(ctx, c, "if", "Só aparece se:"));
            cb.addView(BranchUi.sets(ctx, c, "Ao escolher, mudar a variável:"));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 4);
            box.addView(cb, lp);
        }
        if (ch.length() < 6) box.addView(Ui.button(ctx, "+ Escolha nesta fala", new Runnable() {
            @Override
            public void run() {
                JSONObject c = new JSONObject();
                Proj.put(c, "text", ch.length() == 0 ? "Sim" : ch.length() == 1 ? "Não" : "Opção " + (ch.length() + 1));
                ch.put(c);
                select(selected);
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
            box.addView(Ui.textField(ctx, "Texto (use {variável}, ex.: {item:moeda})", l.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(l, "text", v);
                }
            }));
            // Ramos: rótulo, condição, variável, ir para e escolhas desta fala.
            final boolean open = openBranches.contains(li) || l.has("id") || l.has("if") || l.has("goto") || l.has("end")
                    || l.optJSONArray("choices") != null && l.optJSONArray("choices").length() > 0;
            box.addView(Ui.check(ctx, "Ramos (pular, condições, escolhas desta fala)", open, new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    if (v) openBranches.add(li); else openBranches.remove(li);
                    select(selected);
                }
            }));
            if (open) buildBranches(box, l, lines);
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

        into.addView(Ui.header(ctx, "Escolhas no final (opcional, forma simples)"));
        into.addView(Ui.hint(ctx, "Sem escolhas, o diálogo fecha após a última fala. A escolha 1 é a primeira da lista. "
                + "Para ramos (cada escolha levando a falas diferentes), use \"Ramos\" numa fala."));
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
