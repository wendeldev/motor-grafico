package com.motorgrafico.editor;

import android.graphics.Typeface;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.widget.EditText;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * Shaders de tela: um pequeno programa (GLSL) que recebe cada ponto da tela e devolve a cor. Quem não programa usa
 * os exemplos prontos; quem programa escreve a função efeito(uv). Escolhido por fase em Efeitos de tela ou pela regra
 * "Shader de tela". Se tiver erro, o jogo mostra a mensagem e continua sem ele.
 */
public class ShadersDialog extends EditDialog {
    /** Exemplos prontos: nome e código. */
    static final String[][] EXAMPLES = {
            {"Ondas de calor", "vec4 efeito(vec2 uv) {\n  uv.x += sin(uv.y * 60.0 + tempo * 6.0) * 0.003;\n  return cena(uv);\n}\n"},
            {"Visão noturna", "vec4 efeito(vec2 uv) {\n  float l = dot(cena(uv).rgb, vec3(0.3, 0.6, 0.1));\n"
                    + "  float ruido = fract(sin(dot(uv * tempo, vec2(12.9, 78.2))) * 43758.5) * 0.15;\n"
                    + "  float bordas = smoothstep(0.75, 0.35, distance(uv, vec2(0.5)));\n"
                    + "  return vec4(vec3(0.1, 1.0, 0.2) * (l * 1.6 + ruido) * bordas, 1.0);\n}\n"},
            {"Desenho (contornos)", "vec4 efeito(vec2 uv) {\n  vec2 p = 1.0 / resolucao;\n"
                    + "  float l = dot(cena(uv).rgb, vec3(0.33));\n"
                    + "  float dx = dot(cena(uv + vec2(p.x, 0.0)).rgb, vec3(0.33)) - l;\n"
                    + "  float dy = dot(cena(uv + vec2(0.0, p.y)).rgb, vec3(0.33)) - l;\n"
                    + "  float borda = step(0.08, abs(dx) + abs(dy));\n"
                    + "  vec3 cor = floor(cena(uv).rgb * 4.0) / 4.0;\n"
                    + "  return vec4(mix(cor, vec3(0.0), borda), 1.0);\n}\n"},
            {"Game Boy (4 tons)", "vec4 efeito(vec2 uv) {\n  vec2 px = resolucao / 3.0;\n  uv = (floor(uv * px) + 0.5) / px;\n"
                    + "  float l = dot(cena(uv).rgb, vec3(0.3, 0.6, 0.1));\n"
                    + "  if (l < 0.25) return vec4(0.06, 0.22, 0.06, 1.0);\n"
                    + "  if (l < 0.5) return vec4(0.19, 0.38, 0.19, 1.0);\n"
                    + "  if (l < 0.75) return vec4(0.55, 0.67, 0.06, 1.0);\n"
                    + "  return vec4(0.61, 0.74, 0.06, 1.0);\n}\n"},
            {"Negativo", "vec4 efeito(vec2 uv) {\n  return vec4(1.0 - cena(uv).rgb, 1.0);\n}\n"},
            {"Tontura", "vec4 efeito(vec2 uv) {\n  vec2 c = uv - 0.5;\n  float a = sin(tempo * 2.0) * 0.15 * length(c) * 4.0;\n"
                    + "  c = mat2(cos(a), -sin(a), sin(a), cos(a)) * c;\n  return cena(c + 0.5);\n}\n"},
            {"Dano (vermelho pulsando)", "vec4 efeito(vec2 uv) {\n  vec4 c = cena(uv);\n"
                    + "  float borda = smoothstep(0.3, 0.8, distance(uv, vec2(0.5)));\n"
                    + "  float pulso = 0.5 + 0.5 * sin(tempo * 8.0);\n"
                    + "  return vec4(mix(c.rgb, vec3(0.9, 0.0, 0.0), borda * pulso * 0.7), 1.0);\n}\n"},
    };

    static final String HELP = "Escreva a função efeito(uv): uv vai de 0 a 1 na tela; cena(uv) dá a cor do jogo naquele ponto; "
            + "tempo (segundos) e resolucao (pixels) também existem. Linguagem: GLSL ES 1.0 (a mesma do WebGL). "
            + "Se tiver erro, o jogo mostra a mensagem ao jogar e continua sem o shader.";

    public ShadersDialog(EditorActivity act) {
        super(act, "Shaders de tela");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "shaders");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        return item.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Nenhum shader ainda. Toque em \"+ A partir de um exemplo\" para começar com um pronto.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ A partir de um exemplo", new Runnable() {
            @Override
            public void run() {
                List<String> names = new ArrayList<>();
                for (String[] e : EXAMPLES) names.add(e[0]);
                Ui.pick(ctx, "Exemplo", names, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer i) {
                        add(EXAMPLES[i][0], EXAMPLES[i][1]);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "🧱 + Montar com blocos (sem código)", new Runnable() {
            @Override
            public void run() {
                JSONObject sh = new JSONObject();
                Proj.put(sh, "id", Proj.nextId(project, "shader"));
                Proj.put(sh, "name", "Shader de blocos");
                JSONArray blocks = new JSONArray();
                JSONObject b = new JSONObject();
                Proj.put(b, "kind", "wave");
                Proj.put(b, "value", 1.0);
                Proj.put(b, "on", true);
                blocks.put(b);
                Proj.put(sh, "blocks", blocks);
                Proj.put(sh, "code", generate(blocks));
                items().put(sh);
                refresh();
                select(items().length() - 1);
            }
        }));
        into.addView(Ui.button(ctx, "+ Em branco", new Runnable() {
            @Override
            public void run() {
                add("Meu shader", "vec4 efeito(vec2 uv) {\n  return cena(uv);\n}\n");
            }
        }));
    }

