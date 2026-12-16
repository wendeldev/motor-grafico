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
 * o dedo de um botão para outro. Um controle com "kind":"stick" é um joystick analógico: o dedo arrasta a
 * "bolinha" dentro da base e o jogo anda em qualquer ângulo, com velocidade pela distância do centro.
 */
public class TouchControlsView extends View {
    static final class Button {
        String label, action;
        boolean stick;     // joystick analógico
        float kx, ky;      // bolinha do joystick: deslocamento de -1 a 1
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
    // pointerId -> joystick que o dedo está arrastando ; -1 = nenhum
    private final int[] pointerStick = new int[16];
    // Primeira pessoa: o dedo que tocou numa área livre arrasta o olhar (mira no centro da tela).
    private boolean firstPerson;
    private int lookPointer = -1;
    private float lookX, lookY;
    private final Paint cross = new Paint(Paint.ANTI_ALIAS_FLAG);

    public TouchControlsView(Context ctx) {
        super(ctx);
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(3 * ctx.getResources().getDisplayMetrics().density);
        stroke.setColor(0xCCFFFFFF);
        text.setColor(0xFFFFFFFF);
        text.setTextAlign(Paint.Align.CENTER);
        text.setFakeBoldText(true);
        for (int i = 0; i < pointerButton.length; i++) pointerButton[i] = -1;
        for (int i = 0; i < pointerStick.length; i++) pointerStick[i] = -1;
        cross.setStyle(Paint.Style.STROKE);
        cross.setStrokeWidth(2.5f * ctx.getResources().getDisplayMetrics().density);
        cross.setColor(0xDDFFFFFF);
    }

    /** Liga a mira e o "arrastar para olhar" (fase em primeira pessoa). */
    public void setFirstPerson(boolean on) {
        if (on == firstPerson) return;
        firstPerson = on;
        lookPointer = -1;
        invalidate();
    }

    /**
     * Arrasto em pixels -> fração da largura da tela (o motor gira 180° por largura inteira, vezes a sensibilidade).
     * Puro, para o teste.
     */
    static float[] lookDelta(float dxPx, float dyPx, float width) {
        if (width <= 0) return new float[] {0, 0};
        return new float[] {dxPx / width, dyPx / width};
    }

    private void sendLook(float dxPx, float dyPx) {
        float[] d = lookDelta(dxPx, dyPx, getWidth());
        if (d[0] == 0 && d[1] == 0) return;
        NativeBridge.gameCommand("{\"cmd\":\"look\",\"dx\":" + d[0] + ",\"dy\":" + d[1] + "}");
    }

    /**
     * Deslocamento do joystick a partir do toque (px, py) relativo ao centro, em raios: limitado ao círculo
     * (comprimento máximo 1). Puro, para o teste.
     */
    static float[] stickVector(float dx, float dy, float radius) {
        if (radius <= 0) return new float[] {0, 0};
        float x = dx / radius, y = dy / radius;
        float len = (float) Math.sqrt(x * x + y * y);
        if (len > 1) { x /= len; y /= len; }
        return new float[] {x, y};
    }

    // Poderes: recarga (0..1 restante) e se está pronto, por ação ("skill1"...).
    private final java.util.Map<String, float[]> skillState = new java.util.HashMap<>();
    private final java.util.Map<String, String> skillIcon = new java.util.HashMap<>();
    private final java.util.Set<String> hiddenActions = new java.util.HashSet<>();
    private final Paint cdPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

