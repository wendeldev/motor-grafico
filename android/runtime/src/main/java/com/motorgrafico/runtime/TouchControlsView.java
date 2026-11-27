package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.MotionEvent;
import android.view.View;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * Botões touch do jogo, configurados no projeto ("touchControls": label, action, x, y, r
 * normalizados pela tela). Suporta vários dedos ao mesmo tempo (andar + pular) e deslizar
 * o dedo de um botão para outro.
 */
public class TouchControlsView extends View {
    static final class Button {
        String label, action;
        float x, y, r;     // normalizados
        float px, py, pr;  // pixels
        int pressedBy;     // quantos dedos estão sobre o botão
    }

    private final List<Button> buttons = new ArrayList<>();
    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    // pointerId -> botão atual (índice) ; -1 = nenhum
    private final int[] pointerButton = new int[16];

    public TouchControlsView(Context ctx) {
        super(ctx);
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(3 * ctx.getResources().getDisplayMetrics().density);
        stroke.setColor(0xCCFFFFFF);
        text.setColor(0xFFFFFFFF);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
        for (int i = 0; i < pointerButton.length; i++) pointerButton[i] = -1;
    }

    /** Lê os botões do JSON do projeto. */
    public void setControls(JSONArray controls) {
        releaseAll();
        buttons.clear();
        if (controls != null) {
            for (int i = 0; i < controls.length(); i++) {
                JSONObject o = controls.optJSONObject(i);
                if (o == null) continue;
                Button b = new Button();
                b.label = o.optString("label", "?");
                b.action = o.optString("action", "action1");
                b.x = (float) o.optDouble("x", 0.5);
                b.y = (float) o.optDouble("y", 0.8);
                b.r = (float) o.optDouble("r", 0.08);
                buttons.add(b);
            }
        }
        layoutButtons();
        invalidate();
    }

    private void layoutButtons() {
        int w = getWidth(), h = getHeight();
        float m = Math.min(w, h);
        for (Button b : buttons) {
            b.px = b.x * w;
            b.py = b.y * h;
            b.pr = b.r * m;
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        layoutButtons();
    }

    @Override
    protected void onDraw(Canvas c) {
        for (Button b : buttons) {
            fill.setColor(b.pressedBy > 0 ? 0x99FFFFFF : 0x55000000);
            c.drawCircle(b.px, b.py, b.pr, fill);
            c.drawCircle(b.px, b.py, b.pr, stroke);
            text.setTextSize(b.pr * 0.8f);
            c.drawText(b.label, b.px, b.py + b.pr * 0.28f, text);
        }
    }

    private int hit(float x, float y) {
        int best = -1;
        float bestD = Float.MAX_VALUE;
        for (int i = 0; i < buttons.size(); i++) {
            Button b = buttons.get(i);
            float dx = x - b.px, dy = y - b.py;
            float d = (float) Math.sqrt(dx * dx + dy * dy);
            // Área de toque 25% maior que o desenho: mais fácil acertar sem olhar.
            if (d <= b.pr * 1.25f && d < bestD) {
                bestD = d;
                best = i;
            }
        }
        return best;
    }

    private void setPointer(int pointerId, int button) {
        if (pointerId < 0 || pointerId >= pointerButton.length) return;
        int old = pointerButton[pointerId];
        if (old == button) return;
        if (old >= 0) {
            Button b = buttons.get(old);
            b.pressedBy--;
            if (b.pressedBy == 0) NativeBridge.setInput(b.action, false);
        }
        if (button >= 0) {
            Button b = buttons.get(button);
            b.pressedBy++;
            if (b.pressedBy == 1) NativeBridge.setInput(b.action, true);
        }
        pointerButton[pointerId] = button;
        invalidate();
    }

    public void releaseAll() {
        for (int i = 0; i < pointerButton.length; i++) {
            if (pointerButton[i] >= 0 && pointerButton[i] < buttons.size()) setPointer(i, -1);
            pointerButton[i] = -1;
        }
        for (Button b : buttons) b.pressedBy = 0;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                setPointer(e.getPointerId(idx), hit(e.getX(idx), e.getY(idx)));
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) setPointer(e.getPointerId(i), hit(e.getX(i), e.getY(i)));
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                setPointer(e.getPointerId(idx), -1);
                break;
            case MotionEvent.ACTION_CANCEL:
                releaseAll();
                break;
            default:
                break;
        }
        return true;
    }
}