    private void add(String name, String code) {
        JSONObject s = new JSONObject();
        Proj.put(s, "id", Proj.nextId(project, "shader"));
        Proj.put(s, "name", name);
        Proj.put(s, "code", code);
        items().put(s);
        refresh();
        select(items().length() - 1);
    }

    @Override
    protected void buildDetail(final JSONObject item, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", item.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(item, "name", v);
                refreshLabels();
            }
        }));
        if (item.optJSONArray("blocks") != null) {
            buildBlocks(item, index, into);
            return;
        }
        into.addView(Ui.hint(ctx, HELP));
        EditText code = new EditText(ctx);
        code.setText(item.optString("code"));
        code.setTypeface(Typeface.MONOSPACE);
        code.setTextColor(Ui.TEXT);
        code.setGravity(Gravity.TOP | Gravity.START);
        code.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        code.setHorizontallyScrolling(true);
        code.setMinLines(12);
        code.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) {}
            @Override
            public void afterTextChanged(Editable s) {
                Proj.put(item, "code", s.toString());
            }
        });
        into.addView(code, new LinearLayout.LayoutParams(-1, -2));
        into.addView(Ui.hint(ctx, "Para usar: Efeitos de tela → escolha a fase → Shader de tela. Ou a regra \"Shader de tela\"."));
        addDeleteButton(into, "shader");
    }

    static String generate(JSONArray blocks) {
        java.util.List<ShaderBlocks.Block> l = new java.util.ArrayList<>();
        for (int i = 0; blocks != null && i < blocks.length(); i++) {
            JSONObject b = blocks.optJSONObject(i);
            Object[] def = ShaderBlocks.kind(b.optString("kind"));
            if (def == null) continue;
            l.add(new ShaderBlocks.Block(b.optString("kind"), b.optDouble("value", (Double) def[6]), b.optString("color", "#6699ff"),
                    b.optBoolean("on", true)));
        }
        return ShaderBlocks.generate(l);
    }

    /** Editor por blocos: cada bloco é um passo; a ordem importa; o código é refeito a cada mudança. */
    private void buildBlocks(final JSONObject item, final int index, LinearLayout into) {
        final JSONArray blocks = item.optJSONArray("blocks");
        final Runnable regen = new Runnable() {
            @Override
            public void run() {
                Proj.put(item, "code", generate(blocks));
            }
        };
        into.addView(Ui.hint(ctx, "Cada bloco muda a imagem do jogo, de cima para baixo. Teste com ▶ Jogar (escolha o shader em "
                + "Efeitos de tela → fase → Shader de tela)."));
        for (int i = 0; i < blocks.length(); i++) {
            final JSONObject b = blocks.optJSONObject(i);
            final int bi = i;
            final Object[] def = ShaderBlocks.kind(b.optString("kind"));
            if (def == null) continue;
            LinearLayout head = Ui.hbox(ctx);
            head.addView(Ui.check(ctx, (i + 1) + ". " + def[1], b.optBoolean("on", true), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(b, "on", v);
                    regen.run();
                }
            }), Ui.weight(1));
            head.addView(Ui.button(ctx, "▲", new Runnable() {
                @Override
                public void run() {
                    Proj.move(blocks, bi, bi - 1);
                    regen.run();
                    select(index);
                }
            }));
            head.addView(Ui.button(ctx, "✕", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(blocks, bi);
                    regen.run();
                    select(index);
                }
            }));
            into.addView(head);
            into.addView(Ui.stepper(ctx, (String) def[2], b.optDouble("value", (Double) def[6]), (Double) def[3], (Double) def[4],
                    (Double) def[5], new Ui.Callback<Double>() {
                        @Override
                        public void on(Double v) {
                            Proj.put(b, "value", v);
                            regen.run();
                        }
                    }));
            if ("tint".equals(b.optString("kind")))
                into.addView(Ui.choice(ctx, "Cor", java.util.Arrays.asList("#6699ff", "#ff6644", "#66ff88", "#ffcc44", "#cc66ff"),
                        java.util.Arrays.asList("Azul", "Vermelho", "Verde", "Dourado", "Roxo"), b.optString("color", "#6699ff"),
                        new Ui.Callback<String>() {
                            @Override
                            public void on(String v) {
                                Proj.put(b, "color", v);
                                regen.run();
                            }
                        }));
        }
        into.addView(Ui.button(ctx, "+ Bloco…", new Runnable() {
            @Override
            public void run() {
                java.util.List<String> names = new java.util.ArrayList<>();
                for (Object[] k : ShaderBlocks.KINDS) names.add((String) k[1]);
                Ui.pick(ctx, "Bloco", names, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer k) {
                        JSONObject b = new JSONObject();
                        Proj.put(b, "kind", ShaderBlocks.KINDS[k][0]);
                        Proj.put(b, "value", ShaderBlocks.KINDS[k][6]);
                        Proj.put(b, "on", true);
                        blocks.put(b);
                        regen.run();
                        select(index);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "Transformar em código (para editar à mão)", new Runnable() {
            @Override
            public void run() {
                regen.run();
                item.remove("blocks");
                select(index);
            }
        }));
        addDeleteButton(into, "shader");
    }
}
