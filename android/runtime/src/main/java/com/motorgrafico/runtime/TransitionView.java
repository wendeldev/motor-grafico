package com.motorgrafico.runtime;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.view.View;

/**
 * Transição entre fases desenhada por cima do jogo: escurecer, cortina (varre da esquerda para a direita) ou
 * círculo fechando no jogador. O motor manda o tipo, quanto da tela está coberto (0 a 1), o centro e a cor.
 */
public class TransitionView extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path path = new Path();
    private String type = "none";
    private float amount, cx = 0.5f, cy = 0.5f;
    private boolean closing;
    private int color = 0xFF000000;

    public TransitionView(Context ctx) {
        super(ctx);
        setWillNotDraw(false);
        setClickable(false);
    }

    public void set(String type, float amount, float cx, float cy, int color, boolean closing) {
        if (type.equals(this.type) && amount == this.amount && cx == this.cx && cy == this.cy && color == this.color
                && closing == this.closing) return;
        this.type = type;
        this.amount = Math.max(0, Math.min(1, amount));
        this.cx = cx;
        this.cy = cy;
        this.color = color;
        this.closing = closing;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        if ("none".equals(type) || amount <= 0) return;
        int w = getWidth(), h = getHeight();
        paint.setColor(color);
        switch (type) {
            case "fade":
                paint.setAlpha((int) (amount * 255));
                c.drawRect(0, 0, w, h, paint);
                break;
            case "wipe":
                // Fechando: cobre da esquerda para a direita; abrindo: continua indo e descobre a esquerda.
                if (closing) c.drawRect(0, 0, w * amount, h, paint);
                else c.drawRect(w * (1 - amount), 0, w, h, paint);
                break;
            case "circle": {
                float px = cx * w, py = cy * h;
                float far = 0;
                float[][] corners = {{0, 0}, {w, 0}, {0, h}, {w, h}};
                for (float[] k : corners) far = Math.max(far, (float) Math.hypot(k[0] - px, k[1] - py));
                float r = far * (1 - amount);
                path.reset();
                path.setFillType(Path.FillType.EVEN_ODD);
                path.addRect(0, 0, w, h, Path.Direction.CW);
                if (r > 0.5f) path.addCircle(px, py, r, Path.Direction.CW);
                c.drawPath(path, paint);
                break;
            }
            default:
                break;
        }
    }
}
