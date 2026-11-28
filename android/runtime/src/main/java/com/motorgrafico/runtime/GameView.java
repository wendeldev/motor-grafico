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
                if (!err.isEmpty()) Log.e("MotorGrafico", "Falha no renderer: " + err);
            }

            @Override
            public void onSurfaceChanged(GL10 gl, int w, int h) {
                NativeBridge.surfaceChanged(w, h, density);
            }

            @Override
            public void onDrawFrame(GL10 gl) {
                NativeBridge.drawFrame();
            }
        });
        setRenderMode(RENDERMODE_CONTINUOUSLY);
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
                NativeBridge.touch(NativeBridge.TOUCH_DOWN, e.getPointerId(idx), e.getX(idx), e.getY(idx));
                break;
            case MotionEvent.ACTION_MOVE:
                for (int i = 0; i < e.getPointerCount(); i++) {
                    NativeBridge.touch(NativeBridge.TOUCH_MOVE, e.getPointerId(i), e.getX(i), e.getY(i));
                }
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                NativeBridge.touch(NativeBridge.TOUCH_UP, e.getPointerId(idx), e.getX(idx), e.getY(idx));
                if (listener != null && action == MotionEvent.ACTION_UP) listener.run();
                break;
            case MotionEvent.ACTION_CANCEL:
                NativeBridge.touch(NativeBridge.TOUCH_CANCEL, e.getPointerId(idx), e.getX(idx), e.getY(idx));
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
