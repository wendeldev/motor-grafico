package com.motorgrafico.editor;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;

/**
 * Imagem de pixel art com quadros de animação, sem classes do Android (testada fora do aparelho).
 * A folha é uma grade de quadros (frameW × frameH), cols × rows; cores em ARGB (0 = transparente).
 * Ferramentas trabalham dentro do quadro atual, em coordenadas do quadro.
 */
public class PixelCanvas {
    public int w, h, frameW, frameH;
    public int[] px;
    public int frame = 0;

    private static final int MAX_UNDO = 60;
    private final ArrayDeque<Snapshot> undo = new ArrayDeque<>(), redo = new ArrayDeque<>();

    private static final class Snapshot {
        final int w, h, frame;
        final int[] px;
        Snapshot(PixelCanvas c) { w = c.w; h = c.h; frame = c.frame; px = c.px.clone(); }
    }

    public PixelCanvas(int frameW, int frameH, int frames) {
        this.frameW = Math.max(1, frameW);
        this.frameH = Math.max(1, frameH);
        this.w = this.frameW * Math.max(1, frames);
        this.h = this.frameH;
        px = new int[w * h];
    }

    /** Folha existente (pixels ARGB de w × h), com o tamanho do quadro. */
    public PixelCanvas(int[] pixels, int w, int h, int frameW, int frameH) {
        this.w = w;
        this.h = h;
        this.frameW = Math.max(1, Math.min(frameW, w));
        this.frameH = Math.max(1, Math.min(frameH, h));
        px = pixels.clone();
    }

    public int cols() { return Math.max(1, w / frameW); }
    public int rows() { return Math.max(1, h / frameH); }
    public int frames() { return cols() * rows(); }
    private int ox(int f) { return (f % cols()) * frameW; }
    private int oy(int f) { return (f / cols()) * frameH; }

    /** Pixel do quadro f (coordenadas do quadro). */
    public int get(int f, int x, int y) {
        if (x < 0 || y < 0 || x >= frameW || y >= frameH || f < 0 || f >= frames()) return 0;
        return px[(oy(f) + y) * w + ox(f) + x];
    }

    public int get(int x, int y) { return get(frame, x, y); }

    private void put(int x, int y, int c) {
        if (x < 0 || y < 0 || x >= frameW || y >= frameH) return;
        px[(oy(frame) + y) * w + ox(frame) + x] = c;
    }

    // ---------------------------------------------------------------- desfazer

    /** Chamar antes de cada traço/ação (um desfazer por traço). */
    public void checkpoint() {
        undo.push(new Snapshot(this));
        while (undo.size() > MAX_UNDO) undo.removeLast();
        redo.clear();
    }

    public boolean canUndo() { return !undo.isEmpty(); }
    public boolean canRedo() { return !redo.isEmpty(); }

    public boolean undo() {
        if (undo.isEmpty()) return false;
        redo.push(new Snapshot(this));
        apply(undo.pop());
        return true;
    }

    public boolean redo() {
        if (redo.isEmpty()) return false;
        undo.push(new Snapshot(this));
        apply(redo.pop());
        return true;
    }

    private void apply(Snapshot s) {
        w = s.w; h = s.h; px = s.px; frame = Math.min(s.frame, frames() - 1);
    }

    // ---------------------------------------------------------------- ferramentas

    public void pencil(int x, int y, int c) { put(x, y, c); }

    /** Linha de Bresenham (traço contínuo ao arrastar). */
    public void line(int x0, int y0, int x1, int y1, int c) {
        int dx = Math.abs(x1 - x0), dy = -Math.abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
        while (true) {
            put(x0, y0, c);
            if (x0 == x1 && y0 == y1) break;
            int e2 = 2 * err;
            if (e2 >= dy) { err += dy; x0 += sx; }
            if (e2 <= dx) { err += dx; y0 += sy; }
        }
    }

    public void rect(int x0, int y0, int x1, int y1, int c, boolean filled) {
        int ax = Math.min(x0, x1), bx = Math.max(x0, x1), ay = Math.min(y0, y1), by = Math.max(y0, y1);
        for (int y = ay; y <= by; y++)
            for (int x = ax; x <= bx; x++)
                if (filled || x == ax || x == bx || y == ay || y == by) put(x, y, c);
    }

