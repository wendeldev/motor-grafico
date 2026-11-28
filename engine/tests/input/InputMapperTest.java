import com.motorgrafico.runtime.InputMapper;

import java.util.ArrayList;
import java.util.List;

/** Teste do mapeamento de controle/teclado (Java puro, roda fora do Android). */
public class InputMapperTest {
    static int failures = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) failures++;
    }

    public static void main(String[] args) {
        final List<String> events = new ArrayList<>();
        InputMapper m = new InputMapper(new InputMapper.Sink() {
            @Override
            public void set(String action, boolean down) {
                events.add(action + (down ? "+" : "-"));
            }
        });
        check("jump".equals(m.key(InputMapper.KEYCODE_BUTTON_A, true, false)) && events.equals(List.of("jump+")), "A aperta pular");
        m.key(InputMapper.KEYCODE_BUTTON_A, true, true);
        check(events.size() == 1, "repetição da tecla não duplica");
        m.key(InputMapper.KEYCODE_BUTTON_A, false, false);
        check(events.get(1).equals("jump-"), "soltar A solta pular");
        events.clear();
        m.key(InputMapper.KEYCODE_BUTTON_B, true, false);
        m.key(InputMapper.KEYCODE_BUTTON_X, true, false);
        m.key(InputMapper.KEYCODE_BUTTON_Y, true, false);
        check(events.equals(List.of("attack+", "action1+", "action2+")), "B ataca, X ação 1, Y ação 2");
        check("pause".equals(m.key(InputMapper.KEYCODE_BUTTON_START, true, false)), "Start = pausa");
        events.clear();
        // Analógico: vai contínuo (360°), não vira botão; a zona morta fica no motor.
        final List<float[]> axes = new ArrayList<>();
        InputMapper m2 = new InputMapper(new InputMapper.Sink() {
            @Override
            public void set(String action, boolean down) {
                events.add(action + (down ? "+" : "-"));
            }

            @Override
            public void axis(float x, float y) {
                axes.add(new float[] {x, y});
            }
        });
        m2.axes(0.5f, -0.3f, 0, 0);
        check(events.isEmpty() && axes.size() == 1 && axes.get(0)[0] == 0.5f && axes.get(0)[1] == -0.3f,
              "analógico manda o valor contínuo (sem apertar direções)");
        m2.axes(0.502f, -0.301f, 0, 0);
        check(axes.size() == 1, "mudança mínima não reenvia");
        m2.axes(3f, 0, 0, 0);
        check(axes.size() == 2 && axes.get(1)[0] == 1f, "valor limitado a 1");
        m2.axes(Float.NaN, 0, 0, 0);
        check(axes.size() == 3 && axes.get(2)[0] == 0 && axes.get(2)[1] == 0, "valor inválido vira centro");
        m2.axes(0.1f, 0.1f, 0, 0);
        m2.takeUsed();
        m2.axes(0.1f, 0.05f, 0, 0);
        check(!m2.takeUsed(), "analógico quase no centro não esconde os botões de toque");
        m2.axes(0.8f, 0, 0, 0);
        check(m2.takeUsed(), "analógico inclinado conta como uso do controle");
        int n = axes.size();
        m2.releaseAll();
        check(axes.size() == n + 1 && axes.get(n)[0] == 0 && axes.get(n)[1] == 0, "soltar tudo centraliza o analógico");
        // Direcional (hat): continua digital.
        events.clear();
        m2.axes(0, 0, 1, 0);
        check(events.equals(List.of("right+")), "direcional para a direita");
        m2.axes(0, 0, 1, 0);
        check(events.size() == 1, "direcional parado: um aperto só");
        m2.axes(0, 0, 0, 0);
        check(events.equals(List.of("right+", "right-")), "soltou o direcional: solta");
        events.clear();
        m2.axes(0, 0, -1, -1);
        check(events.contains("left+") && events.contains("up+"), "diagonal: esquerda e cima");
        m.axes(-1, -1, -1, -1);
        check(events.contains("left+"), "sem axis() no Sink o analógico é ignorado sem erro");
        m2.releaseAll();
        check(events.contains("left-") && events.contains("up-"), "soltar tudo");
        events.clear();
        m.releaseAll();
        // Teclado: setas e WASD.
        events.clear();
        m.key(InputMapper.KEYCODE_D, true, false);
        m.key(InputMapper.KEYCODE_DPAD_RIGHT, true, false);
        m.key(InputMapper.KEYCODE_D, false, false);
        check(events.equals(List.of("right+")), "D e seta: segura enquanto uma estiver apertada");
        m.key(InputMapper.KEYCODE_DPAD_RIGHT, false, false);
        check(events.equals(List.of("right+", "right-")), "teclado solta");
        check(m.takeUsed() && !m.takeUsed(), "uso do controle detectado (para esconder os botões de toque)");
        check(InputMapper.actionFor(4) == null, "outras teclas (voltar) não são do jogo");
        check("skill1".equals(InputMapper.actionFor(InputMapper.KEYCODE_K)) && "skill4".equals(InputMapper.actionFor(InputMapper.KEYCODE_O))
              && "skill2".equals(InputMapper.actionFor(InputMapper.KEYCODE_BUTTON_R2)), "poderes: K, L, I, O e gatilhos do controle");
        System.out.println(failures == 0 ? "CONTROLE: tudo ok" : "CONTROLE: " + failures + " falha(s)");
        System.exit(failures == 0 ? 0 : 1);
    }
}
