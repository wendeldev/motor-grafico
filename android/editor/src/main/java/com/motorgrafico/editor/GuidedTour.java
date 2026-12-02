package com.motorgrafico.editor;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

/**
 * Tour guiado: escurece a tela, recorta um "buraco" em volta de uma parte da interface e mostra um balão
 * explicando para que ela serve. Próximo / Pular. Usado na primeira vez que o editor é aberto e pelo menu Ajuda.
 */
final class GuidedTour extends FrameLayout {
    private static final class Step {
        final View target;   // null = sem destaque (mensagem no meio)
        final String title, text;

        Step(View target, String title, String text) {
            this.target = target;
            this.title = title;
            this.text = text;
        }
    }

    private final List<Step> steps = new ArrayList<>();
    private final Paint dim = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint ring = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF hole = new RectF();
    private final Path path = new Path();
    private final LinearLayout bubble;
    private final TextView title, body;
    private final Button next;
    private int index = -1;
    private Runnable onFinish;

    GuidedTour(Context c) {
        super(c);
        setWillNotDraw(false);
        dim.setColor(0xC8000000);
        ring.setStyle(Paint.Style.STROKE);
        ring.setStrokeWidth(Ui.dp(c, 3));
        ring.setColor(Ui.ACCENT);
        bubble = Ui.vbox(c);
        bubble.setBackground(Ui.rounded(c, 0xFF2F3340, 14));
        int p = Ui.dp(c, 16);
        bubble.setPadding(p, p, p, Ui.dp(c, 8));
        title = Ui.label(c, "");
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        body = Ui.label(c, "");
        body.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        body.setLineSpacing(0, 1.15f);
        bubble.addView(title);
        bubble.addView(body);
        LinearLayout row = Ui.hbox(c);
        row.setGravity(Gravity.END | Gravity.CENTER_VERTICAL);
        row.addView(Ui.button(c, "Pular", new Runnable() {
            @Override
            public void run() {
                finish();
            }
        }));
        next = Ui.button(c, "Próximo ›", new Runnable() {
            @Override
            public void run() {
                show(index + 1);
            }
        });
        Ui.setActive(next, true);
        row.addView(next);
        bubble.addView(row, new LinearLayout.LayoutParams(-1, -2));
        addView(bubble, new LayoutParams(Math.min(Ui.dp(c, 420), c.getResources().getDisplayMetrics().widthPixels - Ui.dp(c, 32)),
                ViewGroup.LayoutParams.WRAP_CONTENT));
    }

    GuidedTour step(View target, String title, String text) {
        steps.add(new Step(target, title, text));
        return this;
    }

    /** Mostra o tour por cima da Activity. */
    void start(Activity a, Runnable onFinish) {
        this.onFinish = onFinish;
        ViewGroup content = (ViewGroup) a.findViewById(android.R.id.content);
        content.addView(this, new ViewGroup.LayoutParams(-1, -1));
        post(new Runnable() {
            @Override
            public void run() {
                show(0);
            }
        });
    }

    private void finish() {
        ViewGroup parent = (ViewGroup) getParent();
        if (parent != null) parent.removeView(this);
        if (onFinish != null) onFinish.run();
    }

    private void show(int i) {
        // Pula passos cujo alvo está escondido (ex.: opções avançadas no modo simples).
        while (i < steps.size() && steps.get(i).target != null && !steps.get(i).target.isShown()) i++;
        if (i >= steps.size()) {
            finish();
            return;
        }
        index = i;
        Step s = steps.get(i);
        title.setText(s.title);
        body.setText(s.text);
        boolean last = true;
        for (int k = i + 1; k < steps.size(); k++) if (steps.get(k).target == null || steps.get(k).target.isShown()) last = false;
        next.setText(last ? "Começar!" : "Próximo ›");
        int pad = Ui.dp(getContext(), 6);
        if (s.target != null) {
            int[] me = new int[2], t = new int[2];
            getLocationInWindow(me);
            s.target.getLocationInWindow(t);
            hole.set(t[0] - me[0] - pad, t[1] - me[1] - pad, t[0] - me[0] + s.target.getWidth() + pad,
                    t[1] - me[1] + s.target.getHeight() + pad);
        } else {
            hole.setEmpty();
        }
        // Balão: abaixo do destaque se couber, senão acima, senão ao lado; sem destaque, no meio.
        bubble.measure(MeasureSpec.makeMeasureSpec(bubble.getLayoutParams().width, MeasureSpec.EXACTLY),
                MeasureSpec.makeMeasureSpec(getHeight(), MeasureSpec.AT_MOST));
        int bw = bubble.getMeasuredWidth(), bh = bubble.getMeasuredHeight(), m = Ui.dp(getContext(), 12);
        float x, y;
        if (hole.isEmpty()) {
            x = (getWidth() - bw) / 2f;
            y = (getHeight() - bh) / 2f;
        } else if (hole.bottom + m + bh <= getHeight()) {
            x = hole.centerX() - bw / 2f;
            y = hole.bottom + m;
        } else if (hole.top - m - bh >= 0) {
            x = hole.centerX() - bw / 2f;
            y = hole.top - m - bh;
        } else {
            boolean right = hole.right + m + bw <= getWidth();
            x = right ? hole.right + m : hole.left - m - bw;
            y = hole.centerY() - bh / 2f;
        }
        bubble.setX(Math.max(m, Math.min(getWidth() - bw - m, x)));
        bubble.setY(Math.max(m, Math.min(getHeight() - bh - m, y)));
        invalidate();
    }

    @Override
    protected void onDraw(Canvas c) {
        path.reset();
        path.setFillType(Path.FillType.EVEN_ODD);
        path.addRect(0, 0, getWidth(), getHeight(), Path.Direction.CW);
        float r = Ui.dp(getContext(), 12);
        if (!hole.isEmpty()) path.addRoundRect(hole, r, r, Path.Direction.CW);
        c.drawPath(path, dim);
        if (!hole.isEmpty()) c.drawRoundRect(hole, r, r, ring);
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        return true;   // a tela de baixo não recebe toques durante o tour
    }
}