    /** Balde: pinta a região da mesma cor (4 vizinhos), só dentro do quadro. */
    public int fill(int x, int y, int c) {
        if (x < 0 || y < 0 || x >= frameW || y >= frameH) return 0;
        int target = get(x, y);
        if (target == c) return 0;
        int n = 0;
        ArrayDeque<int[]> q = new ArrayDeque<>();
        q.add(new int[]{x, y});
        put(x, y, c);
        while (!q.isEmpty()) {
            int[] p = q.poll();
            n++;
            int[][] nb = {{p[0] + 1, p[1]}, {p[0] - 1, p[1]}, {p[0], p[1] + 1}, {p[0], p[1] - 1}};
            for (int[] k : nb) {
                if (k[0] < 0 || k[1] < 0 || k[0] >= frameW || k[1] >= frameH || get(k[0], k[1]) != target) continue;
                put(k[0], k[1], c);
                q.add(k);
            }
        }
        return n;
    }

    /** Espelha o quadro atual na horizontal. */
    public void flipH() {
        for (int y = 0; y < frameH; y++)
            for (int x = 0; x < frameW / 2; x++) {
                int a = get(x, y), b = get(frameW - 1 - x, y);
                put(x, y, b);
                put(frameW - 1 - x, y, a);
            }
    }

    public void clearFrame() {
        for (int y = 0; y < frameH; y++) for (int x = 0; x < frameW; x++) put(x, y, 0);
    }

    // ---------------------------------------------------------------- quadros

    /**
     * Novo quadro depois do atual (cópia do atual se duplicate). Folha de uma linha: cresce para o lado;
     * em grade: cresce uma linha quando a última está cheia. Vai para o quadro novo.
     */
    public void addFrame(boolean duplicate) {
        int[] copy = new int[frameW * frameH];
        if (duplicate) for (int y = 0; y < frameH; y++) for (int x = 0; x < frameW; x++) copy[y * frameW + x] = get(x, y);
        List<int[]> all = new ArrayList<>();
        for (int f = 0; f < frames(); f++) all.add(frameData(f));
        all.add(frame + 1, copy);
        layout(all, rows() == 1);
        frame = frame + 1;
    }

    /** Remove o quadro atual (sobra pelo menos um). */
    public boolean removeFrame() {
        if (frames() <= 1) return false;
        List<int[]> all = new ArrayList<>();
        for (int f = 0; f < frames(); f++) if (f != frame) all.add(frameData(f));
        layout(all, rows() == 1);
        frame = Math.min(frame, frames() - 1);
        return true;
    }

    private int[] frameData(int f) {
        int[] d = new int[frameW * frameH];
        for (int y = 0; y < frameH; y++) for (int x = 0; x < frameW; x++) d[y * frameW + x] = get(f, x, y);
        return d;
    }

    /** Remonta a folha com os quadros na ordem: uma linha (singleRow) ou mantendo o número de colunas. */
    private void layout(List<int[]> all, boolean singleRow) {
        int cols = singleRow ? all.size() : cols();
        int rows = (all.size() + cols - 1) / cols;
        w = cols * frameW;
        h = rows * frameH;
        px = new int[w * h];
        for (int f = 0; f < all.size(); f++) {
            int fx = (f % cols) * frameW, fy = (f / cols) * frameH;
            int[] d = all.get(f);
            for (int y = 0; y < frameH; y++) System.arraycopy(d, y * frameW, px, (fy + y) * w + fx, frameW);
        }
    }

    /** Quadros com algum pixel (para criar a animação). */
    public List<Integer> nonEmptyFrames() {
        List<Integer> out = new ArrayList<>();
        for (int f = 0; f < frames(); f++) {
            boolean any = false;
            for (int y = 0; y < frameH && !any; y++) for (int x = 0; x < frameW && !any; x++) any = get(f, x, y) != 0;
            if (any) out.add(f);
        }
        return out;
    }
}
