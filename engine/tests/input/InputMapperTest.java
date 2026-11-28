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
        // Analógico: zona morta e direção.
        m.axes(0.2f, 0.1f, 0, 0);
        check(events.isEmpty(), "analógico na zona morta não anda");
        m.axes(0.9f, 0, 0, 0);
        check(events.equals(List.of("right+")), "analógico para a direita");
        // Direcional (hat) também para a direita: continua apertado ao soltar só o analógico.
        m.axes(0.9f, 0, 1, 0);
        check(events.size() == 1, "duas fontes na mesma direção: um aperto só");
        m.axes(0, 0, 1, 0);
        check(events.size() == 1, "soltou o analógico, o direcional segura");
        m.axes(0, 0, 0, 0);
        check(events.equals(List.of("right+", "right-")), "soltou os dois: solta");
        events.clear();
        m.axes(-1, -1, 0, 0);
        check(events.contains("left+") && events.contains("up+"), "diagonal: esquerda e cima");
        // Teclado: setas e WASD.
        events.clear();
        m.releaseAll();
        check(events.contains("left-") && events.contains("up-"), "soltar tudo");
        events.clear();
        m.key(InputMapper.KEYCODE_D, true, false);
        m.key(InputMapper.KEYCODE_DPAD_RIGHT, true, false);
        m.key(InputMapper.KEYCODE_D, false, false);
        check(events.equals(List.of("right+")), "D e seta: segura enquanto uma estiver apertada");
        m.key(InputMapper.KEYCODE_DPAD_RIGHT, false, false);
        check(events.equals(List.of("right+", "right-")), "teclado solta");
        check(m.takeUsed() && !m.takeUsed(), "uso do controle detectado (para esconder os botões de toque)");
        check(InputMapper.actionFor(4) == null, "outras teclas (voltar) não são do jogo");
        System.out.println(failures == 0 ? "CONTROLE: tudo ok" : "CONTROLE: " + failures + " falha(s)");
        System.exit(failures == 0 ? 0 : 1);
    }
}
