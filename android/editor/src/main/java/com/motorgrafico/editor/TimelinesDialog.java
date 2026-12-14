package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Arrays;
import java.util.List;

/**
 * Linhas do tempo (como o AnimationPlayer da Godot): animam o objeto por quadros-chave — mover, girar, crescer,
 * sumir, subir (3D), zoom da câmera — e disparam ações em momentos marcados (som, partículas, sinal...).
 * Tocadas pela regra "Tocar linha do tempo". Posições são em tiles a partir de onde o objeto estava.
 */
public class TimelinesDialog extends EditDialog {
    static final List<String> PROPS = Arrays.asList("x", "y", "rot", "scale", "alpha", "z", "zoom");
    static final List<String> PROP_LABELS = Arrays.asList("Mover para o lado (tiles)", "Mover para cima/baixo (tiles; − = cima)",
            "Girar (graus)", "Tamanho (1 = normal)", "Transparência (1 = visível, 0 = some)", "Altura (tiles, 3D)", "Zoom da câmera");
    static final List<String> EASES = Arrays.asList("linear", "in", "out", "inOut", "back", "bounce", "elastic");
    static final List<String> EASE_LABELS = Arrays.asList("Constante", "Acelera", "Freia", "Suave", "Passa e volta", "Quica", "Mola");

