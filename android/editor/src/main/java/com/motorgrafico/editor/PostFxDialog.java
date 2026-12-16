package com.motorgrafico.editor;

import android.widget.Button;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Iterator;
import java.util.List;

/**
 * Efeitos de tela e luzes 2D, por fase: predefinições com um toque (Noite, Filme antigo, Retrô...), ajuste fino de
 * cada efeito, escuridão com luzes 2D e o shader de tela. As regras podem mudar tudo durante o jogo
 * ("Efeito de tela", "Shader de tela", "Luzes 2D").
 */
public class PostFxDialog extends EditDialog {
    /** Nome no projeto, rótulo, mínimo, máximo, passo, valor neutro. */
    static final Object[][] FIELDS = {
            {"bloom", "Brilho em volta das luzes", 0.0, 2.0, 0.1, 0.0},
            {"bloomThreshold", "  …a partir de (claridade)", 0.3, 1.0, 0.05, 0.7},
            {"vignette", "Bordas escuras", 0.0, 1.0, 0.1, 0.0},
            {"brightness", "Claridade", -0.5, 0.5, 0.05, 0.0},
            {"contrast", "Contraste", 0.3, 2.0, 0.05, 1.0},
            {"saturation", "Cores (0 = cinza)", 0.0, 2.0, 0.1, 1.0},
            {"grayscale", "Preto e branco", 0.0, 1.0, 0.1, 0.0},
            {"sepia", "Sépia (foto antiga)", 0.0, 1.0, 0.1, 0.0},
            {"pixelate", "Pixelado (tamanho do pixel)", 0.0, 16.0, 1.0, 0.0},
            {"crt", "TV antiga", 0.0, 1.0, 0.1, 0.0},
            {"aberration", "Cores separadas", 0.0, 1.0, 0.1, 0.0},
            {"wave", "Ondulação", 0.0, 1.0, 0.1, 0.0},
    };

    /** Predefinições: nome, efeitos (pares campo/valor), cor do tom, luzes 2D (null = não mexe). */
    static final Object[][] PRESETS = {
            {"✨ Normal (sem efeitos)", new Object[]{}, "#ffffff", Boolean.FALSE},
            {"🌙 Noite", new Object[]{"saturation", 0.7, "brightness", -0.05, "vignette", 0.5, "bloom", 0.8}, "#9fb4ff", Boolean.TRUE},
            {"🎞 Filme antigo", new Object[]{"sepia", 0.85, "vignette", 0.7, "contrast", 1.15}, "#ffffff", null},
            {"👾 Retrô 8-bit", new Object[]{"pixelate", 4.0, "contrast", 1.2, "saturation", 1.3}, "#ffffff", null},
            {"📺 TV antiga", new Object[]{"crt", 0.8, "aberration", 0.5, "vignette", 0.4}, "#ffffff", null},
            {"💭 Sonho", new Object[]{"bloom", 1.2, "bloomThreshold", 0.5, "brightness", 0.08, "saturation", 0.8, "wave", 0.3}, "#ffe6f5", null},
            {"🌊 Debaixo d'água", new Object[]{"wave", 0.8, "saturation", 0.8, "vignette", 0.4}, "#7fd0ff", null},
            {"🔥 Mágico (brilho forte)", new Object[]{"bloom", 1.6, "bloomThreshold", 0.55, "saturation", 1.2}, "#ffffff", null},
            {"👻 Terror", new Object[]{"saturation", 0.3, "contrast", 1.3, "vignette", 0.9, "brightness", -0.1, "aberration", 0.3}, "#d8ffd8", Boolean.TRUE},
    };

