package com.motorgrafico.editor;

import android.net.Uri;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;

/** Importar imagens e definir a grade de quadros (spritesheets e tilesets). */
public class SpritesDialog extends EditDialog {
    public SpritesDialog(EditorActivity act) {
        super(act, "Sprites e tilesets");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "sheets");
    }

    @Override
    protected String itemLabel(JSONObject s, int i) {
        return s.optString("name") + "  (" + s.optInt("frameW") + "×" + s.optInt("frameH") + ")";
    }

    @Override
    protected String emptyHint() {
        return "Importe uma imagem PNG. Uma spritesheet é uma imagem com vários quadros do mesmo tamanho lado a lado; "
                + "defina a largura e a altura de cada quadro e a grade aparece por cima.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Importar imagem…", new Runnable() {
            @Override
            public void run() {
                act.pickFile("image/*", new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        importImage(uri);
                    }
                });
            }
        }));
    }

    private void importImage(Uri uri) {
        String rel = act.importFile(uri, "images");
        if (rel == null) return;
        int[] size = act.imageSize(rel);
        if (size[0] <= 0) {
            Ui.error(ctx, "Não foi possível ler a imagem.");
            return;
        }
        JSONObject s = new JSONObject();
        Proj.put(s, "id", Proj.nextId(project, "sheet"));
        String name = new File(rel).getName().replaceAll("\\.[^.]*$", "");
        Proj.put(s, "name", name);
        Proj.put(s, "file", rel);
        Proj.put(s, "imgW", size[0]);
        Proj.put(s, "imgH", size[1]);
        // Tira horizontal (ex.: 256×32) vira quadros quadrados; senão, a imagem inteira.
        boolean strip = size[0] > size[1] && size[0] % size[1] == 0;
        Proj.put(s, "frameW", strip ? size[1] : size[0]);
        Proj.put(s, "frameH", size[1]);
        items().put(s);
        select(items().length() - 1);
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
        final int[] size = act.imageSize(s.optString("file"));
        into.addView(Ui.hint(ctx, "Arquivo: " + s.optString("file") + "   Tamanho: " + size[0] + "×" + size[1] + " px"));
        final SheetView sv = new SheetView(ctx);
        final Runnable update = new Runnable() {
            @Override
            public void run() {
                sv.setSheet(act.absPath(s.optString("file")), s.optInt("frameW", 32), s.optInt("frameH", 32));
                refreshLabels();
            }
        };
        into.addView(Ui.stepper(ctx, "Largura do quadro (px)", s.optInt("frameW", 32), 1, 4096, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(s, "frameW", v.intValue());
                update.run();
            }
        }));
        into.addView(Ui.stepper(ctx, "Altura do quadro (px)", s.optInt("frameH", 32), 1, 4096, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(s, "frameH", v.intValue());
                update.run();
            }
        }));
        LinearLayout quick = Ui.hbox(ctx);
        int[] presets = {16, 32, 48, 64};
        for (final int p : presets) {
            quick.addView(Ui.button(ctx, p + "×" + p, new Runnable() {
                @Override
                public void run() {
                    Proj.put(s, "frameW", p);
                    Proj.put(s, "frameH", p);
                    select(selected);
                }
            }));
        }
        quick.addView(Ui.button(ctx, "Imagem inteira", new Runnable() {
            @Override
            public void run() {
                Proj.put(s, "frameW", Math.max(1, size[0]));
                Proj.put(s, "frameH", Math.max(1, size[1]));
                select(selected);
            }
        }));
        HorizontalScrollView qs = new HorizontalScrollView(ctx);
        qs.addView(quick);
        into.addView(qs);
        into.addView(Ui.header(ctx, "Pré-visualização da grade"));
        HorizontalScrollView hs = new HorizontalScrollView(ctx);
        hs.addView(sv);
        into.addView(hs);
        update.run();
        addDeleteButton(into, "imagem");
    }
}
