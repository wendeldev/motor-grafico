package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * Sistema visual de eventos: QUANDO (gatilho) + E SE (condições) + ENTÃO (ações).
 * Exemplo: Quando Herói tocar em Moeda → adicionar item "Moedas" → remover o outro objeto.
 */
public class EventsDialog extends EditDialog {
    public EventsDialog(EditorActivity act) {
        super(act, "Eventos (regras)");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "events");
    }

    @Override
    protected String itemLabel(JSONObject e, int i) {
        return (e.optBoolean("enabled", true) ? "" : "(desligada) ") + e.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Cada regra diz: QUANDO algo acontecer, E SE as condições forem verdadeiras, ENTÃO execute as ações.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Nova regra", new Runnable() {
            @Override
            public void run() {
                JSONObject r = new JSONObject();
                Proj.put(r, "id", Proj.nextId(project, "ev"));
                Proj.put(r, "name", "Regra " + (items().length() + 1));
                Proj.put(r, "enabled", true);
                Proj.put(r, "scene", "");
                Proj.put(r, "trigger", Proj.newBlock("triggers", "collision"));
                Proj.put(r, "conditions", new JSONArray());
                Proj.put(r, "actions", new JSONArray());
                items().put(r);
                select(items().length() - 1);
            }
        }));
    }

    private LinearLayout card() {
        LinearLayout box = Ui.vbox(ctx);
        box.setBackgroundColor(Ui.PANEL);
        int p = Ui.dp(ctx, 8);
        box.setPadding(p, p, p, p);
        return box;
    }

    private void addCard(LinearLayout into, LinearLayout box) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = Ui.dp(ctx, 6);
        into.addView(box, lp);
    }

    @Override
    protected void buildDetail(final JSONObject r, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome da regra", r.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(r, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.check(ctx, "Regra ligada", r.optBoolean("enabled", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(r, "enabled", v);
                refreshLabels();
            }
        }));
        List<String> sv = new ArrayList<>(), sl = new ArrayList<>();
        Proj.refOptions(project, "scene", sv, sl);
        sl.set(0, "Todas as fases");
        into.addView(Ui.choice(ctx, "Vale para", sv, sl, r.optString("scene"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(r, "scene", v);
            }
        }));

        // QUANDO
        into.addView(Ui.header(ctx, "QUANDO"));
        LinearLayout tb = card();
        final JSONObject trig = Proj.obj(r, "trigger");
        LinearLayout th = Ui.hbox(ctx);
        th.addView(Ui.label(ctx, Proj.label("triggers", trig.optString("type"))), Ui.weight(1));
        th.addView(Ui.button(ctx, "Trocar…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Quando…", "triggers", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        Proj.put(r, "trigger", Proj.newBlock("triggers", type));
                        select(selected);
                    }
                });
            }
        }));
        tb.addView(th);
        Proj.buildForm(ctx, tb, project, "triggers", trig);
        addCard(into, tb);

        // E SE
        into.addView(Ui.header(ctx, "E SE (todas as condições)"));
        final JSONArray conds = Proj.list(r, "conditions");
        if (conds.length() == 0) into.addView(Ui.hint(ctx, "Sem condições: as ações sempre executam."));
        for (int i = 0; i < conds.length(); i++) {
            final int ci = i;
            final JSONObject c = conds.optJSONObject(i);
            LinearLayout box = card();
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.label(ctx, Proj.label("conditions", c.optString("type"))), Ui.weight(1));
            h.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(conds, ci);
                    select(selected);
                }
            }));
            box.addView(h);
            box.addView(Ui.check(ctx, "Inverter (NÃO)", c.optBoolean("negate"), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(c, "negate", v);
                }
            }));
            Proj.buildForm(ctx, box, project, "conditions", c);
            addCard(into, box);
        }
        into.addView(Ui.button(ctx, "+ Condição…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Condição", "conditions", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        JSONObject c = Proj.newBlock("conditions", type);
                        Proj.put(c, "negate", false);
                        conds.put(c);
                        select(selected);
                    }
                });
            }
        }));

        // ENTÃO
        into.addView(Ui.header(ctx, "ENTÃO (na ordem)"));
        final JSONArray acts = Proj.list(r, "actions");
        for (int i = 0; i < acts.length(); i++) {
            final int ai = i;
            JSONObject a = acts.optJSONObject(i);
            LinearLayout box = card();
            LinearLayout h = Ui.hbox(ctx);
            h.addView(Ui.label(ctx, (i + 1) + ". " + Proj.label("actions", a.optString("type"))), Ui.weight(1));
            h.addView(Ui.button(ctx, "▲", new Runnable() {
                @Override
                public void run() {
                    Proj.move(acts, ai, ai - 1);
                    select(selected);
                }
            }));
            h.addView(Ui.button(ctx, "▼", new Runnable() {
                @Override
                public void run() {
                    Proj.move(acts, ai, ai + 1);
                    select(selected);
                }
            }));
            h.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(acts, ai);
                    select(selected);
                }
            }));
            box.addView(h);
            Proj.buildForm(ctx, box, project, "actions", a);
            addCard(into, box);
        }
        into.addView(Ui.button(ctx, "+ Ação…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Ação", "actions", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        acts.put(Proj.newBlock("actions", type));
                        select(selected);
                    }
                });
            }
        }));
        into.addView(Ui.divider(ctx));
        addDuplicateButton(into, "ev");
        addDeleteButton(into, "regra");
    }
}
