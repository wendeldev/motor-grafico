package com.motorgrafico.runtime;

import java.util.HashMap;
import java.util.Map;

/**
 * Controle (gamepad) e teclado: traduz botões e eixos em entradas do jogo (left, right, up, down, jump,
 * attack, action1, action2). Java puro (sem classes do Android) para ser testado fora do aparelho; os códigos
 * são os mesmos de android.view.KeyEvent. Várias fontes podem segurar a mesma entrada (ex.: direcional e
 * analógico): a entrada só solta quando todas soltarem.
 */
public class InputMapper {
    /** Quem recebe as mudanças (no app: NativeBridge.setInput). */
    public interface Sink {
        void set(String action, boolean down);
    }

    // Códigos de android.view.KeyEvent.
    public static final int KEYCODE_DPAD_UP = 19, KEYCODE_DPAD_DOWN = 20, KEYCODE_DPAD_LEFT = 21, KEYCODE_DPAD_RIGHT = 22;
    public static final int KEYCODE_DPAD_CENTER = 23, KEYCODE_ENTER = 66, KEYCODE_SPACE = 62, KEYCODE_ESCAPE = 111;
    public static final int KEYCODE_BUTTON_A = 96, KEYCODE_BUTTON_B = 97, KEYCODE_BUTTON_X = 99, KEYCODE_BUTTON_Y = 100;
    public static final int KEYCODE_BUTTON_L1 = 102, KEYCODE_BUTTON_R1 = 103, KEYCODE_BUTTON_START = 108;
    public static final int KEYCODE_BUTTON_SELECT = 109;
    public static final int KEYCODE_W = 51, KEYCODE_A = 29, KEYCODE_S = 47, KEYCODE_D = 32;
    public static final int KEYCODE_Z = 54, KEYCODE_X = 52, KEYCODE_C = 31, KEYCODE_V = 50;

    /** Zona morta do analógico. */
    public static final float DEAD_ZONE = 0.4f;

    private final Sink sink;
    private final Map<String, Integer> holders = new HashMap<>();   // quantas fontes seguram cada entrada
    private final Map<String, Boolean> axisState = new HashMap<>();  // "stick:left" etc.
    private boolean used;

    public InputMapper(Sink sink) {
        this.sink = sink;
    }

    /** Entrada do jogo para uma tecla/botão; "pause" para Start/Esc; null se não usada. */
    public static String actionFor(int keyCode) {
        switch (keyCode) {
            case KEYCODE_DPAD_LEFT: case KEYCODE_A: return "left";
            case KEYCODE_DPAD_RIGHT: case KEYCODE_D: return "right";
            case KEYCODE_DPAD_UP: case KEYCODE_W: return "up";
            case KEYCODE_DPAD_DOWN: case KEYCODE_S: return "down";
            case KEYCODE_BUTTON_A: case KEYCODE_SPACE: case KEYCODE_Z: return "jump";
            case KEYCODE_BUTTON_B: case KEYCODE_X: return "attack";
            case KEYCODE_BUTTON_X: case KEYCODE_BUTTON_L1: case KEYCODE_C: return "action1";
            case KEYCODE_BUTTON_Y: case KEYCODE_BUTTON_R1: case KEYCODE_V: return "action2";
            case KEYCODE_BUTTON_START: case KEYCODE_ESCAPE: case KEYCODE_BUTTON_SELECT: return "pause";
            default: return null;
        }
    }

    /** Tecla/botão apertado ou solto. Retorna a entrada usada ("pause" o app trata), ou null. */
    public String key(int keyCode, boolean down, boolean repeat) {
        String a = actionFor(keyCode);
        if (a == null) return null;
        used = true;
        if (a.equals("pause") || repeat) return a;
        hold("key:" + keyCode, a, down);
        return a;
    }

    /**
     * Eixos: analógico esquerdo (x, y) e direcional "hat" (hx, hy), de -1 a 1 (y para baixo positivo).
     * Cada direção vira uma fonte separada que segura left/right/up/down.
     */
    public void axes(float x, float y, float hx, float hy) {
        axis("stick", x, y);
        axis("hat", hx, hy);
    }

    private void axis(String src, float x, float y) {
        boolean l = x < -DEAD_ZONE, r = x > DEAD_ZONE, u = y < -DEAD_ZONE, d = y > DEAD_ZONE;
        if (l || r || u || d) used = true;
        set(src + ":left", "left", l);
        set(src + ":right", "right", r);
        set(src + ":up", "up", u);
        set(src + ":down", "down", d);
    }

    private void set(String source, String action, boolean down) {
        Boolean was = axisState.get(source);
        if (was != null && was == down) return;
        if (was == null && !down) { axisState.put(source, false); return; }
        axisState.put(source, down);
        hold(source, action, down);
    }

    private final Map<String, Boolean> held = new HashMap<>();   // fonte -> segurando

    private void hold(String source, String action, boolean down) {
        Boolean was = held.get(source);
        if (was != null && was == down) return;
        held.put(source, down);
        int n = holders.containsKey(action) ? holders.get(action) : 0;
        int m = Math.max(0, n + (down ? 1 : -1));
        holders.put(action, m);
        if (n == 0 && m > 0) sink.set(action, true);
        else if (n > 0 && m == 0) sink.set(action, false);
    }

    /** Solta tudo (pausa, perda de foco, controle desconectado). */
    public void releaseAll() {
        for (Map.Entry<String, Integer> e : holders.entrySet()) if (e.getValue() > 0) sink.set(e.getKey(), false);
        holders.clear();
        held.clear();
        axisState.clear();
    }

    /** O controle/teclado foi usado desde a última vez que perguntaram (para esconder os botões de toque). */
    public boolean takeUsed() {
        boolean u = used;
        used = false;
        return u;
    }
}
