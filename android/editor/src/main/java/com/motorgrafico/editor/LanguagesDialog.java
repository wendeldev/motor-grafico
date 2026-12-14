package com.motorgrafico.editor;

import android.app.Dialog;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.GameText;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Iterator;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Set;

/**
 * Idiomas: o jogo escolhe o idioma do celular (ou o que a pessoa escolher em Pausa → Som e idioma). Aqui você marca
 * os idiomas, coleta todos os textos do jogo (diálogos, telas, missões, itens, título, mensagens) e escreve as
 * traduções. Texto sem tradução aparece no original.
 */
public class LanguagesDialog {
    static final String[] CODES = {"pt", "en", "es", "fr", "de", "it", "ja"};

    private final EditorActivity act;
    private final JSONObject project;
    private Dialog dialog;
    private LinearLayout body;
    private int page = 0;
    private static final int PER_PAGE = 25;

    public LanguagesDialog(EditorActivity act) {
        this.act = act;
        this.project = act.projectCopy();
    }

    private JSONObject settings() {
        JSONObject s = project.optJSONObject("settings");
        if (s == null) {
            s = new JSONObject();
            Proj.put(project, "settings", s);
        }
        return s;
    }

    private JSONArray langs() {
        JSONArray l = settings().optJSONArray("languages");
        if (l == null) {
            l = new JSONArray();
            l.put("pt");
            Proj.put(settings(), "languages", l);
        }
        return l;
    }

    private JSONObject table() {
        JSONObject t = project.optJSONObject("translations");
        if (t == null) {
            t = new JSONObject();
            Proj.put(project, "translations", t);
        }
        return t;
    }

