package com.motorgrafico.runtime;

/**
 * Qualidade automática pelo FPS: começa na alta e desce um nível quando o jogo fica abaixo de ~45 FPS por alguns
 * segundos; volta a subir quando sobra folga por bastante tempo. Para não ficar indo e voltando: depois de descer,
 * espera antes de tentar subir; se ao subir o FPS cai de novo logo, aquele nível fica bloqueado nesta partida.
 *
 * Java puro (sem Android): testado no computador (engine/tests/input/AutoQualityTest.java).
 */
public final class AutoQuality {
    public static final int LOW = 0, HIGH = 2;
    /** Abaixo disto (FPS) por {@link #DROP_AFTER} segundos: desce um nível. */
    static final float DROP_FPS = 45f, DROP_AFTER = 2.5f;
    /** Acima disto por {@link #RAISE_AFTER} segundos: tenta subir um nível. */
    static final float RAISE_FPS = 57f, RAISE_AFTER = 12f;
    /** Depois de descer, não tenta subir antes disto (s). */
    static final float COOLDOWN = 20f;
    /** Subiu e caiu de novo em menos que isto (s): o nível de cima fica bloqueado. */
    static final float FAIL_WINDOW = 8f;

    private int level;
    private int maxAllowed = HIGH;
    private float low, high, sinceChange, sinceRaise = 1e9f;
    private boolean lastWasRaise;
    private float avg = -1;

    public AutoQuality(int start) {
        level = Math.max(LOW, Math.min(HIGH, start));
    }

    public int level() {
        return level;
    }

    /**
     * Uma amostra de FPS (média recente) a cada dt segundos. Retorna o novo nível se mudou, ou -1.
     * fps <= 0 (ainda medindo, jogo pausado) é ignorado.
     */
    public int sample(float fps, float dt) {
        if (fps <= 0 || dt <= 0) return -1;
        avg = avg < 0 ? fps : avg + (fps - avg) * Math.min(1f, dt * 2f);   // suaviza picos de um quadro
        sinceChange += dt;
        sinceRaise += dt;
        low = avg < DROP_FPS ? low + dt : 0;
        high = avg >= RAISE_FPS ? high + dt : 0;
        if (low >= DROP_AFTER && level > LOW) {
            // Subiu há pouco e já não aguentou: não tenta mais aquele nível nesta partida.
            if (lastWasRaise && sinceRaise < FAIL_WINDOW) maxAllowed = level - 1;
            return change(level - 1, false);
        }
        if (high >= RAISE_AFTER && level < maxAllowed && level < thermalMax && sinceChange >= COOLDOWN) {
            sinceRaise = 0;
            return change(level + 1, true);
        }
        return -1;
    }

    /**
     * Limite de cima vindo de fora (aparelho esquentou: {@link DeviceTier#thermalCap}). Desce na hora se estiver acima.
     * Retorna o novo nível se mudou, ou -1. Chamar de novo com HIGH quando esfriar tira o limite.
     */
    public int cap(int max) {
        max = Math.max(LOW, Math.min(HIGH, max));
        thermalMax = max;
        if (level > max) return change(max, false);
        return -1;
    }

    private int thermalMax = HIGH;

    private int change(int to, boolean raise) {
        level = to;
        lastWasRaise = raise;
        low = high = sinceChange = 0;
        avg = -1;   // mede de novo no nível novo
        return level;
    }
}
