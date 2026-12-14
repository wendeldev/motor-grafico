package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Telas de interface feitas pelo criador do jogo (menus, lojas, placares, mapas): textos, botões, imagens, painéis e
 * barras, posicionados em frações da tela (0..1) para caberem em qualquer aparelho. Os textos chegam do núcleo já com
 * as variáveis trocadas; tocar num botão roda as ações dele no núcleo.
 * Também usado pelo editor como pré-visualização (sem jogo: textos crus, botões sem ação).
 */
public final class UiScreensView extends ViewGroup {
    private JSONObject project = new JSONObject();
    private String dir = "";
    private final Map<String, Screen> open = new HashMap<>();
    private final List<String> order = new ArrayList<>();
    private final float density;
    private boolean preview;

    private final class Screen extends ViewGroup {
        final String id;
        final List<View> widgets = new ArrayList<>();
        final List<JSONObject> specs = new ArrayList<>();
        // Grupos (layout automático): índice do widget -> caixa onde os filhos entram.
        final Map<Integer, android.widget.LinearLayout> groupBox = new HashMap<>();
        final List<Integer> topLevel = new ArrayList<>();
        int tab = 0;

        Screen(Context c, String id, JSONObject spec) {
            super(c);
            this.id = id;
            float dim = (float) spec.optDouble("dim", spec.optBoolean("modal") ? 0.5 : 0);
            setBackgroundColor(Color.argb((int) (255 * Math.max(0, Math.min(1, dim))), 0, 0, 0));
            if (spec.optBoolean("modal")) setClickable(true);   // tela que pausa: toques não vão para o jogo
            JSONArray ws = spec.optJSONArray("widgets");
            for (int i = 0; ws != null && i < ws.length(); i++) {
                JSONObject w = ws.optJSONObject(i);
                View v;
                if ("group".equals(w.optString("kind"))) v = makeGroup(c, i, w);
                else if ("tabs".equals(w.optString("kind"))) v = makeTabs(c, w);
                else v = makeWidget(c, id, i, w);
                widgets.add(v);
                specs.add(w);
            }
            // Filhos de grupos entram no grupo (ordem do projeto); o resto fica solto na tela.
            for (int i = 0; i < widgets.size(); i++) {
                int g = specs.get(i).optInt("in", -1);
                android.widget.LinearLayout box = groupBox.get(g);
                if (box != null && g != i) addToGroup(box, specs.get(g), widgets.get(i));
                else {
                    topLevel.add(i);
                    addView(widgets.get(i));
                }
            }
            applyTab();
        }

        private View makeGroup(Context c, int index, JSONObject w) {
            String layout = w.optString("layout", "vertical");
            android.widget.LinearLayout box = new android.widget.LinearLayout(c);
            box.setOrientation(layout.equals("horizontal") ? android.widget.LinearLayout.HORIZONTAL : android.widget.LinearLayout.VERTICAL);
            int pad = (int) (w.optDouble("padding", 8) * density);
            box.setPadding(pad, pad, pad, pad);
            box.setGravity(w.optString("align", "start").equals("center") ? android.view.Gravity.CENTER : android.view.Gravity.START);
            groupBox.put(index, box);
            View root = box;
            if (w.optBoolean("scroll")) {   // rolagem quando não couber
                if (layout.equals("horizontal")) {
                    android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(c);
                    hs.addView(box);
                    root = hs;
                } else {
                    android.widget.ScrollView sv = new android.widget.ScrollView(c);
                    sv.addView(box);
                    root = sv;
                }
            }
            int bg = color(w.optString("bgColor", theme("panelColor", "#00000000")), 0);
            if (bg != 0) {
                GradientDrawable d = new GradientDrawable();
                d.setColor(bg);
                d.setCornerRadius((float) theme("radius", 12) * density);
                root.setBackground(d);
            }
            return root;
        }

