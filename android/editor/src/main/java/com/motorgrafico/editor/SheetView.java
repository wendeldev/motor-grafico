package com.motorgrafico.editor;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.view.MotionEvent;
import android.view.View;

import java.io.File;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Mostra uma spritesheet com a grade de quadros. Tocar num quadro chama o callback com o
 * índice (linha * colunas + coluna). Usado na paleta de tiles, no editor de animações e
 * para escolher o quadro de um objeto.
 */
public class SheetView extends View {
    private static final Map<String, Bitmap> cache = new HashMap<>();

    public static Bitmap load(String path) {
        Bitmap b = cache.get(path);
        if (b == null && new File(path).exists()) {
            BitmapFactory.Options o = new BitmapFactory.Options();
            o.inScaled = false;
            b = BitmapFactory.decodeFile(path, o);
            if (b != null) cache.put(path, b);
        }
        return b;
    }

    public static void clearCache() {
        cache.clear();
    }

    private Bitmap bmp;
    private int frameW = 32, frameH = 32;
    private float scale = 1;
    private final List<Integer> marked = new ArrayList<>();
    private final Map<Integer, String> labels = new HashMap<>();
    private final Paint labelBg = new Paint();
    private int selected = -1;
    private Ui.Callback<Integer> onTap;
    private final Paint grid = new Paint();
    private final Paint sel = new Paint();
    private final Paint num = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint px = new Paint();
    private final Paint checker = new Paint();
    private float downX, downY;

    public SheetView(Context c) {
        super(c);
        grid.setColor(0x88FFFFFF);
        grid.setStrokeWidth(1);
        sel.setStyle(Paint.Style.STROKE);
        sel.setColor(0xFFFFD21F);
        sel.setStrokeWidth(Ui.dp(c, 3));
        num.setColor(0xFFFFD21F);
        num.setTextSize(Ui.dp(c, 12));
        num.setFakeBoldText(true);
        px.setFilterBitmap(false);
        checker.setColor(0xFF3A3D46);
    }

    public void setSheet(String path, int frameW, int frameH) {
        bmp = path == null ? null : load(path);
        this.frameW = Math.max(1, frameW);
        this.frameH = Math.max(1, frameH);
        requestLayout();
        invalidate();
    }

    public int columns() {
        return bmp == null ? 1 : Math.max(1, bmp.getWidth() / frameW);
    }

    public int frameCount() {
        return bmp == null ? 0 : columns() * Math.max(1, bmp.getHeight() / frameH);
    }

    public void setSelected(int frame) {
        selected = frame;
        invalidate();
    }

    /** Quadros numerados (ordem da animação). */
    public void setMarked(List<Integer> frames) {
        marked.clear();
        if (frames != null) marked.addAll(frames);
        invalidate();
    }

    /** Rótulos curtos desenhados no canto de cada quadro (ex.: colisão por tile). */
    public void setLabels(Map<Integer, String> l) {
        labels.clear();
        if (l != null) labels.putAll(l);
        invalidate();
    }

    public void setOnFrameTap(Ui.Callback<Integer> cb) {
        onTap = cb;
    }

    @Override
    protected void onMeasure(int wSpec, int hSpec) {
        int avail = MeasureSpec.getSize(wSpec);
        if (MeasureSpec.getMode(wSpec) == MeasureSpec.UNSPECIFIED || avail <= 0) avail = Ui.dp(getContext(), 360);
        if (bmp == null) {
            setMeasuredDimension(avail, Ui.dp(getContext(), 60));
            return;
        }
        float fit = (float) avail / bmp.getWidth();
        float minCell = Ui.dp(getContext(), 36) / (float) frameW;  // quadros grandes o bastante para o dedo
        scale = Math.max(Math.min(fit, Ui.dp(getContext(), 8)), minCell);
        setMeasuredDimension((int) (bmp.getWidth() * scale), (int) (bmp.getHeight() * scale));
    }

    @Override
    protected void onDraw(Canvas c) {
        if (bmp == null) {
            num.setColor(0xFF9A9CA6);
            c.drawText("Sem imagem", Ui.dp(getContext(), 8), Ui.dp(getContext(), 30), num);
            num.setColor(0xFFFFD21F);
            return;
        }
        float cs = Ui.dp(getContext(), 8);
        for (int y = 0; y * cs < getHeight(); y++)
            for (int x = 0; x * cs < getWidth(); x++)
                if (((x + y) & 1) == 0) c.drawRect(x * cs, y * cs, (x + 1) * cs, (y + 1) * cs, checker);
        c.drawBitmap(bmp, new Rect(0, 0, bmp.getWidth(), bmp.getHeight()),
                new RectF(0, 0, bmp.getWidth() * scale, bmp.getHeight() * scale), px);
        float fw = frameW * scale, fh = frameH * scale;
        int cols = columns(), rows = Math.max(1, bmp.getHeight() / frameH);
        for (int i = 1; i < cols; i++) c.drawLine(i * fw, 0, i * fw, rows * fh, grid);
        for (int j = 1; j < rows; j++) c.drawLine(0, j * fh, cols * fw, j * fh, grid);
        if (selected >= 0) {
            int sx = selected % cols, sy = selected / cols;
            c.drawRect(sx * fw, sy * fh, (sx + 1) * fw, (sy + 1) * fh, sel);
        }
        labelBg.setColor(0xCC000000);
        for (Map.Entry<Integer, String> e : labels.entrySet()) {
            int f = e.getKey();
            float lx = (f % cols) * fw + 2, ly = (f / cols) * fh + 2;
            float tw = num.measureText(e.getValue()) + 8;
            c.drawRect(lx, ly, lx + tw, ly + num.getTextSize() + 6, labelBg);
            c.drawText(e.getValue(), lx + 4, ly + num.getTextSize() + 1, num);
        }
        for (int k = 0; k < marked.size(); k++) {
            int f = marked.get(k);
            int sx = f % cols, sy = f / cols;
            c.drawRect(sx * fw + 2, sy * fh + 2, (sx + 1) * fw - 2, (sy + 1) * fh - 2, sel);
            c.drawText(String.valueOf(k + 1), sx * fw + 6, sy * fh + num.getTextSize() + 4 + (k % 3) * 4, num);
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (bmp == null) return false;
        if (e.getAction() == MotionEvent.ACTION_DOWN) {
            downX = e.getX();
            downY = e.getY();
            return true;
        }
        if (e.getAction() == MotionEvent.ACTION_UP) {
            // Só conta como toque se o dedo não arrastou (arrastar rola a lista).
            if (Math.abs(e.getX() - downX) > Ui.dp(getContext(), 12) || Math.abs(e.getY() - downY) > Ui.dp(getContext(), 12))
                return true;
            int cols = columns();
            int fx = (int) (e.getX() / (frameW * scale)), fy = (int) (e.getY() / (frameH * scale));
            if (fx < 0 || fx >= cols || fy < 0 || fy >= Math.max(1, bmp.getHeight() / frameH)) return true;
            int frame = fy * cols + fx;
            if (onTap != null) onTap.on(frame);
            return true;
        }
        return true;
    }
}