    public void show() {
        dialog = new Dialog(act, android.R.style.Theme_DeviceDefault_NoActionBar);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout root = Ui.vbox(act);
        root.setBackgroundColor(Ui.BG);
        LinearLayout top = Ui.hbox(act);
        top.setBackgroundColor(Ui.PANEL);
        int p = Ui.dp(act, 8);
        top.setPadding(p, p, p, p);
        TextView t = new TextView(act);
        t.setText("🌍 Idiomas");
        t.setTextColor(Ui.TEXT);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        top.addView(t, Ui.weight(1));
        top.addView(Ui.button(act, "Cancelar", new Runnable() {
            @Override
            public void run() {
                dialog.dismiss();
            }
        }));
        Button ok = Ui.button(act, "Concluir", new Runnable() {
            @Override
            public void run() {
                if (act.applyProject(project)) dialog.dismiss();
            }
        });
        Ui.setActive(ok, true);
        top.addView(ok);
        root.addView(top);
        ScrollView sv = new ScrollView(act);
        body = Ui.vbox(act);
        body.setPadding(Ui.dp(act, 16), p, Ui.dp(act, 16), Ui.dp(act, 120));
        sv.addView(body);
        root.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1));
        dialog.setContentView(root);
        rebuild();
        dialog.show();
        if (dialog.getWindow() != null) dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }

    private void rebuild() {
        body.removeAllViews();
        body.addView(Ui.hint(act, "O primeiro idioma marcado é o original (o que você escreveu). O jogo abre no idioma do celular, "
                + "se você tiver traduzido para ele."));
        body.addView(Ui.header(act, "Idiomas do jogo"));
        LinearLayout row = Ui.hbox(act);
        final JSONArray langs = langs();
        for (final String code : CODES) {
            boolean on = false;
            for (int i = 0; i < langs.length(); i++) if (code.equals(langs.optString(i))) on = true;
            row.addView(Ui.check(act, GameText.label(code), on, new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    JSONArray out = new JSONArray();
                    for (int i = 0; i < langs().length(); i++) if (!code.equals(langs().optString(i))) out.put(langs().optString(i));
                    if (v) out.put(code);
                    if (out.length() == 0) out.put("pt");
                    Proj.put(settings(), "languages", out);
                    Proj.put(settings(), "sourceLanguage", out.optString(0));
                    rebuild();
                }
            }));
        }
        android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(act);
        hs.addView(row);
        body.addView(hs);

        body.addView(Ui.header(act, "Textos"));
        Button collect = Ui.button(act, "🔎 Coletar todos os textos do jogo", new Runnable() {
            @Override
            public void run() {
                int n = collect();
                Ui.toast(act, n + " textos novos para traduzir");
                rebuild();
            }
        });
        Ui.setActive(collect, true);
        body.addView(collect);
        final JSONObject tab = table();
        final List<String> keys = new ArrayList<>();
        for (Iterator<String> it = tab.keys(); it.hasNext(); ) keys.add(it.next());
        if (keys.isEmpty()) {
            body.addView(Ui.hint(act, "Nenhum texto ainda. Toque em \"Coletar\" para trazer diálogos, telas, missões, itens, título "
                    + "e mensagens das regras."));
            return;
        }
        int pages = (keys.size() + PER_PAGE - 1) / PER_PAGE;
        page = Math.min(page, pages - 1);
        int done = 0;
        for (String k : keys) {
            JSONObject e = tab.optJSONObject(k);
            boolean all = true;
            for (int i = 1; i < langs.length(); i++) if (e == null || e.optString(langs.optString(i)).isEmpty()) all = false;
            if (all) done++;
        }
        body.addView(Ui.hint(act, done + " de " + keys.size() + " textos traduzidos em todos os idiomas."));
        for (int k = page * PER_PAGE; k < Math.min(keys.size(), (page + 1) * PER_PAGE); k++) {
            final String key = keys.get(k);
            JSONObject e = tab.optJSONObject(key);
            if (e == null) {
                e = new JSONObject();
                Proj.put(tab, key, e);
            }
            final JSONObject entry = e;
            TextView orig = Ui.label(act, "“" + key + "”");
            orig.setTypeface(Typeface.DEFAULT_BOLD);
            body.addView(orig);
            for (int i = 1; i < langs.length(); i++) {
                final String code = langs.optString(i);
                body.addView(Ui.textField(act, GameText.label(code), entry.optString(code), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(entry, code, v);
                    }
                }));
            }
            body.addView(Ui.divider(act));
        }
        if (pages > 1) {
            LinearLayout nav = Ui.hbox(act);
            nav.addView(Ui.button(act, "‹ Anteriores", new Runnable() {
                @Override
                public void run() {
                    page = Math.max(0, page - 1);
                    rebuild();
                }
            }), Ui.weight(1));
            nav.addView(Ui.label(act, (page + 1) + "/" + pages));
            nav.addView(Ui.button(act, "Próximos ›", new Runnable() {
                @Override
                public void run() {
                    page++;
                    rebuild();
                }
            }), Ui.weight(1));
            body.addView(nav);
        }
        if (langs.length() < 2) body.addView(Ui.hint(act, "Marque pelo menos mais um idioma acima para escrever as traduções."));
    }

    /** Junta os textos que aparecem para quem joga. Retorna quantos entraram na tabela agora. */
    private int collect() {
        Set<String> found = new LinkedHashSet<>();
        JSONObject title = settings().optJSONObject("title");
        if (title != null) {
            found.add(title.optString("title"));
            found.add(title.optString("subtitle"));
        }
        JSONArray dialogs = Proj.list(project, "dialogs");
        for (int i = 0; i < dialogs.length(); i++) {
            JSONArray lines = Proj.list(dialogs.optJSONObject(i), "lines");
            for (int k = 0; k < lines.length(); k++) {
                JSONObject l = lines.optJSONObject(k);
                found.add(l.optString("speaker"));
                found.add(l.optString("text"));
                JSONArray ch = l.optJSONArray("choices");
                for (int c = 0; ch != null && c < ch.length(); c++) {
                    Object o = ch.opt(c);
                    found.add(o instanceof JSONObject ? ((JSONObject) o).optString("text") : String.valueOf(o));
                }
            }
        }
        JSONArray screens = Proj.list(project, "uiScreens");
        for (int i = 0; i < screens.length(); i++) {
            JSONArray ws = Proj.list(screens.optJSONObject(i), "widgets");
            for (int k = 0; k < ws.length(); k++) {
                found.add(ws.optJSONObject(k).optString("text"));
                found.add(ws.optJSONObject(k).optString("requireText"));
            }
        }
        for (String list : new String[]{"quests", "items"}) {
            JSONArray l = Proj.list(project, list);
            for (int i = 0; i < l.length(); i++) {
                found.add(l.optJSONObject(i).optString("name"));
                found.add(l.optJSONObject(i).optString("description"));
            }
        }
        JSONObject hud = project.optJSONObject("hud");
        JSONArray els = hud == null ? null : hud.optJSONArray("elements");
        for (int i = 0; els != null && i < els.length(); i++) found.add(els.optJSONObject(i).optString("text"));
        // Mensagens e telas de fim das regras.
        JSONArray evs = Proj.list(project, "events");
        for (int i = 0; i < evs.length(); i++) {
            JSONArray acts = Proj.list(evs.optJSONObject(i), "actions");
            for (int k = 0; k < acts.length(); k++) {
                JSONObject a = acts.optJSONObject(k);
                for (String f : new String[]{"text", "message"}) if (a.has(f)) found.add(a.optString(f));
            }
        }
        JSONObject tab = table();
        int n = 0;
        for (String s : found) {
            if (s == null || s.trim().isEmpty() || s.matches("[\\d\\s{}:/%.,-]*") || tab.has(s)) continue;
            Proj.put(tab, s, new JSONObject());
            n++;
        }
        return n;
    }
}
