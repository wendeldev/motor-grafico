package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.os.SystemClock;
import android.text.Layout;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Menu de subir de nível (bullet heaven): o jogo pausa e aparecem até 4 cartas — aprender ou evoluir um poder, ou
 * uma passiva. As cartas entram animadas (uma depois da outra), brilham na cor do poder e a escolhida pisca antes
 * de fechar. Toque, ou no controle/teclado: ◀ ▶ escolhem e A/Enter confirma.
 */
public class LevelUpView extends View {
    public interface Listener {
        void onChoose(int index);
    }

    private static final class Card {
        String kind, name, desc, icon;
        int level, color;
        boolean isNew;
        RectF rect = new RectF();
        StaticLayout descLayout;
    }

    private final float dp;
    private Card[] cards = new Card[0];
    private int level;
    private int pending;
    private String key = "";
    private long shownAt;
    private int focus = -1;
    private int chosen = -1;
    private long chosenAt;
    private int pressed = -1;
    private Listener listener;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final TextPaint title = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final TextPaint text = new TextPaint(Paint.ANTI_ALIAS_FLAG);
    private final TextPaint small = new TextPaint(Paint.ANTI_ALIAS_FLAG);

    public LevelUpView(Context ctx) {
        super(ctx);
        dp = ctx.getResources().getDisplayMetrics().density;
        stroke.setStyle(Paint.Style.STROKE);
        title.setTextAlign(Paint.Align.CENTER);
        title.setTypeface(Typeface.create(Typeface.SERIF, Typeface.BOLD));
        text.setTextAlign(Paint.Align.CENTER);
        small.setTextAlign(Paint.Align.CENTER);
        setFocusable(true);
        setVisibility(GONE);
    }

    public void setListener(Listener l) {
        listener = l;
    }

    /** pollGame.levelUp ({level, pending, options:[{kind,name,desc,icon,level,new,color}]}) ou null. */
    public void update(JSONObject lu) {
        if (lu == null) {
            if (getVisibility() != GONE && chosen < 0) setVisibility(GONE);
            if (chosen >= 0 && SystemClock.uptimeMillis() - chosenAt > 260) { chosen = -1; setVisibility(GONE); }
            key = "";
            return;
        }
        String k = lu.toString();
        if (k.equals(key) && getVisibility() == VISIBLE) return;
        key = k;
        level = lu.optInt("level", 1);
        pending = lu.optInt("pending", 1);
        JSONArray ops = lu.optJSONArray("options");
        int n = ops == null ? 0 : Math.min(4, ops.length());
        cards = new Card[n];
        for (int i = 0; i < n; i++) {
            JSONObject o = ops.optJSONObject(i);
            Card c = new Card();
            c.kind = o.optString("kind");
            c.name = o.optString("name");
            c.desc = o.optString("desc");
            c.icon = o.optString("icon");
            c.level = o.optInt("level", 1);
            c.isNew = o.optBoolean("new");
            try {
                c.color = Color.parseColor(o.optString("color", "#ffcc66"));
            } catch (IllegalArgumentException e) {
                c.color = 0xFFFFCC66;
            }
            cards[i] = c;
        }
        shownAt = SystemClock.uptimeMillis();
        focus = -1;
        chosen = -1;
        pressed = -1;
        setVisibility(VISIBLE);
        layoutCards();
        postInvalidateOnAnimation();
    }

    public boolean isShowing() {
        return getVisibility() == VISIBLE && cards.length > 0 && chosen < 0;
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        layoutCards();
    }

