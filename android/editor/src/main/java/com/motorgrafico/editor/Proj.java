package com.motorgrafico.editor;

import android.content.Context;
import android.view.View;
import android.view.ViewGroup;

import com.motorgrafico.runtime.NativeBridge;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * Acesso ao JSON do projeto e ao catálogo (comportamentos, gatilhos, condições, ações)
 * definido no C++. Os formulários são gerados a partir do catálogo, então um recurso novo
 * implementado no runtime aparece no editor sem mudar a interface.
 */
public final class Proj {
    private Proj() {}

    private static JSONObject catalog;

    public static JSONObject catalog() {
        if (catalog == null) {
            try {
                catalog = new JSONObject(NativeBridge.catalog());
            } catch (JSONException e) {
                catalog = new JSONObject();
            }
        }
        return catalog;
    }

    public static JSONArray list(JSONObject o, String key) {
        JSONArray a = o.optJSONArray(key);
        if (a == null) {
            a = new JSONArray();
            put(o, key, a);
        }
        return a;
    }

    public static JSONObject obj(JSONObject o, String key) {
        JSONObject a = o.optJSONObject(key);
        if (a == null) {
            a = new JSONObject();
            put(o, key, a);
        }
        return a;
    }

    public static void put(JSONObject o, String key, Object value) {
        try {
            o.put(key, value);
        } catch (JSONException e) {
            throw new RuntimeException(e);
        }
    }

    public static void put(JSONArray a, int index, Object value) {
        try {
            a.put(index, value);
        } catch (JSONException e) {
            throw new RuntimeException(e);
        }
    }

    public static String nextId(JSONObject project, String prefix) {
        int n = project.optInt("nextId", 1);
        put(project, "nextId", n + 1);
        return prefix + "_" + n;
    }

