package com.motorgrafico.editor;

import android.widget.FrameLayout;
import android.widget.LinearLayout;

import com.motorgrafico.runtime.UiScreensView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Arrays;

/**
 * Telas de interface: menus, lojas, placares, mapas, "você venceu"... Cada tela tem peças (texto, botão, imagem,
 * painel, barra) posicionadas em % da tela; botões executam as mesmas ações das regras. Abrem com a regra
 * "Mostrar tela de interface". Textos aceitam variáveis: {moedas}, {vida}, {vidaMax}, {nivel}, {fase}, {item:chave}.
 */
public class UiScreensDialog extends EditDialog {
    private UiScreensView preview;

    public UiScreensDialog(EditorActivity act) {
        super(act, "Telas de interface");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "uiScreens");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        return item.optString("name") + (item.optBoolean("modal") ? " · pausa" : "");
    }

    @Override
    protected String emptyHint() {
        return "Nenhuma tela ainda. Comece por um modelo (Loja, Pausa, Vitória, Placar) e mude o que quiser.";
    }

    static JSONObject w(String kind, String text, double x, double y, double ww, double h) {
        JSONObject o = new JSONObject();
        Proj.put(o, "kind", kind);
        Proj.put(o, "text", text);
        Proj.put(o, "x", x);
        Proj.put(o, "y", y);
        Proj.put(o, "w", ww);
        Proj.put(o, "h", h);
        Proj.put(o, "actions", new JSONArray());
        return o;
    }

    private static JSONObject act(String type, String k1, Object v1, String k2, Object v2) {
        JSONObject a = Proj.newBlock("actions", type);
        if (k1 != null) Proj.put(a, k1, v1);
        if (k2 != null) Proj.put(a, k2, v2);
        return a;
    }

    /** Modelos prontos de tela. */
    private JSONObject template(String which, String id) {
        JSONObject s = new JSONObject();
        Proj.put(s, "id", id);
        JSONArray ws = new JSONArray();
        switch (which) {
            case "loja": {
                Proj.put(s, "name", "Loja");
                Proj.put(s, "modal", true);
                ws.put(w("panel", "", 0.2, 0.15, 0.6, 0.7));
                JSONObject t = w("text", "🛒 Loja do Ferreiro", 0.22, 0.18, 0.56, 0.1);
                Proj.put(t, "align", "center");
                Proj.put(t, "size", 1.4);
                ws.put(t);
                ws.put(w("text", "Moedas: {item:moeda}", 0.25, 0.3, 0.5, 0.08));
                JSONObject b = w("button", "Poção (5 moedas)", 0.25, 0.42, 0.5, 0.1);
                Proj.put(b, "requireVar", "item:moeda");
                Proj.put(b, "requireMin", 5);
                Proj.put(b, "requireText", "Faltam moedas! Você tem {item:moeda}.");
                b.optJSONArray("actions").put(act("removeItem", "item", "moeda", "amount", 5));
                b.optJSONArray("actions").put(act("addItem", "item", "pocao", "amount", 1));
                ws.put(b);
                JSONObject x = w("button", "Sair", 0.35, 0.7, 0.3, 0.1);
                Proj.put(x, "bgColor", "#c0404a");
                x.optJSONArray("actions").put(act("hideScreen", "screen", id, null, null));
                ws.put(x);
                break;
            }
            case "vitoria": {
                Proj.put(s, "name", "Vitória");
                Proj.put(s, "modal", true);
                Proj.put(s, "dim", 0.7);
                JSONObject t = w("text", "⭐ Você venceu! ⭐", 0.1, 0.25, 0.8, 0.15);
                Proj.put(t, "align", "center");
                Proj.put(t, "size", 2.2);
                Proj.put(t, "color", "#ffd84a");
                ws.put(t);
                JSONObject p = w("text", "Pontos: {pontos}", 0.1, 0.42, 0.8, 0.1);
                Proj.put(p, "align", "center");
                ws.put(p);
                JSONObject b = w("button", "Jogar de novo", 0.35, 0.6, 0.3, 0.12);
                b.optJSONArray("actions").put(act("hideScreen", "screen", id, null, null));
                b.optJSONArray("actions").put(act("restartScene", null, null, null, null));
                ws.put(b);
                break;
            }
            case "placar": {
                Proj.put(s, "name", "Placar");
                Proj.put(s, "modal", false);
                ws.put(w("panel", "", 0.68, 0.03, 0.3, 0.18));
                ws.put(w("text", "❤ {vida}/{vidaMax}", 0.7, 0.04, 0.26, 0.07));
                JSONObject bar = w("bar", "", 0.7, 0.115, 0.26, 0.035);
                Proj.put(bar, "var", "vida");
                ws.put(bar);
                ws.put(w("text", "🪙 {item:moeda}", 0.7, 0.15, 0.26, 0.06));
                break;
            }
            default: {   // pausa / menu
                Proj.put(s, "name", "Menu");
                Proj.put(s, "modal", true);
                JSONObject t = w("text", "Menu", 0.3, 0.15, 0.4, 0.12);
                Proj.put(t, "align", "center");
                Proj.put(t, "size", 1.8);
                ws.put(t);
                JSONObject c = w("button", "Continuar", 0.35, 0.35, 0.3, 0.11);
                c.optJSONArray("actions").put(act("hideScreen", "screen", id, null, null));
                ws.put(c);
                JSONObject sv = w("button", "Salvar", 0.35, 0.5, 0.3, 0.11);
                sv.optJSONArray("actions").put(Proj.newBlock("actions", "saveGame"));
                ws.put(sv);
                break;
            }
        }
        Proj.put(s, "widgets", ws);
        return s;
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ A partir de um modelo", new Runnable() {
            @Override
            public void run() {
                final String[] keys = {"loja", "menu", "vitoria", "placar"};
                Ui.pick(ctx, "Modelo de tela", Arrays.asList("🛒 Loja (com botão de comprar)", "⏸ Menu (continuar, salvar)",
                        "⭐ Vitória (pontos, jogar de novo)", "📊 Placar (vida e moedas, sem pausar)"), null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer i) {
                        items().put(template(keys[i], Proj.nextId(project, "ui")));
                        refresh();
                        select(items().length() - 1);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "+ Tela vazia", new Runnable() {
            @Override
            public void run() {
                JSONObject s = new JSONObject();
                Proj.put(s, "id", Proj.nextId(project, "ui"));
                Proj.put(s, "name", "Tela " + (items().length() + 1));
                Proj.put(s, "modal", true);
                Proj.put(s, "widgets", new JSONArray());
                items().put(s);
                refresh();
                select(items().length() - 1);
            }
        }));
        addDuplicateButton(into, "ui");
    }

    private void refreshPreview(JSONObject screen) {
        if (preview != null) preview.showPreview(screen);
    }

    @Override
    protected void buildDetail(final JSONObject screen, final int index, LinearLayout into) {
        // Pré-visualização na proporção da tela do aparelho.
        android.util.DisplayMetrics dm = ctx.getResources().getDisplayMetrics();
        int pw = Ui.dp(ctx, 360), ph = (int) (pw * (float) Math.min(dm.widthPixels, dm.heightPixels) / Math.max(dm.widthPixels, dm.heightPixels));
        FrameLayout frame = new FrameLayout(ctx);
        frame.setBackgroundColor(0xFF3A6EA5);
        preview = new UiScreensView(ctx);
        preview.setProject(project, act.projectDir());
        frame.addView(preview, new FrameLayout.LayoutParams(-1, -1));
        into.addView(frame, new LinearLayout.LayoutParams(pw, ph));
        refreshPreview(screen);
        into.addView(Ui.textField(ctx, "Nome", screen.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(screen, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.check(ctx, "Pausa o jogo enquanto está aberta", screen.optBoolean("modal"), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(screen, "modal", v);
                refreshLabels();
                refreshPreview(screen);
            }
        }));
        into.addView(Ui.stepper(ctx, "Escurecer o fundo (0 a 1)", screen.optDouble("dim", screen.optBoolean("modal") ? 0.5 : 0), 0, 1, 0.1,
                new Ui.Callback<Double>() {
                    @Override
                    public void on(Double v) {
                        Proj.put(screen, "dim", v);
                        refreshPreview(screen);
                    }
                }));
        buildTheme(screen, into);
        into.addView(Ui.hint(ctx, "Para abrir: regra com a ação \"Mostrar tela de interface\" (ex.: QUANDO tocar no vendedor). "
                + "Textos com variáveis: {moedas}, {vida}, {vidaMax}, {nivel}, {fase}, {item:chave}."));
        final JSONArray ws = Proj.list(screen, "widgets");
        for (int i = 0; i < ws.length(); i++) buildWidget(screen, ws, i, index, into);
        into.addView(Ui.button(ctx, "+ Peça…", new Runnable() {
            @Override
            public void run() {
                final String[] kinds = {"text", "button", "image", "panel", "bar", "group", "tabs", "input"};
                Ui.pick(ctx, "Tipo de peça", Arrays.asList("Texto", "Botão", "Imagem", "Painel (fundo)", "Barra (vida, energia)",
                        "Grupo (arruma as peças sozinho; pode rolar)", "Abas", "Campo de texto (digitar nome...)"), null,
                        new Ui.Callback<Integer>() {
                            @Override
                            public void on(Integer k) {
                                String txt = k == 1 ? "Botão" : k == 0 ? "Texto" : k == 6 ? "Itens|Mapa|Opções" : k == 7 ? "Seu nome" : "";
                                JSONObject o = w(kinds[k], txt, 0.35, 0.45, 0.3, k == 5 ? 0.5 : 0.1);
                                if (k == 4) Proj.put(o, "var", "vida");
                                if (k == 5) Proj.put(o, "layout", "vertical");
                                if (k == 7) Proj.put(o, "var", "nome");
                                ws.put(o);
                                select(index);
                            }
                        });
            }
        }));
        addDeleteButton(into, "tela");
    }

    private void buildWidget(final JSONObject screen, final JSONArray ws, final int wi, final int index, LinearLayout into) {
        final JSONObject w = ws.optJSONObject(wi);
        String kind = w.optString("kind", "text");
        String[] names = {"text", "Texto", "button", "Botão", "image", "Imagem", "panel", "Painel", "bar", "Barra", "group", "Grupo",
                "tabs", "Abas", "input", "Campo de texto"};
        String kname = kind;
        for (int k = 0; k < names.length; k += 2) if (names[k].equals(kind)) kname = names[k + 1];
        LinearLayout head = Ui.hbox(ctx);
        head.addView(Ui.header(ctx, (wi + 1) + ". " + kname), Ui.weight(1));
        head.addView(Ui.button(ctx, "Remover", new Runnable() {
            @Override
            public void run() {
                Proj.removeAt(ws, wi);
                select(index);
            }
        }));
        into.addView(head);
        final Runnable upd = new Runnable() {
            @Override
            public void run() {
                refreshPreview(screen);
            }
        };
        if (kind.equals("group")) {
            into.addView(Ui.choice(ctx, "Arrumar", Arrays.asList("vertical", "horizontal", "grid"),
                    Arrays.asList("Um embaixo do outro", "Lado a lado", "Grade"), w.optString("layout", "vertical"), new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(w, "layout", v);
                            upd.run();
                        }
                    }));
            into.addView(Ui.stepper(ctx, "Colunas (grade)", w.optInt("columns", 3), 1, 10, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(w, "columns", v.intValue());
                    upd.run();
                }
            }));
            into.addView(Ui.check(ctx, "Rolar quando não couber", w.optBoolean("scroll"), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(w, "scroll", v);
                    upd.run();
                }
            }));
            into.addView(Ui.hint(ctx, "Coloque peças dentro com \"Dentro do grupo\" em cada uma: elas se arrumam sozinhas."));
        }
        if (kind.equals("tabs")) {
            into.addView(Ui.textField(ctx, "Nomes das abas (separe com |)", w.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "text", v);
                    upd.run();
                }
            }));
            into.addView(Ui.hint(ctx, "Em cada peça, \"Aparece na aba\" escolhe em qual aba ela aparece (0 = primeira)."));
        }
        if (kind.equals("input")) {
            into.addView(Ui.textField(ctx, "Texto de ajuda (some ao digitar)", w.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "text", v);
                    upd.run();
                }
            }));
            into.addView(Ui.textField(ctx, "Guardar em (variável de texto)", w.optString("var", "nome"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "var", v.trim());
                }
            }));
            into.addView(Ui.hint(ctx, "Depois use {nome} em diálogos e textos."));
        }
        // Dentro de um grupo e em qual aba aparece.
        java.util.List<String> gv = new java.util.ArrayList<>(), gl = new java.util.ArrayList<>();
        gv.add("-1");
        gl.add("(solta na tela)");
        for (int g = 0; g < ws.length(); g++)
            if (g != wi && "group".equals(ws.optJSONObject(g).optString("kind"))) {
                gv.add(String.valueOf(g));
                gl.add("Grupo " + (g + 1));
            }
        if (gv.size() > 1 && !kind.equals("group"))
            into.addView(Ui.choice(ctx, "Dentro do grupo", gv, gl, String.valueOf(w.optInt("in", -1)), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    if (v.equals("-1")) w.remove("in");
                    else Proj.put(w, "in", Integer.parseInt(v));
                    upd.run();
                }
            }));
        into.addView(Ui.stepper(ctx, "Aparece na aba (-1 = sempre)", w.optInt("tab", -1), -1, 20, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                if (v < 0) w.remove("tab");
                else Proj.put(w, "tab", v.intValue());
                upd.run();
            }
        }));
        if (kind.equals("text") || kind.equals("button")) {
            into.addView(Ui.hint(ctx, "Texto rico: [b]negrito[/b], [i]itálico[/i], [cor=#ff4040]vermelho[/cor], [tam=1.5]maior[/tam]."));
            into.addView(Ui.textField(ctx, "Texto", w.optString("text"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "text", v);
                    upd.run();
                }
            }));
            into.addView(Ui.stepper(ctx, "Tamanho da letra", w.optDouble("size", 1), 0.4, 4, 0.1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(w, "size", v);
                    upd.run();
                }
            }));
            into.addView(Ui.choice(ctx, "Alinhar", Arrays.asList("left", "center", "right"), Arrays.asList("Esquerda", "Centro", "Direita"),
                    w.optString("align", kind.equals("button") ? "center" : "left"), new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(w, "align", v);
                            upd.run();
                        }
                    }));
        }
        if (kind.equals("image")) {
            into.addView(Proj.refChoice(ctx, project, "Imagem", "sheet", w.optString("sheet"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "sheet", v);
                    upd.run();
                }
            }));
            into.addView(Ui.stepper(ctx, "Quadro", w.optInt("frame"), 0, 9999, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(w, "frame", v.intValue());
                    upd.run();
                }
            }));
        }
        if (kind.equals("bar")) {
            into.addView(Ui.textField(ctx, "Variável (vida = a do herói)", w.optString("var", "vida"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "var", v);
                }
            }));
            into.addView(Ui.stepper(ctx, "Valor cheio (0 = vida máxima)", w.optDouble("max", 0), 0, 1e6, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(w, "max", v);
                }
            }));
        }
        if (!kind.equals("image")) {
            java.util.List<String> cv = Arrays.asList("#ffffff", "#ffd84a", "#ff5a6e", "#7cff8a", "#4c8dff", "#202430", "#000000");
            java.util.List<String> cl = Arrays.asList("Branco", "Dourado", "Vermelho", "Verde", "Azul", "Grafite", "Preto");
            into.addView(Ui.choice(ctx, kind.equals("bar") ? "Cor da barra" : "Cor do texto", cv, cl, w.optString("color", "#ffffff"),
                    new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(w, "color", v);
                            upd.run();
                        }
                    }));
            if (!kind.equals("text") || w.has("bgColor")) {
                java.util.List<String> bv = Arrays.asList("#4c8dff", "#c0404a", "#3aa856", "#cc202430", "#80000000", "#00000000");
                java.util.List<String> bl = Arrays.asList("Azul", "Vermelho", "Verde", "Grafite", "Escuro transparente", "Sem fundo");
                into.addView(Ui.choice(ctx, "Fundo", bv, bl, w.optString("bgColor", kind.equals("button") ? "#4c8dff" : "#cc202430"),
                        new Ui.Callback<String>() {
                            @Override
                            public void on(String v) {
                                Proj.put(w, "bgColor", v);
                                upd.run();
                            }
                        }));
            }
        }
        // Posição e tamanho em % da tela.
        String[][] pos = {{"x", "Esquerda (%)"}, {"y", "Topo (%)"}, {"w", "Largura (%)"}, {"h", "Altura (%)"}};
        for (final String[] p : pos) {
            into.addView(Ui.stepper(ctx, p[1], Math.round(w.optDouble(p[0], 0.1) * 100), 0, 100, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(w, p[0], v / 100.0);
                    upd.run();
                }
            }));
        }
        if (kind.equals("button")) {
            into.addView(Ui.textField(ctx, "Só funciona se a variável (vazio = sempre)", w.optString("requireVar"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "requireVar", v.trim());
                }
            }));
            into.addView(Ui.stepper(ctx, "…for pelo menos", w.optDouble("requireMin", 1), -1e6, 1e6, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(w, "requireMin", v);
                }
            }));
            into.addView(Ui.textField(ctx, "Mensagem quando não dá", w.optString("requireText"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(w, "requireText", v);
                }
            }));
            into.addView(Ui.label(ctx, "Ao tocar (na ordem):"));
            final JSONArray acts = Proj.list(w, "actions");
            for (int i = 0; i < acts.length(); i++) {
                final int ai = i;
                JSONObject a = acts.optJSONObject(i);
                LinearLayout h = Ui.hbox(ctx);
                h.addView(Ui.label(ctx, "  " + (i + 1) + ". " + Proj.label("actions", a.optString("type"))), Ui.weight(1));
                h.addView(Ui.button(ctx, "Remover", new Runnable() {
                    @Override
                    public void run() {
                        Proj.removeAt(acts, ai);
                        select(index);
                    }
                }));
                into.addView(h);
                Proj.buildForm(ctx, into, project, "actions", a);
            }
            into.addView(Ui.button(ctx, "+ Ação do botão…", new Runnable() {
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
        into.addView(Ui.divider(ctx));
    }

    /** Tema: estilo padrão de todas as telas (botões, textos, painéis, cantos, letra). */
    private void buildTheme(final JSONObject screen, LinearLayout into) {
        JSONObject th = project.optJSONObject("uiTheme");
        if (th == null) {
            th = new JSONObject();
            Proj.put(project, "uiTheme", th);
        }
        final JSONObject theme = th;
        into.addView(Ui.header(ctx, "🎨 Tema (vale para todas as telas)"));
        java.util.List<String> cv = Arrays.asList("#4c8dff", "#c0404a", "#3aa856", "#8a5cf0", "#e08a2a", "#202430");
        java.util.List<String> cl = Arrays.asList("Azul", "Vermelho", "Verde", "Roxo", "Laranja", "Grafite");
        into.addView(Ui.choice(ctx, "Botões", cv, cl, theme.optString("buttonColor", "#4c8dff"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(theme, "buttonColor", v);
                refreshPreview(screen);
            }
        }));
        into.addView(Ui.choice(ctx, "Painéis", Arrays.asList("#cc202430", "#cc2a1a10", "#cc10203a", "#ccf0e6d2"),
                Arrays.asList("Grafite", "Madeira", "Azul noite", "Papel"), theme.optString("panelColor", "#cc202430"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(theme, "panelColor", v);
                        refreshPreview(screen);
                    }
                }));
        into.addView(Ui.stepper(ctx, "Cantos arredondados", theme.optDouble("radius", 12), 0, 40, 2, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(theme, "radius", v);
                refreshPreview(screen);
            }
        }));
        into.addView(Ui.stepper(ctx, "Tamanho da letra", theme.optDouble("fontScale", 1), 0.5, 2.5, 0.1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(theme, "fontScale", v);
                refreshPreview(screen);
            }
        }));
    }
}
