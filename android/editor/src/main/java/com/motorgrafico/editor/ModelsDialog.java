package com.motorgrafico.editor;

import android.net.Uri;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.util.List;
import java.util.Locale;

/**
 * Modelos 3D importados: .glb/.gltf (recomendado: um arquivo com tudo) ou .obj com .mtl e texturas
 * (escolha todos os arquivos juntos). Cada modelo fica em models/<nome>/ dentro do projeto.
 */
public class ModelsDialog extends EditDialog {
    public ModelsDialog(EditorActivity act) {
        super(act, "Modelos 3D");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "models");
    }

    @Override
    protected String itemLabel(JSONObject m, int i) {
        return m.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Importe modelos estáticos .glb (glTF binário) ou .obj. Depois, em Objetos, escolha o modelo de um tipo: "
                + "em fases 3D ele aparece no lugar do sprite. Ainda não há suporte a animações e esqueleto.";
    }

    static boolean isMain(String name) {
        String n = name.toLowerCase(Locale.ROOT);
        return n.endsWith(".glb") || n.endsWith(".gltf") || n.endsWith(".obj");
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Importar modelo…", new Runnable() {
            @Override
            public void run() {
                Ui.toast(ctx, "Escolha o .glb, ou o .obj junto com o .mtl e as texturas.");
                act.pickFiles("*/*", new Ui.Callback<List<Uri>>() {
                    @Override
                    public void on(List<Uri> uris) {
                        importModel(uris);
                    }
                });
            }
        }));
    }

    private void importModel(List<Uri> uris) {
        String main = null;
        for (Uri u : uris) {
            String n = act.displayName(u);
            if (isMain(n) && (main == null || !main.toLowerCase(Locale.ROOT).endsWith(".obj"))) main = n;
        }
        if (main == null) {
            Ui.error(ctx, "Nenhum modelo entre os arquivos escolhidos. Use .glb, .gltf ou .obj.");
            return;
        }
        String base = main.replaceAll("\\.[^.]*$", "").replaceAll("[^A-Za-z0-9_-]", "_");
        String folderRel = "models/" + base;
        File folder = new File(act.projectDir(), folderRel);
        for (int k = 2; folder.exists(); k++) {
            folderRel = "models/" + base + "_" + k;
            folder = new File(act.projectDir(), folderRel);
        }
        for (Uri u : uris) {
            if (!act.copyInto(u, folder, act.displayName(u))) {
                Ui.error(ctx, "Falha ao copiar " + act.displayName(u));
                return;
            }
        }
        JSONObject m = new JSONObject();
        Proj.put(m, "id", Proj.nextId(project, "model"));
        Proj.put(m, "name", base);
        Proj.put(m, "file", folderRel + "/" + main);
        items().put(m);
        select(items().length() - 1);
    }

    @Override
    protected void buildDetail(final JSONObject m, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", m.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(m, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.hint(ctx, "Arquivo: " + m.optString("file")));
        JSONObject c = new JSONObject();
        Proj.put(c, "cmd", "modelInfo");
        Proj.put(c, "file", m.optString("file"));
        JSONObject info = act.cmd(c);
        TextView t;
        if (info.optBoolean("ok")) {
            JSONArray size = info.optJSONArray("size");
            t = Ui.label(ctx, String.format(Locale.US, "%d triângulos · %d partes · %d com textura · tamanho %.2f × %.2f × %.2f",
                    info.optInt("triangles"), info.optInt("parts"), info.optInt("texturedParts"),
                    size.optDouble(0), size.optDouble(1), size.optDouble(2)));
            JSONArray anims = info.optJSONArray("animations");
            if (anims != null && anims.length() > 0) {
                StringBuilder sb = new StringBuilder(info.optBoolean("skinned") ? "Animações (com esqueleto): " : "Animações: ");
                for (int i = 0; i < anims.length(); i++) {
                    if (i > 0) sb.append(", ");
                    sb.append(anims.optJSONObject(i).optString("name"))
                            .append(String.format(Locale.US, " (%.1f s)", anims.optJSONObject(i).optDouble("duration")));
                }
                into.addView(Ui.hint(ctx, sb.toString() + ". Nomes como Idle, Walk/Run, Jump, Attack, Hit e Climb são "
                        + "ligados sozinhos aos estados do objeto; dá para escolher outros em Objetos."));
            } else {
                into.addView(Ui.hint(ctx, "Sem animações (modelo estático)."));
            }
            if (info.optInt("normalMaps") + info.optInt("mrMaps") + info.optInt("emissive") + info.optInt("metalParts") > 0) {
                into.addView(Ui.hint(ctx, String.format(Locale.US,
                        "Material: %d parte(s) com mapa de normais, %d com textura de metal/rugosidade, %d com brilho próprio "
                                + "(emissivo), %d metálica(s).", info.optInt("normalMaps"), info.optInt("mrMaps"),
                        info.optInt("emissive"), info.optInt("metalParts"))));
            }
            JSONArray morphs = info.optJSONArray("morphs");
            if (morphs != null && morphs.length() > 0) {
                StringBuilder sb = new StringBuilder("Deformações (morph targets): ");
                for (int i = 0; i < morphs.length(); i++) {
                    if (i > 0) sb.append(", ");
                    sb.append(morphs.optString(i));
                }
                into.addView(Ui.hint(ctx, sb.toString() + ". Use a ação \"Deformação do modelo 3D\" nas regras com um "
                        + "desses nomes (ex.: sorrir ao pegar uma moeda); animações do arquivo que mexem nos pesos tocam sozinhas."));
            }
            if (info.optInt("triangles") > 20000)
                into.addView(Ui.hint(ctx, "Atenção: modelo pesado. Prefira modelos low-poly (até alguns milhares de triângulos)."));
        } else {
            t = Ui.label(ctx, "Não foi possível abrir: " + info.optString("error"));
            t.setTextColor(0xFFFF6B6B);
        }
        into.addView(t);
        int uses = 0;
        JSONArray types = Proj.list(project, "objectTypes");
        for (int i = 0; i < types.length(); i++) if (m.optString("id").equals(types.optJSONObject(i).optString("model"))) uses++;
        into.addView(Ui.hint(ctx, uses == 0 ? "Nenhum objeto usa este modelo ainda (escolha em Objetos → Modelo 3D)."
                : "Usado por " + uses + " tipo(s) de objeto."));
        addDeleteButton(into, "modelo (os arquivos ficam na pasta do projeto)");
    }

    @Override
    protected boolean onFinish() {
        // Tipos que apontavam para um modelo excluído voltam a usar o sprite.
        JSONArray types = Proj.list(project, "objectTypes");
        for (int i = 0; i < types.length(); i++) {
            JSONObject t = types.optJSONObject(i);
            if (!t.optString("model").isEmpty() && Proj.findById(items(), t.optString("model")) == null) Proj.put(t, "model", "");
        }
        return true;
    }
}