    public TimelinesDialog(EditorActivity act) {
        super(act, "Linhas do tempo");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "timelines");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        return item.optString("name") + String.format(java.util.Locale.US, " (%.1fs%s)", item.optDouble("length", 1),
                item.optBoolean("loop") ? ", repete" : "");
    }

    @Override
    protected String emptyHint() {
        return "Animações feitas de quadros-chave: porta que abre, plataforma que sobe, moeda que pula e some, "
                + "câmera que aproxima numa cena. Comece por um modelo.";
    }

    private static JSONObject key(double t, double v, String ease) {
        JSONObject k = new JSONObject();
        Proj.put(k, "t", t);
        Proj.put(k, "v", v);
        Proj.put(k, "ease", ease);
        return k;
    }

    private static JSONObject track(String prop, JSONObject... keys) {
        JSONObject tr = new JSONObject();
        Proj.put(tr, "prop", prop);
        JSONArray ks = new JSONArray();
        for (JSONObject k : keys) ks.put(k);
        Proj.put(tr, "keys", ks);
        return tr;
    }

    private JSONObject template(int which) {
        JSONObject tl = new JSONObject();
        Proj.put(tl, "id", Proj.nextId(project, "tl"));
        JSONArray tracks = new JSONArray();
        switch (which) {
            case 0:
                Proj.put(tl, "name", "Pular e sumir (moeda)");
                Proj.put(tl, "length", 0.6);
                tracks.put(track("y", key(0, 0, "linear"), key(0.6, -1.5, "out")));
                tracks.put(track("alpha", key(0.2, 1, "linear"), key(0.6, 0, "linear")));
                tracks.put(track("scale", key(0, 1, "linear"), key(0.6, 1.6, "out")));
                break;
            case 1:
                Proj.put(tl, "name", "Porta subindo");
                Proj.put(tl, "length", 1.2);
                tracks.put(track("y", key(0, 0, "linear"), key(1.2, -2, "inOut")));
                break;
            case 2:
                Proj.put(tl, "name", "Flutuar (repete)");
                Proj.put(tl, "length", 2);
                Proj.put(tl, "loop", true);
                tracks.put(track("y", key(0, 0, "linear"), key(1, -0.3, "inOut"), key(2, 0, "inOut")));
                break;
            case 3:
                Proj.put(tl, "name", "Girar e crescer");
                Proj.put(tl, "length", 0.8);
                tracks.put(track("rot", key(0, 0, "linear"), key(0.8, 360, "out")));
                tracks.put(track("scale", key(0, 1, "linear"), key(0.4, 1.5, "out"), key(0.8, 1, "bounce")));
                break;
            default:
                Proj.put(tl, "name", "Câmera aproxima");
                Proj.put(tl, "length", 1.5);
                tracks.put(track("zoom", key(0, 1, "linear"), key(1.5, 2, "inOut")));
                break;
        }
        Proj.put(tl, "tracks", tracks);
        Proj.put(tl, "events", new JSONArray());
        return tl;
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ A partir de um modelo", new Runnable() {
            @Override
            public void run() {
                Ui.pick(ctx, "Modelo", Arrays.asList("🪙 Pular e sumir (moeda)", "🚪 Porta subindo", "🎈 Flutuar (repete)",
                        "🌀 Girar e crescer", "🎥 Câmera aproxima"), null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer i) {
                        items().put(template(i));
                        refresh();
                        select(items().length() - 1);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "+ Vazia", new Runnable() {
            @Override
            public void run() {
                JSONObject tl = new JSONObject();
                Proj.put(tl, "id", Proj.nextId(project, "tl"));
                Proj.put(tl, "name", "Linha do tempo " + (items().length() + 1));
                Proj.put(tl, "length", 1.0);
                Proj.put(tl, "tracks", new JSONArray());
                Proj.put(tl, "events", new JSONArray());
                items().put(tl);
                refresh();
                select(items().length() - 1);
            }
        }));
        addDuplicateButton(into, "tl");
    }

    @Override
    protected void buildDetail(final JSONObject tl, final int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", tl.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(tl, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.stepper(ctx, "Duração (s)", tl.optDouble("length", 1), 0.05, 120, 0.1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(tl, "length", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.check(ctx, "Repetir sem parar", tl.optBoolean("loop"), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(tl, "loop", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.hint(ctx, "Para tocar: regra com a ação \"Tocar linha do tempo\" (no próprio objeto, no outro ou no jogador)."));

        final JSONArray tracks = Proj.list(tl, "tracks");
        for (int i = 0; i < tracks.length(); i++) {
            final JSONObject tr = tracks.optJSONObject(i);
            final int ti = i;
            LinearLayout head = Ui.hbox(ctx);
            int pi = PROPS.indexOf(tr.optString("prop"));
            head.addView(Ui.header(ctx, "🎚 " + (pi >= 0 ? PROP_LABELS.get(pi) : tr.optString("prop"))), Ui.weight(1));
            head.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(tracks, ti);
                    select(index);
                }
            }));
            into.addView(head);
            final JSONArray keys = Proj.list(tr, "keys");
            for (int k = 0; k < keys.length(); k++) {
                final JSONObject kf = keys.optJSONObject(k);
                final int ki = k;
                LinearLayout row = Ui.hbox(ctx);
                row.addView(Ui.stepper(ctx, "tempo", kf.optDouble("t"), 0, 120, 0.1, new Ui.Callback<Double>() {
                    @Override
                    public void on(Double v) {
                        Proj.put(kf, "t", v);
                    }
                }), Ui.weight(1));
                row.addView(Ui.stepper(ctx, "valor", kf.optDouble("v"), -10000, 10000,
                        tr.optString("prop").equals("rot") ? 15 : 0.1, new Ui.Callback<Double>() {
                            @Override
                            public void on(Double v) {
                                Proj.put(kf, "v", v);
                            }
                        }), Ui.weight(1));
                into.addView(row);
                LinearLayout row2 = Ui.hbox(ctx);
                row2.addView(Ui.choice(ctx, "chegada", EASES, EASE_LABELS, kf.optString("ease", "inOut"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(kf, "ease", v);
                    }
                }), Ui.weight(1));
                row2.addView(Ui.button(ctx, "✕", new Runnable() {
                    @Override
                    public void run() {
                        Proj.removeAt(keys, ki);
                        select(index);
                    }
                }));
                into.addView(row2);
            }
            into.addView(Ui.button(ctx, "+ Quadro-chave", new Runnable() {
                @Override
                public void run() {
                    double last = keys.length() > 0 ? keys.optJSONObject(keys.length() - 1).optDouble("t") : -0.5;
                    double lastV = keys.length() > 0 ? keys.optJSONObject(keys.length() - 1).optDouble("v") : 0;
                    keys.put(key(Math.min(tl.optDouble("length", 1), last + 0.5), lastV, "inOut"));
                    select(index);
                }
            }));
        }
        into.addView(Ui.button(ctx, "+ Trilha (o que animar)…", new Runnable() {
            @Override
            public void run() {
                Ui.pick(ctx, "Animar", PROP_LABELS, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer i) {
                        String prop = PROPS.get(i);
                        double neutral = prop.equals("scale") || prop.equals("alpha") || prop.equals("zoom") ? 1 : 0;
                        tracks.put(track(prop, key(0, neutral, "linear"), key(tl.optDouble("length", 1), neutral, "inOut")));
                        select(index);
                    }
                });
            }
        }));

        into.addView(Ui.header(ctx, "⚡ Eventos (ações num momento)"));
        final JSONArray evs = Proj.list(tl, "events");
        for (int i = 0; i < evs.length(); i++) {
            final JSONObject ev = evs.optJSONObject(i);
            final int ei = i;
            LinearLayout row = Ui.hbox(ctx);
            row.addView(Ui.stepper(ctx, "Aos (s)", ev.optDouble("t"), 0, 120, 0.1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(ev, "t", v);
                }
            }), Ui.weight(1));
            row.addView(Ui.button(ctx, "✕", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(evs, ei);
                    select(index);
                }
            }));
            into.addView(row);
            final JSONArray acts = Proj.list(ev, "actions");
            for (int k = 0; k < acts.length(); k++) {
                into.addView(Ui.label(ctx, "  " + (k + 1) + ". " + Proj.label("actions", acts.optJSONObject(k).optString("type"))));
                Proj.buildForm(ctx, into, project, "actions", acts.optJSONObject(k));
            }
            into.addView(Ui.button(ctx, "+ Ação neste momento…", new Runnable() {
                @Override
                public void run() {
                    Proj.pickFromCatalog(ctx, "Ação", "actions", new Ui.Callback<String>() {
                        @Override
                        public void on(String type) {
                            acts.put(Proj.newBlock("actions", type));
                            select(index);
                        }
                    });
                }
            }));
        }
        into.addView(Ui.button(ctx, "+ Evento", new Runnable() {
            @Override
            public void run() {
                JSONObject ev = new JSONObject();
                Proj.put(ev, "t", 0.0);
                Proj.put(ev, "actions", new JSONArray());
                evs.put(ev);
                select(index);
            }
        }));
        addDeleteButton(into, "linha do tempo");
    }

    @Override
    protected boolean onFinish() {
        // Eventos em ordem de tempo (a engine dispara na ordem).
        for (int i = 0; i < items().length(); i++) {
            JSONArray evs = Proj.list(items().optJSONObject(i), "events");
            java.util.List<JSONObject> l = new java.util.ArrayList<>();
            for (int k = 0; k < evs.length(); k++) l.add(evs.optJSONObject(k));
            java.util.Collections.sort(l, new java.util.Comparator<JSONObject>() {
                @Override
                public int compare(JSONObject a, JSONObject b) {
                    return Double.compare(a.optDouble("t"), b.optDouble("t"));
                }
            });
            JSONArray sorted = new JSONArray();
            for (JSONObject o : l) sorted.put(o);
            Proj.put(items().optJSONObject(i), "events", sorted);
            JSONArray trs = Proj.list(items().optJSONObject(i), "tracks");
            for (int k = 0; k < trs.length(); k++) {
                JSONArray ks = Proj.list(trs.optJSONObject(k), "keys");
                java.util.List<JSONObject> kl = new java.util.ArrayList<>();
                for (int q = 0; q < ks.length(); q++) kl.add(ks.optJSONObject(q));
                java.util.Collections.sort(kl, new java.util.Comparator<JSONObject>() {
                    @Override
                    public int compare(JSONObject a, JSONObject b) {
                        return Double.compare(a.optDouble("t"), b.optDouble("t"));
                    }
                });
                JSONArray ksorted = new JSONArray();
                for (JSONObject o : kl) ksorted.put(o);
                Proj.put(trs.optJSONObject(k), "keys", ksorted);
            }
        }
        return true;
    }
}
