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
    private final Button pauseBtn, speedBtn, boxesBtn, inspectBtn, fieldBtn;
    private final LinearLayout objList, editRow;
    private boolean inspecting;
    private int selUid;
    private int fieldIdx;
    private static final String[] FIELDS = {"x", "y", "hp", "vx", "vy", "rot", "alpha", "scale"};
    private static final double[] STEPS = {0.5, 0.5, 1, 1, 1, 15, 0.1, 0.1};
    private JSONObject selObj;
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
        LinearLayout row3 = new LinearLayout(c);
        inspectBtn = small(c, "", new Runnable() {
            @Override
            public void run() {
                inspecting = !inspecting;
                if (inspecting) refreshList();
                objList.setVisibility(inspecting ? VISIBLE : GONE);
                editRow.setVisibility(inspecting && selUid != 0 ? VISIBLE : GONE);
                refreshButtons();
            }
        });
        row3.addView(inspectBtn);
        row3.addView(small(c, "🔄 Lista", new Runnable() {
            @Override
            public void run() {
                if (inspecting) refreshList();
            }
        }));
        addView(row3);
        // Editar o objeto escolhido com o jogo rodando (só nesta partida).
        editRow = new LinearLayout(c);
        fieldBtn = small(c, "", new Runnable() {
            @Override
            public void run() {
                fieldIdx = (fieldIdx + 1) % FIELDS.length;
                refreshButtons();
            }
        });
        editRow.addView(fieldBtn);
        editRow.addView(small(c, "−", new Runnable() {
            @Override
            public void run() {
                nudge(-1);
            }
        }));
        editRow.addView(small(c, "+", new Runnable() {
            @Override
            public void run() {
                nudge(1);
            }
        }));
        editRow.addView(small(c, "🗑", new Runnable() {
            @Override
            public void run() {
                if (selUid == 0) return;
                cmd("{\"cmd\":\"setObject\",\"uid\":" + selUid + ",\"field\":\"remove\"}");
                selUid = 0;
                selObj = null;
                editRow.setVisibility(GONE);
                refreshList();
            }
        }));
        editRow.setVisibility(GONE);
        addView(editRow);
        objList = new LinearLayout(c);
        objList.setOrientation(VERTICAL);
        objList.setVisibility(GONE);
        body = new TextView(c);
        body.setTextColor(0xFFE8E8EC);
        body.setTypeface(Typeface.MONOSPACE);
        body.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        ScrollView sv = new ScrollView(c);
        LinearLayout inner = new LinearLayout(c);
        inner.setOrientation(VERTICAL);
        inner.addView(objList);
        inner.addView(body);
        sv.addView(inner);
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
        inspectBtn.setText(inspecting ? "🔎 Objetos: sim" : "🔎 Objetos");
        double cur = selObj == null ? 0 : selObj.optDouble(FIELDS[fieldIdx], 0);
        fieldBtn.setText(FIELDS[fieldIdx] + " = " + num(cur));
    }

    /** Lista os objetos mais perto do jogador (botões: tocar escolhe). */
    private void refreshList() {
        objList.removeAllViews();
        JSONArray arr;
        try {
            arr = new JSONObject(NativeBridge.gameCommand("{\"cmd\":\"inspectList\"}")).optJSONArray("objects");
        } catch (Exception e) {
            return;
        }
        if (arr == null) return;
        for (int i = 0; i < arr.length() && i < 25; i++) {
            final JSONObject o = arr.optJSONObject(i);
            if (o == null) continue;
            final int uid = o.optInt("uid");
            Button b = small(getContext(), (uid == selUid ? "▶ " : "") + o.optString("name") + "  · " + num(o.optDouble("dist"))
                    + " tiles", new Runnable() {
                @Override
                public void run() {
                    selUid = uid;
                    editRow.setVisibility(VISIBLE);
                    refreshList();
                    update();
                }
            });
            b.setLayoutParams(new LayoutParams(-1, -2));
            b.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
            objList.addView(b);
        }
    }

    private void nudge(int dir) {
        if (selUid == 0 || selObj == null) return;
        String f = FIELDS[fieldIdx];
        double v = selObj.optDouble(f, 0) + dir * STEPS[fieldIdx];
        try {
            selObj = new JSONObject(NativeBridge.gameCommand("{\"cmd\":\"setObject\",\"uid\":" + selUid + ",\"field\":\"" + f
                    + "\",\"value\":" + String.format(Locale.US, "%.3f", v) + "}")).optJSONObject("object");
        } catch (Exception e) {
            selObj = null;
        }
        refreshButtons();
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
        sb.append(String.format(Locale.US, "tempo %.1fs · %d objetos · %d partículas\n", d.optDouble("time"), d.optInt("objects"),
                d.optInt("particles")));
        if (inspecting && selUid != 0) {
            try {
                selObj = new JSONObject(NativeBridge.gameCommand("{\"cmd\":\"inspect\",\"uid\":" + selUid + "}")).optJSONObject("object");
            } catch (Exception e) {
                selObj = null;
            }
            if (selObj == null) {
                sb.append("\nOBJETO ESCOLHIDO: sumiu\n");
                selUid = 0;
                editRow.setVisibility(GONE);
            } else {
                sb.append("\nOBJETO: ").append(selObj.optString("name")).append(" #").append(selObj.optInt("uid")).append('\n');
                sb.append(String.format(Locale.US, " pos (%.2f, %.2f, %.2f) tiles\n vel (%.1f, %.1f) tiles/s\n vida %s · %s%s\n",
                        selObj.optDouble("x"), selObj.optDouble("y"), selObj.optDouble("z"), selObj.optDouble("vx"),
                        selObj.optDouble("vy"), num(selObj.optDouble("hp")), selObj.optString("state"),
                        selObj.optBoolean("onGround") ? " · no chão" : ""));
                sb.append(String.format(Locale.US, " giro %s° · opacidade %s · tamanho %s\n", num(selObj.optDouble("rot")),
                        num(selObj.optDouble("alpha")), num(selObj.optDouble("scale"))));
                JSONArray g = selObj.optJSONArray("groups");
                if (g != null && g.length() > 0) {
                    sb.append(" grupos");
                    for (int k = 0; k < g.length(); k++) sb.append(k == 0 ? " " : ", ").append(g.optString(k));
                    sb.append('\n');
                }
                if (selObj.optInt("parent") != 0) sb.append(" preso em #").append(selObj.optInt("parent")).append('\n');
                appendMap(sb, null, selObj.optJSONObject("vars"));
            }
        }
        // Medidor de desempenho: tempo de cada parte do jogo por passo (o passo é 1/60 s = 16,7 ms ao todo).
        JSONArray prof = d.optJSONArray("prof");
        if (prof != null) {
            sb.append(String.format(Locale.US, "\nDESEMPENHO (%.2f ms por passo)\n", d.optDouble("stepMs")));
            for (int i = 0; i < prof.length(); i++) {
                JSONObject e = prof.optJSONObject(i);
                if (e == null) continue;
                double ms = e.optDouble("ms");
                int bars = (int) Math.min(12, Math.round(ms * 4));
                StringBuilder bar = new StringBuilder();
                for (int k = 0; k < bars; k++) bar.append('█');
                sb.append(String.format(Locale.US, " %-20s %5.2f %s\n", e.optString("name"), ms, bar));
            }
        }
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
