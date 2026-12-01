package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.net.Uri;
import android.widget.LinearLayout;
import android.widget.VideoView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;

/**
 * Vídeos do jogo (abertura, cenas, final): importados para videos/ e tocados pela regra "Tocar vídeo".
 * Vão dentro do APK exportado: prefira vídeos curtos e leves (MP4 H.264, até ~720p).
 */
public class VideosDialog extends EditDialog {
    public VideosDialog(EditorActivity act) {
        super(act, "Vídeos");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "videos");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        File f = new File(act.projectDir(), item.optString("file"));
        return item.optString("name") + String.format(java.util.Locale.US, " (%.1f MB)", f.length() / 1048576.0);
    }

    @Override
    protected String emptyHint() {
        return "Nenhum vídeo. Importe um MP4 e use a regra \"Tocar vídeo\" (ex.: QUANDO a fase começar → tocar a abertura).";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Importar vídeo", new Runnable() {
            @Override
            public void run() {
                act.pickFile("video/*", new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        String rel = act.importFile(uri, "videos");
                        if (rel == null) return;
                        JSONObject v = new JSONObject();
                        Proj.put(v, "id", Proj.nextId(project, "video"));
                        Proj.put(v, "name", act.displayName(uri).replaceAll("\\.[A-Za-z0-9]+$", ""));
                        Proj.put(v, "file", rel);
                        items().put(v);
                        refresh();
                        select(items().length() - 1);
                        long mb = new File(act.projectDir(), rel).length() / 1048576;
                        if (mb > 40) Ui.error(ctx, "Este vídeo tem " + mb + " MB: o jogo exportado fica grande. Prefira vídeos "
                                + "curtos ou com resolução menor.");
                    }
                });
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject item, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", item.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(item, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.button(ctx, "▶ Assistir", new Runnable() {
            @Override
            public void run() {
                final VideoView vv = new VideoView(ctx);
                vv.setVideoPath(new File(act.projectDir(), item.optString("file")).getAbsolutePath());
                AlertDialog d = new AlertDialog.Builder(ctx).setView(vv).setPositiveButton("Fechar", null).create();
                d.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() {
                    @Override
                    public void onDismiss(android.content.DialogInterface di) {
                        vv.stopPlayback();
                    }
                });
                d.show();
                vv.start();
            }
        }));
        into.addView(Ui.hint(ctx, "Para tocar no jogo: 🎮 Jogo → Regras → ação \"Tocar vídeo\". O jogo pausa enquanto o vídeo "
                + "passa; quem joga pode pular (se você deixar)."));
        addDeleteButton(into, "vídeo");
    }
}
