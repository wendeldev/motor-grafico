package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.media.MediaPlayer;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.util.Arrays;
import java.util.List;

/**
 * Criar efeitos sonoros sem arquivo: escolha um modelo (moeda, pulo, tiro...), sorteie variações e ajuste.
 * O motor gera o som (onda + envelope + deslize de tom) e grava um WAV em sounds/ do projeto.
 */
public class SfxDialog {
    static final List<String> PRESETS = Arrays.asList("coin", "jump", "shoot", "explosion", "hurt", "powerup", "blip");
    static final List<String> PRESET_LABELS = Arrays.asList("Moeda", "Pulo", "Tiro", "Explosão", "Dano", "Power-up", "Clique");
    static final List<String> WAVES = Arrays.asList("0", "1", "2", "3", "4");
    static final List<String> WAVE_LABELS = Arrays.asList("Quadrada (8 bits)", "Dente de serra", "Senoide (suave)",
            "Ruído (explosão)", "Triângulo");

    private final EditorActivity act;
    private JSONObject params;
    private String preset = "coin";
    private int seed = 0;
    private final LinearLayout box;
    private MediaPlayer player;

    private SfxDialog(EditorActivity act, JSONObject params) {
        this.act = act;
        this.params = params;
        box = Ui.vbox(act);
    }

    /** sound = null cria um som novo; senão edita o efeito guardado em sound.sfx. onDone recebe o som. */
    public static void show(final EditorActivity act, final JSONObject project, final JSONObject sound,
                            final Ui.Callback<JSONObject> onDone) {
        JSONObject p = sound != null ? sound.optJSONObject("sfx") : null;
        final SfxDialog d = new SfxDialog(act, p != null ? Proj.copy(p) : null);
        if (d.params == null) d.loadPreset("coin", 0);
        int pad = Ui.dp(act, 14);
        d.box.setPadding(pad, pad, pad, pad);
        d.rebuild();
        ScrollView sv = new ScrollView(act);
        sv.addView(d.box);
        new AlertDialog.Builder(act)
                .setTitle(sound == null ? "Novo efeito sonoro" : "Efeito sonoro: " + sound.optString("name"))
                .setView(sv)
                .setPositiveButton("Salvar", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface di, int w) {
                        d.stop();
                        JSONObject s = sound;
                        if (s == null) {
                            s = new JSONObject();
                            String id = Proj.nextId(project, "snd");
                            Proj.put(s, "id", id);
                            Proj.put(s, "name", PRESET_LABELS.get(Math.max(0, PRESETS.indexOf(d.preset))) + " " + id);
                            Proj.put(s, "file", "sounds/" + id + ".wav");
                        }
                        if (!s.optString("file").endsWith(".wav")) Proj.put(s, "file", "sounds/" + s.optString("id") + ".wav");
                        JSONObject r = d.render(s.optString("file"), null);
                        if (!r.optBoolean("ok")) {
                            Ui.error(act, "Não foi possível gravar o som.");
                            return;
                        }
                        Proj.put(s, "sfx", d.params);
                        onDone.on(s);
                    }
                })
                .setNegativeButton("Cancelar", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface di, int w) {
                        d.stop();
                    }
                })
                .show();
    }

    private void loadPreset(String name, int sd) {
        preset = name;
        seed = sd;
        try {
            JSONObject c = new JSONObject().put("cmd", "sfxPreset").put("preset", name).put("seed", sd)
                    .put("variation", sd == 0 ? 0 : 0.8);
            JSONObject r = act.cmd(c);
            params = r.optJSONObject("params");
        } catch (JSONException ignored) {
        }
        if (params == null) params = new JSONObject();
    }

    private JSONObject render(String rel, String abs) {
        try {
            JSONObject c = new JSONObject().put("cmd", "sfxRender").put("params", params);
            if (abs != null) c.put("path", abs); else c.put("file", rel);
            return act.cmd(c);
        } catch (JSONException e) {
            return new JSONObject();
        }
    }

    private void play() {
        File f = new File(act.getCacheDir(), "sfx-previa.wav");
        JSONObject r = render(null, f.getAbsolutePath());
        if (!r.optBoolean("ok")) return;
        try {
            stop();
            player = new MediaPlayer();
            player.setDataSource(f.getAbsolutePath());
            player.prepare();
            player.start();
        } catch (Exception e) {
            Ui.toast(act, "Não foi possível tocar: " + e.getMessage());
        }
    }

    private void stop() {
        if (player != null) {
            player.release();
            player = null;
        }
    }

    private void num(String key, String label, double min, double max, double step) {
        box.addView(Ui.stepper(act, label, params.optDouble(key, min), min, max, step, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(params, key, v);
            }
        }));
    }

    private void rebuild() {
        box.removeAllViews();
        box.addView(Ui.header(act, "Modelo"));
        LinearLayout row = null;
        for (int i = 0; i < PRESETS.size(); i++) {
            if (i % 4 == 0) {
                row = Ui.hbox(act);
                box.addView(row);
            }
            final String p = PRESETS.get(i);
            android.widget.Button b = Ui.button(act, PRESET_LABELS.get(i), new Runnable() {
                @Override
                public void run() {
                    loadPreset(p, 0);
                    rebuild();
                    play();
                }
            });
            Ui.setActive(b, p.equals(preset));
            row.addView(b, Ui.weight(1));
        }
        LinearLayout r2 = Ui.hbox(act);
        r2.addView(Ui.button(act, "🎲 Variar", new Runnable() {
            @Override
            public void run() {
                loadPreset(preset, seed + 1 + (int) (Math.random() * 1000));
                rebuild();
                play();
            }
        }), Ui.weight(1));
        r2.addView(Ui.button(act, "▶ Tocar", new Runnable() {
            @Override
            public void run() {
                play();
            }
        }), Ui.weight(1));
        box.addView(r2);
        box.addView(Ui.header(act, "Ajustes"));
        box.addView(Ui.choice(act, "Onda", WAVES, WAVE_LABELS, String.valueOf(params.optInt("wave")), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(params, "wave", Integer.parseInt(v));
            }
        }));
        num("freq", "Tom inicial (Hz)", 20, 8000, 20);
        num("freqEnd", "Tom final (Hz)", 20, 8000, 20);
        num("attack", "Ataque (s)", 0, 2, 0.01);
        num("sustain", "Duração (s)", 0, 3, 0.01);
        num("decay", "Sumir (s)", 0, 3, 0.02);
        num("punch", "Impacto no começo (0 a 1)", 0, 1, 0.1);
        if (params.optInt("wave") == 0) num("duty", "Largura do pulso", 0.05, 0.5, 0.05);
        num("vibratoDepth", "Vibrato (0 a 1)", 0, 1, 0.05);
        num("vibratoSpeed", "Velocidade do vibrato (Hz)", 0, 60, 1);
        num("arpMul", "Arpejo: multiplicar o tom", 0.25, 4, 0.05);
        num("arpTime", "Arpejo: depois de (s; 0 = sem)", 0, 3, 0.02);
        num("volume", "Volume", 0, 1, 0.05);
        box.addView(Ui.hint(act, "Toque em ▶ Tocar para ouvir depois de ajustar. Salvar grava um WAV em sounds/ do projeto; "
                + "use o som em \"Tocar som\" nas regras."));
    }
}
