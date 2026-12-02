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

        Screen(Context c, String id, JSONObject spec) {
            super(c);
            this.id = id;
            float dim = (float) spec.optDouble("dim", spec.optBoolean("modal") ? 0.5 : 0);
            setBackgroundColor(Color.argb((int) (255 * Math.max(0, Math.min(1, dim))), 0, 0, 0));
            if (spec.optBoolean("modal")) setClickable(true);   // tela que pausa: toques não vão para o jogo
            JSONArray ws = spec.optJSONArray("widgets");
            for (int i = 0; ws != null && i < ws.length(); i++) {
                JSONObject w = ws.optJSONObject(i);
                View v = makeWidget(c, id, i, w);
                widgets.add(v);
                specs.add(w);
                addView(v);
            }
        }

        @Override
        protected void onLayout(boolean changed, int l, int t, int r, int b) {
            int W = r - l, H = b - t;
            for (int i = 0; i < widgets.size(); i++) {
                JSONObject s = specs.get(i);
                int x0 = (int) (s.optDouble("x", 0.1) * W), y0 = (int) (s.optDouble("y", 0.1) * H);
                int x1 = x0 + Math.max(1, (int) (s.optDouble("w", 0.3) * W)), y1 = y0 + Math.max(1, (int) (s.optDouble("h", 0.1) * H));
                View v = widgets.get(i);
                v.measure(MeasureSpec.makeMeasureSpec(x1 - x0, MeasureSpec.EXACTLY), MeasureSpec.makeMeasureSpec(y1 - y0, MeasureSpec.EXACTLY));
                v.layout(x0, y0, x1, y1);
            }
        }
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
        int fg = color(w.optString("color", "#ffffff"), Color.WHITE);
        int bg = color(w.optString("bgColor", kind.equals("button") ? "#4c8dff" : kind.equals("panel") ? "#cc202430" : "#00000000"), 0);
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
                d.setCornerRadius(12 * density);
                v.setBackground(d);
                return v;
            }
            default: {
                TextView t = new TextView(c);
                t.setText(w.optString("text"));
                t.setTextColor(fg);
                t.setTextSize(TypedValue.COMPLEX_UNIT_SP, (float) (18 * w.optDouble("size", 1)));
                String al = w.optString("align", kind.equals("button") ? "center" : "left");
                t.setGravity(Gravity.CENTER_VERTICAL | (al.equals("center") ? Gravity.CENTER_HORIZONTAL : al.equals("right") ? Gravity.END : Gravity.START));
                t.setShadowLayer(3, 1, 1, Color.BLACK);
                if (bg != 0) {
                    GradientDrawable d = new GradientDrawable();
                    d.setColor(bg);
                    d.setCornerRadius(12 * density);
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
                if (v instanceof TextView && texts != null) {
                    String t = texts.optString(k);
                    if (!t.contentEquals(((TextView) v).getText())) ((TextView) v).setText(t);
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