        /** Grade: filhos em linhas de "columns" itens. */
        private void addToGroup(android.widget.LinearLayout box, JSONObject group, View child) {
            int gap = (int) (group.optDouble("gap", 6) * density);
            int cols = group.optInt("columns", 0);
            if (group.optString("layout").equals("grid") && cols > 0) {
                android.widget.LinearLayout row = box.getChildCount() == 0 ? null
                        : (android.widget.LinearLayout) box.getChildAt(box.getChildCount() - 1);
                if (row == null || row.getChildCount() >= cols) {
                    row = new android.widget.LinearLayout(getContext());
                    row.setOrientation(android.widget.LinearLayout.HORIZONTAL);
                    box.addView(row);
                }
                android.widget.LinearLayout.LayoutParams lp = new android.widget.LinearLayout.LayoutParams(0, -2, 1);
                lp.setMargins(gap / 2, gap / 2, gap / 2, gap / 2);
                row.addView(child, lp);
                return;
            }
            android.widget.LinearLayout.LayoutParams lp = new android.widget.LinearLayout.LayoutParams(-2, -2);
            lp.setMargins(gap / 2, gap / 2, gap / 2, gap / 2);
            box.addView(child, lp);
        }

        private View makeTabs(Context c, final JSONObject w) {
            final android.widget.LinearLayout row = new android.widget.LinearLayout(c);
            String[] names = w.optString("text", "Aba 1|Aba 2").split("\\|");
            for (int k = 0; k < names.length; k++) {
                final int idx = k;
                TextView b = (TextView) makeWidget(c, id, -1, buttonSpec(names[k].trim()));
                b.setOnClickListener(new OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        tab = idx;
                        applyTab();
                    }
                });
                row.addView(b, new android.widget.LinearLayout.LayoutParams(0, -1, 1));
            }
            return row;
        }

        private JSONObject buttonSpec(String text) {
            JSONObject o = new JSONObject();
            try {
                o.put("kind", "button").put("text", text);
            } catch (Exception ignored) {
            }
            return o;
        }

        /** Mostra só os widgets da aba escolhida (os que têm "tab"); os outros ficam sempre. */
        void applyTab() {
            for (int i = 0; i < widgets.size(); i++) {
                JSONObject s = specs.get(i);
                if (!s.has("tab")) continue;
                widgets.get(i).setVisibility(s.optInt("tab") == tab ? VISIBLE : GONE);
            }
        }

        @Override
        protected void onLayout(boolean changed, int l, int t, int r, int b) {
            int W = r - l, H = b - t;
            for (int i : topLevel) {
                JSONObject s = specs.get(i);
                int x0 = (int) (s.optDouble("x", 0.1) * W), y0 = (int) (s.optDouble("y", 0.1) * H);
                int x1 = x0 + Math.max(1, (int) (s.optDouble("w", 0.3) * W)), y1 = y0 + Math.max(1, (int) (s.optDouble("h", 0.1) * H));
                View v = widgets.get(i);
                // Filhos de grupo: tamanho em % da tela também (o grupo arruma a posição).
                for (int k = 0; k < widgets.size(); k++) {
                    if (specs.get(k).optInt("in", -1) != i || k == i) continue;
                    ViewGroup.LayoutParams lp = widgets.get(k).getLayoutParams();
                    if (lp == null) continue;
                    String layout = s.optString("layout", "vertical");
                    int cw = layout.equals("vertical") ? ViewGroup.LayoutParams.MATCH_PARENT : (int) (specs.get(k).optDouble("w", 0.2) * W);
                    if (layout.equals("grid")) cw = 0;
                    int ch = (int) (specs.get(k).optDouble("h", 0.08) * H);
                    if (lp.width != cw || lp.height != ch) {
                        lp.width = cw;
                        lp.height = ch;
                        widgets.get(k).setLayoutParams(lp);
                    }
                }
                v.measure(MeasureSpec.makeMeasureSpec(x1 - x0, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(y1 - y0, MeasureSpec.EXACTLY));
                v.layout(x0, y0, x1, y1);
            }
        }
    }

    /** Tema das telas (project.uiTheme): cores, cantos e tamanho de letra padrão. */
    private String theme(String key, String def) {
        JSONObject t = project.optJSONObject("uiTheme");
        return t == null ? def : t.optString(key, def);
    }

    private double theme(String key, double def) {
        JSONObject t = project.optJSONObject("uiTheme");
        return t == null ? def : t.optDouble(key, def);
    }

    /** Barra (vida, energia, progresso). */
    private static final class Bar extends View {
        float value = 1;
        final int fg, bg;
        final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        final RectF r = new RectF();

        Bar(Context c, int fg, int bg) {
            super(c);
            this.fg = fg;
            this.bg = bg;
        }

        @Override
        protected void onDraw(Canvas c) {
            float rad = getHeight() * 0.35f;
            r.set(0, 0, getWidth(), getHeight());
            p.setColor(bg);
            c.drawRoundRect(r, rad, rad, p);
            r.set(0, 0, getWidth() * Math.max(0, Math.min(1, value)), getHeight());
            p.setColor(fg);
            if (r.width() > 0.5f) c.drawRoundRect(r, rad, rad, p);
        }
    }

    public UiScreensView(Context c) {
        super(c);
        density = c.getResources().getDisplayMetrics().scaledDensity;
    }

    public void setProject(JSONObject project, String dir) {
        this.project = project == null ? new JSONObject() : project;
        this.dir = dir == null ? "" : dir;
        closeAll();
    }

    public void setPreview(boolean p) {
        preview = p;
    }

    public void closeAll() {
        removeAllViews();
        open.clear();
        order.clear();
    }

    private JSONObject screenSpec(String id) {
        JSONArray l = project.optJSONArray("uiScreens");
        for (int i = 0; l != null && i < l.length(); i++) if (id.equals(l.optJSONObject(i).optString("id"))) return l.optJSONObject(i);
        return null;
    }

    private static int color(String hex, int def) {
        try {
            return Color.parseColor(hex);
        } catch (Exception e) {
            return def;
        }
    }

    private View makeWidget(Context c, final String screen, final int index, JSONObject w) {
        String kind = w.optString("kind", "text");
        int fg = color(w.optString("color", theme("textColor", "#ffffff")), Color.WHITE);
        int bg = color(w.optString("bgColor", kind.equals("button") ? theme("buttonColor", "#4c8dff")
                : kind.equals("panel") ? theme("panelColor", "#cc202430") : kind.equals("input") ? "#e0ffffff" : "#00000000"), 0);
        final float radius = (float) theme("radius", 12) * density;
        if (kind.equals("input")) {   // campo de texto: o que a pessoa digita vira a variável de texto ({nome})
            final android.widget.EditText e = new android.widget.EditText(c);
            e.setHint(w.optString("text", "Digite aqui"));
            e.setSingleLine(true);
            e.setTextColor(color(w.optString("color", "#202020"), Color.BLACK));
            e.setTextSize(TypedValue.COMPLEX_UNIT_SP, (float) (18 * w.optDouble("size", 1) * theme("fontScale", 1)));
            GradientDrawable d = new GradientDrawable();
            d.setColor(bg);
            d.setCornerRadius(radius);
            e.setBackground(d);
            int pd = (int) (8 * density);
            e.setPadding(pd, 0, pd, 0);
            final String var = w.optString("var", "nome");
            e.addTextChangedListener(new android.text.TextWatcher() {
                @Override public void beforeTextChanged(CharSequence s, int a, int b, int d) {}
                @Override public void onTextChanged(CharSequence s, int a, int b, int d) {}
                @Override
                public void afterTextChanged(android.text.Editable s) {
                    if (preview) return;
                    NativeBridge.gameCommand("{\"cmd\":\"setText\",\"name\":" + JSONObject.quote(var) + ",\"value\":"
                            + JSONObject.quote(s.toString()) + "}");
                }
            });
            return e;
        }
        switch (kind) {
            case "image": {
                ImageView iv = new ImageView(c);
                iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
                Bitmap b = frameBitmap(w.optString("sheet"), w.optInt("frame"));
                if (b != null) {
                    BitmapDrawable d = new BitmapDrawable(c.getResources(), b);
                    d.setFilterBitmap(false);   // pixel art nítida
                    iv.setImageDrawable(d);
                }
                return iv;
            }
            case "bar": {
                Bar bar = new Bar(c, fg == Color.WHITE ? 0xFFFF5A6E : fg, bg == 0 ? 0x80000000 : bg);
                bar.value = 0.7f;
                return bar;
            }
            case "panel": {
                View v = new View(c);
                GradientDrawable d = new GradientDrawable();
                d.setColor(bg);
                d.setCornerRadius(radius);
                v.setBackground(d);
                return v;
            }
            default: {
                TextView t = new TextView(c);
                t.setText(RichText.parse(w.optString("text")));
                t.setTextColor(fg);
                t.setTextSize(TypedValue.COMPLEX_UNIT_SP, (float) (18 * w.optDouble("size", 1) * theme("fontScale", 1)));
                String al = w.optString("align", kind.equals("button") ? "center" : "left");
                t.setGravity(Gravity.CENTER_VERTICAL | (al.equals("center") ? Gravity.CENTER_HORIZONTAL : al.equals("right") ? Gravity.END : Gravity.START));
                t.setShadowLayer(3, 1, 1, Color.BLACK);
                if (bg != 0) {
                    GradientDrawable d = new GradientDrawable();
                    d.setColor(bg);
                    d.setCornerRadius(radius);
                    t.setBackground(d);
                    int pd = (int) (8 * density);
                    t.setPadding(pd, 0, pd, 0);
                }
                if (kind.equals("button")) {
                    t.setTypeface(t.getTypeface(), android.graphics.Typeface.BOLD);
                    t.setClickable(true);
                    t.setOnClickListener(new OnClickListener() {
                        @Override
                        public void onClick(View v) {
                            if (preview) return;
                            NativeBridge.gameCommand("{\"cmd\":\"uiAction\",\"screen\":" + JSONObject.quote(screen) + ",\"widget\":" + index + "}");
                        }
                    });
                }
                return t;
            }
        }
    }

    private final Map<String, Bitmap> sheets = new HashMap<>();

    private Bitmap frameBitmap(String sheetId, int frame) {
        JSONArray l = project.optJSONArray("sheets");
        JSONObject sh = null;
        for (int i = 0; l != null && i < l.length(); i++) if (sheetId.equals(l.optJSONObject(i).optString("id"))) sh = l.optJSONObject(i);
        if (sh == null) return null;
        String file = new File(dir, sh.optString("file")).getAbsolutePath();
        Bitmap all = sheets.get(file);
        if (all == null) {
            all = BitmapFactory.decodeFile(file);
            if (all == null) return null;
            sheets.put(file, all);
        }
        int fw = Math.max(1, sh.optInt("frameW", 32)), fh = Math.max(1, sh.optInt("frameH", 32));
        int cols = Math.max(1, all.getWidth() / fw), rows = Math.max(1, all.getHeight() / fh);
        int f = Math.max(0, frame) % (cols * rows);
        return Bitmap.createBitmap(all, (f % cols) * fw, (f / cols) * fh, Math.min(fw, all.getWidth()), Math.min(fh, all.getHeight()));
    }

    /** Estado vindo do núcleo: telas abertas, textos e barras. */
    public void update(JSONArray screens) {
        List<String> now = new ArrayList<>();
        for (int i = 0; screens != null && i < screens.length(); i++) {
            JSONObject o = screens.optJSONObject(i);
            String id = o.optString("id");
            now.add(id);
            Screen s = open.get(id);
            if (s == null) {
                JSONObject spec = screenSpec(id);
                if (spec == null) continue;
                s = new Screen(getContext(), id, spec);
                open.put(id, s);
                order.add(id);
                addView(s);
            }
            JSONArray texts = o.optJSONArray("texts"), bars = o.optJSONArray("bars");
            for (int k = 0; k < s.widgets.size(); k++) {
                View v = s.widgets.get(k);
                if (v instanceof TextView && !(v instanceof android.widget.EditText) && texts != null && k < s.specs.size()
                        && !"tabs".equals(s.specs.get(k).optString("kind"))) {
                    String t = texts.optString(k);
                    String shown = (String) v.getTag();
                    if (!t.equals(shown)) {
                        ((TextView) v).setText(RichText.parse(t));
                        v.setTag(t);
                    }
                } else if (v instanceof Bar && bars != null) {
                    float nv = (float) bars.optDouble(k, 0);
                    if (Math.abs(nv - ((Bar) v).value) > 0.001f) {
                        ((Bar) v).value = nv;
                        v.invalidate();
                    }
                }
            }
        }
        for (String id : new ArrayList<>(order)) {
            if (now.contains(id)) continue;
            removeView(open.remove(id));
            order.remove(id);
        }
    }

    /** Editor: mostra uma tela só, sem o jogo rodando. */
    public void showPreview(JSONObject spec) {
        closeAll();
        preview = true;
        Screen s = new Screen(getContext(), spec.optString("id"), spec);
        open.put(s.id, s);
        order.add(s.id);
        addView(s);
    }

    @Override
    protected void onLayout(boolean changed, int l, int t, int r, int b) {
        for (int i = 0; i < getChildCount(); i++) {
            View v = getChildAt(i);
            v.measure(MeasureSpec.makeMeasureSpec(r - l, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(b - t, MeasureSpec.EXACTLY));
            v.layout(0, 0, r - l, b - t);
        }
    }
}
