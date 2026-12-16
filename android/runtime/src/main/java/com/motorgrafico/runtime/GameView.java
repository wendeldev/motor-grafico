package com.motorgrafico.runtime;

import android.content.Context;
import android.opengl.GLSurfaceView;
import android.util.Log;
import android.view.MotionEvent;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/**
 * Superfície OpenGL ES 2.0 onde o núcleo C++ desenha o editor e o jogo.
 * No modo editor, repassa os toques (inclusive multitoque para pinça) ao C++.
 */
public class GameView extends GLSurfaceView {
    private boolean editorTouch = true;
    /** Resolução de desenho em relação à tela (qualidade gráfica): 1 = nativa; 0,7 = 70% (mais leve). */
    private float scale = 1f;
    private int viewW, viewH;

    public GameView(Context ctx) {
        super(ctx);
        setEGLContextClientVersion(2);
        // RGBA 8888 + profundidade 16 bits (necessária para as fases 3D).
        setEGLConfigChooser(8, 8, 8, 8, 16, 0);
        setPreserveEGLContextOnPause(true);
        final float density = ctx.getResources().getDisplayMetrics().density;
        setRenderer(new Renderer() {
            @Override
            public void onSurfaceCreated(GL10 gl, EGLConfig config) {
                String err = NativeBridge.surfaceCreated();
                try {
                    String r = android.opengl.GLES20.glGetString(android.opengl.GLES20.GL_RENDERER);
                    if (r != null) DeviceInfo.gpu = r;
                } catch (Exception ignored) {
                }
                if (!err.isEmpty()) Log.e("MotorGrafico", "Falha no renderer: " + err);
            }

            @Override
            public void onSurfaceChanged(GL10 gl, int w, int h) {
                NativeBridge.surfaceChanged(w, h, density * scale);
            }

            @Override
            public void onDrawFrame(GL10 gl) {
                NativeBridge.drawFrame();
            }
        });
        setRenderMode(RENDERMODE_CONTINUOUSLY);
    }

    /** Desenha numa resolução menor (e o Android amplia na tela): menos pixels para a GPU. */
    public void setResolutionScale(float s) {
        float ns = Math.max(0.4f, Math.min(1f, s));
        if (ns == scale) return;
        scale = ns;
        applyScale();
    }

    /**
     * Altura máxima de desenho (linhas): telas muito densas (tablets 2560×1600) desenham no máximo isso e o Android
     * amplia — quase não se nota e a GPU pinta bem menos pixels. 0 = sem limite.
     */
    public void setMaxRenderHeight(int lines) {
        if (lines == maxHeight) return;
        maxHeight = lines;
        applyScale();
    }

    public float getResolutionScale() {
        return scale;
    }

    private int maxHeight = 0;

    private void applyScale() {
        if (viewW <= 0 || viewH <= 0) return;
        float s = scale;
        int shortSide = Math.min(viewW, viewH);
        if (maxHeight > 0 && shortSide * s > maxHeight) s = maxHeight / (float) shortSide;
        if (s >= 0.999f) getHolder().setSizeFromLayout();
        else getHolder().setFixedSize(Math.max(1, Math.round(viewW * s)), Math.max(1, Math.round(viewH * s)));
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        super.onSizeChanged(w, h, oldw, oldh);
        viewW = w;
        viewH = h;
        applyScale();
    }

    /** Desliga o repasse de toques para o editor (durante o jogo os botões touch cuidam disso). */
    public void setEditorTouch(boolean enabled) {
        editorTouch = enabled;
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        if (!editorTouch) return false;
        int action = e.getActionMasked();
        int idx = e.getActionIndex();
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                NativeBridge.touch(NativeBridge.TOUCH_DOWN, e.getPointerId(idx), e.getX(idx) * scale, e.getY(idx) * scale);
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    NativeBridge.touch(NativeBridge.TOUCH_MOVE, e.getPointerId(i), e.getX(i) * scale, e.getY(i) * scale);
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                NativeBridge.touch(NativeBridge.TOUCH_UP, e.getPointerId(idx), e.getX(idx) * scale, e.getY(idx) * scale);
                if (listener != null && action == MotionEvent.ACTION_UP) listener.run();
                break;
            case MotionEvent.ACTION_CANCEL:
                NativeBridge.touch(NativeBridge.TOUCH_CANCEL, e.getPointerId(idx), e.getX(idx) * scale, e.getY(idx) * scale);
                if (listener != null) listener.run();
                break;
            default:
                break;
        }
        return true;
    }

    private Runnable listener;

    /** Chamado quando todos os dedos saem da tela (o editor atualiza os painéis). */
    public void setOnGestureEnd(Runnable r) {
        listener = r;
    }
}