    public PostFxDialog(EditorActivity act) {
        super(act, "Efeitos de tela e luzes");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "scenes");
    }

    @Override
    protected String itemLabel(JSONObject scene, int index) {
        JSONObject fx = scene.optJSONObject("postfx");
        boolean on = fx != null && fx.length() > 0;
        JSONObject l = scene.optJSONObject("lighting2d");
        boolean dark = l != null && l.optBoolean("enabled");
        return scene.optString("name") + (on ? " · efeitos" : "") + (dark ? " · luzes 2D" : "");
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "🧪 Shaders de tela…", new Runnable() {
            @Override
            public void run() {
                new ShadersDialog(act).show();
            }
        }));
        into.addView(Ui.hint(ctx, "Os efeitos aparecem ao jogar (▶). No editor a fase fica sempre clara."));
    }

    private static JSONObject obj(JSONObject parent, String key) {
        JSONObject o = parent.optJSONObject(key);
        if (o == null) {
            o = new JSONObject();
            Proj.put(parent, key, o);
        }
        return o;
    }

    @Override
    protected void buildDetail(final JSONObject scene, final int index, LinearLayout into) {
        final JSONObject fx = obj(scene, "postfx");
        into.addView(Ui.header(ctx, "Estilo com um toque"));
        LinearLayout grid = null;
        for (int i = 0; i < PRESETS.length; i++) {
            if (i % 3 == 0) {
                grid = Ui.hbox(ctx);
                into.addView(grid);
            }
            final Object[] pr = PRESETS[i];
            grid.addView(Ui.button(ctx, (String) pr[0], new Runnable() {
                @Override
                public void run() {
                    applyPreset(scene, pr);
                    select(index);   // refaz o painel com os valores novos
                    refreshLabels();
                }
            }), Ui.weight(1));
        }
        if (grid != null) for (int k = PRESETS.length % 3; k > 0 && k < 3; k++) grid.addView(new android.view.View(ctx), Ui.weight(1));

        // Luzes 2D: só fases 2D e isométricas (o 3D tem as luzes dele).
        boolean is3d = "3d".equals(scene.optString("projection"));
        into.addView(Ui.header(ctx, "Luzes 2D (escuridão)"));
        if (is3d) {
            into.addView(Ui.hint(ctx, "Fase 3D: as luzes e o sol ficam em Fases e camadas (iluminação 3D)."));
        } else {
            final JSONObject l = obj(scene, "lighting2d");
            into.addView(Ui.check(ctx, "Fase escura: só os objetos com o comportamento Luz iluminam", l.optBoolean("enabled"),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(l, "enabled", v);
                            refreshLabels();
                        }
                    }));
            into.addView(Ui.choice(ctx, "Escuridão", Arrays.asList("#101018", "#262640", "#3a3a55", "#5a5a78", "#7a6a5a"),
                    Arrays.asList("Breu total", "Noite fechada", "Noite (padrão)", "Anoitecer", "Caverna com tochas"),
                    l.optString("ambient", "#3a3a55"), new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(l, "ambient", v);
                        }
                    }));
            into.addView(Ui.check(ctx, "Sombras: paredes (blocos sólidos) bloqueiam a luz", l.optBoolean("shadows"),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(l, "shadows", v);
                        }
                    }));
            into.addView(Ui.hint(ctx, "Dê o comportamento \"Luz\" a tochas, lampiões, cristais ou ao próprio herói "
                    + "(🎮 Jogo → Personagens e objetos)."));
        }

        into.addView(Ui.header(ctx, "Shader de tela"));
        into.addView(Proj.refChoice(ctx, project, "Shader", "shader", fx.optString("shader"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                if (v.isEmpty()) fx.remove("shader");
                else Proj.put(fx, "shader", v);
                refreshLabels();
            }
        }));

        into.addView(Ui.header(ctx, "Ajuste fino"));
        into.addView(Ui.choice(ctx, "Tom da cor", Arrays.asList("#ffffff", "#9fb4ff", "#ffd9a0", "#ffb0b0", "#b0ffb0", "#ffe6f5", "#7fd0ff"),
                Arrays.asList("Nenhum", "Azulado (noite)", "Dourado (pôr do sol)", "Avermelhado", "Esverdeado", "Rosado", "Aquático"),
                fx.optString("tint", "#ffffff"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        if (v.equals("#ffffff")) fx.remove("tint");
                        else Proj.put(fx, "tint", v);
                        refreshLabels();
                    }
                }));
        for (final Object[] f : FIELDS) {
            final String key = (String) f[0];
            final double neutral = (Double) f[5];
            into.addView(Ui.stepper(ctx, (String) f[1], fx.optDouble(key, neutral), (Double) f[2], (Double) f[3], (Double) f[4],
                    new Ui.Callback<Double>() {
                        @Override
                        public void on(Double v) {
                            if (Math.abs(v - neutral) < 1e-6) fx.remove(key);
                            else Proj.put(fx, key, v);
                            refreshLabels();
                        }
                    }));
        }
        Button reset = Ui.button(ctx, "Tirar todos os efeitos desta fase", new Runnable() {
            @Override
            public void run() {
                applyPreset(scene, PRESETS[0]);
                select(index);
                refreshLabels();
            }
        });
        into.addView(reset);
    }

    static void applyPreset(JSONObject scene, Object[] pr) {
        JSONObject fx = obj(scene, "postfx");
        String shader = fx.optString("shader");
        List<String> keys = new ArrayList<>();
        for (Iterator<String> it = fx.keys(); it.hasNext(); ) keys.add(it.next());
        for (String k : keys) fx.remove(k);
        if (!shader.isEmpty()) Proj.put(fx, "shader", shader);
        Object[] vals = (Object[]) pr[1];
        for (int i = 0; i + 1 < vals.length; i += 2) Proj.put(fx, (String) vals[i], vals[i + 1]);
        if (!"#ffffff".equals(pr[2])) Proj.put(fx, "tint", pr[2]);
        if (pr[3] != null && !"3d".equals(scene.optString("projection"))) Proj.put(obj(scene, "lighting2d"), "enabled", pr[3]);
    }
}
