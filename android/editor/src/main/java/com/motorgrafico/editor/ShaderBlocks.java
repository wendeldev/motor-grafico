package com.motorgrafico.editor;

import java.util.Locale;

/**
 * Shader por blocos (como o editor visual de shaders da Godot, em versão de lista): cada bloco é um passo aplicado
 * em ordem sobre a imagem do jogo. O resultado é o mesmo código GLSL que alguém escreveria à mão (função efeito(uv)).
 * Java puro: testado no computador (engine/tests/shaderblocks/ShaderBlocksTest.java), que também compila o código.
 */
public final class ShaderBlocks {
    private ShaderBlocks() {}

    /** Tipo, nome para a tela, rótulo do valor, mínimo, máximo, passo, padrão. */
    public static final Object[][] KINDS = {
            {"wave", "Ondular", "Força", 0.0, 3.0, 0.1, 1.0},
            {"swirl", "Redemoinho no meio", "Força", -3.0, 3.0, 0.1, 1.0},
            {"zoom", "Aproximar / afastar", "Zoom (1 = normal)", 0.5, 2.0, 0.05, 1.1},
            {"shake", "Tremer", "Força", 0.0, 3.0, 0.1, 1.0},
            {"pixelate", "Pixelar", "Tamanho do pixel", 1.0, 32.0, 1.0, 4.0},
            {"chroma", "Separar cores (RGB)", "Força", 0.0, 3.0, 0.1, 1.0},
            {"gray", "Preto e branco", "Quanto", 0.0, 1.0, 0.1, 1.0},
            {"sepia", "Sépia", "Quanto", 0.0, 1.0, 0.1, 1.0},
            {"invert", "Negativo", "Quanto", 0.0, 1.0, 0.1, 1.0},
            {"tint", "Tom de cor", "Quanto", 0.0, 1.0, 0.1, 0.4},
            {"contrast", "Contraste", "Valor (1 = normal)", 0.0, 3.0, 0.1, 1.4},
            {"brightness", "Claridade", "Valor", -1.0, 1.0, 0.05, 0.1},
            {"posterize", "Poucas cores (cartoon)", "Níveis de cor", 2.0, 16.0, 1.0, 4.0},
            {"scanlines", "Linhas de TV", "Força", 0.0, 1.0, 0.05, 0.3},
            {"noise", "Chuvisco (ruído)", "Força", 0.0, 1.0, 0.05, 0.15},
            {"vignette", "Bordas escuras", "Força", 0.0, 2.0, 0.1, 0.8},
            {"pulse", "Piscar (claridade pulsando)", "Força", 0.0, 1.0, 0.05, 0.3},
    };

    private static String f(double v) {
        return String.format(Locale.US, "%.4f", v);
    }

    static Object[] kind(String id) {
        for (Object[] k : KINDS) if (k[0].equals(id)) return k;
        return null;
    }

    /** Cor do bloco "tom" a partir de #rrggbb (padrão: azulado). */
    private static String rgb(String hex) {
        try {
            int c = Integer.parseInt(hex.replace("#", ""), 16);
            return "vec3(" + f(((c >> 16) & 255) / 255.0) + ", " + f(((c >> 8) & 255) / 255.0) + ", " + f((c & 255) / 255.0) + ")";
        } catch (Exception e) {
            return "vec3(0.4, 0.6, 1.0)";
        }
    }

    /** Um bloco: tipo, valor, cor (só no "tom") e se está ligado. */
    public static final class Block {
        public final String kind, color;
        public final double value;
        public final boolean on;

        public Block(String kind, double value, String color, boolean on) {
            this.kind = kind;
            this.value = value;
            this.color = color == null ? "#6699ff" : color;
            this.on = on;
        }
    }

    /** Gera o código GLSL dos blocos (passos de coordenada primeiro, depois os de cor, na ordem da lista). */
    public static String generate(java.util.List<Block> blocks) {
        StringBuilder uv = new StringBuilder(), col = new StringBuilder();
        for (int i = 0; blocks != null && i < blocks.size(); i++) {
            Block b = blocks.get(i);
            if (b == null || !b.on) continue;
            String k = b.kind;
            Object[] def = kind(k);
            if (def == null) continue;
            String v = f(b.value);
            switch (k) {
                case "wave": uv.append("  uv.x += sin(uv.y * 30.0 + tempo * 3.0) * 0.004 * ").append(v).append(";\n"); break;
                case "swirl":
                    uv.append("  { vec2 c = uv - 0.5; float a = ").append(v).append(" * max(0.0, 0.5 - length(c)) * 4.0;\n")
                            .append("    uv = vec2(c.x * cos(a) - c.y * sin(a), c.x * sin(a) + c.y * cos(a)) + 0.5; }\n");
                    break;
                case "zoom": uv.append("  uv = (uv - 0.5) / max(0.05, ").append(v).append(") + 0.5;\n"); break;
                case "shake":
                    uv.append("  uv += vec2(sin(tempo * 47.0), cos(tempo * 53.0)) * 0.004 * ").append(v).append(";\n");
                    break;
                case "pixelate":
                    uv.append("  { vec2 px = resolucao / max(1.0, ").append(v).append("); uv = (floor(uv * px) + 0.5) / px; }\n");
                    break;
                case "chroma":
                    col.append("  { vec2 d = (uv - 0.5) * 0.01 * ").append(v)
                            .append("; c.r = cena(uv + d).r; c.b = cena(uv - d).b; }\n");
                    break;
                case "gray": col.append("  c.rgb = mix(c.rgb, vec3(dot(c.rgb, vec3(0.299, 0.587, 0.114))), ").append(v).append(");\n"); break;
                case "sepia":
                    col.append("  c.rgb = mix(c.rgb, vec3(dot(c.rgb, vec3(0.299, 0.587, 0.114))) * vec3(1.2, 1.0, 0.78), ").append(v).append(");\n");
                    break;
                case "invert": col.append("  c.rgb = mix(c.rgb, 1.0 - c.rgb, ").append(v).append(");\n"); break;
                case "tint": col.append("  c.rgb = mix(c.rgb, c.rgb * ").append(rgb(b.color)).append(" * 1.6, ").append(v).append(");\n"); break;
                case "contrast": col.append("  c.rgb = (c.rgb - 0.5) * ").append(v).append(" + 0.5;\n"); break;
                case "brightness": col.append("  c.rgb += ").append(v).append(";\n"); break;
                case "posterize":
                    col.append("  { float n = max(2.0, ").append(v).append("); c.rgb = floor(c.rgb * n) / (n - 1.0); }\n");
                    break;
                case "scanlines": col.append("  c.rgb *= 1.0 - ").append(v).append(" * (0.5 + 0.5 * sin(uv.y * resolucao.y * 1.5));\n"); break;
                case "noise":
                    col.append("  c.rgb += (fract(sin(dot(uv * (tempo + 1.0), vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * ")
                            .append(v).append(";\n");
                    break;
                case "vignette": col.append("  c.rgb *= 1.0 - ").append(v).append(" * smoothstep(0.3, 0.85, distance(uv, vec2(0.5)));\n"); break;
                case "pulse": col.append("  c.rgb *= 1.0 + ").append(v).append(" * sin(tempo * 6.0);\n"); break;
                default: break;
            }
        }
        return "// Gerado pelos blocos (mude os blocos, não este código)\n"
                + "vec4 efeito(vec2 uv) {\n" + uv + "  vec4 c = cena(uv);\n" + col + "  return vec4(clamp(c.rgb, 0.0, 1.0), 1.0);\n}\n";
    }
}
