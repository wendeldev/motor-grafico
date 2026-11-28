package com.motorgrafico.editor;

import android.net.Uri;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Iterator;
import java.util.List;
import java.util.Map;

/** Importar imagens e definir a grade de quadros (spritesheets e tilesets). */
public class SpritesDialog extends EditDialog {
    private String mode = "view";
    private int animBase = -1;
    private int lastIndex = -1;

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
    protected android.view.View itemIcon(JSONObject s) {
        List<Integer> f = new ArrayList<>();
        f.add(0);
        return thumb(s.optString("id"), f, 1);
    }

    @Override
    protected String emptyHint() {
        return "Importe uma imagem PNG. Uma spritesheet é uma imagem com vários quadros do mesmo tamanho lado a lado; "
                + "defina a largura e a altura de cada quadro e a grade aparece por cima.";
    }

    /** Novo desenho em pixel art: escolhe o tamanho do quadro e abre o editor. */
    private void newDrawing() {
        final int[] sizes = {16, 24, 32, 48, 64};
        java.util.List<String> labels = new java.util.ArrayList<>();
        for (int sz : sizes) labels.add(sz + " × " + sz + " (4 quadros)");
        Ui.pick(ctx, "Tamanho do quadro", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(final Integer i) {
                Ui.prompt(ctx, "Nome do desenho", "desenho", new Ui.Callback<String>() {
                    @Override
                    public void on(String name) {
                        String clean = name.trim().replaceAll("[^A-Za-z0-9_\\-]", "_");
                        if (clean.isEmpty()) clean = "desenho";
                        String rel = "images/" + clean + ".png";
                        for (int n = 2; new File(act.absPath(rel)).exists(); n++) rel = "images/" + clean + "_" + n + ".png";
                        final String relFinal = rel;
                        final String nameFinal = name.trim().isEmpty() ? clean : name.trim();
                        PixelArtEditor.open(ctx, new File(act.absPath(rel)), sizes[i], sizes[i], 4, new PixelArtEditor.OnSave() {
                            @Override
                            public void saved(File f, int w, int h, int fw, int fh, java.util.List<Integer> frames) {
                                JSONObject s = new JSONObject();
                                Proj.put(s, "id", Proj.nextId(project, "sheet"));
                                Proj.put(s, "name", nameFinal);
                                Proj.put(s, "file", relFinal);
                                Proj.put(s, "imgW", w);
                                Proj.put(s, "imgH", h);
                                Proj.put(s, "frameW", fw);
                                Proj.put(s, "frameH", fh);
                                items().put(s);
                                addAnimation(s, frames);
                                SheetView.clearCache();
                                select(items().length() - 1);
                            }
                        });
                    }
                });
            }
        });
    }

    /** Animação com os quadros desenhados (se houver mais de um). */
    private void addAnimation(JSONObject sheet, java.util.List<Integer> frames) {
        if (frames.size() < 2) return;
        JSONObject a = new JSONObject();
        Proj.put(a, "id", Proj.nextId(project, "anim"));
        Proj.put(a, "name", sheet.optString("name"));
        Proj.put(a, "sheet", sheet.optString("id"));
        JSONArray fa = new JSONArray();
        for (int f : frames) fa.put(f);
        Proj.put(a, "frames", fa);
        Proj.put(a, "fps", 8);
        Proj.put(a, "loop", true);
        Proj.list(project, "animations").put(a);
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Desenhar (pixel art)…", new Runnable() {
            @Override
            public void run() {
                newDrawing();
            }
        }));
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

    private JSONObject analyze(JSONObject s) {
        JSONObject c = new JSONObject();
        Proj.put(c, "cmd", "analyzeSheet");
        Proj.put(c, "file", s.optString("file"));
        JSONObject r = act.cmd(c);
        return r == null ? new JSONObject() : r;
    }

    @Override
    protected void buildDetail(final JSONObject s, int index, LinearLayout into) {
        if (index != lastIndex) {
            mode = "view";
            animBase = -1;
            lastIndex = index;
        }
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
        into.addView(Ui.button(ctx, "Editar desenho (pixel art)", new Runnable() {
            @Override
            public void run() {
                PixelArtEditor.open(ctx, new File(act.absPath(s.optString("file"))), s.optInt("frameW", 32), s.optInt("frameH", 32), 1,
                        new PixelArtEditor.OnSave() {
                            @Override
                            public void saved(File f, int w, int h, int fw, int fh, java.util.List<Integer> frames) {
                                Proj.put(s, "imgW", w);
                                Proj.put(s, "imgH", h);
                                Proj.put(s, "frameW", fw);
                                Proj.put(s, "frameH", fh);
                                SheetView.clearCache();
                                select(selected);
                            }
                        });
            }
        }));
        // Corte automático: acha o tamanho do quadro pelos espaços entre os desenhos (ou a regra da tira).
        LinearLayout auto = Ui.hbox(ctx);
        auto.addView(Ui.button(ctx, "Detectar quadros", new Runnable() {
            @Override
            public void run() {
                JSONObject r = analyze(s);
                if (!r.optBoolean("ok")) {
                    Ui.error(ctx, "Não consegui detectar os quadros desta imagem. Ajuste a largura e a altura à mão.");
                    return;
                }
                Proj.put(s, "frameW", r.optInt("frameW"));
                Proj.put(s, "frameH", r.optInt("frameH"));
                Ui.toast(ctx, "Quadros de " + r.optInt("frameW") + "×" + r.optInt("frameH") + " (" + r.optInt("cols") + " × "
                        + r.optInt("rows") + ")" + (r.optBoolean("fromGaps") ? "" : " — sem espaço entre os desenhos: confira"));
                select(selected);
            }
        }));
        auto.addView(Ui.button(ctx, "Criar animações (uma por linha)", new Runnable() {
            @Override
            public void run() {
                JSONObject r = analyze(s);
                JSONArray rows = r.optJSONArray("frames");
                if (!r.optBoolean("ok") || rows == null || rows.length() == 0) {
                    Ui.error(ctx, "Não achei quadros com desenho nesta imagem.");
                    return;
                }
                Proj.put(s, "frameW", r.optInt("frameW"));
                Proj.put(s, "frameH", r.optInt("frameH"));
                JSONArray anims = Proj.list(project, "animations");
                for (int i = 0; i < rows.length(); i++) {
                    JSONObject a = new JSONObject();
                    Proj.put(a, "id", Proj.nextId(project, "anim"));
                    Proj.put(a, "name", s.optString("name") + (rows.length() > 1 ? " linha " + (i + 1) : ""));
                    Proj.put(a, "sheet", s.optString("id"));
                    Proj.put(a, "frames", rows.optJSONArray(i));
                    Proj.put(a, "fps", 8);
                    Proj.put(a, "loop", true);
                    anims.put(a);
                }
                Ui.toast(ctx, rows.length() + " animação(ões) criada(s); renomeie e ajuste em Animações.");
                select(selected);
            }
        }));
        into.addView(auto);
        into.addView(Ui.header(ctx, "Grade e tiles"));
        List<String> mv = Arrays.asList("view", "collision", "anim");
        List<String> ml = Arrays.asList("Só ver a grade", "Colisão por tile (tileset)", "Tile animado (tileset)");
        into.addView(Ui.choice(ctx, "Modo", mv, ml, mode, new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                mode = v;
                animBase = -1;
                select(selected);
            }
        }));
        final JSONObject coll = Proj.obj(s, "tileCollision");
        final JSONObject anims = Proj.obj(s, "tileAnims");
        final Runnable labels = new Runnable() {
            @Override
            public void run() {
                Map<Integer, String> m = new HashMap<>();
                if (mode.equals("collision")) {
                    for (Iterator<String> it = coll.keys(); it.hasNext(); ) {
                        String k = it.next();
                        String v = coll.optString(k);
                        m.put(Integer.parseInt(k), v.equals("solid") ? "sólido" : v.equals("oneWay") ? "mão única" : "sem");
                    }
                } else if (mode.equals("anim")) {
                    for (Iterator<String> it = anims.keys(); it.hasNext(); ) m.put(Integer.parseInt(it.next()), "anim");
                }
                sv.setLabels(m);
                if (mode.equals("anim") && animBase >= 0 && anims.optJSONObject(String.valueOf(animBase)) != null)
                    sv.setMarked(AnimationsDialog.frames(anims.optJSONObject(String.valueOf(animBase))));
                else sv.setMarked(null);
                sv.setSelected(mode.equals("anim") ? animBase : -1);
            }
        };
        if (mode.equals("collision")) {
            into.addView(Ui.hint(ctx, "Toque num tile para alternar: padrão da camada → sólido → mão única → sem colisão. "
                    + "Vale para qualquer camada que use este tileset."));
            sv.setOnFrameTap(new Ui.Callback<Integer>() {
                @Override
                public void on(Integer f) {
                    String k = String.valueOf(f), cur = coll.optString(k, "");
                    String next = cur.isEmpty() ? "solid" : cur.equals("solid") ? "oneWay" : cur.equals("oneWay") ? "none" : "";
                    if (next.isEmpty()) coll.remove(k);
                    else Proj.put(coll, k, next);
                    labels.run();
                }
            });
        } else if (mode.equals("anim")) {
            final AnimPreviewView pv = new AnimPreviewView(ctx);
            final JSONObject cur = animBase >= 0 ? anims.optJSONObject(String.valueOf(animBase)) : null;
            if (animBase < 0) {
                into.addView(Ui.hint(ctx, "1) Toque no tile que será animado (o que você pinta no mapa)."));
            } else {
                into.addView(Ui.hint(ctx, "2) Toque nos quadros da animação do tile " + animBase + ", na ordem."));
                into.addView(Ui.stepper(ctx, "Velocidade (quadros/s)", cur.optDouble("fps", 4), 0.5, 60, 1, new Ui.Callback<Double>() {
                    @Override
                    public void on(Double v) {
                        Proj.put(cur, "fps", v);
                        pv.set(act.absPath(s.optString("file")), s.optInt("frameW"), s.optInt("frameH"),
                                AnimationsDialog.frames(cur), v.floatValue(), true);
                    }
                }));
                LinearLayout row = Ui.hbox(ctx);
                row.addView(pv);
                row.addView(Ui.button(ctx, "Limpar quadros", new Runnable() {
                    @Override
                    public void run() {
                        Proj.put(cur, "frames", new JSONArray());
                        select(selected);
                    }
                }));
                row.addView(Ui.button(ctx, "Remover animação", new Runnable() {
                    @Override
                    public void run() {
                        anims.remove(String.valueOf(animBase));
                        animBase = -1;
                        select(selected);
                    }
                }));
                row.addView(Ui.button(ctx, "Outro tile", new Runnable() {
                    @Override
                    public void run() {
                        animBase = -1;
                        select(selected);
                    }
                }));
                into.addView(row);
                pv.set(act.absPath(s.optString("file")), s.optInt("frameW"), s.optInt("frameH"),
                        AnimationsDialog.frames(cur), (float) cur.optDouble("fps", 4), true);
            }
            sv.setOnFrameTap(new Ui.Callback<Integer>() {
                @Override
                public void on(Integer f) {
                    if (animBase < 0) {
                        animBase = f;
                        String k = String.valueOf(f);
                        if (anims.optJSONObject(k) == null) {
                            JSONObject a = new JSONObject();
                            JSONArray fr = new JSONArray();
                            fr.put(f);
                            Proj.put(a, "frames", fr);
                            Proj.put(a, "fps", 4);
                            Proj.put(anims, k, a);
                        }
                        select(selected);
                    } else {
                        anims.optJSONObject(String.valueOf(animBase)).optJSONArray("frames").put(f);
                        select(selected);
                    }
                }
            });
        }
        HorizontalScrollView hs = new HorizontalScrollView(ctx);
        hs.addView(sv);
        into.addView(hs);
        update.run();
        labels.run();
        addDeleteButton(into, "imagem");
    }
}
