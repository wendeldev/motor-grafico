package com.motorgrafico.runtime;

import android.graphics.Typeface;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

import org.json.JSONObject;

import java.io.File;
import java.util.HashMap;
import java.util.Map;

/**
 * Fontes de texto do jogo: arquivos .ttf/.otf importados para a pasta fonts/ do projeto.
 *   settings.font      = fonte de todos os textos (HUD, diálogos, menus, telas de interface);
 *   settings.titleFont = fonte dos títulos (tela de título, nomes nos diálogos); vazio = a mesma.
 * Sem fonte escolhida (ou arquivo inválido), fica a do Android.
 */
public final class GameFonts {
    private GameFonts() {}

    private static final Map<String, Typeface> cache = new HashMap<>();

    /** Carrega (com cache) uma fonte do projeto; null se não houver ou não abrir. */
    public static Typeface load(String dir, String rel) {
        if (dir == null || rel == null || rel.isEmpty()) return null;
        File f = new File(dir, rel);
        String key = f.getAbsolutePath() + "@" + f.lastModified();
        if (cache.containsKey(key)) return cache.get(key);
        Typeface tf = null;
        try {
            if (f.isFile()) tf = Typeface.createFromFile(f);
        } catch (RuntimeException ignored) {
            // arquivo que não é fonte: usa a padrão
        }
        cache.put(key, tf);
        return tf;
    }

    public static Typeface body(JSONObject project, String dir) {
        JSONObject s = project == null ? null : project.optJSONObject("settings");
        return s == null ? null : load(dir, s.optString("font"));
    }

    public static Typeface title(JSONObject project, String dir) {
        JSONObject s = project == null ? null : project.optJSONObject("settings");
        if (s == null) return null;
        Typeface t = load(dir, s.optString("titleFont"));
        return t != null ? t : load(dir, s.optString("font"));
    }

    /**
     * Troca a fonte de todos os textos dentro de root, mantendo negrito/itálico. Views marcadas com a tag
     * "titulo" usam a fonte de título. Só mexe em quem ainda não está com a fonte certa (barato chamar sempre).
     */
    public static void apply(View root, Typeface body, Typeface title) {
        if (root == null || (body == null && title == null) || root instanceof DebugPanel) return;
        if (root instanceof TextView) {
            TextView t = (TextView) root;
            Typeface want = "titulo".equals(t.getTag()) && title != null ? title : body;
            if (want != null) {
                Typeface cur = t.getTypeface();
                int style = cur == null ? Typeface.NORMAL : cur.getStyle();
                if (applied.get(t) != want) {
                    t.setTypeface(Typeface.create(want, style));
                    applied.put(t, want);
                }
            }
        }
        if (root instanceof ViewGroup) {
            ViewGroup g = (ViewGroup) root;
            for (int i = 0; i < g.getChildCount(); i++) apply(g.getChildAt(i), body, title);
        }
    }

    /** Fonte já aplicada em cada texto (some sozinho quando a view deixa de existir). */
    private static final java.util.WeakHashMap<TextView, Typeface> applied = new java.util.WeakHashMap<>();
}
