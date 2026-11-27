package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;

/**
 * Modo Jogar: coloca por cima do GameView os botões touch, o HUD configurável, a caixa de
 * diálogo (com escolhas), a tela de fim e, opcionalmente, a tela de título. Consulta o estado
 * do jogo ~15x por segundo e toca os sons pedidos pelas regras. Usado pelo editor (testar a
 * fase) e pelo app exportado.
 */
public class PlaySession {
    /** Chamado pelo botão "Sair" da tela de fim/título (null = sem botão). */
    public interface ExitListener {
        void onExit();
    }

    private final GameView view;
    private final FrameLayout container;
    private final Context ctx;
    private final float dp;
    private final TouchControlsView controls;
    private final HudView hud;
    private final TextView message;
    private final LinearLayout dialogBox;
    private final TextView dialogSpeaker, dialogText;
    private final LinearLayout dialogChoices;
    private final LinearLayout endScreen;
    private final TextView endText;
    private final SoundPlayer sound = new SoundPlayer();
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean running;
    private String shownDialogKey = "";
    private ExitListener exitListener;
    /** Mostra o contador de desempenho (FPS, tempo da engine, chamadas de desenho). */
    public static boolean showStats = false;
    private final TextView stats;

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
        this.ctx = view.getContext();
        this.dp = ctx.getResources().getDisplayMetrics().density;
        controls = new TouchControlsView(ctx);
        hud = new HudView(ctx);
        message = new TextView(ctx);
        message.setTextColor(Color.WHITE);
        message.setShadowLayer(6, 2, 2, Color.BLACK);
        message.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
        message.setGravity(Gravity.CENTER);

