package com.motorgrafico.runtime;

import java.util.Locale;

/**
 * Qualidade gráfica inicial pelo aparelho (Java puro, testado no computador: engine/tests/input/AutoQualityTest.java).
 *
 * Regras (o jogo depois continua se ajustando pelo FPS com {@link AutoQuality}):
 *  - RAM total: 4 GB ou mais começa na ALTA; de 2 a 4 GB na MÉDIA (qualidade normal); menos de 2 GB ou aparelho
 *    marcado pelo Android como "pouca memória" na BAIXA.
 *  - Memória livre agora abaixo de 400 MB: um nível abaixo (o jogo precisa de espaço para texturas).
 *  - Processador com menos de 4 núcleos: no máximo MÉDIA.
 *  - Placa de vídeo antiga conhecida (Mali-400/450, Mali-T6xx/T7xx, Adreno 2xx/3xx/4xx, PowerVR SGX/GE8100...):
 *    no máximo BAIXA (as mais antigas) ou MÉDIA.
 *  - Tela muito grande (mais de 2560x1440) com GPU que não é de topo: no máximo MÉDIA (a resolução de desenho já
 *    é limitada por nível em {@code PlaySession.applyQuality}).
 *  - Temperatura (Android 10+): MODERADA limita à MÉDIA; GRAVE ou pior, à BAIXA. Durante o jogo o mesmo limite é
 *    aplicado quando o aparelho esquenta ({@link #thermalCap}).
 */
public final class DeviceTier {
    public static final int LOW = 0, MEDIUM = 1, HIGH = 2;
    /** PowerManager.THERMAL_STATUS_* (Android 10+). */
    public static final int THERMAL_NONE = 0, THERMAL_LIGHT = 1, THERMAL_MODERATE = 2, THERMAL_SEVERE = 3;

    /** O que se sabe do aparelho; valores desconhecidos ficam 0 / vazio e não pesam na decisão. */
    public static final class Info {
        public long totalRamMb, availRamMb;
        public boolean lowRamDevice;
        public int cores;
        public String gpu = "";
        public int screenW, screenH;
        public int thermal;
    }

    /** Nível escolhido e o motivo (mostrado nas opções do jogo). */
    public static final class Choice {
        public final int level;
        public final String reason;

        Choice(int level, String reason) {
            this.level = level;
            this.reason = reason;
        }
    }

    private DeviceTier() {}

    /** GPU antiga: 0 = muito antiga (só baixa), 1 = antiga (até média), 2 = boa ou desconhecida. */
    static int gpuClass(String renderer) {
        String g = renderer == null ? "" : renderer.toLowerCase(Locale.ROOT);
        if (g.isEmpty()) return 2;
        if (g.contains("mali-400") || g.contains("mali-450") || g.contains("powervr sgx") || g.contains("adreno (tm) 2")
                || g.contains("adreno (tm) 3") || g.contains("videocore") || g.contains("tegra 3") || g.contains("tegra 2"))
            return 0;
        if (g.matches(".*mali-t[67]\\d\\d.*") || g.contains("adreno (tm) 4") || g.contains("adreno (tm) 50")
                || g.contains("powervr rogue ge8") || g.contains("mali-g31") || g.contains("mali-g51") || g.contains("mali-g52"))
            return 1;
        return 2;
    }

    /** GPU de topo (aguenta tela grande na alta). */
    static boolean gpuTop(String renderer) {
        String g = renderer == null ? "" : renderer.toLowerCase(Locale.ROOT);
        return g.matches(".*adreno \\(tm\\) (6[4-9]\\d|[7-9]\\d\\d).*") || g.matches(".*mali-g(7[1-9]|[89]\\d|7\\d\\d|9\\d\\d).*")
                || g.contains("immortalis") || g.contains("xclipse") || g.contains("apple");
    }

    public static Choice choose(Info d) {
        StringBuilder why = new StringBuilder();
        int level;
        if (d.lowRamDevice || (d.totalRamMb > 0 && d.totalRamMb < 2048)) {
            level = LOW;
            why.append("pouca memória (").append(gb(d.totalRamMb)).append(")");
        } else if (d.totalRamMb > 0 && d.totalRamMb < 4096) {
            level = MEDIUM;
            why.append(gb(d.totalRamMb)).append(" de memória");
        } else {
            level = HIGH;
            why.append(d.totalRamMb > 0 ? gb(d.totalRamMb) + " de memória" : "memória desconhecida");
        }
        if (d.availRamMb > 0 && d.availRamMb < 400 && level > LOW) {
            level--;
            why.append(", pouca memória livre agora");
        }
        if (d.cores > 0 && d.cores < 4 && level > MEDIUM) {
            level = MEDIUM;
            why.append(", ").append(d.cores).append(" núcleos");
        }
        int gc = gpuClass(d.gpu);
        if (gc < level) {
            level = gc;
            why.append(", placa de vídeo antiga");
        }
        long px = (long) d.screenW * d.screenH;
        if (px > 2560L * 1440L && level > MEDIUM && !gpuTop(d.gpu)) {
            level = MEDIUM;
            why.append(", tela muito grande");
        }
        int cap = thermalCap(d.thermal);
        if (cap < level) {
            level = cap;
            why.append(", aparelho quente");
        }
        return new Choice(level, why.toString());
    }

    /** Nível máximo para a temperatura atual. */
    public static int thermalCap(int status) {
        if (status >= THERMAL_SEVERE) return LOW;
        if (status >= THERMAL_MODERATE) return MEDIUM;
        return HIGH;
    }

    static String gb(long mb) {
        if (mb <= 0) return "?";
        return String.format(Locale.ROOT, "%.1f GB", mb / 1024.0).replace('.', ',');
    }
}
