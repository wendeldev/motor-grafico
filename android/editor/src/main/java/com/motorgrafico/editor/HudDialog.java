package com.motorgrafico.editor;

import android.view.MotionEvent;
import android.view.View;
import android.widget.LinearLayout;

import com.motorgrafico.runtime.HudView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Arrays;
import java.util.List;

/** Editor da interface do jogo (HUD): elementos posicionados arrastando na pré-visualização. */
public class HudDialog extends EditDialog {
    private static final List<String> KINDS = Arrays.asList("health", "item", "items", "global", "quests", "text", "minimap",
            "level", "mp", "exp");
    private static final List<String> KIND_LABELS = Arrays.asList("Vida do jogador", "Um item (com ícone)",
            "Lista do inventário", "Variável global", "Missões", "Texto fixo", "Minimapa", "Nível e classe (RPG)",
            "Barra de MP (RPG)", "Barra de EXP (RPG)");

    public HudDialog(EditorActivity act) {
        super(act, "Interface do jogo (HUD)");
        JSONObject hud = Proj.obj(project, "hud");
        if (hud.optJSONArray("elements") == null) Proj.put(hud, "elements", HudView.defaultElements());
    }

    @Override
    protected JSONArray items() {
        return Proj.list(Proj.obj(project, "hud"), "elements");
    }

    @Override
    protected String itemLabel(JSONObject e, int i) {
        String k = e.optString("kind");
        String label = KIND_LABELS.get(Math.max(0, KINDS.indexOf(k)));
        if (k.equals("item")) label += ": " + Proj.nameOf(project, "items", e.optString("item"));
        if (k.equals("global")) label += ": " + e.optString("name");
        if (k.equals("text")) label += ": " + e.optString("text");
        return label;
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Elemento…", new Runnable() {
            @Override
            public void run() {
                Ui.pick(ctx, "Elemento", KIND_LABELS, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer i) {
                        JSONObject e = new JSONObject();
                        Proj.put(e, "kind", KINDS.get(i));
                        Proj.put(e, "x", 0.4);
                        Proj.put(e, "y", 0.05);
                        Proj.put(e, "size", 1.0);
                        Proj.put(e, "color", "#ffffff");
                        if (KINDS.get(i).equals("global")) {
                            Proj.put(e, "name", "pontos");
                            Proj.put(e, "label", "Pontos");
                        }
                        if (KINDS.get(i).equals("text")) Proj.put(e, "text", "Meu jogo");
                        if (KINDS.get(i).equals("item")) {
                            JSONArray its = Proj.list(project, "items");
                            Proj.put(e, "item", its.length() > 0 ? its.optJSONObject(0).optString("id") : "");
                        }
                        items().put(e);
                        select(items().length() - 1);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "Restaurar padrão", new Runnable() {
            @Override
            public void run() {
                Proj.put(Proj.obj(project, "hud"), "elements", HudView.defaultElements());
                selected = -1;
                refresh();
            }
        }));
    }

    /** Dados de exemplo para a pré-visualização. */
    private JSONObject sample() {
        JSONObject d = new JSONObject();
        Proj.put(d, "health", 2);
        Proj.put(d, "maxHealth", 3);
        Proj.put(d, "rpg", true);
        Proj.put(d, "level", 5);
        Proj.put(d, "className", "Guerreiro");
        Proj.put(d, "mp", 30);
        Proj.put(d, "maxMp", 60);
        Proj.put(d, "exp", 40);
        Proj.put(d, "expNext", 100);
        JSONArray its = new JSONArray();
        JSONArray defs = Proj.list(project, "items");
        for (int i = 0; i < Math.min(3, defs.length()); i++) {
            JSONObject it = new JSONObject();
            Proj.put(it, "id", defs.optJSONObject(i).optString("id"));
            Proj.put(it, "name", defs.optJSONObject(i).optString("name"));
            Proj.put(it, "count", 3 + i);
            its.put(it);
        }
        Proj.put(d, "items", its);
        JSONArray qs = new JSONArray();
        JSONArray qdefs = Proj.list(project, "quests");
        for (int i = 0; i < Math.min(2, qdefs.length()); i++) {
            JSONObject q = new JSONObject();
            Proj.put(q, "name", qdefs.optJSONObject(i).optString("name"));
            Proj.put(q, "done", i == 1);
            qs.put(q);
        }
        Proj.put(d, "quests", qs);
        JSONObject g = new JSONObject();
        Proj.put(g, "pontos", 120);
        Proj.put(d, "globals", g);
        return d;
    }