    /** pollGame.hud.skills: [{action, cd, ready, locked, unlock}] — desenha a recarga nos botões de poder. */
    public void setSkillState(JSONArray list) {
        boolean changed = false;
        for (int i = 0; list != null && i < list.length(); i++) {
            JSONObject o = list.optJSONObject(i);
            if (o == null) continue;
            float[] v = {(float) o.optDouble("cd", 0), o.optBoolean("ready", true) ? 1 : 0, o.optBoolean("locked") ? 1 : 0,
                    o.optString("id").isEmpty() ? 1 : 0, o.optInt("unlock", 1)};
            String action = o.optString("action");
            float[] old = skillState.get(action);
            if (old == null || old[0] != v[0] || old[1] != v[1] || old[2] != v[2] || old[3] != v[3]) changed = true;
            skillState.put(action, v);
            // Ícone do poder no botão (modo escolhas: o botão mostra o poder aprendido) e nível.
            String icon = o.optString("icon", "");
            int lv = o.optInt("level", 0);
            String shown = icon.isEmpty() ? "" : icon + (lv > 1 ? "\u00b7" + lv : "");
            if (!shown.equals(skillIcon.containsKey(action) ? skillIcon.get(action) : "")) changed = true;
            if (shown.isEmpty()) skillIcon.remove(action); else skillIcon.put(action, shown);
            boolean hide = o.optBoolean("hidden", false);
            if (hide != hiddenActions.contains(action)) {
                changed = true;
                if (hide) {
                    hiddenActions.add(action);
                    for (Button b : buttons) if (b.action.equals(action) && b.pressedBy > 0) releaseAll();
                } else {
                    hiddenActions.remove(action);
                }
            }
        }
        if (changed) invalidate();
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
                b.stick = "stick".equals(o.optString("kind", "button"));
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
        if (firstPerson) {   // mira: cruz pequena no centro, com contorno escuro para aparecer no céu claro
            float cx = getWidth() * 0.5f, cy = getHeight() * 0.5f, a = 9 * getResources().getDisplayMetrics().density;
            float g = a * 0.35f;
            for (int k = 0; k < 2; k++) {
                cross.setColor(k == 0 ? 0x88000000 : 0xEEFFFFFF);
                cross.setStrokeWidth((k == 0 ? 4.5f : 2.2f) * getResources().getDisplayMetrics().density);
                c.drawLine(cx - a, cy, cx - g, cy, cross);
                c.drawLine(cx + g, cy, cx + a, cy, cross);
                c.drawLine(cx, cy - a, cx, cy - g, cross);
                c.drawLine(cx, cy + g, cx, cy + a, cross);
            }
        }
        for (Button b : buttons) {
            if (b.stick) {
                fill.setColor(0x44000000);
                c.drawCircle(b.px, b.py, b.pr, fill);
                c.drawCircle(b.px, b.py, b.pr, stroke);
                float kx = b.px + b.kx * b.pr, ky = b.py + b.ky * b.pr;
                fill.setColor(b.pressedBy > 0 ? 0xCCFFFFFF : 0x88FFFFFF);
                c.drawCircle(kx, ky, b.pr * 0.42f, fill);
                c.drawCircle(kx, ky, b.pr * 0.42f, stroke);
                continue;
            }
            if (hiddenActions.contains(b.action)) continue;   // poder ainda não aprendido
            fill.setColor(b.pressedBy > 0 ? 0x99FFFFFF : 0x55000000);
            c.drawCircle(b.px, b.py, b.pr, fill);
            c.drawCircle(b.px, b.py, b.pr, stroke);
            float[] st = skillState.get(b.action);
            String icon = skillIcon.get(b.action);
            String label = icon != null ? icon : b.label;
            text.setTextSize(b.pr * (icon != null && label.length() > 2 ? 0.55f : 0.8f));
            if (st != null && st[3] > 0) text.setAlpha(70);   // botão sem poder
            c.drawText(label, b.px, b.py + b.pr * 0.28f, text);
            text.setAlpha(255);
            if (st != null && st[3] == 0) {
                if (st[2] > 0) {          // bloqueado pelo nível: escuro com o nível
                    cdPaint.setColor(0xAA000000);
                    c.drawCircle(b.px, b.py, b.pr, cdPaint);
                    text.setTextSize(b.pr * 0.45f);
                    c.drawText("Nv " + (int) st[4], b.px, b.py + b.pr * 0.75f, text);
                } else if (st[0] > 0) {   // recarga: fatia escura que diminui
                    cdPaint.setColor(0x99000000);
                    c.drawArc(b.px - b.pr, b.py - b.pr, b.px + b.pr, b.py + b.pr, -90, 360 * st[0], true, cdPaint);
                } else if (st[1] == 0) {  // sem MP
                    cdPaint.setColor(0x663050FF);
                    c.drawCircle(b.px, b.py, b.pr, cdPaint);
                }
            }
        }
    }

    private int hit(float x, float y) {
        int best = -1;
        float bestD = Float.MAX_VALUE;
        for (int i = 0; i < buttons.size(); i++) {
            Button b = buttons.get(i);
            if (b.stick || hiddenActions.contains(b.action)) continue;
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

    /** Joystick sob o toque (área 50% maior que a base), ou -1. */
    private int hitStick(float x, float y) {
        for (int i = 0; i < buttons.size(); i++) {
            Button b = buttons.get(i);
            if (!b.stick) continue;
            float dx = x - b.px, dy = y - b.py;
            if (dx * dx + dy * dy <= b.pr * b.pr * 2.25f) return i;
        }
        return -1;
    }

    private void moveStick(int s, float x, float y) {
        Button b = buttons.get(s);
        float[] v = stickVector(x - b.px, y - b.py, b.pr);
        b.kx = v[0];
        b.ky = v[1];
        NativeBridge.setAxis(v[0], v[1]);
        invalidate();
    }

    private void releaseStick(int pointerId) {
        if (pointerId < 0 || pointerId >= pointerStick.length) return;
        int s = pointerStick[pointerId];
        pointerStick[pointerId] = -1;
        if (s < 0 || s >= buttons.size()) return;
        Button b = buttons.get(s);
        b.pressedBy = 0;
        b.kx = b.ky = 0;
        NativeBridge.setAxis(0, 0);
        invalidate();
    }

    public void releaseAll() {
        lookPointer = -1;
        for (int i = 0; i < pointerStick.length; i++) if (pointerStick[i] >= 0) releaseStick(i);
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
            case MotionEvent.ACTION_POINTER_DOWN: {
                int id = e.getPointerId(idx);
                int st = hitStick(e.getX(idx), e.getY(idx));
                if (st >= 0 && id >= 0 && id < pointerStick.length) {
                    pointerStick[id] = st;
                    buttons.get(st).pressedBy = 1;
                    moveStick(st, e.getX(idx), e.getY(idx));
                } else {
                    int b = hit(e.getX(idx), e.getY(idx));
                    if (b < 0 && firstPerson && lookPointer < 0) {
                        lookPointer = id;
                        lookX = e.getX(idx);
                        lookY = e.getY(idx);
                    } else {
                        setPointer(id, b);
                    }
                }
                break;
            }
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    int id = e.getPointerId(i);
                    if (id >= 0 && id < pointerStick.length && pointerStick[id] >= 0) moveStick(pointerStick[id], e.getX(i), e.getY(i));
                    else if (id == lookPointer) {
                        sendLook(e.getX(i) - lookX, e.getY(i) - lookY);
                        lookX = e.getX(i);
                        lookY = e.getY(i);
                    } else setPointer(id, hit(e.getX(i), e.getY(i)));
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP: {
                int id = e.getPointerId(idx);
                if (id >= 0 && id < pointerStick.length && pointerStick[id] >= 0) releaseStick(id);
                else if (id == lookPointer) lookPointer = -1;
                else setPointer(id, -1);
                break;
            }
            case MotionEvent.ACTION_CANCEL:
                releaseAll();
                break;
            default:
                break;
        }
        return true;
    }
}
