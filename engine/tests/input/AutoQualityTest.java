import com.motorgrafico.runtime.AutoQuality;

/** Qualidade automática: desce quando o FPS cai, sobe com folga, não fica oscilando. */
public class AutoQualityTest {
    static int fails = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) fails++;
    }

    /** Roda segundos de jogo a um FPS fixo (amostras de 1/15 s, como o PlaySession). */
    static void run(AutoQuality q, float fps, float seconds) {
        for (float t = 0; t < seconds; t += 1f / 15) q.sample(fps, 1f / 15);
    }

    public static void main(String[] a) {
        AutoQuality q = new AutoQuality(2);
        run(q, 60, 30);
        check(q.level() == 2, "60 FPS: continua na alta");
        run(q, 30, 1);
        check(q.level() == 2, "queda curta (1 s) não muda nada");
        run(q, 30, 4);
        check(q.level() == 1, "30 FPS por 4 s: desce para média");
        run(q, 30, 4);
        check(q.level() == 0, "continua lento: desce para baixa");
        run(q, 30, 60);
        check(q.level() == 0, "nunca abaixo da baixa");
        // Espera depois de descer: aparelho que só esquentou um pouco não volta na hora.
        AutoQuality c = new AutoQuality(2);
        run(c, 30, 4);
        check(c.level() == 1, "desceu para média");
        run(c, 60, 15);
        check(c.level() == 1, "folga logo depois de descer: espera (20 s)");
        run(c, 60, 8);
        check(c.level() == 2, "folga longa: volta para alta");
        // Subiu e o FPS caiu de novo logo: volta e não tenta mais a alta nesta partida.
        run(c, 35, 4);
        check(c.level() == 1, "não aguentou a alta: volta para média");
        run(c, 60, 180);
        check(c.level() == 1, "alta bloqueada nesta partida (sem ficar indo e voltando)");
        // Picos isolados (um quadro lento) não derrubam.
        AutoQuality p = new AutoQuality(2);
        for (int i = 0; i < 600; i++) p.sample(i % 15 == 0 ? 20 : 60, 1f / 15);
        check(p.level() == 2, "picos isolados não derrubam a qualidade");
        check(p.sample(0, 1f / 15) == -1, "FPS 0 (pausado) é ignorado");
        System.out.println(fails == 0 ? "QUALIDADE AUTOMÁTICA: tudo ok" : "QUALIDADE AUTOMÁTICA: " + fails + " falhas");
        System.exit(fails == 0 ? 0 : 1);
    }
}
