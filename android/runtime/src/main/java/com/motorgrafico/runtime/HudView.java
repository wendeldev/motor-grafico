package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.util.HashMap;
import java.util.Map;

/**
 * HUD do jogo configurável no editor (project.hud.elements). Cada elemento tem um tipo
 * (vida, item, variável, missões, texto), posição normalizada (x, y de 0 a 1), tamanho e cor.
 * Os valores vêm do pollGame do núcleo.
 */
public class HudView extends View {
    private JSONArray elements = new JSONArray();
    private JSONObject project = new JSONObject();
    private String dir = "";
    private JSONObject data = new JSONObject();
    private int selected = -1;
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint px = new Paint();
    private final Map<String, Bitmap> bitmaps = new HashMap<>();
    private final float density;

    public HudView(Context c) {
        super(c);
        density = c.getResources().getDisplayMetrics().scaledDensity;
        text.setFakeBoldText(true);
        text.setShadowLayer(4, 1, 1, Color.BLACK);
        px.setFilterBitmap(false);
        setLayerType(LAYER_TYPE_SOFTWARE, null);  // sombra do texto
    }

    /** HUD padrão quando o projeto não define um. */
    public static JSONArray defaultElements() {
        JSONArray a = new JSONArray();
        try {
            a.put(new JSONObject().put("kind", "health").put("x", 0.02).put("y", 0.03).put("size", 1.2).put("color", "#ff5a6e"));
            a.put(new JSONObject().put("kind", "items").put("x", 0.02).put("y", 0.11).put("size", 1.0).put("color", "#ffffff"));
            a.put(new JSONObject().put("kind", "quests").put("x", 0.70).put("y", 0.03).put("size", 0.9).put("color", "#ffffff"));
        } catch (JSONException ignored) {
        }
        return a;
    }

    public static JSONArray elementsOf(JSONObject project) {
        JSONObject hud = project.optJSONObject("hud");
        JSONArray e = hud == null ? null : hud.optJSONArray("elements");
        return e == null ? defaultElements() : e;
    }

    public void setProject(JSONObject project, String dir) {
        this.project = project;
        this.dir = dir;
        this.elements = elementsOf(project);
        bitmaps.clear();
        invalidate();
    }

    /** Usado pela pré-visualização do editor. */
    public void setElements(JSONArray e, int selected) {
        elements = e;
        this.selected = selected;
        invalidate();
    }

    /** "hud" do pollGame: health, maxHealth, items[], quests[], globals{}. */
    public void setData(JSONObject hud) {
        data = hud == null ? new JSONObject() : hud;
        invalidate();
    }

    public JSONArray elements() {
        return elements;
    }

    /** Retângulo ocupado por um elemento (para tocar e arrastar no editor). */
    public RectF bounds(int i) {
        JSONObject e = elements.optJSONObject(i);
        float size = size(e);
        float x = (float) e.optDouble("x") * getWidth(), y = (float) e.optDouble("y") * getHeight();
        String[] lines = lines(e);
        float w = 0;
        text.setTextSize(size);
        for (String l : lines) w = Math.max(w, text.measureText(l) + (hasIcon(e) ? size * 1.2f : 0));
        return new RectF(x, y, x + Math.max(w, size), y + size * 1.25f * Math.max(1, lines.length));
    }

    private float size(JSONObject e) {
        return (float) (18 * density * e.optDouble("size", 1));
    }

    private boolean hasIcon(JSONObject e) {
        return "item".equals(e.optString("kind")) && itemIcon(e.optString("item")) != null;
    }

    private JSONObject itemDef(String id) {
        JSONArray items = project.optJSONArray("items");
        for (int i = 0; items != null && i < items.length(); i++)
            if (id.equals(items.optJSONObject(i).optString("id"))) return items.optJSONObject(i);
        return null;
    }

    private int itemCount(String id) {
        JSONArray items = data.optJSONArray("items");
        for (int i = 0; items != null && i < items.length(); i++)
            if (id.equals(items.optJSONObject(i).optString("id"))) return items.optJSONObject(i).optInt("count");
        return 0;
    }

