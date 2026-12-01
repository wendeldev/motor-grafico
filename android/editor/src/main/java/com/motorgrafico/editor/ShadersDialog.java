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
}