    public static JSONObject findById(JSONArray list, String id) {
        if (list == null || id == null) return null;
        for (int i = 0; i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i);
            if (o != null && id.equals(o.optString("id"))) return o;
        }
        return null;
    }

    public static int indexById(JSONArray list, String id) {
        for (int i = 0; list != null && i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i);
            if (o != null && id.equals(o.optString("id"))) return i;
        }
        return -1;
    }

    public static String nameOf(JSONObject project, String listKey, String id) {
        JSONObject o = findById(project.optJSONArray(listKey), id);
        return o == null ? (id == null || id.isEmpty() ? "(nenhum)" : id) : o.optString("name", id);
    }

    /** Remove o elemento i de um JSONArray (JSONArray.remove só existe a partir da API 19). */
    public static void removeAt(JSONArray a, int i) {
        a.remove(i);
    }

    /** Insere na posição i deslocando os seguintes. */
    public static void insertAt(JSONArray a, int i, Object value) {
        try {
            for (int k = a.length(); k > i; k--) a.put(k, a.get(k - 1));
            a.put(i, value);
        } catch (JSONException e) {
            throw new RuntimeException(e);
        }
    }

    public static void move(JSONArray a, int from, int to) {
        if (from < 0 || to < 0 || from >= a.length() || to >= a.length()) return;
        try {
            Object x = a.get(from);
            a.put(from, a.get(to));
            a.put(to, x);
        } catch (JSONException e) {
            throw new RuntimeException(e);
        }
    }

    public static JSONObject copy(JSONObject o) {
        try {
            return new JSONObject(o.toString());
        } catch (JSONException e) {
            throw new RuntimeException(e);
        }
    }

    // ------------------------------------------------------------------ catálogo

    public static JSONObject catalogEntry(String group, String type) {
        return findByKey(catalog().optJSONArray(group), "type", type);
    }

    private static JSONObject findByKey(JSONArray list, String key, String value) {
        for (int i = 0; list != null && i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i);
            if (o != null && value.equals(o.optString(key))) return o;
        }
        return null;
    }

    public static boolean isReady(JSONObject entry) {
        return entry != null && "pronto".equals(entry.optString("status"));
    }

    /** Cria um bloco (comportamento/gatilho/condição/ação) com os valores padrão do catálogo. */
    public static JSONObject newBlock(String group, String type) {
        JSONObject b = new JSONObject();
        put(b, "type", type);
        applyDefaults(group, b);
        return b;
    }

    public static void applyDefaults(String group, JSONObject block) {
        JSONObject e = catalogEntry(group, block.optString("type"));
        if (e == null) return;
        JSONArray ps = e.optJSONArray("params");
        for (int i = 0; ps != null && i < ps.length(); i++) {
            JSONObject p = ps.optJSONObject(i);
            String n = p.optString("name");
            if (!block.has(n)) put(block, n, p.opt("default"));
        }
    }

    public static String label(String group, String type) {
        JSONObject e = catalogEntry(group, type);
        return e == null ? type : e.optString("label", type);
    }

    /** Escolher um item do catálogo; itens "planejado" aparecem como "(em breve)" e não podem ser escolhidos. */
    public static void pickFromCatalog(Context c, String title, String group, final Ui.Callback<String> onPick) {
        JSONArray list = catalog().optJSONArray(group);
        final List<String> types = new ArrayList<>();
        List<String> labels = new ArrayList<>();
        int n = list == null ? 0 : list.length();
        boolean[] enabled = new boolean[n];
        for (int i = 0; i < n; i++) {
            JSONObject e = list.optJSONObject(i);
            types.add(e.optString("type"));
            boolean ready = isReady(e);
            enabled[i] = ready;
            labels.add(e.optString("label") + (ready ? "" : "  (em breve)"));
        }
        Ui.pick(c, title, labels, enabled, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                onPick.on(types.get(i));
            }
        });
    }

    // ------------------------------------------------------------------ referências

    /** Opções para parâmetros de referência: tipo de objeto, fase, som, item, missão, botão. */
    public static void refOptions(JSONObject project, String kind, List<String> values, List<String> labels) {
        values.add("");
        labels.add("(nenhum)");
        String key = null;
        switch (kind) {
            case "type": key = "objectTypes"; break;
            case "scene": key = "scenes"; break;
            case "sound": key = "sounds"; break;
            case "item": key = "items"; break;
            case "quest": key = "quests"; break;
            case "sheet": key = "sheets"; break;
            case "anim": key = "animations"; break;
            case "dialog": key = "dialogs"; break;
            case "model": key = "models"; break;
            case "path": key = "paths"; break;
            case "cutscene": key = "cutscenes"; break;
            case "shader": key = "shaders"; break;
            case "uiScreen": key = "uiScreens"; break;
            case "video": key = "videos"; break;
            case "prefab": key = "prefabs"; break;
            case "timeline": key = "timelines"; break;
            case "input": {
                values.clear();
                labels.clear();
                JSONArray in = catalog().optJSONArray("inputs");
                for (int i = 0; in != null && i < in.length(); i++) {
                    values.add(in.optJSONObject(i).optString("value"));
                    labels.add(in.optJSONObject(i).optString("label"));
                }
                return;
            }
            default: return;
        }
        JSONArray l = project.optJSONArray(key);
        for (int i = 0; l != null && i < l.length(); i++) {
            JSONObject o = l.optJSONObject(i);
            values.add(o.optString("id"));
            labels.add(o.optString("name", o.optString("id")));
        }
        // Tipos: os grupos também servem (regras para "todos os inimigos").
        if (kind.equals("type")) {
            java.util.Set<String> seen = new java.util.LinkedHashSet<>();
            for (int i = 0; l != null && i < l.length(); i++) {
                JSONArray gs = l.optJSONObject(i).optJSONArray("groups");
                for (int k = 0; gs != null && k < gs.length(); k++) seen.add(gs.optString(k));
            }
            for (String g : seen) {
                values.add("grupo:" + g);
                labels.add("👥 grupo: " + g);
            }
        }
    }

    public static View refChoice(Context c, JSONObject project, String text, String kind, String current,
                                 Ui.Callback<String> onChange) {
        List<String> v = new ArrayList<>(), l = new ArrayList<>();
        refOptions(project, kind, v, l);
        if (current != null && !current.isEmpty() && !v.contains(current)) {
            v.add(current);
            l.add(current + " (não encontrado)");
        }
        return Ui.choice(c, text, v, l, current == null ? "" : current, onChange);
    }

    /**
     * Monta o formulário de parâmetros de um bloco a partir do catálogo e grava as alterações
     * direto no JSONObject.
     */
    public static void buildForm(Context c, ViewGroup into, final JSONObject project, final String group,
                                 final JSONObject block) {
        JSONObject e = catalogEntry(group, block.optString("type"));
        if (e == null) {
            into.addView(Ui.hint(c, "Tipo desconhecido: " + block.optString("type")));
            return;
        }
        buildParamsForm(c, into, project, e, block, null);
    }

    /**
     * Formulário a partir de uma entrada com "params" (catálogo de regras ou bloco do Blueprint). `onChange` (pode
     * ser null) roda depois de cada mudança.
     */
    public static void buildParamsForm(Context c, ViewGroup into, final JSONObject project, JSONObject e,
                                       final JSONObject block, final Runnable onChange) {
        if (!e.optString("help").isEmpty()) into.addView(Ui.hint(c, e.optString("help")));
        JSONArray ps = e.optJSONArray("params");
        for (int i = 0; ps != null && i < ps.length(); i++) {
            final JSONObject p = ps.optJSONObject(i);
            final String name = p.optString("name");
            String kind = p.optString("kind");
            String text = p.optString("label");
            switch (kind) {
                case "number":
                    into.addView(Ui.stepper(c, text, block.optDouble(name, p.optDouble("default")), p.optDouble("min", -1e9),
                            p.optDouble("max", 1e9), p.optDouble("step", 1), new Ui.Callback<Double>() {
                                @Override
                                public void on(Double v) {
                                    put(block, name, v);
                            if (onChange != null) onChange.run();
                                }
                            }));
                    break;
                case "bool":
                    into.addView(Ui.check(c, text, block.optBoolean(name, p.optBoolean("default")), new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            put(block, name, v);
                            if (onChange != null) onChange.run();
                        }
                    }));
                    break;
                case "text":
                    into.addView(Ui.textField(c, text, block.optString(name, p.optString("default")), new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            put(block, name, v);
                            if (onChange != null) onChange.run();
                        }
                    }));
                    break;
                case "choice": {
                    List<String> v = new ArrayList<>(), l = new ArrayList<>();
                    JSONArray opts = p.optJSONArray("options");
                    for (int k = 0; opts != null && k < opts.length(); k++) {
                        v.add(opts.optJSONObject(k).optString("value"));
                        l.add(opts.optJSONObject(k).optString("label"));
                    }
                    into.addView(Ui.choice(c, text, v, l, block.optString(name, p.optString("default")), new Ui.Callback<String>() {
                        @Override
                        public void on(String val) {
                            put(block, name, val);
                            if (onChange != null) onChange.run();
                        }
                    }));
                    break;
                }
                default:
                    into.addView(refChoice(c, project, text, kind, block.optString(name, p.optString("default")),
                            new Ui.Callback<String>() {
                                @Override
                                public void on(String val) {
                                    put(block, name, val);
                            if (onChange != null) onChange.run();
                                }
                            }));
            }
        }
    }

    /** Frase curta que descreve o bloco, ex.: "Quando A tocar em B (Herói, Moeda)". */
    public static String summary(JSONObject project, String group, JSONObject block) {
        JSONObject e = catalogEntry(group, block.optString("type"));
        if (e == null) return block.optString("type");
        StringBuilder sb = new StringBuilder(e.optString("label"));
        JSONArray ps = e.optJSONArray("params");
        List<String> parts = new ArrayList<>();
        for (int i = 0; ps != null && i < ps.length(); i++) {
            JSONObject p = ps.optJSONObject(i);
            String n = p.optString("name"), kind = p.optString("kind");
            Object v = block.opt(n);
            if (v == null) continue;
            String s;
            switch (kind) {
                case "type": s = nameOf(project, "objectTypes", block.optString(n)); break;
                case "scene": s = nameOf(project, "scenes", block.optString(n)); break;
                case "sound": s = nameOf(project, "sounds", block.optString(n)); break;
                case "item": s = nameOf(project, "items", block.optString(n)); break;
                case "quest": s = nameOf(project, "quests", block.optString(n)); break;
                case "dialog": s = nameOf(project, "dialogs", block.optString(n)); break;
                case "anim": s = nameOf(project, "animations", block.optString(n)); break;
                case "path": s = nameOf(project, "paths", block.optString(n)); break;
                case "cutscene": s = nameOf(project, "cutscenes", block.optString(n)); break;
                case "number": s = Ui.fmt(block.optDouble(n)); break;
                case "bool": s = block.optBoolean(n) ? "sim" : "não"; break;
                case "choice": {
                    s = String.valueOf(v);
                    JSONArray opts = p.optJSONArray("options");
                    for (int k = 0; opts != null && k < opts.length(); k++)
                        if (s.equals(opts.optJSONObject(k).optString("value"))) s = opts.optJSONObject(k).optString("label");
                    break;
                }
                default: s = String.valueOf(v);
            }
            parts.add(s);
        }
        if (!parts.isEmpty()) {
            sb.append(" (");
            for (int i = 0; i < parts.size(); i++) {
                if (i > 0) sb.append(", ");
                sb.append(parts.get(i));
            }
            sb.append(")");
        }
        if (block.optBoolean("negate")) sb.insert(0, "NÃO ");
        return sb.toString();
    }

    public static String nameOfInput(String value) {
        if (value.startsWith("p2:")) return "Jogador 2: " + nameOfInput(value.substring(3));
        JSONArray in = catalog().optJSONArray("inputs");
        for (int i = 0; in != null && i < in.length(); i++)
            if (value.equals(in.optJSONObject(i).optString("value"))) return in.optJSONObject(i).optString("label");
        return value;
    }

    private static JSONObject button(String label, String action, double x, double y, double r) {
        JSONObject b = new JSONObject();
        put(b, "label", label);
        put(b, "action", action);
        put(b, "x", x);
        put(b, "y", y);
        put(b, "r", r);
        return b;
    }

    /** Dois jogadores no mesmo tablet: metade esquerda para o jogador 1, direita para o 2. */
    public static JSONArray twoPlayerControls() {
        JSONArray a = new JSONArray();
        a.put(button("◀", "left", 0.06, 0.84, 0.06));
        a.put(button("▶", "right", 0.16, 0.84, 0.06));
        a.put(button("A", "jump", 0.40, 0.80, 0.065));
        a.put(button("B", "attack", 0.30, 0.88, 0.055));
        a.put(button("◀", "p2:left", 0.60, 0.84, 0.06));
        a.put(button("▶", "p2:right", 0.70, 0.84, 0.06));
        a.put(button("A", "p2:jump", 0.94, 0.80, 0.065));
        a.put(button("B", "p2:attack", 0.84, 0.88, 0.055));
        return a;
    }

    /** Mesmo padrão do C++ (defaultTouchControls). */
    public static JSONArray defaultControls() {
        JSONArray a = new JSONArray();
        a.put(button("◀", "left", 0.08, 0.82, 0.085));
        a.put(button("▶", "right", 0.22, 0.82, 0.085));
        a.put(button("A", "jump", 0.90, 0.78, 0.09));
        a.put(button("B", "attack", 0.77, 0.86, 0.075));
        return a;
    }
}
