package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Máquina de estados do inimigo (comportamento "Inimigo", modo "Máquina de estados"): diagrama com os estados e
 * as setas, e embaixo o estado escolhido: o que ele faz, a velocidade, ações ao entrar e as setas para outros.
 */
public class StateMachineDialog {
    static final List<String> ACTS = Arrays.asList("idle", "patrol", "chase", "flee", "wander", "home", "followPath");
    static final List<String> ACT_LABELS = Arrays.asList("Ficar parado", "Patrulhar (vai e volta)", "Perseguir o alvo",
            "Fugir do alvo", "Vagar (direções ao acaso)", "Voltar para casa (onde começou)", "Seguir o caminho");
    static final List<String> CONDS = Arrays.asList("sees", "notSees", "near", "far", "time", "hpBelow", "hurt",
            "noTarget", "atHome", "chance", "var");
    static final List<String> COND_LABELS = Arrays.asList("Vê o alvo (até N tiles; paredes tapam)",
            "Não vê o alvo (ou mais longe que N tiles)", "Alvo perto (até N tiles)", "Alvo longe (mais de N tiles)",
            "Tempo no estado (N segundos)", "Vida até N%", "Levou dano", "Sem alvo", "Chegou em casa",
            "Sorte (N% por segundo)", "Variável do objeto ≥ N");

    static String actLabel(String act) {
        int i = ACTS.indexOf(act);
        return i >= 0 ? ACT_LABELS.get(i).replaceAll(" \\(.*\\)", "") : act;
    }

    private final Context ctx;
    private final JSONObject project;
    private final JSONArray states;
    private int selected = 0;
    private final LinearLayout box;
    private final StateGraphView graph;

    private StateMachineDialog(Context ctx, JSONObject project, JSONArray states) {
        this.ctx = ctx;
        this.project = project;
        this.states = states;
        box = Ui.vbox(ctx);
        graph = new StateGraphView(ctx);
    }

