import com.motorgrafico.editor.PixelCanvas;

/** Teste do editor de pixel art (Java puro, roda fora do Android). */
public class PixelCanvasTest {
    static int failures = 0;

    static void check(boolean ok, String what) {
        System.out.println((ok ? "[ok]    " : "[FALHA] ") + what);
        if (!ok) failures++;
    }

    public static void main(String[] args) {
        final int RED = 0xFFFF0000, BLUE = 0xFF0000FF, GREEN = 0xFF00FF00;
        PixelCanvas c = new PixelCanvas(8, 8, 2);
        check(c.w == 16 && c.h == 8 && c.frames() == 2, "folha nova de 2 quadros 8x8");
        c.checkpoint();
        c.line(0, 0, 7, 7, RED);
        check(c.get(0, 0) == RED && c.get(3, 3) == RED && c.get(7, 7) == RED && c.get(1, 0) == 0, "linha diagonal");
        check(c.get(1, 0, 0) == 0, "linha só no quadro atual");
        c.checkpoint();
        int n = c.fill(7, 0, BLUE);
        check(n == 28 && c.get(7, 0) == BLUE && c.get(0, 7) == 0, "balde para na linha (28 pixels do triângulo de cima)");
        c.checkpoint();
        c.rect(0, 0, 3, 3, GREEN, false);
        check(c.get(0, 3) == GREEN && c.get(1, 1) == RED && c.get(2, 2) == RED, "retângulo só a borda");
        check(c.undo() && c.get(0, 3) == 0, "desfazer o retângulo");
        check(c.undo() && c.get(7, 0) == 0, "desfazer o balde");
        check(c.redo() && c.get(7, 0) == BLUE, "refazer o balde");
        // Quadros: duplicar, desenhar no novo, conferir que o anterior não mudou.
        c.checkpoint();
        c.addFrame(true);
        check(c.frames() == 3 && c.frame == 1 && c.w == 24, "duplicar quadro: 3 quadros, foi para o novo");
        check(c.get(1, 7, 0) == BLUE && c.get(2, 0, 0) == 0, "cópia certa e o antigo 2º quadro foi para o 3º");
        c.pencil(0, 7, GREEN);
        check(c.get(1, 0, 7) == GREEN && c.get(0, 0, 7) == 0, "desenho no quadro novo não mexe no primeiro");
        c.flipH();
        check(c.get(1, 7, 7) == GREEN && c.get(1, 0, 0) == BLUE, "espelhar na horizontal");
        check(c.nonEmptyFrames().size() == 2, "dois quadros com desenho");
        c.checkpoint();
        check(c.removeFrame() && c.frames() == 2 && c.frame == 1, "excluir quadro");
        check(c.undo() && c.frames() == 3, "desfazer a exclusão do quadro");
        // Folha existente em grade (2x2 quadros de 4x4): adicionar quadro cria uma linha nova.
        int[] pix = new int[8 * 8];
        pix[0] = RED;
        PixelCanvas g = new PixelCanvas(pix, 8, 8, 4, 4);
        check(g.frames() == 4 && g.cols() == 2 && g.get(0, 0, 0) == RED, "folha em grade 2x2");
        g.frame = 3;
        g.addFrame(false);
        check(g.frames() == 6 && g.h == 12 && g.w == 8 && g.frame == 4 && g.get(0, 0, 0) == RED, "grade cresce uma linha");
        // Fora do quadro: ignorado.
        g.pencil(-1, 99, RED);
        g.fill(50, 50, RED);
        check(true, "coordenadas fora do quadro não quebram");
        System.out.println(failures == 0 ? "PIXEL ART: tudo ok" : "PIXEL ART: " + failures + " falha(s)");
        System.exit(failures == 0 ? 0 : 1);
    }
}
