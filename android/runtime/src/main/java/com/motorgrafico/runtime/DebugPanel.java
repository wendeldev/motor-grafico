package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Iterator;
import java.util.Locale;

/**
 * Depurador visual (só ao testar pelo editor): pausar, avançar um quadro, câmera lenta, caixas de colisão, e o que o
 * jogo está "pensando" — jogador, variáveis, itens, missões e as últimas regras que dispararam.
 */
public final class DebugPanel extends LinearLayout {
    private final TextView body;
    private final Button pauseBtn, speedBtn, boxesBtn;
    private final float dp;
    private boolean paused, boxes;
    private float speed = 1;

    public DebugPanel(Context c) {
        super(c);
        setOrientation(VERTICAL);
        dp = c.getResources().getDisplayMetrics().density;
        GradientDrawable bg = new GradientDrawable();
        bg.setColor(0xE0101216);
        bg.setCornerRadius(10 * dp);
        setBackground(bg);
        int p = (int) (8 * dp);
        setPadding(p, p, p, p);
        setClickable(true);   // toques no painel não vão para o jogo
        TextView title = new TextView(c);
        title.setText("🐞 Depurador");
        title.setTextColor(Color.WHITE);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        addView(title);
        LinearLayout row = new LinearLayout(c);
        pauseBtn = small(c, "⏸ Pausar", new Runnable() {
            @Override
            public void run() {
                paused = !paused;
                cmd("{\"cmd\":\"pause\",\"on\":" + paused + "}");
                refreshButtons();
            }
        });
        row.addView(pauseBtn);
        row.addView(small(c, "⏭ 1 quadro", new Runnable() {
            @Override
            public void run() {
                if (!paused) {
                    paused = true;
                    cmd("{\"cmd\":\"pause\",\"on\":true}");
                    refreshButtons();
                }
                cmd("{\"cmd\":\"debugStep\"}");
            }
        }));
        addView(row);
        LinearLayout row2 = new LinearLayout(c);
        speedBtn = small(c, "", new Runnable() {
            @Override
            public void run() {
                speed = speed >= 1 ? 0.5f : speed >= 0.5f ? 0.25f : speed >= 0.25f ? 0.1f : 1f;
                cmd("{\"cmd\":\"debugSpeed\",\"speed\":" + speed + "}");
                refreshButtons();
            }
        });
        row2.addView(speedBtn);
        boxesBtn = small(c, "", new Runnable() {
            @Override
            public void run() {
                boxes = !boxes;
                cmd("{\"cmd\":\"debugBoxes\",\"on\":" + boxes + "}");
                refreshButtons();
            }
        });
        row2.addView(boxesBtn);
        addView(row2);
        body = new TextView(c);
        body.setTextColor(0xFFE8E8EC);
        body.setTypeface(Typeface.MONOSPACE);
        body.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        ScrollView sv = new ScrollView(c);
        sv.addView(body);
        addView(sv, new LayoutParams(-1, 0, 1));
        refreshButtons();
    }

    private Button small(Context c, String text, final Runnable r) {
        Button b = new Button(c);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        b.setMinHeight(0);
        b.setMinimumHeight((int) (36 * dp));
        b.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                r.run();
            }
        });
        b.setLayoutParams(new LayoutParams(0, -2, 1));
        return b;
    }

    private void refreshButtons() {
        pauseBtn.setText(paused ? "▶ Continuar" : "⏸ Pausar");
        speedBtn.setText("🐢 Velocidade " + (speed >= 1 ? "1x" : String.format(Locale.US, "%.2gx", speed)));
        boxesBtn.setText(boxes ? "⬚ Caixas: sim" : "⬚ Caixas: não");
    }

    private static void cmd(String json) {
        NativeBridge.gameCommand(json);
    }

    /** Fechou o painel: o jogo volta ao normal (sem pausa do depurador, velocidade 1, sem caixas). */
    public void resetGame() {
        if (paused) cmd("{\"cmd\":\"pause\",\"on\":false}");
        if (speed != 1) cmd("{\"cmd\":\"debugSpeed\",\"speed\":1}");
        if (boxes) cmd("{\"cmd\":\"debugBoxes\",\"on\":false}");
        paused = boxes = false;
        speed = 1;
        refreshButtons();
    }

    /** Atualiza o texto (chamado pelo PlaySession enquanto o painel está aberto). */
    public void update() {
        JSONObject d;
        try {
            d = new JSONObject(NativeBridge.gameCommand("{\"cmd\":\"debug\"}"));
        } catch (Exception e) {
            return;
        }
        paused = d.optBoolean("paused", paused);
        StringBuilder sb = new StringBuilder();
        sb.append(String.format(Locale.US, "tempo %.1fs · %d objetos\n", d.optDouble("time"), d.optInt("objects")));
        JSONObject p = d.optJSONObject("player");
        if (p != null) {
            sb.append("\nJOGADOR\n");
            sb.append(String.format(Locale.US, " pos (%.1f, %.1f) tiles\n vel (%d, %d) px/s\n vida %s · %s%s\n",
                    p.optDouble("x"), p.optDouble("y"), p.optInt("vx"), p.optInt("vy"), num(p.optDouble("hp")),
                    p.optString("state"), p.optBoolean("onGround") ? " · no chão" : ""));
            appendMap(sb, null, p.optJSONObject("vars"));
        } else sb.append("\n(sem jogador vivo)\n");
        appendMap(sb, "VARIÁVEIS", d.optJSONObject("vars"));
        appendMap(sb, "ITENS", d.optJSONObject("items"));
        appendMap(sb, "MISSÕES (1 andando, 2 feita)", d.optJSONObject("quests"));
        JSONArray log = d.optJSONArray("log");
        sb.append("\nREGRAS QUE DISPARARAM\n");
        if (log == null || log.length() == 0) sb.append(" (nenhuma ainda)\n");
        for (int i = log == null ? -1 : log.length() - 1; i >= 0 && i >= log.length() - 15; i--)
            sb.append(' ').append(log.optString(i)).append('\n');
        body.setText(sb.toString());
        refreshButtons();
    }

    private static void appendMap(StringBuilder sb, String title, JSONObject m) {
        if (m == null || m.length() == 0) return;
        if (title != null) sb.append('\n').append(title).append('\n');
        for (Iterator<String> it = m.keys(); it.hasNext(); ) {
            String k = it.next();
            sb.append(' ').append(k).append(" = ").append(num(m.optDouble(k))).append('\n');
        }
    }

    private static String num(double v) {
        return v == Math.rint(v) ? String.valueOf((long) v) : String.format(Locale.US, "%.2f", v);
    }

    /** Posição padrão: coluna à esquerda, abaixo do botão. */
    public static android.widget.FrameLayout.LayoutParams layout(float dp) {
        android.widget.FrameLayout.LayoutParams lp = new android.widget.FrameLayout.LayoutParams((int) (300 * dp), -1,
                Gravity.START | Gravity.TOP);
        lp.topMargin = (int) (56 * dp);
        lp.bottomMargin = (int) (8 * dp);
        lp.leftMargin = (int) (8 * dp);
        return lp;
    }
}
