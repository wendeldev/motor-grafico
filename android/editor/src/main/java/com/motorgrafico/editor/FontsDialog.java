package com.motorgrafico.editor;

import android.graphics.Typeface;
import android.net.Uri;
import android.util.TypedValue;
import android.widget.LinearLayout;
import android.widget.TextView;

import com.motorgrafico.runtime.GameFonts;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Fontes de texto: importar arquivos .ttf/.otf (ficam em fonts/ e vão junto no APK exportado) e escolher a fonte
 * dos textos (HUD, diálogos, menus, telas de interface) e a dos títulos.
 */
public class FontsDialog extends EditDialog {
    public FontsDialog(EditorActivity act) {
        super(act, "Fontes de texto");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "fonts");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        JSONObject s = settings();
        String file = item.optString("file");
        String use = file.equals(s.optString("font")) ? " · textos" : "";
        if (file.equals(s.optString("titleFont"))) use += " · títulos";
        return item.optString("name") + use;
    }

    @Override
    protected String emptyHint() {
        return "Nenhuma fonte importada: o jogo usa a do Android. Toque em \"+ Importar fonte\" e escolha um arquivo "
                + ".ttf ou .otf (há muitas grátis, ex.: Google Fonts).";
    }

    private JSONObject settings() {
        JSONObject s = project.optJSONObject("settings");
        if (s == null) {
            s = new JSONObject();
            Proj.put(project, "settings", s);
        }
        return s;
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Importar fonte (.ttf/.otf)", new Runnable() {
            @Override
            public void run() {
                act.pickFile("*/*", new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        String name = act.displayName(uri);
                        String low = name.toLowerCase(java.util.Locale.ROOT);
                        if (!low.endsWith(".ttf") && !low.endsWith(".otf")) {
                            Ui.error(ctx, "Escolha um arquivo de fonte .ttf ou .otf.");
                            return;
                        }
                        String rel = act.importFile(uri, "fonts");
                        if (rel == null) return;
                        if (GameFonts.load(act.projectDir(), rel) == null) {
                            new java.io.File(act.projectDir(), rel).delete();
                            Ui.error(ctx, "Esse arquivo não abriu como fonte.");
                            return;
                        }
                        JSONObject f = new JSONObject();
                        Proj.put(f, "id", Proj.nextId(project, "font"));
                        Proj.put(f, "name", name.replaceAll("\\.(ttf|otf|TTF|OTF)$", ""));
                        Proj.put(f, "file", rel);
                        items().put(f);
                        // A primeira fonte já vira a dos textos (é o que quase todo mundo quer).
                        if (settings().optString("font").isEmpty()) Proj.put(settings(), "font", rel);
                        refresh();
                        select(items().length() - 1);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "Voltar à fonte do Android", new Runnable() {
            @Override
            public void run() {
                Proj.put(settings(), "font", "");
                Proj.put(settings(), "titleFont", "");
                refresh();
                Ui.toast(ctx, "O jogo vai usar a fonte padrão");
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject item, int index, LinearLayout into) {
        final String file = item.optString("file");
        Typeface tf = GameFonts.load(act.projectDir(), file);
        into.addView(Ui.header(ctx, item.optString("name")));
        TextView big = Ui.label(ctx, "Aventura Mágica");
        big.setTextSize(TypedValue.COMPLEX_UNIT_SP, 40);
        TextView small = Ui.label(ctx, "Vida 3/5 · Moedas: 120\nOlá, viajante! Você viu o dragão? 0123456789 áéíóú ç");
        small.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        if (tf != null) {
            big.setTypeface(tf);
            small.setTypeface(tf);
        } else {
            into.addView(Ui.hint(ctx, "Não consegui abrir esta fonte (arquivo apagado ou inválido)."));
        }
        into.addView(big);
        into.addView(small);
        into.addView(Ui.check(ctx, "Usar em todos os textos (HUD, diálogos, menus, telas)",
                file.equals(settings().optString("font")), new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(settings(), "font", v ? file : "");
                        refreshLabels();
                    }
                }));
        into.addView(Ui.check(ctx, "Usar nos títulos (tela de título, nomes nos diálogos)",
                file.equals(settings().optString("titleFont")), new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(settings(), "titleFont", v ? file : "");
                        refreshLabels();
                    }
                }));
        into.addView(Ui.textField(ctx, "Nome", item.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(item, "name", v);
                refreshLabels();
            }
        }));
        addDeleteButton(into, "fonte");
        into.addView(Ui.hint(ctx, "Confira a licença da fonte antes de publicar o jogo (fontes do Google Fonts podem ser "
                + "usadas em jogos, inclusive pagos)."));
    }

    @Override
    protected boolean onFinish() {
        // Fonte em uso que foi excluída da lista: deixa de ser usada.
        JSONObject s = settings();
        for (String k : new String[]{"font", "titleFont"}) {
            String f = s.optString(k);
            if (f.isEmpty()) continue;
            boolean found = false;
            for (int i = 0; i < items().length(); i++) if (f.equals(items().optJSONObject(i).optString("file"))) found = true;
            if (!found) Proj.put(s, k, "");
        }
        return true;
    }
}