        // Caixa de diálogo: toque para continuar; na última fala, botões de escolha.
        dialogBox = new LinearLayout(ctx);
        dialogBox.setOrientation(LinearLayout.VERTICAL);
        int p = (int) (16 * dp);
        dialogBox.setPadding(p, p, p, p);
        dialogBox.setBackground(rounded(0xE6141A2A, 0xFFFFFFFF));
        dialogSpeaker = new TextView(ctx);
        dialogSpeaker.setTextColor(0xFFFFD21F);
        dialogSpeaker.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        dialogSpeaker.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        dialogText = new TextView(ctx);
        dialogText.setTextColor(Color.WHITE);
        dialogText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        dialogChoices = new LinearLayout(ctx);
        dialogChoices.setOrientation(LinearLayout.HORIZONTAL);
        dialogBox.addView(dialogSpeaker);
        dialogBox.addView(dialogText);
        dialogBox.addView(dialogChoices);
        dialogBox.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (dialogChoices.getChildCount() == 0) command("{\"cmd\":\"dialog\",\"choice\":-1}");
            }
        });

        endScreen = new LinearLayout(ctx);
        endScreen.setOrientation(LinearLayout.VERTICAL);
        endScreen.setGravity(Gravity.CENTER);
        endScreen.setBackgroundColor(0xCC000000);
        endScreen.setClickable(true);
        stats = new TextView(ctx);
        stats.setTextColor(0xFFFFFF00);
        stats.setBackgroundColor(0x99000000);
        stats.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        stats.setPadding(p / 2, p / 4, p / 2, p / 4);
        endText = new TextView(ctx);
        endText.setTextColor(Color.WHITE);
        endText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 34);
        endText.setGravity(Gravity.CENTER);
        endText.setPadding(p, p, p, p);
    }

    private GradientDrawable rounded(int fill, int stroke) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(12 * dp);
        d.setStroke((int) (2 * dp), stroke);
        return d;
    }

    private Button bigButton(String text, View.OnClickListener l) {
        Button b = new Button(ctx);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        b.setMinWidth((int) (180 * dp));
        b.setOnClickListener(l);
        return b;
    }

    public void setExitListener(ExitListener l) {
        exitListener = l;
    }

    /** Arquivo onde as ações Salvar/Carregar progresso gravam (um por jogo). */
    public static void setSavePath(String path) {
        try {
            NativeBridge.gameCommand(new JSONObject().put("cmd", "setSavePath").put("path", path).toString());
        } catch (Exception ignored) {
        }
    }

    /**
     * Tela de título (project.settings.title): "Jogar" começa do zero; "Continuar" aparece
     * quando existe progresso salvo. Se a tela estiver desligada, começa direto.
     */
    public String startWithTitle(final JSONObject project, final String dir, final String savePath) {
        JSONObject title = project.optJSONObject("settings") == null ? null
                : project.optJSONObject("settings").optJSONObject("title");
        setSavePath(savePath);
        if (title == null || !title.optBoolean("enabled", false)) return start("", project, dir);
        final LinearLayout screen = new LinearLayout(ctx);
        screen.setOrientation(LinearLayout.VERTICAL);
        screen.setGravity(Gravity.CENTER);
        screen.setBackgroundColor(parse(title.optString("bgColor", "#1e3a5f"), 0xFF1E3A5F));
        TextView t = new TextView(ctx);
        t.setText(title.optString("title", project.optString("name")));
        t.setTextColor(Color.WHITE);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 44);
        t.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        t.setGravity(Gravity.CENTER);
        screen.addView(t);
        if (!title.optString("subtitle").isEmpty()) {
            TextView s = new TextView(ctx);
            s.setText(title.optString("subtitle"));
            s.setTextColor(0xFFDDDDDD);
            s.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
            s.setGravity(Gravity.CENTER);
            s.setPadding(0, 0, 0, (int) (24 * dp));
            screen.addView(s);
        }
        screen.addView(bigButton("Jogar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                container.removeView(screen);
                start("", project, dir);
            }
        }));
        if (savePath != null && new File(savePath).exists()) {
            screen.addView(bigButton("Continuar", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    container.removeView(screen);
                    if (start("", project, dir).isEmpty()) command("{\"cmd\":\"load\"}");
                }
            }));
        }
        container.addView(screen, new FrameLayout.LayoutParams(-1, -1));
        return "";
    }

    private static int parse(String hex, int def) {
        try {
            return Color.parseColor(hex);
        } catch (Exception e) {
            return def;
        }
    }

    /** Inicia o jogo na fase indicada ("" = fase atual do editor / fase inicial). */
    public String start(String sceneId, JSONObject project, String dir) {
        String err = NativeBridge.startPlay(sceneId == null ? "" : sceneId);
        if (!err.isEmpty()) return err;
        view.setEditorTouch(false);
        controls.setControls(project.optJSONArray("touchControls"));
        hud.setProject(project, dir);
        container.addView(controls, new FrameLayout.LayoutParams(-1, -1));
        container.addView(hud, new FrameLayout.LayoutParams(-1, -1));
        container.addView(message, new FrameLayout.LayoutParams(-1, -2, Gravity.CENTER));
        FrameLayout.LayoutParams dl = new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM);
        int m = (int) (24 * dp);
        dl.setMargins(m, m, m, m);
        container.addView(dialogBox, dl);
        dialogBox.setVisibility(View.GONE);
        container.addView(endScreen, new FrameLayout.LayoutParams(-1, -1));
        endScreen.setVisibility(View.GONE);
        container.addView(stats, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL));
        stats.setVisibility(showStats ? View.VISIBLE : View.GONE);
        running = true;
        shownDialogKey = "";
        handler.post(poll);
        return "";
    }

    /** Compatibilidade: iniciar só com os controles (sem HUD do projeto). */
    public String start(String sceneId, JSONArray touchControls) {
        JSONObject p = new JSONObject();
        try {
            p.put("touchControls", touchControls);
        } catch (Exception ignored) {
        }
        return start(sceneId, p, "");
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
        container.removeView(dialogBox);
        container.removeView(endScreen);
        container.removeView(stats);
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

    private void command(String json) {
        NativeBridge.gameCommand(json);
        update();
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
        hud.setData(g.optJSONObject("hud"));

        JSONArray msgs = g.optJSONArray("messages");
        StringBuilder m = new StringBuilder();
        if (msgs != null) for (int i = 0; i < msgs.length(); i++) m.append(msgs.optString(i)).append('\n');
        message.setText(m.toString().trim());
        message.setVisibility(m.length() > 0 ? View.VISIBLE : View.GONE);

        JSONObject st = g.optJSONObject("stats");
        if (showStats && st != null) {
            stats.setText(String.format(java.util.Locale.US, "%.0f FPS · engine %.1f ms · lógica %.1f ms · %d chamadas · %d quads · %d objetos",
                    st.optDouble("fps"), st.optDouble("workMs"), st.optDouble("stepMs"), st.optInt("drawCalls"),
                    st.optInt("quads"), st.optInt("instances")));
        }
        updateDialog(g.optJSONObject("dialog"));
        updateEnd(g.optBoolean("ended"), g.optString("endedText"));
    }

    private void updateDialog(JSONObject d) {
        if (d == null) {
            dialogBox.setVisibility(View.GONE);
            shownDialogKey = "";
            return;
        }
        String key = d.optString("id") + "|" + d.optString("text") + "|" + d.optBoolean("last");
        dialogBox.setVisibility(View.VISIBLE);
        controls.releaseAll();
        if (key.equals(shownDialogKey)) return;
        shownDialogKey = key;
        dialogSpeaker.setText(d.optString("speaker"));
        dialogSpeaker.setVisibility(d.optString("speaker").isEmpty() ? View.GONE : View.VISIBLE);
        JSONArray ch = d.optJSONArray("choices");
        dialogChoices.removeAllViews();
        boolean hasChoices = ch != null && ch.length() > 0;
        dialogText.setText(d.optString("text") + (hasChoices ? "" : "   ▼"));
        for (int i = 0; hasChoices && i < ch.length(); i++) {
            final int idx = i;
            Button b = bigButton(ch.optString(i), new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    command("{\"cmd\":\"dialog\",\"choice\":" + idx + "}");
                }
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2);
            lp.setMargins(0, (int) (8 * dp), (int) (8 * dp), 0);
            dialogChoices.addView(b, lp);
        }
    }

    private void updateEnd(boolean ended, String text) {
        if (!ended) {
            endScreen.setVisibility(View.GONE);
            return;
        }
        if (endScreen.getVisibility() == View.VISIBLE) return;
        controls.releaseAll();
        endScreen.removeAllViews();
        endText.setText(text.isEmpty() ? "Fim" : text);
        endScreen.addView(endText);
        endScreen.addView(bigButton("Jogar de novo", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                command("{\"cmd\":\"restart\"}");
            }
        }));
        if (exitListener != null) {
            endScreen.addView(bigButton("Sair", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    exitListener.onExit();
                }
            }));
        }
        endScreen.setVisibility(View.VISIBLE);
        endScreen.bringToFront();
    }
}
