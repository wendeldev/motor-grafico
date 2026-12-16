import com.motorgrafico.runtime.AutoQuality;
import com.motorgrafico.runtime.DeviceTier;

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

    static DeviceTier.Info info(long ram, long avail, int cores, String gpu, int w, int h, int thermal) {
        DeviceTier.Info d = new DeviceTier.Info();
        d.totalRamMb = ram; d.availRamMb = avail; d.cores = cores; d.gpu = gpu; d.screenW = w; d.screenH = h; d.thermal = thermal;
        return d;
    }

    static int tier(long ram, long avail, int cores, String gpu, int w, int h, int thermal) {
        return DeviceTier.choose(info(ram, avail, cores, gpu, w, h, thermal)).level;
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
        // Aparelho esquentou: limite de cima na hora; não sobe acima do limite; esfriou, volta a poder subir.
        AutoQuality t = new AutoQuality(2);
        check(t.cap(DeviceTier.thermalCap(DeviceTier.THERMAL_MODERATE)) == 1, "aparelho quente (moderado): desce para média");
        run(t, 60, 120);
        check(t.level() == 1, "quente: não sobe mesmo com FPS sobrando");
        check(t.cap(DeviceTier.thermalCap(DeviceTier.THERMAL_SEVERE)) == 0, "muito quente: baixa");
        check(t.cap(DeviceTier.thermalCap(DeviceTier.THERMAL_NONE)) == -1, "esfriou: tira o limite sem mudar na hora");
        run(t, 60, 40);
        check(t.level() >= 1, "esfriou e sobrou FPS: sobe de novo aos poucos (nível " + t.level() + ")");

        // Nível inicial pelo aparelho.
        check(tier(6144, 3000, 8, "Adreno (TM) 650", 2400, 1080, 0) == 2, "6 GB, Adreno 650: alta");
        check(tier(4096, 1500, 8, "Mali-G57", 1600, 720, 0) == 2, "4 GB (exatos): alta");
        check(tier(3072, 1200, 8, "Mali-G57", 1600, 720, 0) == 1, "3 GB: média (qualidade normal)");
        check(tier(1536, 600, 4, "Mali-G52", 1280, 720, 0) == 0, "1,5 GB: baixa");
        check(tier(8192, 300, 8, "Adreno (TM) 730", 2400, 1080, 0) == 1, "8 GB mas só 300 MB livres agora: um nível abaixo");
        check(tier(6144, 3000, 2, "", 1920, 1080, 0) == 1, "2 núcleos: no máximo média");
        check(tier(6144, 3000, 8, "Mali-400 MP", 1280, 720, 0) == 0, "GPU muito antiga (Mali-400): baixa");
        check(tier(6144, 3000, 8, "Mali-T760", 1920, 1080, 0) == 1, "GPU antiga (Mali-T760): média");
        check(tier(6144, 3000, 8, "Mali-G57", 2800, 1752, 0) == 1, "tablet 2800x1752 com GPU média: média");
        check(tier(8192, 3000, 8, "Adreno (TM) 740", 3200, 1440, 0) == 2, "tela grande com GPU de topo: alta");
        check(tier(8192, 3000, 8, "Adreno (TM) 740", 2400, 1080, DeviceTier.THERMAL_SEVERE) == 0, "aparelho muito quente: baixa");
        check(tier(0, 0, 0, "", 0, 0, 0) == 2, "nada conhecido (ex.: navegador): alta, o FPS ajusta depois");
        DeviceTier.Info low = new DeviceTier.Info();
        low.totalRamMb = 6144; low.lowRamDevice = true;
        check(DeviceTier.choose(low).level == 0, "Android diz 'pouca memória': baixa");
        System.out.println("motivo exemplo: " + DeviceTier.choose(info(3072, 1200, 8, "Mali-G57", 1600, 720, 0)).reason);

        System.out.println(fails == 0 ? "QUALIDADE AUTOMÁTICA: tudo ok" : "QUALIDADE AUTOMÁTICA: " + fails + " falhas");
        System.exit(fails == 0 ? 0 : 1);
    }
}