    private String[] lines(JSONObject e) {
        String kind = e.optString("kind");
        switch (kind) {
            case "health": {
                double max = data.optDouble("maxHealth", 0);
                int hp = (int) Math.ceil(data.optDouble("health", 0));
                if ("bar".equals(e.optString("style"))) return new String[]{e.optString("label", "Vida")};
                StringBuilder sb = new StringBuilder();
                for (int i = 0; i < (int) max; i++) sb.append(i < hp ? "♥" : "♡");
                return new String[]{sb.toString()};
            }
            case "item": {
                JSONObject def = itemDef(e.optString("item"));
                String label = e.optString("label", def == null ? e.optString("item") : def.optString("name"));
                return new String[]{(label.isEmpty() ? "" : label + ": ") + itemCount(e.optString("item"))};
            }
            case "items": {
                JSONArray items = data.optJSONArray("items");
                int n = items == null ? 0 : items.length();
                String[] out = new String[n];
                for (int i = 0; i < n; i++) {
                    JSONObject it = items.optJSONObject(i);
                    out[i] = it.optString("name") + ": " + it.optInt("count") + (it.optBoolean("equipped") ? " (equipado)" : "");
                }
                return out;
            }
            case "global": {
                JSONObject g = data.optJSONObject("globals");
                double v = g == null ? 0 : g.optDouble(e.optString("name"), 0);
                String s = v == Math.rint(v) ? String.valueOf((long) v) : String.valueOf(v);
                return new String[]{e.optString("label", e.optString("name")) + ": " + s};
            }
            case "quests": {
                JSONArray q = data.optJSONArray("quests");
                int n = q == null ? 0 : q.length();
                String[] out = new String[n];
                for (int i = 0; i < n; i++) {
                    JSONObject qi = q.optJSONObject(i);
                    StringBuilder b = new StringBuilder(qi.optBoolean("done") ? "✔ " : "• ").append(qi.optString("name"));
                    // Objetivos com contador: "Moedas 3/10".
                    JSONArray ob = qi.optJSONArray("objectives");
                    if (!qi.optBoolean("done") && ob != null)
                        for (int k = 0; k < ob.length(); k++) {
                            JSONObject o = ob.optJSONObject(k);
                            b.append(k == 0 ? " — " : ", ").append(o.optString("text")).append(' ')
                                    .append((long) o.optDouble("value")).append('/').append((long) o.optDouble("target"));
                        }
                    out[i] = b.toString();
                }
                return out;
            }
            default:
                return new String[]{e.optString("text")};
        }
    }

    Bitmap itemIcon(String itemId) {
        JSONObject def = itemDef(itemId);
        if (def == null || def.optString("sheet").isEmpty()) return null;
        String key = def.optString("sheet") + "#" + def.optInt("frame");
        if (bitmaps.containsKey(key)) return bitmaps.get(key);
        Bitmap out = null;
        JSONArray sheets = project.optJSONArray("sheets");
        for (int i = 0; sheets != null && i < sheets.length(); i++) {
            JSONObject s = sheets.optJSONObject(i);
            if (!def.optString("sheet").equals(s.optString("id"))) continue;
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inScaled = false;
            Bitmap b = BitmapFactory.decodeFile(new File(dir, s.optString("file")).getAbsolutePath(), o);
            if (b == null) break;
            int fw = Math.max(1, s.optInt("frameW")), fh = Math.max(1, s.optInt("frameH"));
            int cols = Math.max(1, b.getWidth() / fw);
            int f = def.optInt("frame");
            int sx = (f % cols) * fw, sy = (f / cols) * fh;
            if (sx + fw <= b.getWidth() && sy + fh <= b.getHeight()) out = Bitmap.createBitmap(b, sx, sy, fw, fh);
            break;
        }
        bitmaps.put(key, out);
        return out;
    }

    private static int color(String hex, int def) {
        try {
            return Color.parseColor(hex);
        } catch (Exception e) {
            return def;
        }
    }

    @Override
    protected void onDraw(Canvas c) {
        for (int i = 0; i < elements.length(); i++) {
            JSONObject e = elements.optJSONObject(i);
            if (e == null) continue;
            float size = size(e);
            float x = (float) e.optDouble("x") * getWidth(), y = (float) e.optDouble("y") * getHeight();
            int col = color(e.optString("color", "#ffffff"), Color.WHITE);
            text.setTextSize(size);
            text.setColor(col);
            if ("health".equals(e.optString("kind")) && "bar".equals(e.optString("style"))) {
                double max = Math.max(1, data.optDouble("maxHealth", 1));
                float frac = (float) Math.max(0, Math.min(1, data.optDouble("health", 0) / max));
                float w = size * 6, h = size * 0.7f;
                fill.setColor(0x99000000);
                c.drawRect(x, y, x + w, y + h, fill);
                fill.setColor(col);
                c.drawRect(x + 2, y + 2, x + 2 + (w - 4) * frac, y + h - 2, fill);
            } else {
                float ix = x;
                Bitmap icon = "item".equals(e.optString("kind")) ? itemIcon(e.optString("item")) : null;
                if (icon != null) {
                    c.drawBitmap(icon, new Rect(0, 0, icon.getWidth(), icon.getHeight()), new RectF(x, y, x + size, y + size), px);
                    ix += size * 1.2f;
                }
                String[] ls = lines(e);
                for (int k = 0; k < ls.length; k++) c.drawText(ls[k], ix, y + size * (k + 0.9f) * 1.15f, text);
            }
            if (i == selected) {
                fill.setColor(0x55FFD21F);
                c.drawRect(bounds(i), fill);
            }
        }
    }
}
