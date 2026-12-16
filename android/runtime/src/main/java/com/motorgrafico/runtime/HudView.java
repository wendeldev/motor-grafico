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

    private String lang = "";

    public void setLanguage(String l) {
        lang = l == null ? "" : l;
        invalidate();
    }

    public void setProject(JSONObject project, String dir) {
        this.project = project;
        this.dir = dir;
        this.elements = elementsOf(project);
        bitmaps.clear();
        android.graphics.Typeface tf = GameFonts.body(project, dir);
        text.setTypeface(tf);
        popPaint.setTypeface(tf);
        text.setFakeBoldText(tf == null);   // fonte própria: desenho original (sem negrito falso)
        invalidate();
    }

    /** Usado pela pré-visualização do editor. */
    public void setElements(JSONArray e, int selected) {
        elements = e;
        this.selected = selected;
        invalidate();
    }

    /** "hud" do pollGame: health, maxHealth, items[], quests[], globals{}. */
    // ---------------------------------------------------------------- minimapa
    private JSONObject mini;                // pollGame.minimap: scene, cols, rows, rev, marks
    private Bitmap miniBmp;
    private String miniKey = "";
    private long miniFetched;

    /** Marcas do minimapa (a grade é buscada no motor quando a fase muda ou algo novo é explorado). */
    public void setMinimap(JSONObject m) {
        mini = m;
        invalidate();
    }

    static int miniColor(char ch) {
        switch (ch) {
            case '#': return 0xFFB8C0C8;   // parede / chão sólido
            case '=': return 0xFF8FA0B0;   // plataforma de mão única
            case '~': return 0xFF3A7BD5;   // água
            case ',': return 0x99707A80;   // chão (visto de cima)
            case '?': return 0xDD101014;   // não explorado
            default: return 0x55000000;    // vazio
        }
    }

    private Bitmap minimapBitmap(boolean explore) {
        if (mini == null) return null;
        String key = mini.optString("scene") + "|" + explore + "|" + (explore ? mini.optInt("rev") : 0);
        long now = System.currentTimeMillis();
        if (key.equals(miniKey) || (miniBmp != null && explore && key.startsWith(miniKey.split("\\|")[0]) && now - miniFetched < 300))
            return miniBmp;
        try {
            JSONObject r = new JSONObject(NativeBridge.gameCommand("{\"cmd\":\"minimap\",\"explored\":" + explore + "}"));
            int cols = r.optInt("cols"), rows = r.optInt("rows");
            String g = r.optString("grid");
            if (cols <= 0 || rows <= 0 || g.length() < cols * rows) return miniBmp;
            int[] px = new int[cols * rows];
            for (int i = 0; i < px.length; i++) px[i] = miniColor(g.charAt(i));
            miniBmp = Bitmap.createBitmap(px, cols, rows, Bitmap.Config.ARGB_8888);
            miniKey = key;
            miniFetched = now;
        } catch (Exception | UnsatisfiedLinkError e) {
            // editor sem jogo rodando
        }
        return miniBmp;
    }

    private static final int[] MARK_COLORS = {0, 0xFFFFD21F, 0xFFFF4D4D, 0xFFFFC83A, 0xFF5BE37A, 0xFF5AD8FF};

    /** Caixa do minimapa: até 2 lados de largura, 1 de altura (o lado é 22% da tela × tamanho). */
    private RectF minimapRect(JSONObject e) {
        float side = 0.22f * Math.min(getWidth(), getHeight()) * (float) e.optDouble("size", 1);
        float cols = mini != null ? mini.optInt("cols", 1) : 2, rows = mini != null ? mini.optInt("rows", 1) : 1;
        float aspect = Math.max(0.5f, Math.min(2f, cols / Math.max(1f, rows)));
        float w = side * aspect, h = side;   // largo: até 2 lados; alto: estreita
        float x = (float) e.optDouble("x") * getWidth(), y = (float) e.optDouble("y") * getHeight();
        x = Math.min(x, getWidth() - w);
        return new RectF(x, y, x + w, y + h);
    }

    private void drawMinimap(Canvas c, JSONObject e) {
        RectF r = minimapRect(e);
        fill.setColor(0x88000000);
        c.drawRect(r, fill);
        Bitmap b = minimapBitmap(e.optBoolean("explore", false));
        if (b != null) {
            // Mapa inteiro dentro da caixa, mantendo a proporção.
            float s = Math.min(r.width() / b.getWidth(), r.height() / b.getHeight());
            float mw = b.getWidth() * s, mh = b.getHeight() * s;
            float ox = r.left + (r.width() - mw) / 2, oy = r.top + (r.height() - mh) / 2;
            c.drawBitmap(b, new Rect(0, 0, b.getWidth(), b.getHeight()), new RectF(ox, oy, ox + mw, oy + mh), px);
            JSONArray marks = mini.optJSONArray("marks");
            float rad = Math.max(2.5f * density, s * 0.45f);
            for (int i = 0; marks != null && i < marks.length(); i++) {
                JSONArray m = marks.optJSONArray(i);
                int k = m.optInt(2);
                if (k <= 0 || k >= MARK_COLORS.length) continue;
                float mx = ox + (float) m.optDouble(0) * s, my = oy + (float) m.optDouble(1) * s;
                if (mx < r.left || mx > r.right || my < r.top || my > r.bottom) continue;
                fill.setColor(0xFF000000);
                c.drawCircle(mx, my, (k == 1 ? rad * 1.4f : rad) + density, fill);
                fill.setColor(MARK_COLORS[k]);
                c.drawCircle(mx, my, k == 1 ? rad * 1.4f : rad, fill);
            }
        } else {
            text.setTextSize(12 * density);
            text.setColor(0xFFCCCCCC);
            c.drawText("Minimapa", r.left + 6 * density, r.centerY(), text);
        }
        fill.setStyle(Paint.Style.STROKE);
        fill.setStrokeWidth(1.5f * density);
        fill.setColor(color(e.optString("color", "#ffffff"), Color.WHITE));
        c.drawRect(r, fill);
        fill.setStyle(Paint.Style.FILL);
    }

    // ---------------------------------------------------------------- números de dano
    private static final class Pop { float x, y; int v; boolean crit, onPlayer; long t0; }
    private final java.util.ArrayList<Pop> pops = new java.util.ArrayList<>();
    private final Paint popPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    /** pollGame.pops: [[x, y (fração da tela), valor, crítico, no jogador], ...] */
    public void addPops(JSONArray list) {
        long now = System.currentTimeMillis();
        for (int i = 0; list != null && i < list.length() && pops.size() < 60; i++) {
            JSONArray a = list.optJSONArray(i);
            if (a == null) continue;
            Pop p = new Pop();
            p.x = (float) a.optDouble(0); p.y = (float) a.optDouble(1); p.v = a.optInt(2);
            p.crit = a.optInt(3) != 0; p.onPlayer = a.optInt(4) != 0; p.t0 = now + (long) (Math.random() * 60);
            pops.add(p);
        }
        if (!pops.isEmpty()) invalidate();
    }

    private void drawPops(Canvas c) {
        long now = System.currentTimeMillis();
        popPaint.setTextAlign(Paint.Align.CENTER);
        popPaint.setFakeBoldText(true);
        for (java.util.Iterator<Pop> it = pops.iterator(); it.hasNext(); ) {
            Pop p = it.next();
            float k = (now - p.t0) / 800f;   // sobe e some em 0,8 s
            if (k >= 1) { it.remove(); continue; }
            if (k < 0) continue;
            float sz = (p.crit ? 24 : 17) * density * (k < 0.15f ? 0.6f + k / 0.15f * 0.4f : 1f);
            popPaint.setTextSize(sz);
            int alpha = (int) (255 * Math.min(1, (1 - k) * 2));
            float x = p.x * getWidth(), y = p.y * getHeight() - k * 40 * density;
            String s = p.crit ? p.v + "!" : String.valueOf(p.v);
            popPaint.setColor(Color.argb(alpha, 0, 0, 0));
            c.drawText(s, x + 1.5f * density, y + 1.5f * density, popPaint);
            popPaint.setColor(p.onPlayer ? Color.argb(alpha, 255, 90, 90) : p.crit ? Color.argb(alpha, 255, 210, 60)
                    : Color.argb(alpha, 255, 255, 255));
            c.drawText(s, x, y, popPaint);
        }
        if (!pops.isEmpty()) postInvalidateOnAnimation();
    }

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
        if ("minimap".equals(e.optString("kind"))) return minimapRect(e);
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
            case "level":
                return new String[]{data.optBoolean("rpg") ? "Nv " + data.optInt("level", 1)
                        + (data.optString("className").isEmpty() ? "" : "  " + data.optString("className")) : ""};
            case "mp":
                return new String[]{e.optString("label", "MP")};
            case "exp":
                return new String[]{e.optString("label", "EXP")};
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
                return new String[]{GameText.tr(project, lang, e.optString("text"))};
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

    /** Fase carregando em segundo plano (pollGame.hud.loading 0..1): "Carregando… 40%" acima da barra do motor. */
    private void drawLoading(Canvas c) {
        double ld = data.optDouble("loading", -1);
        if (ld < 0) return;
        String t = "Carregando… " + Math.round(ld * 100) + "%";
        text.setTextSize(16 * density);
        text.setColor(0xFFE8E2D6);
        c.drawText(t, (getWidth() - text.measureText(t)) / 2, getHeight() * 0.62f - 14 * density, text);
    }

    /**
     * FPS: arma na mão e munição (pollGame.hud.weapon) no alto, à direita: "Pistola  12 / 48",
     * com a barra de recarga enquanto recarrega e "∞" para reserva sem fim.
     */
    private void drawWeapon(Canvas c) {
        JSONObject w = data.optJSONObject("weapon");
        if (w == null) return;
        int mag = w.optInt("mag", -1), res = w.optInt("reserve", -1);
        String ammo = mag < 0 ? "∞" : mag + " / " + (res < 0 ? "∞" : String.valueOf(res));
        String name = w.optString("name") + (w.optInt("weapons", 1) > 1 ? "  🔁" : "");
        text.setFakeBoldText(true);
        text.setTextSize(22 * density);
        float aw = text.measureText(ammo);
        text.setFakeBoldText(false);
        text.setTextSize(13 * density);
        float nw = text.measureText(name);
        float pad = 10 * density, bw = Math.max(aw, nw) + 2 * pad, bh = 52 * density;
        float x = getWidth() - bw - 12 * density, y = 12 * density;
        fill.setColor(0x88000000);
        c.drawRoundRect(new RectF(x, y, x + bw, y + bh), 10 * density, 10 * density, fill);
        text.setColor(0xFFE0E6EE);
        c.drawText(name, x + pad, y + 17 * density, text);
        text.setFakeBoldText(true);
        text.setTextSize(22 * density);
        boolean empty = mag == 0;
        text.setColor(empty ? 0xFFFF6060 : 0xFFFFFFFF);
        c.drawText(ammo, x + pad, y + 42 * density, text);
        text.setFakeBoldText(false);
        double rl = w.optDouble("reload", -1);
        if (rl >= 0) {
            fill.setColor(0x55FFFFFF);
            c.drawRect(x + pad, y + bh - 6 * density, x + bw - pad, y + bh - 3 * density, fill);
            fill.setColor(0xFFFFD060);
            c.drawRect(x + pad, y + bh - 6 * density, x + pad + (float) ((bw - 2 * pad) * rl), y + bh - 3 * density, fill);
        }
    }

    /** Barra de vida do chefe no alto da tela (pollGame.hud.boss). */
    private void drawBoss(Canvas c) {
        JSONObject b = data.optJSONObject("boss");
        if (b == null) return;
        float w = getWidth() * 0.5f, h = 12 * density, x = (getWidth() - w) / 2, y = 14 * density;
        float frac = (float) Math.max(0, Math.min(1, b.optDouble("hp") / Math.max(1, b.optDouble("max", 1))));
        fill.setColor(0xAA000000);
        c.drawRect(x - 3 * density, y - 3 * density, x + w + 3 * density, y + h + 3 * density, fill);
        fill.setColor(b.optBoolean("enraged") ? 0xFFFF3030 : 0xFFD0303A);
        c.drawRect(x, y, x + w * frac, y + h, fill);
        text.setTextSize(13 * density);
        text.setColor(Color.WHITE);
        float tw = text.measureText(b.optString("name"));
        c.drawText(b.optString("name"), (getWidth() - tw) / 2, y + h + 15 * density, text);
    }

    /**
     * Horda (bullet heaven): tempo e abates no alto, no meio; os poderes automáticos aprendidos como ícones com
     * nível e a recarga (fatia escura), embaixo do tempo.
     */
    private void drawHorde(Canvas c) {
        if (!data.has("time") && !data.has("autoSkills")) return;
        float cx = getWidth() / 2f, y = 30 * density;
        if (data.has("time")) {
            int s = data.optInt("time");
            String t = String.format(java.util.Locale.US, "%02d:%02d", s / 60, s % 60);
            String k = "☠ " + data.optInt("kills");
            text.setTextSize(22 * density);
            text.setFakeBoldText(true);
            float tw = text.measureText(t);
            text.setTextSize(15 * density);
            float kw = text.measureText(k);
            float w = tw + kw + 34 * density, h = 34 * density;
            fill.setColor(0x88000000);
            c.drawRoundRect(new RectF(cx - w / 2, y - h + 8 * density, cx + w / 2, y + 8 * density), h / 2, h / 2, fill);
            text.setTextSize(22 * density);
            text.setColor(0xFFFFE6B0);
            c.drawText(t, cx - w / 2 + 14 * density, y, text);
            text.setTextSize(15 * density);
            text.setColor(0xFFE0D6C6);
            c.drawText(k, cx - w / 2 + 20 * density + tw, y - 2 * density, text);
            text.setFakeBoldText(false);
            y += 26 * density;
        }
        JSONArray a = data.optJSONArray("autoSkills");
        if (a == null || a.length() == 0) return;
        float r = 15 * density, gap = 8 * density;
        float x = cx - (a.length() * (2 * r + gap) - gap) / 2 + r;
        for (int i = 0; i < a.length(); i++, x += 2 * r + gap) {
            JSONObject o = a.optJSONObject(i);
            int col = color(o.optString("color", "#ffcc66"), 0xFFFFCC66);
            fill.setColor(0xAA000000);
            c.drawCircle(x, y + r, r + 2 * density, fill);
            fill.setColor((col & 0xFFFFFF) | 0x99000000);
            c.drawCircle(x, y + r, r, fill);
            float cd = (float) o.optDouble("cd", 0);
            if (cd > 0) {
                fill.setColor(0x99000000);
                c.drawArc(x - r, y, x + r, y + 2 * r, -90, 360 * cd, true, fill);
            }
            String ic = o.optString("icon");
            if (ic.isEmpty()) ic = o.optString("name", "?").substring(0, 1);
            text.setTextSize(r * 1.1f);
            text.setColor(Color.WHITE);
            float iw = text.measureText(ic);
            c.drawText(ic, x - iw / 2, y + r + r * 0.38f, text);
            int lv = o.optInt("level", 1);
            if (lv > 1) {
                text.setTextSize(10 * density);
                text.setColor(0xFFFFE6B0);
                c.drawText(String.valueOf(lv), x + r * 0.55f, y + 2 * r + 2 * density, text);
            }
        }
    }

    @Override
    protected void onDraw(Canvas c) {
        if (data.optDouble("loading", -1) >= 0) {   // carregando a fase: só o texto (o resto aparece depois)
            drawLoading(c);
            return;
        }
        drawPops(c);
        drawBoss(c);
        drawHorde(c);
        drawWeapon(c);
        for (int i = 0; i < elements.length(); i++) {
            JSONObject e = elements.optJSONObject(i);
            if (e == null) continue;
            float size = size(e);
            float x = (float) e.optDouble("x") * getWidth(), y = (float) e.optDouble("y") * getHeight();
            int col = color(e.optString("color", "#ffffff"), Color.WHITE);
            text.setTextSize(size);
            text.setColor(col);
            String kind = e.optString("kind");
            boolean bar = ("health".equals(kind) && "bar".equals(e.optString("style"))) || "mp".equals(kind) || "exp".equals(kind);
            if ("minimap".equals(kind)) {
                drawMinimap(c, e);
            } else if (bar) {
                double val = "mp".equals(kind) ? data.optDouble("mp", 0) : "exp".equals(kind) ? data.optDouble("exp", 0)
                        : data.optDouble("health", 0);
                double max = Math.max(1, "mp".equals(kind) ? data.optDouble("maxMp", 1) : "exp".equals(kind)
                        ? data.optDouble("expNext", 1) : data.optDouble("maxHealth", 1));
                float frac = (float) Math.max(0, Math.min(1, val / max));
                float w = size * 6, h = size * 0.7f;
                fill.setColor(0x99000000);
                c.drawRect(x, y, x + w, y + h, fill);
                fill.setColor(col);
                c.drawRect(x + 2, y + 2, x + 2 + (w - 4) * frac, y + h - 2, fill);
                // número por cima da barra (ex.: "Vida 90/111")
                text.setTextSize(h * 0.8f);
                text.setColor(Color.WHITE);
                c.drawText(lines(e)[0] + " " + (long) Math.floor(val) + "/" + (long) Math.round(max), x + 6, y + h * 0.78f, text);
                text.setTextSize(size);
                text.setColor(col);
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
