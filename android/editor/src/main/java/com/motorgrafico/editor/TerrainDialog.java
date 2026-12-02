package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Arrays;

/**
 * Terreno automático de um tileset (sheet.autotiles): nome, formato (3×3 ou 16) e qual tile vai em cada
 * posição. Pintando com o terreno, o editor escolhe sozinho bordas, cantos e centro pelos vizinhos.
 */
public class TerrainDialog {
    static final String[] SLOTS_9 = {"Canto cima-esquerda", "Topo", "Canto cima-direita", "Lado esquerdo", "Centro",
            "Lado direito", "Canto baixo-esquerda", "Base", "Canto baixo-direita"};

    /** Nome da posição do conjunto de 16: quais vizinhos são do mesmo terreno. */
    static String slot16(int mask) {
        if (mask == 0) return "Sozinho";
        StringBuilder b = new StringBuilder("Vizinhos: ");
        if ((mask & 1) != 0) b.append("cima ");
        if ((mask & 2) != 0) b.append("direita ");
        if ((mask & 4) != 0) b.append("baixo ");
        if ((mask & 8) != 0) b.append("esquerda");
        return b.toString().trim();
    }

    /** terrainId null = novo terreno. */
    public static void show(final EditorActivity act, final String sheetId, final String terrainId) {
        final JSONObject project = act.projectCopy();
        final JSONObject sheet = Proj.findById(project.optJSONArray("sheets"), sheetId);
        if (sheet == null) return;
        final JSONArray list = Proj.list(sheet, "autotiles");
        JSONObject found = terrainId == null ? null : Proj.findById(list, terrainId);
        final boolean isNew = found == null;
        final JSONObject t = isNew ? new JSONObject() : found;
        if (isNew) {
            Proj.put(t, "id", Proj.nextId(project, "terreno"));
            Proj.put(t, "name", "Terreno " + (list.length() + 1));
            Proj.put(t, "kind", "3x3");
            Proj.put(t, "edgesConnect", true);
            fillSequence(t, sheet, act.currentTile());
            list.put(t);
        }
        final int imgCols = Math.max(1, sheet.optInt("imgW") / Math.max(1, sheet.optInt("frameW", 32)));
        final LinearLayout box = Ui.vbox(act);
        int p = Ui.dp(act, 16);
        box.setPadding(p, p, p, p);
        final Runnable[] rebuild = new Runnable[1];
        rebuild[0] = new Runnable() {
            @Override
            public void run() {
                box.removeAllViews();
                box.addView(Ui.textField(act, "Nome", t.optString("name"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(t, "name", v);
                    }
                }));
                box.addView(Ui.choice(act, "Formato", Arrays.asList("3x3", "16"),
                        Arrays.asList("9 tiles (3×3: cantos, bordas e centro)", "16 tiles (um para cada combinação de vizinhos)"),
                        t.optString("kind", "3x3"), new Ui.Callback<String>() {
                            @Override
                            public void on(String v) {
                                if (v.equals(t.optString("kind"))) return;
                                Proj.put(t, "kind", v);
                                JSONArray old = t.optJSONArray("tiles");
                                fillSequence(t, sheet, old != null && old.length() > 0 ? old.optInt(0) : 0);
                                rebuild[0].run();
                            }
                        }));
                box.addView(Ui.check(act, "A borda do mapa conta como terreno (chão que vai até a borda sem contorno)",
                        t.optBoolean("edgesConnect", true), new Ui.Callback<Boolean>() {
                            @Override
                            public void on(Boolean v) {
                                Proj.put(t, "edgesConnect", v);
                            }
                        }));
                box.addView(Ui.hint(act, "Rápido: desenhe as peças no tileset em bloco (3×3 ou 4×4, linha a linha) e "
                        + "toque em \"Preencher em bloco\" com o tile do canto de cima à esquerda selecionado na paleta."));
                box.addView(Ui.button(act, "Preencher em bloco a partir do tile " + act.currentTile(), new Runnable() {
                    @Override
                    public void run() {
                        fillBlock(t, act.currentTile(), imgCols);
                        rebuild[0].run();
                    }
                }));
                final JSONArray tiles = Proj.list(t, "tiles");
                boolean nine = "3x3".equals(t.optString("kind", "3x3"));
                int n = nine ? 9 : 16;
                int maxTile = Math.max(1, imgCols * Math.max(1, sheet.optInt("imgH") / Math.max(1, sheet.optInt("frameH", 32)))) - 1;
                for (int i = 0; i < n; i++) {
                    final int k = i;
                    box.addView(Ui.stepper(act, nine ? SLOTS_9[i] : slot16(i), tiles.optInt(i), 0, maxTile, 1,
                            new Ui.Callback<Double>() {
                                @Override
                                public void on(Double v) {
                                    Proj.put(tiles, k, (int) Math.round(v));
                                }
                            }));
                }
                if (!isNew) box.addView(Ui.button(act, "Apagar terreno", new Runnable() {
                    @Override
                    public void run() {
                        Ui.confirm(act, "Apagar terreno", "Os tiles já pintados continuam no mapa.", new Runnable() {
                            @Override
                            public void run() {
                                int idx = Proj.indexById(list, t.optString("id"));
                                if (idx >= 0) list.remove(idx);
                                act.applyProject(project);
                            }
                        });
                    }
                }));
            }
        };
        rebuild[0].run();
        ScrollView sv = new ScrollView(act);
        sv.addView(box);
        new AlertDialog.Builder(act)
                .setTitle(isNew ? "Novo terreno automático" : "Terreno automático")
                .setView(sv)
                .setPositiveButton("Concluir", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        if (!act.applyProject(project)) return;
                        // Já pintado com o terreno: acerta o mapa com os tiles novos e deixa o terreno escolhido.
                        act.cmd("{\"cmd\":\"retileTerrain\",\"terrain\":" + JSONObject.quote(t.optString("id")) + "}");
                        act.cmd("{\"cmd\":\"setTerrain\",\"terrain\":" + JSONObject.quote(t.optString("id")) + "}");
                        act.refreshPanel();
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }

    /** Tiles seguidos (first, first+1, ...): ponto de partida para editar. */
    static void fillSequence(JSONObject t, JSONObject sheet, int first) {
        int n = "16".equals(t.optString("kind")) ? 16 : 9;
        JSONArray a = new JSONArray();
        for (int i = 0; i < n; i++) a.put(first + i);
        Proj.put(t, "tiles", a);
    }

    /** Bloco 3×3 ou 4×4 no tileset (linha a linha), começando no tile do canto de cima à esquerda. */
    static void fillBlock(JSONObject t, int first, int imgCols) {
        int side = "16".equals(t.optString("kind")) ? 4 : 3;
        JSONArray a = new JSONArray();
        for (int r = 0; r < side; r++) for (int c = 0; c < side; c++) a.put(first + r * imgCols + c);
        Proj.put(t, "tiles", a);
    }
}
