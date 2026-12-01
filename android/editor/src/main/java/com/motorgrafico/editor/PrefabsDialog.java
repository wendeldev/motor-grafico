package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Objetos compostos (prefabs): um grupo de objetos (ex.: casa com porta, luz e baú) que vira uma peça só. Colocado
 * várias vezes na fase pela ferramenta Colocar; mudar o composto aqui muda todas as cópias.
 * Crie um com o objeto selecionado: "Juntar com os objetos perto num composto".
 */
public class PrefabsDialog extends EditDialog {
    public PrefabsDialog(EditorActivity act) {
        super(act, "Objetos compostos");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "prefabs");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        return item.optString("name") + " (" + Proj.list(item, "parts").length() + " peças)";
    }

    @Override
    protected String emptyHint() {
        return "Nenhum composto ainda. Para criar: na fase, selecione um objeto (👆) e toque em \"📦 Juntar com os objetos "
                + "perto num composto\". Ou crie aqui um vazio e adicione as peças.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo composto vazio", new Runnable() {
            @Override
            public void run() {
                JSONObject pf = new JSONObject();
                Proj.put(pf, "id", Proj.nextId(project, "prefab"));
                Proj.put(pf, "name", "Composto " + (items().length() + 1));
                Proj.put(pf, "parts", new JSONArray());
                items().put(pf);
                refresh();
                select(items().length() - 1);
            }
        }));
        addDuplicateButton(into, "prefab");
    }

    @Override
    protected void buildDetail(final JSONObject item, final int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", item.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(item, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.hint(ctx, "Posição de cada peça em relação ao ponto do composto (em tiles; Y negativo = acima). "
                + "Mudanças aqui valem para todas as cópias na fase."));
        final JSONArray parts = Proj.list(item, "parts");
        final double ts = 32;
        for (int i = 0; i < parts.length(); i++) {
            final JSONObject part = parts.optJSONObject(i);
            final int pi = i;
            into.addView(Ui.header(ctx, "Peça " + (i + 1)));
            into.addView(Proj.refChoice(ctx, project, "Objeto", "type", part.optString("type"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(part, "type", v);
                }
            }));
            into.addView(Ui.stepper(ctx, "Deslocamento X", part.optDouble("dx", 0) / ts, -50, 50, 0.25, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(part, "dx", v * ts);
                }
            }));
            into.addView(Ui.stepper(ctx, "Deslocamento Y", part.optDouble("dy", 0) / ts, -50, 50, 0.25, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(part, "dy", v * ts);
                }
            }));
            into.addView(Ui.check(ctx, "Virado para a esquerda", part.optBoolean("flip"), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(part, "flip", v);
                }
            }));
            into.addView(Ui.button(ctx, "Tirar a peça " + (i + 1), new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(parts, pi);
                    select(index);
                    refreshLabels();
                }
            }));
        }
        into.addView(Ui.button(ctx, "+ Adicionar peça", new Runnable() {
            @Override
            public void run() {
                if (parts.length() >= 64) {
                    Ui.toast(ctx, "No máximo 64 peças");
                    return;
                }
                JSONArray types = Proj.list(project, "objectTypes");
                JSONObject part = new JSONObject();
                Proj.put(part, "type", types.length() > 0 ? types.optJSONObject(0).optString("id") : "");
                Proj.put(part, "dx", 0.0);
                Proj.put(part, "dy", 0.0);
                Proj.put(part, "z", 0.0);
                Proj.put(part, "flip", false);
                Proj.put(part, "vars", new JSONObject());
                parts.put(part);
                select(index);
                refreshLabels();
            }
        }));
        addDeleteButton(into, "composto (as cópias na fase somem)");
    }
}
