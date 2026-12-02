package com.motorgrafico.editor;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.view.View;

import java.util.ArrayList;
import java.util.List;

/** Pré-visualização animada (ou quadro único) de uma spritesheet. */
public class AnimPreviewView extends View {
    private Bitmap bmp;
    private int frameW = 32, frameH = 32;
    private final List<Integer> frames = new ArrayList<>();
    private float fps = 8;
    private boolean loop = true;
    private final long start = System.currentTimeMillis();
    private final Paint px = new Paint();

    public AnimPreviewView(Context c) {
        super(c);
        px.setFilterBitmap(false);
        setBackgroundColor(0xFF3A3D46);
    }

    public void set(String path, int fw, int fh, List<Integer> frames, float fps, boolean loop) {
        bmp = path == null ? null : SheetView.load(path);
        frameW = Math.max(1, fw);
        frameH = Math.max(1, fh);
        this.frames.clear();
        if (frames != null) this.frames.addAll(frames);
        this.fps = Math.max(0.1f, fps);
        this.loop = loop;
        invalidate();
    }

    @Override
    protected void onMeasure(int w, int h) {
        int s = Ui.dp(getContext(), 128);
        setMeasuredDimension(s, s);
    }

    @Override
    protected void onDraw(Canvas c) {
        if (bmp == null || frames.isEmpty()) return;
        int cols = Math.max(1, bmp.getWidth() / frameW);
        int n = frames.size();
        int i = (int) ((System.currentTimeMillis() - start) / 1000f * fps);
        i = loop ? i % n : Math.min(i, n - 1);
        int f = frames.get(i);
        int sx = (f % cols) * frameW, sy = (f / cols) * frameH;
        float s = Math.min(getWidth() / (float) frameW, getHeight() / (float) frameH);
        float w = frameW * s, h = frameH * s;
        c.drawBitmap(bmp, new Rect(sx, sy, sx + frameW, sy + frameH),
                new RectF((getWidth() - w) / 2, (getHeight() - h) / 2, (getWidth() + w) / 2, (getHeight() + h) / 2), px);
        if (n > 1) postInvalidateDelayed(30);
    }
}
