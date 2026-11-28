package com.motorgrafico.editor;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Diagrama da máquina de estados: cada estado é uma caixa, cada seta liga um estado a outro com a condição
 * escrita. Toque numa caixa para escolher; arraste para mudar de lugar (a posição fica guardada no estado).
 */
public class StateGraphView extends View {
    private JSONArray states = new JSONArray();
    private int selected = -1;
    private Ui.Callback<Integer> onSelect;
    private final Paint box = new Paint(Paint.ANTI_ALIAS_FLAG), line = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG), small = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final float dp;
    private int dragging = -1;
    private float downX, downY;
    private boolean moved;

    public StateGraphView(Context c) {
        super(c);
        dp = c.getResources().getDisplayMetrics().density;
        line.setStyle(Paint.Style.STROKE);
        line.setStrokeWidth(2 * dp);
        text.setColor(Ui.TEXT);
        text.setTextAlign(Paint.Align.CENTER);
        text.setTextSize(13 * dp);
        text.setFakeBoldText(true);
        small.setColor(0xFFFFD27A);
        small.setTextAlign(Paint.Align.CENTER);
        small.setTextSize(10.5f * dp);
    }

    public void set(JSONArray states, int selected, Ui.Callback<Integer> onSelect) {
        this.states = states;
        this.selected = selected;
        this.onSelect = onSelect;
        invalidate();
    }

    @Override
    protected void onMeasure(int w, int h) {
        setMeasuredDimension(MeasureSpec.getSize(w), (int) (280 * dp));
    }

    /** Centro do estado i (fração da área): guardado em "gx"/"gy" ou em círculo. */
    private float[] pos(int i) {
        JSONObject s = states.optJSONObject(i);
        int n = Math.max(1, states.length());
        double a = -Math.PI / 2 + 2 * Math.PI * i / n;
        float gx = (float) s.optDouble("gx", 0.5 + 0.33 * Math.cos(a));
        float gy = (float) s.optDouble("gy", 0.5 + 0.36 * Math.sin(a));
        return new float[]{gx * getWidth(), gy * getHeight()};
    }

    private RectF rectOf(int i) {
        float[] p = pos(i);
        float hw = 62 * dp, hh = 22 * dp;
        return new RectF(p[0] - hw, p[1] - hh, p[0] + hw, p[1] + hh);
    }

    static String condLabel(JSONObject t) {
        double v = t.optDouble("value", 0);
        String vs = Ui.fmt(v);
        switch (t.optString("when", "time")) {
            case "sees": return "vê o alvo" + (v > 0 ? " (" + vs + " tiles)" : "");
            case "notSees": return "não vê" + (v > 0 ? " / longe " + vs : "");
            case "near": return "perto (" + vs + ")";
            case "far": return "longe (" + vs + ")";
            case "time": return vs + " s no estado";
            case "hpBelow": return "vida ≤ " + vs + "%";
            case "hurt": return "levou dano";
            case "noTarget": return "sem alvo";
            case "atHome": return "chegou em casa";
            case "chance": return "sorte " + vs + "%/s";
            case "var": return t.optString("var") + " ≥ " + vs;
            default: return "?";
        }
    }

    private int indexOf(String id) {
        for (int i = 0; i < states.length(); i++) if (states.optJSONObject(i).optString("id").equals(id)) return i;
        return -1;
    }

    @Override
    protected void onDraw(Canvas c) {
        c.drawColor(0xFF15161A);
        int n = states.length();
        // Setas primeiro (por baixo das caixas). Ida e volta entre os mesmos estados: curvas para lados opostos.
        for (int i = 0; i < n; i++) {
            JSONArray tr = states.optJSONObject(i).optJSONArray("transitions");
            if (tr == null) continue;
            for (int k = 0; k < tr.length(); k++) {
                JSONObject t = tr.optJSONObject(k);
                int j = indexOf(t.optString("to"));
                if (j < 0 || j == i) continue;
                float[] a = pos(i), b = pos(j);
                float dx = b[0] - a[0], dy = b[1] - a[1], len = (float) Math.hypot(dx, dy);
                if (len < 1) continue;
                float nx = -dy / len, ny = dx / len, bend = 22 * dp;
                float mx = (a[0] + b[0]) / 2 + nx * bend, my = (a[1] + b[1]) / 2 + ny * bend;
                line.setColor(i == selected ? 0xFFFFD21F : 0xAA9AB4FF);
                Path p = new Path();
                p.moveTo(a[0], a[1]);
                p.quadTo(mx, my, b[0], b[1]);
                c.drawPath(p, line);
                // Ponta da seta perto da caixa de destino.
                float tx = b[0] - (b[0] - mx) / (float) Math.hypot(b[0] - mx, b[1] - my) * 30 * dp;
                float ty = b[1] - (b[1] - my) / (float) Math.hypot(b[0] - mx, b[1] - my) * 30 * dp;
                float ux = (b[0] - mx), uy = (b[1] - my), ul = (float) Math.hypot(ux, uy);
                ux /= ul; uy /= ul;
                Path head = new Path();
                head.moveTo(tx, ty);
                head.lineTo(tx - ux * 10 * dp - uy * 6 * dp, ty - uy * 10 * dp + ux * 6 * dp);
                head.moveTo(tx, ty);
                head.lineTo(tx - ux * 10 * dp + uy * 6 * dp, ty - uy * 10 * dp - ux * 6 * dp);
                c.drawPath(head, line);
                c.drawText(condLabel(t), mx, my - 3 * dp, small);
            }
        }
        for (int i = 0; i < n; i++) {
            JSONObject s = states.optJSONObject(i);
            RectF r = rectOf(i);
            box.setStyle(Paint.Style.FILL);
            box.setColor(i == selected ? 0xFF3A4A7A : Ui.PANEL);
            c.drawRoundRect(r, 10 * dp, 10 * dp, box);
            box.setStyle(Paint.Style.STROKE);
            box.setStrokeWidth((i == 0 ? 3 : 1.5f) * dp);
            box.setColor(i == selected ? 0xFFFFD21F : i == 0 ? 0xFF6FD08C : 0xFF9A9CA6);
            c.drawRoundRect(r, 10 * dp, 10 * dp, box);
            c.drawText(s.optString("name"), r.centerX(), r.centerY() - 2 * dp, text);
            small.setColor(0xFFB8BAC4);
            c.drawText(StateMachineDialog.actLabel(s.optString("act")) + (i == 0 ? " · início" : ""), r.centerX(),
                    r.centerY() + 13 * dp, small);
            small.setColor(0xFFFFD27A);
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                dragging = -1;
                for (int i = states.length() - 1; i >= 0; i--) if (rectOf(i).contains(x, y)) { dragging = i; break; }
                downX = x; downY = y; moved = false;
                if (dragging >= 0) getParent().requestDisallowInterceptTouchEvent(true);
                return true;
            case MotionEvent.ACTION_MOVE:
                if (dragging >= 0 && (moved || Math.hypot(x - downX, y - downY) > 8 * dp)) {
                    moved = true;
                    JSONObject s = states.optJSONObject(dragging);
                    Proj.put(s, "gx", Math.max(0.1, Math.min(0.9, x / Math.max(1, getWidth()))));
                    Proj.put(s, "gy", Math.max(0.08, Math.min(0.92, y / Math.max(1, getHeight()))));
                    invalidate();
                }
                return true;
            case MotionEvent.ACTION_UP:
                if (dragging >= 0 && onSelect != null) onSelect.on(dragging);
                dragging = -1;
                return true;
            default:
                return true;
        }
    }
}
