package com.motorgrafico.editor;

import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import com.motorgrafico.runtime.NativeBridge;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * Lista dos blueprints (lógica com blocos ligados) do jogo. Cada um abre no editor de blocos em tela cheia.
 * Os blueprints convivem com as Regras: os dois usam os mesmos gatilhos e ações por dentro.
 */
public class BlueprintsDialog extends EditDialog {
    public BlueprintsDialog(EditorActivity act) {
        super(act, "🧩 Blueprint (blocos ligados)");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "blueprints");
    }

    @Override
    protected String itemLabel(JSONObject b, int i) {
        return (b.optBoolean("enabled", true) ? "🧩 " : "(desligado) ") + b.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Blueprint é a lógica do jogo com blocos que você liga com o dedo: um ⚡ evento, depois o que acontece, "
                + "com contas, variáveis, \"se/senão\", repetições e objetos. Comece por um exemplo pronto.";
    }

    private JSONObject emptyBlueprint(String name) {
        JSONObject b = new JSONObject();
        Proj.put(b, "id", Proj.nextId(project, "bp"));
        Proj.put(b, "name", name);
        Proj.put(b, "scene", "");
        Proj.put(b, "enabled", true);
        JSONArray nodes = new JSONArray();
        JSONObject start = new JSONObject();
        Proj.put(start, "id", "n1");
        Proj.put(start, "type", "event:start");
        Proj.put(start, "x", 40);
        Proj.put(start, "y", 40);
        Proj.put(start, "params", new JSONObject());
        nodes.put(start);
        Proj.put(b, "nodes", nodes);
        Proj.put(b, "links", new JSONArray());
        return b;
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        Button ex = Ui.button(ctx, "✨ De um exemplo pronto…", new Runnable() {
            @Override
            public void run() {
                pickExample();
            }
        });
        Ui.setActive(ex, true);
        into.addView(ex);
        into.addView(Ui.button(ctx, "+ Blueprint vazio", new Runnable() {
            @Override
            public void run() {
                items().put(emptyBlueprint("Blueprint " + (items().length() + 1)));
                select(items().length() - 1);
            }
        }));
    }

    private void pickExample() {
        final JSONArray ex;
        try {
            ex = new JSONArray(NativeBridge.blueprintExamples());
        } catch (Exception e) {
            Ui.error(ctx, "Não deu para carregar os exemplos.");
            return;
        }
        List<String> labels = new ArrayList<>();
        for (int i = 0; i < ex.length(); i++)
            labels.add(ex.optJSONObject(i).optString("name") + " — " + ex.optJSONObject(i).optString("help"));
        Ui.pick(ctx, "Exemplos prontos", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                JSONObject b = Proj.copy(ex.optJSONObject(i).optJSONObject("blueprint"));
                Proj.put(b, "id", Proj.nextId(project, "bp"));
                items().put(b);
                select(items().length() - 1);
            }
        });
    }

    @Override
    protected void buildDetail(final JSONObject b, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", b.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(b, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.check(ctx, "Ligado", b.optBoolean("enabled", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(b, "enabled", v);
                refreshLabels();
            }
        }));
        List<String> sv = new ArrayList<>(), sl = new ArrayList<>();
        Proj.refOptions(project, "scene", sv, sl);
        sl.set(0, "Todas as fases");
        into.addView(Ui.choice(ctx, "Vale para", sv, sl, b.optString("scene"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(b, "scene", v);
            }
        }));
        Button open = Ui.button(ctx, "🧩 Abrir os blocos", new Runnable() {
            @Override
            public void run() {
                new BlueprintEditor(ctx, project, b, new Runnable() {
                    @Override
                    public void run() {
                        select(selected);
                    }
                }).show();
            }
        });
        Ui.setActive(open, true);
        into.addView(open);

        JSONArray nodes = b.optJSONArray("nodes"), links = b.optJSONArray("links");
        into.addView(Ui.hint(ctx, (nodes == null ? 0 : nodes.length()) + " blocos, " + (links == null ? 0 : links.length())
                + " ligações."));
        JSONArray problems;
        try {
            problems = new JSONArray(NativeBridge.blueprintCheck(b.toString(), items().toString()));
        } catch (Throwable e) {
            problems = new JSONArray();
        }
        if (problems.length() == 0) {
            TextView ok = Ui.label(ctx, "✔ Sem erros.");
            ok.setTextColor(0xFF8FE08F);
            into.addView(ok);
        }
        for (int i = 0; i < problems.length(); i++) {
            JSONObject e = problems.optJSONObject(i);
            boolean err = "erro".equals(e.optString("level"));
            TextView tv = Ui.label(ctx, (err ? "⛔ " : "⚠ ") + e.optString("message"));
            tv.setTextColor(err ? 0xFFFF7A7A : 0xFFE0C060);
            into.addView(tv);
        }
        into.addView(Ui.divider(ctx));
        addDuplicateButton(into, "bp");
        addDeleteButton(into, "blueprint");
    }
}
