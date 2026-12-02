package com.motorgrafico.editor;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Miniatura da tela do jogo (proporção do tablet) com os botões touch.
 * Tocar seleciona um botão; arrastar move o botão selecionado.
 */
public class ControlsPreviewView extends View {
    private JSONArray buttons = new JSONArray();
    private int selected = -1;
    private float aspect = 16f / 10f;
    private Ui.Callback<Integer> onSelect;
    private Runnable onMoved;
    private final Paint frame = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private boolean dragging;

    public ControlsPreviewView(Context c) {
        super(c);
        frame.setColor(0xFF4A90C8);
        ring.setStyle(Paint.Style.STROKE);
        ring.setStrokeWidth(Ui.dp(c, 2));
        text.setColor(0xFFFFFFFF);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
        android.util.DisplayMetrics dm = c.getResources().getDisplayMetrics();
        aspect = Math.max(dm.widthPixels, dm.heightPixels) / (float) Math.min(dm.widthPixels, dm.heightPixels);
    }

    public void set(JSONArray b, int sel, Ui.Callback<Integer> onSelect, Runnable onMoved) {
        buttons = b;
        selected = sel;
        this.onSelect = onSelect;
        this.onMoved = onMoved;
        invalidate();
    }

    @Override
    protected void onMeasure(int w, int h) {
        int width = MeasureSpec.getSize(w);
        if (width <= 0) width = Ui.dp(getContext(), 400);
        setMeasuredDimension(width, (int) (width / aspect));
    }

    @Override
    protected void onDraw(Canvas c) {
        c.drawRect(0, 0, getWidth(), getHeight(), frame);
        float m = Math.min(getWidth(), getHeight());
        for (int i = 0; i < buttons.length(); i++) {
            JSONObject b = buttons.optJSONObject(i);
            float x = (float) b.optDouble("x") * getWidth(), y = (float) b.optDouble("y") * getHeight();
            float r = (float) b.optDouble("r") * m;
            fill.setColor(i == selected ? 0xCCFFD21F : 0x66000000);
            c.drawCircle(x, y, r, fill);
            ring.setColor(i == selected ? 0xFFFFD21F : 0xCCFFFFFF);
            c.drawCircle(x, y, r, ring);
            if ("stick".equals(b.optString("kind"))) {   // joystick: base + bolinha no centro
                c.drawCircle(x, y, r * 0.42f, ring);
                continue;
            }
            text.setTextSize(r * 0.8f);
            c.drawText(b.optString("label"), x, y + r * 0.28f, text);
        }
    }

    private int hit(float x, float y) {
        float m = Math.min(getWidth(), getHeight());
        for (int i = buttons.length() - 1; i >= 0; i--) {
            JSONObject b = buttons.optJSONObject(i);
            float dx = x - (float) b.optDouble("x") * getWidth(), dy = y - (float) b.optDouble("y") * getHeight();
            float r = (float) b.optDouble("r") * m * 1.2f;
            if (dx * dx + dy * dy <= r * r) return i;
        }
        return -1;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN: {
                int h = hit(e.getX(), e.getY());
                dragging = h >= 0;
                if (h >= 0 && h != selected) {
                    selected = h;
                    invalidate();
                }
                getParent().requestDisallowInterceptTouchEvent(true);
                return true;
            }
            case MotionEvent.ACTION_MOVE:
                if (dragging && selected >= 0) {
                    JSONObject b = buttons.optJSONObject(selected);
                    Proj.put(b, "x", Math.round(Math.max(0, Math.min(1, e.getX() / getWidth())) * 100) / 100.0);
                    Proj.put(b, "y", Math.round(Math.max(0, Math.min(1, e.getY() / getHeight())) * 100) / 100.0);
                    invalidate();
                }
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                getParent().requestDisallowInterceptTouchEvent(false);
                if (selected >= 0 && onSelect != null) onSelect.on(selected);
                if (dragging && onMoved != null) onMoved.run();
                dragging = false;
                return true;
            default:
                return true;
        }
    }
}