    @Override
    protected void refresh() {
        super.refresh();
        final HudView pv = new HudView(ctx) {
            private int drag = -1;
            private float offX, offY;

            @Override
            protected void onMeasure(int w, int h) {
                int width = MeasureSpec.getSize(w);
                if (width <= 0) width = Ui.dp(getContext(), 500);
                android.util.DisplayMetrics dm = getResources().getDisplayMetrics();
                float aspect = Math.max(dm.widthPixels, dm.heightPixels) / (float) Math.min(dm.widthPixels, dm.heightPixels);
                setMeasuredDimension(width, (int) (width / aspect));
            }

            @Override
            public boolean onTouchEvent(MotionEvent e) {
                switch (e.getActionMasked()) {
                    case MotionEvent.ACTION_DOWN:
                        drag = -1;
                        for (int i = elements().length() - 1; i >= 0; i--) {
                            if (bounds(i).contains(e.getX(), e.getY())) {
                                drag = i;
                                JSONObject el = elements().optJSONObject(i);
                                offX = e.getX() - (float) el.optDouble("x") * getWidth();
                                offY = e.getY() - (float) el.optDouble("y") * getHeight();
                                setElements(elements(), i);
                                break;
                            }
                        }
                        getParent().requestDisallowInterceptTouchEvent(true);
                        return true;
                    case MotionEvent.ACTION_MOVE:
                        if (drag >= 0) {
                            JSONObject el = elements().optJSONObject(drag);
                            Proj.put(el, "x", Math.round(Math.max(0, Math.min(0.98, (e.getX() - offX) / getWidth())) * 100) / 100.0);
                            Proj.put(el, "y", Math.round(Math.max(0, Math.min(0.98, (e.getY() - offY) / getHeight())) * 100) / 100.0);
                            invalidate();
                        }
                        return true;
                    case MotionEvent.ACTION_UP:
                    case MotionEvent.ACTION_CANCEL:
                        getParent().requestDisallowInterceptTouchEvent(false);
                        if (drag >= 0) select(drag);
                        return true;
                    default:
                        return true;
                }
            }
        };
        pv.setBackgroundColor(0xFF4A90C8);
        pv.setProject(project, act.projectDir());
        pv.setElements(items(), selected);
        pv.setData(sample());
        detail.addView(Ui.hint(ctx, "Pré-visualização com valores de exemplo: arraste os elementos para posicionar."), 0);
        detail.addView(pv, 1);
    }

    @Override
    protected void buildDetail(final JSONObject e, int index, LinearLayout into) {
        String k = e.optString("kind");
        into.addView(Ui.header(ctx, KIND_LABELS.get(Math.max(0, KINDS.indexOf(k)))));
        if (k.equals("item")) {
            into.addView(Proj.refChoice(ctx, project, "Item", "item", e.optString("item"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(e, "item", v);
                    select(selected);
                }
            }));
            into.addView(Ui.hint(ctx, "O ícone é a imagem/quadro definidos no item (em Itens)."));
        }
        if (k.equals("global")) {
            into.addView(Ui.textField(ctx, "Variável global", e.optString("name"), str(e, "name")));
        }
        if (k.equals("item") || k.equals("global") || (k.equals("health") && "bar".equals(e.optString("style")))) {
            into.addView(Ui.textField(ctx, "Rótulo", e.optString("label"), str(e, "label")));
        }
        if (k.equals("text")) into.addView(Ui.textField(ctx, "Texto", e.optString("text"), str(e, "text")));
        if (k.equals("minimap")) {
            into.addView(Ui.hint(ctx, "Mostra a fase inteira de cima: paredes, plataformas, água e chão. Marcas: jogador "
                    + "(amarelo), inimigos (vermelho), itens (dourado), saída (verde), personagens (azul). Escolha a marca de "
                    + "cada objeto em Objetos → Marca no minimapa."));
            into.addView(Ui.check(ctx, "Só mostrar o que o jogador já explorou", e.optBoolean("explore", false),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(e, "explore", v);
                        }
                    }));
            into.addView(Ui.stepper(ctx, "Raio revelado (tiles)", e.optDouble("reveal", 6), 1, 50, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(e, "reveal", v);
                }
            }));
        }
        if (k.equals("health")) {
            into.addView(Ui.choice(ctx, "Estilo", Arrays.asList("hearts", "bar"), Arrays.asList("Corações", "Barra"),
                    e.optString("style", "hearts"), new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(e, "style", v);
                            select(selected);
                        }
                    }));
        }
        into.addView(Ui.stepper(ctx, "Tamanho", e.optDouble("size", 1), 0.4, 4, 0.1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(e, "size", v);
            }
        }));
        into.addView(Ui.choice(ctx, "Cor", Arrays.asList("#ffffff", "#ffd21f", "#ff5a6e", "#7ddc6a", "#6ec6ff", "#000000"),
                Arrays.asList("Branco", "Amarelo", "Vermelho", "Verde", "Azul", "Preto"), e.optString("color", "#ffffff"),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(e, "color", v);
                        select(selected);
                    }
                }));
        into.addView(Ui.stepper(ctx, "Posição horizontal", e.optDouble("x"), 0, 1, 0.02, ObjectTypesDialog.setter(e, "x")));
        into.addView(Ui.stepper(ctx, "Posição vertical", e.optDouble("y"), 0, 1, 0.02, ObjectTypesDialog.setter(e, "y")));
        addDeleteButton(into, "elemento");
    }

    private static Ui.Callback<String> str(final JSONObject o, final String key) {
        return new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(o, key, v);
            }
        };
    }

}
