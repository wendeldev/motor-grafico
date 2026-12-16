package com.motorgrafico.runtime;

import android.content.Context;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Locale;

/**
 * Idiomas do jogo: a mesma tabela que o núcleo usa (project.translations: texto ou "@chave" → {idioma: texto}).
 * O idioma vem da escolha de quem joga (salva no aparelho) ou do idioma do celular, se o jogo tiver tradução para ele.
 */
public final class GameText {
    private GameText() {}

    /** Idiomas do jogo (settings.languages); o primeiro é o original. */
    public static JSONArray languages(JSONObject project) {
        JSONObject s = project == null ? null : project.optJSONObject("settings");
        JSONArray l = s == null ? null : s.optJSONArray("languages");
        return l == null ? new JSONArray() : l;
    }

    private static String prefKey(JSONObject project) {
        return "idioma:" + (project == null ? "" : project.optString("name"));
    }

    /** Idioma a usar: escolhido antes, senão o do aparelho (se existir no jogo), senão o original. */
    public static String current(Context ctx, JSONObject project) {
        JSONArray langs = languages(project);
        if (langs.length() == 0) return "";
        String saved = ctx.getSharedPreferences("motorgrafico", Context.MODE_PRIVATE).getString(prefKey(project), "");
        if (!saved.isEmpty()) return saved;
        String dev = Locale.getDefault().getLanguage();
        for (int i = 0; i < langs.length(); i++) if (dev.equals(langs.optString(i))) return dev;
        return langs.optString(0);
    }

    public static void choose(Context ctx, JSONObject project, String lang) {
        ctx.getSharedPreferences("motorgrafico", Context.MODE_PRIVATE).edit().putString(prefKey(project), lang).apply();
    }

    /** Mesma regra do núcleo (World::tr). */
    public static String tr(JSONObject project, String lang, String text) {
        if (text == null || text.isEmpty() || lang == null || lang.isEmpty() || project == null) return text;
        JSONObject t = project.optJSONObject("translations");
        if (t == null) return text;
        boolean byKey = text.charAt(0) == '@';
        JSONObject e = t.optJSONObject(byKey ? text.substring(1) : text);
        if (e == null) return text;
        String v = e.optString(lang, "");
        if (!v.isEmpty()) return v;
        if (byKey) {
            JSONObject s = project.optJSONObject("settings");
            return e.optString(s == null ? "pt" : s.optString("sourceLanguage", "pt"), text.substring(1));
        }
        return text;
    }

    public static String label(String code) {
        switch (code) {
            case "pt": return "Português";
            case "en": return "English";
            case "es": return "Español";
            case "fr": return "Français";
            case "de": return "Deutsch";
            case "it": return "Italiano";
            case "ja": return "日本語";
            default: return code;
        }
    }
}