    private void layoutCards() {
        int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0 || cards.length == 0) return;
        float gap = 18 * dp;
        float cw = Math.min(260 * dp, (w - gap * (cards.length + 1)) / cards.length);
        float ch = Math.min(h * 0.6f, Math.max(cw * 1.3f, 300 * dp));
        ch = Math.min(ch, h * 0.66f);
        float total = cards.length * cw + (cards.length - 1) * gap;
        float x0 = (w - total) / 2f, y0 = h * 0.30f;
        for (int i = 0; i < cards.length; i++) {
            Card c = cards[i];
            c.rect.set(x0 + i * (cw + gap), y0, x0 + i * (cw + gap) + cw, y0 + ch);
            text.setTextSize(14 * dp);
            c.descLayout = new StaticLayout(c.desc, text, (int) (cw - 28 * dp), Layout.Alignment.ALIGN_NORMAL, 1.15f, 0, false);
        }
    }

    private static int mix(int a, int b, float k) {
        int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255, br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
        return 0xFF000000 | ((int) (ar + (br - ar) * k) << 16) | ((int) (ag + (bg - ag) * k) << 8) | (int) (ab + (bb - ab) * k);
    }

    private static int alpha(int c, float a) {
        return (Math.max(0, Math.min(255, (int) (a * 255))) << 24) | (c & 0xFFFFFF);
    }

    @Override
    protected void onDraw(Canvas cv) {
        if (cards.length == 0) return;
        long now = SystemClock.uptimeMillis();
        float t = (now - shownAt) / 1000f;
        int w = getWidth(), h = getHeight();
        float appear = Math.min(1f, t / 0.25f);
        // Fundo: escurece o jogo, com uma luz dourada no alto.
        fill.setShader(null);
        fill.setColor(alpha(0xFF05060C, 0.78f * appear));
        cv.drawRect(0, 0, w, h, fill);
        fill.setShader(new RadialGradient(w / 2f, h * 0.16f, Math.max(w, h) * 0.55f,
                alpha(0xFFFFC870, 0.22f * appear), 0x00000000, Shader.TileMode.CLAMP));
        cv.drawRect(0, 0, w, h, fill);
        fill.setShader(null);
        // Título.
        float ts = 44 * dp * (0.85f + 0.15f * easeOut(Math.min(1f, t / 0.35f)));
        title.setTextSize(ts);
        title.setShadowLayer(18 * dp, 0, 0, alpha(0xFFFFB347, 0.9f * appear));
        title.setColor(alpha(0xFFFFE2A0, appear));
        cv.drawText("NÍVEL " + level, w / 2f, h * 0.15f, title);
        title.setShadowLayer(0, 0, 0, 0);
        small.setTextSize(15 * dp);
        small.setColor(alpha(0xFFCFC6B4, appear));
        small.setLetterSpacing(0.12f);
        cv.drawText(pending > 1 ? "ESCOLHA UMA BÊNÇÃO  ·  MAIS " + (pending - 1) + " DEPOIS" : "ESCOLHA UMA BÊNÇÃO",
                w / 2f, h * 0.15f + 30 * dp, small);
        small.setLetterSpacing(0);
        for (int i = 0; i < cards.length; i++) drawCard(cv, cards[i], i, t, now);
        boolean animating = t < 1.2f || chosen >= 0 || true;   // brilho pulsando enquanto aberto
        if (animating && getVisibility() == VISIBLE) postInvalidateOnAnimation();
    }

    private static float easeOut(float k) {
        return 1 - (1 - k) * (1 - k) * (1 - k);
    }

    private void drawCard(Canvas cv, Card c, int i, float t, long now) {
        float k = easeOut(Math.max(0f, Math.min(1f, (t - 0.08f * i) / 0.32f)));
        if (k <= 0) return;
        RectF r = new RectF(c.rect);
        float lift = (1 - k) * 60 * dp;
        boolean hot = i == focus || i == pressed;
        float scale = hot ? 1.04f : 1f;
        if (chosen == i) scale = 1.06f + 0.04f * (float) Math.sin((now - chosenAt) / 40.0);
        float cx = r.centerX(), cy = r.centerY();
        r.set(cx - r.width() / 2 * scale, cy - r.height() / 2 * scale + lift, cx + r.width() / 2 * scale, cy + r.height() / 2 * scale + lift);
        float alphaK = chosen >= 0 && chosen != i ? 0.35f : k;
        float rad = 18 * dp;
        float pulse = 0.55f + 0.45f * (float) Math.sin(t * 3.2 + i * 1.1);
        // Brilho em volta.
        stroke.setStrokeWidth(3 * dp);
        stroke.setColor(alpha(c.color, alphaK * (hot ? 1f : 0.85f)));
        stroke.setShadowLayer((hot ? 22 : 12 + 6 * pulse) * dp, 0, 0, alpha(c.color, alphaK));
        // Corpo: cor do poder no alto, escurecendo para baixo.
        fill.setShader(new LinearGradient(0, r.top, 0, r.bottom, alpha(mix(c.color, 0xFF000000, 0.45f), alphaK),
                alpha(0xFF100E16, alphaK * 0.97f), Shader.TileMode.CLAMP));
        cv.drawRoundRect(r, rad, rad, fill);
        fill.setShader(null);
        cv.drawRoundRect(r, rad, rad, stroke);
        stroke.setShadowLayer(0, 0, 0, 0);
        // Selo: NOVO ou Nv a → b.
        String badge = "heal".equals(c.kind) ? "" : c.isNew ? "NOVO" : "Nv " + (c.level - 1) + " → " + c.level;
        if (!badge.isEmpty()) {
            small.setTextSize(12 * dp);
            small.setTypeface(Typeface.DEFAULT_BOLD);
            float bw = small.measureText(badge) + 16 * dp, bh = 22 * dp;
            RectF b = new RectF(r.right - bw - 10 * dp, r.top + 10 * dp, r.right - 10 * dp, r.top + 10 * dp + bh);
            fill.setColor(alpha(c.isNew ? c.color : 0xFF2A2633, alphaK));
            cv.drawRoundRect(b, bh / 2, bh / 2, fill);
            small.setColor(alpha(c.isNew ? 0xFF1A1208 : 0xFFF0E6D2, alphaK));
            cv.drawText(badge, b.centerX(), b.centerY() + 4 * dp, small);
            small.setTypeface(Typeface.DEFAULT);
        }
        // Ícone num círculo brilhante.
        float ir = Math.min(38 * dp, r.width() * 0.2f);
        float icy = r.top + 30 * dp + ir;
        fill.setShader(new RadialGradient(cx, icy, ir * 1.6f, alpha(c.color, alphaK * (0.55f + 0.25f * pulse)), 0x00000000,
                Shader.TileMode.CLAMP));
        cv.drawCircle(cx, icy, ir * 1.6f, fill);
        fill.setShader(new RadialGradient(cx, icy - ir * 0.3f, ir * 1.2f, alpha(mix(c.color, 0xFFFFFFFF, 0.35f), alphaK),
                alpha(mix(c.color, 0xFF000000, 0.5f), alphaK), Shader.TileMode.CLAMP));
        cv.drawCircle(cx, icy, ir, fill);
        fill.setShader(null);
        stroke.setStrokeWidth(2 * dp);
        stroke.setColor(alpha(0xFFFFFFFF, alphaK * 0.6f));
        cv.drawCircle(cx, icy, ir, stroke);
        text.setTextSize(ir * 1.05f);
        text.setColor(alpha(0xFFFFFFFF, alphaK));
        String icon = c.icon == null || c.icon.isEmpty() ? (c.name.isEmpty() ? "?" : c.name.substring(0, 1)) : c.icon;
        cv.drawText(icon, cx, icy + ir * 0.36f, text);
        // Nome, tipo e descrição.
        float y = icy + ir + 30 * dp;
        text.setTextSize(19 * dp);
        text.setTypeface(Typeface.create(Typeface.SERIF, Typeface.BOLD));
        text.setColor(alpha(0xFFFFF4DE, alphaK));
        cv.drawText(c.name, cx, y, text);
        text.setTypeface(Typeface.DEFAULT);
        small.setTextSize(11 * dp);
        small.setLetterSpacing(0.15f);
        small.setColor(alpha(mix(c.color, 0xFFFFFFFF, 0.3f), alphaK));
        String kindLabel = "passive".equals(c.kind) ? "PASSIVA" : "heal".equals(c.kind) ? "RECOMPENSA" : "PODER";
        cv.drawText(kindLabel, cx, y + 20 * dp, small);
        small.setLetterSpacing(0);
        if (c.descLayout != null) {
            cv.save();
            cv.translate(r.left + 14 * dp + (r.width() - 28 * dp) / 2f, y + 36 * dp);
            text.setTextSize(14 * dp);
            text.setColor(alpha(0xFFD9D2C4, alphaK));
            c.descLayout.draw(cv);
            cv.restore();
        }
        // Rodapé: "Toque para escolher" na carta em foco.
        if (hot && chosen < 0) {
            small.setTextSize(12 * dp);
            small.setColor(alpha(0xFFFFFFFF, 0.7f));
            cv.drawText("toque para escolher", cx, r.bottom - 14 * dp, small);
        }
    }

    private int cardAt(float x, float y) {
        for (int i = 0; i < cards.length; i++) if (cards[i].rect.contains(x, y)) return i;
        return -1;
    }

    private void choose(int i) {
        if (i < 0 || i >= cards.length || chosen >= 0) return;
        // Meio segundo depois de abrir: um toque que já estava acontecendo (joystick, ataque) não escolhe sem querer.
        if (SystemClock.uptimeMillis() - shownAt < 450) return;
        chosen = i;
        chosenAt = SystemClock.uptimeMillis();
        invalidate();
        final int idx = i;
        postDelayed(new Runnable() {
            @Override
            public void run() {
                if (listener != null) listener.onChoose(idx);
            }
        }, 220);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (!isShowing()) return getVisibility() == VISIBLE;
        int i = cardAt(e.getX(), e.getY());
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                pressed = i;
                if (i >= 0) focus = i;
                invalidate();
                return true;
            case MotionEvent.ACTION_MOVE:
                if (i != pressed) { pressed = i; if (i >= 0) focus = i; invalidate(); }
                return true;
            case MotionEvent.ACTION_UP:
                if (i >= 0 && i == pressed) choose(i);
                pressed = -1;
                invalidate();
                return true;
            default:
                pressed = -1;
                return true;
        }
    }

    /** Controle/teclado: ◀ ▶ (ou ▲ ▼) mudam a carta; confirmar escolhe. Retorna true se usou. */
    public boolean key(String action, boolean confirm) {
        if (!isShowing()) return false;
        if (confirm) {
            if (focus < 0) focus = 0;
            else choose(focus);
        } else if ("left".equals(action) || "up".equals(action)) {
            focus = focus <= 0 ? cards.length - 1 : focus - 1;
        } else if ("right".equals(action) || "down".equals(action)) {
            focus = focus < 0 || focus >= cards.length - 1 ? 0 : focus + 1;
        }
        invalidate();
        return true;
    }
}
