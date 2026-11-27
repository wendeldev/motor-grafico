package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Color;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Modo Jogar: coloca os botões touch e o HUD por cima do GameView, consulta o estado
 * do jogo ~15x por segundo (vida, inventário, missões, mensagens) e toca os sons pedidos
 * pelas regras. Usado pelo editor (testar a fase) e pelo app exportado.
 */
public class PlaySession {
    private final GameView view;
    private final FrameLayout container;
    private final TouchControlsView controls;
    private final TextView hud;
    private final TextView message;
    private final SoundPlayer sound = new SoundPlayer();
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean running;

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            if (!running) return;
            update();
            handler.postDelayed(this, 66);
        }
    };

    public PlaySession(GameView view, FrameLayout container) {
        this.view = view;
        this.container = container;
        Context ctx = view.getContext();
        controls = new TouchControlsView(ctx);
        hud = new TextView(ctx);
        hud.setTextColor(Color.WHITE);
        hud.setShadowLayer(4, 1, 1, Color.BLACK);
        hud.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        int pad = (int) (12 * ctx.getResources().getDisplayMetrics().density);
        hud.setPadding(pad, pad, pad, pad);
        message = new TextView(ctx);
        message.setTextColor(Color.WHITE);
        message.setShadowLayer(6, 2, 2, Color.BLACK);
        message.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
        message.setGravity(Gravity.CENTER);
    }

    /** Inicia o jogo na fase indicada ("" = fase atual do editor / fase inicial). */
    public String start(String sceneId, JSONArray touchControls) {
        String err = NativeBridge.startPlay(sceneId == null ? "" : sceneId);
        if (!err.isEmpty()) return err;
        view.setEditorTouch(false);
        controls.setControls(touchControls);
        container.addView(controls, new FrameLayout.LayoutParams(-1, -1));
        container.addView(hud, new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.START));
        FrameLayout.LayoutParams mp = new FrameLayout.LayoutParams(-1, -2, Gravity.CENTER);
        container.addView(message, mp);
        running = true;
        handler.post(poll);
        return "";
    }

    public boolean isRunning() {
        return running;
    }

    public void stop() {
        if (!running) return;
        running = false;
        handler.removeCallbacks(poll);
        controls.releaseAll();
        container.removeView(controls);
        container.removeView(hud);
        container.removeView(message);
        sound.stopMusic();
        NativeBridge.stopPlay();
        view.setEditorTouch(true);
    }

    public void onPause() {
        controls.releaseAll();
        sound.pause();
    }

    public void onResume() {
        if (running) sound.resume();
    }

    public void release() {
        stop();
        sound.release();
    }

    private void update() {
        JSONObject g;
        try {
            g = new JSONObject(NativeBridge.pollGame());
        } catch (Exception e) {
            return;
        }
        if (!g.optBoolean("playing")) return;
        JSONArray sounds = g.optJSONArray("sounds");
        if (sounds != null) for (int i = 0; i < sounds.length(); i++) sound.play(sounds.optString(i));
        sound.setMusic(g.optString("music", ""));

        JSONObject h = g.optJSONObject("hud");
        StringBuilder sb = new StringBuilder();
        if (h != null) {
            double max = h.optDouble("maxHealth", 0);
            if (max > 0) {
                int hp = (int) Math.ceil(h.optDouble("health", 0));
                sb.append("Vida ");
                for (int i = 0; i < (int) max; i++) sb.append(i < hp ? "♥" : "♡");
                sb.append('\n');
            }
            JSONArray items = h.optJSONArray("items");
            if (items != null) {
                for (int i = 0; i < items.length(); i++) {
                    JSONObject it = items.optJSONObject(i);
                    sb.append(it.optString("name")).append(": ").append(it.optInt("count"));
                    if (it.optBoolean("equipped")) sb.append(" (equipado)");
                    sb.append('\n');
                }
            }
            JSONArray quests = h.optJSONArray("quests");
            if (quests != null) {
                for (int i = 0; i < quests.length(); i++) {
                    JSONObject q = quests.optJSONObject(i);
                    sb.append(q.optBoolean("done") ? "✔ " : "• ").append(q.optString("name")).append('\n');
                }
            }
        }
        hud.setText(sb.toString().trim());
        JSONArray msgs = g.optJSONArray("messages");
        StringBuilder m = new StringBuilder();
        if (msgs != null) for (int i = 0; i < msgs.length(); i++) m.append(msgs.optString(i)).append('\n');
        message.setText(m.toString().trim());
        message.setVisibility(m.length() > 0 ? View.VISIBLE : View.GONE);
    }
}
