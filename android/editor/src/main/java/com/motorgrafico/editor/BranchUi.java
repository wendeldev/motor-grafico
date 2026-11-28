package com.motorgrafico.editor;

import android.content.Context;
import android.view.View;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * Pedaços de formulário dos diálogos com ramos: condição por variável ("só se"), mudar variáveis e "ir para"
 * um rótulo. Variáveis: nome simples = global; item:moeda = quantidade do item; quest:id = 0, 1 ou 2.
 */
final class BranchUi {
    private BranchUi() {}

    static final List<String> OPS = Arrays.asList(">=", "==", "!=", "<", "<=", ">");
    static final List<String> OP_LABELS = Arrays.asList("≥", "=", "≠", "<", "≤", ">");

    /** Condição owner[key] = {var, op, value}; variável vazia = sempre. */
    static View condition(Context c, final JSONObject owner, final String key, String title) {
        final JSONObject cond = owner.optJSONObject(key) != null ? owner.optJSONObject(key) : new JSONObject();
        LinearLayout box = Ui.vbox(c);
        box.addView(Ui.label(c, title));
        LinearLayout row = Ui.hbox(c);
        row.addView(Ui.textField(c, "Variável (vazio = sempre)", cond.optString("var"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(cond, "var", v.trim());
                if (v.trim().isEmpty()) owner.remove(key);
                else Proj.put(owner, key, cond);
            }
        }), Ui.weight(1));
        box.addView(row);
        LinearLayout row2 = Ui.hbox(c);
        row2.addView(Ui.choice(c, "", OPS, OP_LABELS, cond.optString("op", ">="), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(cond, "op", v);
            }
        }), Ui.weight(1));
        row2.addView(Ui.stepper(c, "Valor", cond.optDouble("value", 1), -1e6, 1e6, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(cond, "value", v);
            }
        }), Ui.weight(1));
        box.addView(row2);
        return box;
    }

    /** owner.set = [{var, op: set|add, value}] (só uma mudança editável aqui, a mais comum). */
    static View sets(Context c, final JSONObject owner, String title) {
        JSONArray a = owner.optJSONArray("set");
        final JSONObject s = a != null && a.length() > 0 ? a.optJSONObject(0) : new JSONObject();
        LinearLayout box = Ui.vbox(c);
        box.addView(Ui.label(c, title));
        box.addView(Ui.textField(c, "Variável (vazio = nenhuma)", s.optString("var"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "var", v.trim());
                if (v.trim().isEmpty()) { owner.remove("set"); return; }
                JSONArray arr = new JSONArray();
                arr.put(s);
                Proj.put(owner, "set", arr);
            }
        }));
        LinearLayout row = Ui.hbox(c);
        row.addView(Ui.choice(c, "", Arrays.asList("set", "add"), Arrays.asList("Definir", "Somar"), s.optString("op", "set"),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(s, "op", v);
                    }
                }), Ui.weight(1));
        row.addView(Ui.stepper(c, "Valor", s.optDouble("value", 1), -1e6, 1e6, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(s, "value", v);
            }
        }), Ui.weight(1));
        box.addView(row);
        return box;
    }

    /** "Ir para": seguir a ordem (""), fechar ("fim") ou o rótulo de uma fala. */
    static View gotoChoice(Context c, final JSONObject owner, JSONArray lines, String title) {
        List<String> vals = new ArrayList<>(), labels = new ArrayList<>();
        vals.add(""); labels.add("Seguir para a próxima fala");
        vals.add("fim"); labels.add("Fechar o diálogo");
        for (int i = 0; i < lines.length(); i++) {
            String id = lines.optJSONObject(i).optString("id");
            if (id.isEmpty()) continue;
            vals.add(id);
            labels.add("Fala " + (i + 1) + " (" + id + ")");
        }
        String cur = owner.optBoolean("end") ? "fim" : owner.optString("goto");
        return Ui.choice(c, title, vals, labels, vals.contains(cur) ? cur : "", new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                owner.remove("end");
                if (v.isEmpty()) owner.remove("goto");
                else Proj.put(owner, "goto", v);
            }
        });
    }
}