    /** Edita uma cópia de behavior.states; ao concluir grava no comportamento e chama onDone. */
    public static void show(Context ctx, JSONObject project, final JSONObject behavior, final Runnable onDone) {
        JSONArray copy;
        try {
            copy = new JSONArray(Proj.list(behavior, "states").toString());
        } catch (JSONException e) {
            copy = new JSONArray();
        }
        if (copy.length() == 0) copy = starter();
        final StateMachineDialog d = new StateMachineDialog(ctx, project, copy);
        LinearLayout root = Ui.vbox(ctx);
        int p = Ui.dp(ctx, 12);
        root.setPadding(p, p, p, p);
        root.addView(Ui.hint(ctx, "Cada caixa é um estado (o verde é o inicial). Cada seta troca de estado quando a "
                + "condição dela acontece; vale a primeira seta da lista. Toque numa caixa para editar; arraste para mover."));
        root.addView(d.graph);
        root.addView(d.box);
        d.rebuild();
        ScrollView sv = new ScrollView(ctx);
        sv.addView(root);
        final JSONArray result = copy;
        new AlertDialog.Builder(ctx)
                .setTitle("Máquina de estados")
                .setView(sv)
                .setPositiveButton("Concluir", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface di, int w) {
                        Proj.put(behavior, "states", result);
                        Proj.put(behavior, "mode", "states");
                        if (onDone != null) onDone.run();
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    /** Ponto de partida: patrulha, persegue quando vê, volta quando perde de vista. */
    static JSONArray starter() {
        try {
            return new JSONArray("[{\"id\":\"patrulhar\",\"name\":\"Patrulhar\",\"act\":\"patrol\",\"speed\":50,\"onEnter\":[],"
                    + "\"transitions\":[{\"to\":\"perseguir\",\"when\":\"sees\",\"value\":5}]},"
                    + "{\"id\":\"perseguir\",\"name\":\"Perseguir\",\"act\":\"chase\",\"speed\":90,\"onEnter\":[],"
                    + "\"transitions\":[{\"to\":\"voltar\",\"when\":\"notSees\",\"value\":8}]},"
                    + "{\"id\":\"voltar\",\"name\":\"Voltar\",\"act\":\"home\",\"speed\":60,\"onEnter\":[],"
                    + "\"transitions\":[{\"to\":\"perseguir\",\"when\":\"sees\",\"value\":4},{\"to\":\"patrulhar\",\"when\":\"atHome\",\"value\":0}]}]");
        } catch (JSONException e) {
            return new JSONArray();
        }
    }

    private String newStateId() {
        for (int n = states.length() + 1; ; n++) {
            String id = "estado" + n;
            boolean used = false;
            for (int i = 0; i < states.length(); i++) if (states.optJSONObject(i).optString("id").equals(id)) used = true;
            if (!used) return id;
        }
    }

    private void rebuild() {
        if (selected >= states.length()) selected = states.length() - 1;
        graph.set(states, selected, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                selected = i;
                rebuild();
            }
        });
        box.removeAllViews();
        LinearLayout top = Ui.hbox(ctx);
        top.addView(Ui.button(ctx, "+ Estado", new Runnable() {
            @Override
            public void run() {
                JSONObject s = new JSONObject();
                Proj.put(s, "id", newStateId());
                Proj.put(s, "name", "Estado " + (states.length() + 1));
                Proj.put(s, "act", "idle");
                Proj.put(s, "speed", 60);
                Proj.put(s, "onEnter", new JSONArray());
                Proj.put(s, "transitions", new JSONArray());
                states.put(s);
                selected = states.length() - 1;
                rebuild();
            }
        }));
        box.addView(top);
        if (selected < 0) return;
        final JSONObject s = states.optJSONObject(selected);
        box.addView(Ui.header(ctx, "Estado: " + s.optString("name")));
        box.addView(Ui.textField(ctx, "Nome", s.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "name", v);
                graph.invalidate();
            }
        }));
        box.addView(Ui.choice(ctx, "O que faz", ACTS, ACT_LABELS, s.optString("act", "idle"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "act", v);
                graph.invalidate();
            }
        }));
        box.addView(Ui.stepper(ctx, "Velocidade", s.optDouble("speed", 60), 0, 1000, 5, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(s, "speed", v);
            }
        }));
        if ("followPath".equals(s.optString("act")))
            box.addView(Ui.hint(ctx, "Seguir o caminho usa o comportamento \"Seguir caminho\" do objeto (adicione-o)."));

        // ---- Setas
        box.addView(Ui.header(ctx, "Setas (trocar de estado quando…)"));
        final JSONArray tr = Proj.list(s, "transitions");
        List<String> ids = new ArrayList<>(), names = new ArrayList<>();
        for (int i = 0; i < states.length(); i++) {
            ids.add(states.optJSONObject(i).optString("id"));
            names.add(states.optJSONObject(i).optString("name"));
        }
        for (int k = 0; k < tr.length(); k++) {
            final int ki = k;
            final JSONObject t = tr.optJSONObject(k);
            LinearLayout b = Ui.vbox(ctx);
            b.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 8);
            b.setPadding(p, p, p, p);
            b.addView(Ui.choice(ctx, "Ir para", ids, names, t.optString("to"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(t, "to", v);
                    graph.invalidate();
                }
            }));
            b.addView(Ui.choice(ctx, "Quando", CONDS, COND_LABELS, t.optString("when", "time"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(t, "when", v);
                    rebuild();
                }
            }));
            String w = t.optString("when", "time");
            if (!w.equals("hurt") && !w.equals("noTarget")) {
                b.addView(Ui.stepper(ctx, w.equals("time") ? "Segundos" : w.equals("hpBelow") || w.equals("chance") ? "Porcentagem"
                                : w.equals("var") ? "Valor" : "Tiles", t.optDouble("value", 0), 0, 1000, w.equals("time") ? 0.5 : 1,
                        new Ui.Callback<Double>() {
                            @Override
                            public void on(Double v) {
                                Proj.put(t, "value", v);
                                graph.invalidate();
                            }
                        }));
            }
            if (w.equals("var")) b.addView(Ui.textField(ctx, "Variável", t.optString("var"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(t, "var", v);
                    graph.invalidate();
                }
            }));
            LinearLayout row = Ui.hbox(ctx);
            row.addView(Ui.button(ctx, "▲", new Runnable() {
                @Override
                public void run() {
                    Proj.move(tr, ki, ki - 1);
                    rebuild();
                }
            }));
            row.addView(Ui.button(ctx, "Remover seta", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(tr, ki);
                    rebuild();
                }
            }));
            b.addView(row);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 6);
            box.addView(b, lp);
        }
        box.addView(Ui.button(ctx, "+ Seta", new Runnable() {
            @Override
            public void run() {
                JSONObject t = new JSONObject();
                String to = states.length() > 1 ? states.optJSONObject(selected == 0 ? 1 : 0).optString("id") : s.optString("id");
                Proj.put(t, "to", to);
                Proj.put(t, "when", "sees");
                Proj.put(t, "value", 5);
                tr.put(t);
                rebuild();
            }
        }));

        // ---- Ações ao entrar
        box.addView(Ui.header(ctx, "Ao entrar no estado"));
        final JSONArray acts = Proj.list(s, "onEnter");
        for (int k = 0; k < acts.length(); k++) {
            final int ki = k;
            LinearLayout b = Ui.vbox(ctx);
            b.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 8);
            b.setPadding(p, p, p, p);
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.label(ctx, "● " + Proj.label("actions", acts.optJSONObject(k).optString("type"))), Ui.weight(1));
            h.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(acts, ki);
                    rebuild();
                }
            }));
            b.addView(h);
            Proj.buildForm(ctx, b, project, "actions", acts.optJSONObject(k));
            box.addView(b);
        }
        box.addView(Ui.button(ctx, "+ Ação ao entrar…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Ação ao entrar no estado", "actions", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        acts.put(Proj.newBlock("actions", type));
                        rebuild();
                    }
                });
            }
        }));
        box.addView(Ui.hint(ctx, "Dica: \"Trocar animação\", \"Tocar som\" ou \"Emitir partículas\" mostram que o inimigo "
                + "mudou de ideia. Nas Regras, \"Quando o inimigo entrar no estado\" também funciona."));

        // ---- Estado
        box.addView(Ui.divider(ctx));
        LinearLayout bottom = Ui.hbox(ctx);
        if (selected > 0) bottom.addView(Ui.button(ctx, "Tornar inicial", new Runnable() {
            @Override
            public void run() {
                Proj.move(states, selected, 0);
                selected = 0;
                rebuild();
            }
        }));
        if (states.length() > 1) bottom.addView(Ui.button(ctx, "Apagar estado", new Runnable() {
            @Override
            public void run() {
                String id = s.optString("id");
                Proj.removeAt(states, selected);
                // Setas que apontavam para ele somem junto.
                for (int i = 0; i < states.length(); i++) {
                    JSONArray t2 = Proj.list(states.optJSONObject(i), "transitions");
                    for (int k = t2.length() - 1; k >= 0; k--) if (t2.optJSONObject(k).optString("to").equals(id)) Proj.removeAt(t2, k);
                }
                selected = Math.max(0, selected - 1);
                rebuild();
            }
        }));
        box.addView(bottom);
    }
}
