package com.motorgrafico.editor;

import android.media.MediaPlayer;
import android.net.Uri;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;

/** Importar efeitos sonoros e músicas (WAV, OGG, MP3). */
public class SoundsDialog extends EditDialog {
    private MediaPlayer player;

    public SoundsDialog(EditorActivity act) {
        super(act, "Sons e músicas");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "sounds");
    }

    @Override
    protected String itemLabel(JSONObject s, int i) {
        return s.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Importe arquivos de som. Use a ação 'Tocar som' nas regras, ou defina a música da fase em Fases.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Criar efeito sonoro…", new Runnable() {
            @Override
            public void run() {
                SfxDialog.show(act, project, null, new Ui.Callback<JSONObject>() {
                    @Override
                    public void on(JSONObject s) {
                        items().put(s);
                        select(items().length() - 1);
                    }
                });
            }
        }));
        into.addView(Ui.button(ctx, "+ Importar som…", new Runnable() {
            @Override
            public void run() {
                act.pickFile("audio/*", new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        String rel = act.importFile(uri, "sounds");
                        if (rel == null) return;
                        JSONObject s = new JSONObject();
                        Proj.put(s, "id", Proj.nextId(project, "snd"));
                        Proj.put(s, "name", new File(rel).getName().replaceAll("\\.[^.]*$", ""));
                        Proj.put(s, "file", rel);
                        items().put(s);
                        select(items().length() - 1);
                    }
                });
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject s, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", s.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.hint(ctx, "Arquivo: " + s.optString("file")));
        into.addView(Ui.button(ctx, "▶ Ouvir", new Runnable() {
            @Override
            public void run() {
                try {
                    if (player != null) player.release();
                    player = new MediaPlayer();
                    player.setDataSource(act.absPath(s.optString("file")));
                    player.prepare();
                    player.start();
                } catch (Exception e) {
                    Ui.toast(ctx, "Não foi possível tocar: " + e.getMessage());
                }
            }
        }));
        if (s.optJSONObject("sfx") != null) {
            into.addView(Ui.button(ctx, "Editar efeito sonoro…", new Runnable() {
                @Override
                public void run() {
                    SfxDialog.show(act, project, s, new Ui.Callback<JSONObject>() {
                        @Override
                        public void on(JSONObject v) {
                            select(selected);
                        }
                    });
                }
            }));
            into.addView(Ui.hint(ctx, "Som gerado no editor (sem arquivo importado)."));
        }
        addDeleteButton(into, "som");
    }
}
