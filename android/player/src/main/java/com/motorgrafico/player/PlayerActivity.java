package com.motorgrafico.player;

import android.app.Activity;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;

import com.motorgrafico.runtime.GameView;
import com.motorgrafico.runtime.NativeBridge;
import com.motorgrafico.runtime.PlaySession;
import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONObject;

import java.io.File;

/**
 * App exportado: roda o jogo embutido em assets/game (o mesmo project.json do editor),
 * sem nenhuma ferramenta de edição. É a base da exportação para APK independente.
 */
public class PlayerActivity extends Activity {
    private GameView view;
    private PlaySession play;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON | WindowManager.LayoutParams.FLAG_FULLSCREEN);
        FrameLayout root = new FrameLayout(this);
        File dir = new File(getFilesDir(), "game");
        String err;
        try {
            // Copia o jogo dos assets para o disco (o núcleo lê arquivos por caminho).
            ProjectFiles.deleteRecursive(dir);
            ProjectFiles.copyAssetDir(getAssets(), "game", dir);
            err = new File(dir, "project.json").exists() ? NativeBridge.openProject(dir.getAbsolutePath())
                    : "Nenhum jogo embutido neste APK (assets/game/project.json).";
        } catch (Exception e) {
            err = e.toString();
        }
        if (!err.isEmpty()) {
            TextView t = new TextView(this);
            t.setText(err);
            t.setPadding(40, 40, 40, 40);
            root.addView(t);
            setContentView(root);
            return;
        }
        view = new GameView(this);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
        setContentView(root);
        play = new PlaySession(view, root);
        play.setExitListener(new PlaySession.ExitListener() {
            @Override
            public void onExit() {
                finish();
            }
        });
        try {
            JSONObject project = new JSONObject(NativeBridge.getProject());
            // Progresso do jogador fica fora da pasta do jogo (que é recopiada a cada abertura).
            String save = new File(getFilesDir(), "progresso.json").getAbsolutePath();
            err = play.startWithTitle(project, dir.getAbsolutePath(), save);
        } catch (Exception e) {
            err = e.toString();
        }
        if (!err.isEmpty()) {
            TextView t = new TextView(this);
            t.setText(err);
            root.addView(t);
        }
        hideSystemUi();
    }

    @SuppressWarnings("deprecation")
    private void hideSystemUi() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_LAYOUT_STABLE);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        // Controle bluetooth / teclado durante o jogo.
        if (play != null && play.handleKey(e)) return true;
        return super.dispatchKeyEvent(e);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (play != null && play.handleMotion(e)) return true;
        return super.dispatchGenericMotionEvent(e);
    }

    @Override
    public void onBackPressed() {
        // Durante o jogo, "voltar" abre/fecha a pausa (sair fica no menu de pausa).
        if (play != null && play.onBackPressed()) return;
        super.onBackPressed();
    }

    @Override
    protected void onPause() {
        super.onPause();
        // Saiu do app no meio do jogo: volta com o menu de pausa aberto.
        if (play != null && play.isRunning()) play.showPause();
        if (play != null) play.onPause();
        if (view != null) view.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (view != null) view.onResume();
        if (play != null) play.onResume();
        hideSystemUi();
    }

    @Override
    protected void onDestroy() {
        if (play != null) play.release();
        super.onDestroy();
    }
}
