package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Arrays;
import java.util.List;

/** Fases (tamanho, cor de fundo, câmera, música) e suas camadas (tiles, objetos, imagem/paralaxe). */
public class ScenesDialog extends EditDialog {
    private int openLayer = -1;

    public ScenesDialog(EditorActivity act) {
        super(act, "Fases e camadas");
        JSONArray scenes = items();
        selected = Proj.indexById(scenes, act.currentSceneId());
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "scenes");
    }

    @Override
    protected String itemLabel(JSONObject s, int i) {
        boolean start = s.optString("id").equals(Proj.obj(project, "settings").optString("startScene"));
        return (start ? "★ " : "") + s.optString("name") + "  (" + s.optInt("cols") + "×" + s.optInt("rows") + ")";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Nova fase", new Runnable() {
            @Override
            public void run() {
                JSONObject s = new JSONObject();
                Proj.put(s, "id", Proj.nextId(project, "scene"));
                Proj.put(s, "name", "Fase " + (items().length() + 1));
                Proj.put(s, "cols", 40);
                Proj.put(s, "rows", 12);
                Proj.put(s, "tileSize", 32);
                Proj.put(s, "bgColor", "#6ec6ff");
                Proj.put(s, "viewHeight", 288);
                JSONArray layers = new JSONArray();
                layers.put(newLayer("image", "Fundo"));
                JSONObject ground = newLayer("tiles", "Chão");
                Proj.put(ground, "solid", true);
                JSONArray sheets = Proj.list(project, "sheets");
                if (sheets.length() > 0) Proj.put(ground, "tileset", sheets.optJSONObject(0).optString("id"));
                layers.put(ground);
                layers.put(newLayer("objects", "Objetos"));
                Proj.put(s, "layers", layers);
                Proj.put(s, "instances", new JSONArray());
                Proj.put(s, "nextUid", 1);
                items().put(s);
                select(items().length() - 1);
            }
        }));
    }

    private JSONObject newLayer(String kind, String name) {
        JSONObject l = new JSONObject();
        Proj.put(l, "id", Proj.nextId(project, "layer"));
        Proj.put(l, "name", name);
        Proj.put(l, "kind", kind);
        return l;  // o núcleo completa os campos (normalizeProject)
    }

    /** Muda o tamanho do mapa preservando os tiles nas mesmas linhas/colunas. */
    static void resize(JSONObject scene, int cols, int rows) {
        int oc = scene.optInt("cols"), or = scene.optInt("rows");
        if (oc == cols && or == rows) return;
        JSONArray layers = Proj.list(scene, "layers");
        for (int i = 0; i < layers.length(); i++) {
            JSONObject l = layers.optJSONObject(i);
            JSONArray t = l.optJSONArray("tiles");
            if (t == null) continue;
            JSONArray n = new JSONArray();
            for (int r = 0; r < rows; r++)
                for (int c = 0; c < cols; c++)
                    n.put(r < or && c < oc ? t.optInt(r * oc + c, -1) : -1);
            Proj.put(l, "tiles", n);
        }
        Proj.put(scene, "cols", cols);
        Proj.put(scene, "rows", rows);
    }

    private static final List<String> COLORS = Arrays.asList("#6ec6ff", "#2b2350", "#000000", "#87d37c", "#f5d76e",
            "#e8e8e8", "#4b3a2a", "#1e3a5f");
    private static final List<String> COLOR_NAMES = Arrays.asList("Céu azul", "Noite", "Preto", "Verde", "Areia",
            "Cinza claro", "Caverna", "Mar profundo");

    @Override
    protected void buildDetail(final JSONObject s, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", s.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "name", v);
                refreshLabels();
            }
        }));
        LinearLayout row = Ui.hbox(ctx);
        row.addView(Ui.button(ctx, "Editar esta fase", new Runnable() {
            @Override
            public void run() {
                act.setPendingScene(s.optString("id"));
                Ui.toast(ctx, "A fase será aberta ao concluir.");
            }
        }));
        row.addView(Ui.button(ctx, "★ Fase inicial do jogo", new Runnable() {
            @Override
            public void run() {
                Proj.put(Proj.obj(project, "settings"), "startScene", s.optString("id"));
                refreshLabels();
            }
        }));
        into.addView(row);

        into.addView(Ui.header(ctx, "Mapa"));
        into.addView(Ui.choice(ctx, "Projeção", Arrays.asList("ortho", "iso", "3d"),
                Arrays.asList("Normal (lado / cima)", "Isométrica (losangos)", "3D (blocos em perspectiva)"),
                s.optString("projection", "ortho"),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(s, "projection", v);
                        select(selected);
                    }
                }));
        if ("3d".equals(s.optString("projection"))) {
            into.addView(Ui.hint(ctx, "3D: camadas de tiles com altura viram blocos (muros, caixas); altura 0 é chão. "
                    + "Objetos aparecem em pé, virados para a câmera. Use 'Personagem visto de cima': cima = para a frente."));
            final JSONObject c3 = Proj.obj(s, "camera3d");
            final boolean fp = "firstPerson".equals(c3.optString("mode", "orbit"));
            into.addView(Ui.choice(ctx, "Câmera do jogo", Arrays.asList("orbit", "firstPerson"),
                    Arrays.asList("De fora (vê o personagem)", "Primeira pessoa (olhos do personagem)"),
                    fp ? "firstPerson" : "orbit",
                    new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(c3, "mode", v);
                            select(selected);
                        }
                    }));
            into.addView(Ui.stepper(ctx, fp ? "Câmera: para onde olha no início (graus; 0 = norte)" : "Câmera: giro (graus)",
                    c3.optDouble("yaw", 0), 0, 345, 15, ObjectTypesDialog.setter(c3, "yaw")));
            if (fp) {
                into.addView(Ui.hint(ctx, "Primeira pessoa: arraste o dedo na tela (fora dos botões) para olhar; o joystick anda "
                        + "para a frente e para os lados. O personagem não aparece (a câmera está nos olhos dele) e o tiro sai na mira."));
                into.addView(Ui.stepper(ctx, "Sensibilidade do olhar", c3.optDouble("sensitivity", 1), 0.1, 5, 0.1,
                        ObjectTypesDialog.setter(c3, "sensitivity")));
                into.addView(Ui.stepper(ctx, "Altura dos olhos (tiles)", c3.optDouble("eyeHeight", 0.6), 0.1, 4, 0.1,
                        ObjectTypesDialog.setter(c3, "eyeHeight")));
            } else {
                into.addView(Ui.stepper(ctx, "Câmera: inclinação (graus)", c3.optDouble("pitch", 50), 5, 89, 5, ObjectTypesDialog.setter(c3, "pitch")));
                into.addView(Ui.stepper(ctx, "Câmera: distância (tiles)", c3.optDouble("distance", 7), 1, 100, 1, ObjectTypesDialog.setter(c3, "distance")));
            }
            into.addView(Ui.stepper(ctx, "Câmera: campo de visão (graus)", c3.optDouble("fov", 60), 20, 110, 5, ObjectTypesDialog.setter(c3, "fov")));
            // Iluminação: sol (direção, altura, força, cor), luz ambiente e sombras reais.
            final JSONObject li = Proj.obj(s, "lighting");
            into.addView(Ui.hint(ctx, "Luz: o sol ilumina as faces viradas para ele e projeta sombras reais (muros, caixas e "
                    + "modelos 3D). Luzes pontuais: dê o comportamento 'Luz' a um objeto (tocha, lampião)."));
            into.addView(Ui.stepper(ctx, "Sol: direção (graus; 0 = norte, 90 = leste)", li.optDouble("sunYaw", 135), 0, 345, 15,
                    ObjectTypesDialog.setter(li, "sunYaw")));
            into.addView(Ui.stepper(ctx, "Sol: altura no céu (graus)", li.optDouble("sunPitch", 50), 5, 90, 5,
                    ObjectTypesDialog.setter(li, "sunPitch")));
            into.addView(Ui.stepper(ctx, "Sol: força", li.optDouble("sunIntensity", 0.65), 0, 3, 0.05,
                    ObjectTypesDialog.setter(li, "sunIntensity")));
            into.addView(Ui.textField(ctx, "Sol: cor (#rrggbb)", li.optString("sunColor", "#fff5e0"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(li, "sunColor", v.trim());
                }
            }));
            into.addView(Ui.stepper(ctx, "Luz ambiente (0 = noite escura)", li.optDouble("ambient", 0.5), 0, 2, 0.05,
                    ObjectTypesDialog.setter(li, "ambient")));
            into.addView(Ui.textField(ctx, "Luz ambiente: cor (#rrggbb)", li.optString("ambientColor", "#f2f7ff"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(li, "ambientColor", v.trim());
                }
            }));
            into.addView(Ui.check(ctx, "Sombras reais", li.optBoolean("shadows", true), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(li, "shadows", v);
                }
            }));
            into.addView(Ui.check(ctx, "Sombras das luzes (tochas, lampiões: até 4 perto da câmera)",
                    li.optBoolean("pointShadows", true), new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(li, "pointShadows", v);
                        }
                    }));
            into.addView(Ui.check(ctx, "Reflexos do cenário nos metais (mapa de ambiente)", li.optBoolean("reflections", true),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(li, "reflections", v);
                        }
                    }));
            into.addView(Ui.stepper(ctx, "Oclusão de ambiente e sombra de contato (cantos e pés mais escuros; 0 = desligada)",
                    li.optDouble("ao", 0.6), 0, 1, 0.1, ObjectTypesDialog.setter(li, "ao")));
            // Céu e neblina.
            into.addView(Ui.check(ctx, "Céu em degradê (desligado: cor de fundo da fase)", li.optBoolean("sky", true),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(li, "sky", v);
                        }
                    }));
            into.addView(Ui.textField(ctx, "Céu: cor do alto (#rrggbb)", li.optString("skyTop", "#5a9af2"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(li, "skyTop", v.trim());
                }
            }));
            into.addView(Ui.textField(ctx, "Céu: cor do horizonte e da neblina (#rrggbb)", li.optString("skyHorizon", "#c0def9"),
                    new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(li, "skyHorizon", v.trim());
                        }
                    }));
            into.addView(Ui.hint(ctx, "Neblina: começa a aparecer a 'início' tiles da câmera e cobre tudo a partir de 'fim'. "
                    + "Fim 0 = sem neblina."));
            into.addView(Ui.stepper(ctx, "Neblina: início (tiles)", li.optDouble("fogStart", 0), 0, 500, 1,
                    ObjectTypesDialog.setter(li, "fogStart")));
            into.addView(Ui.stepper(ctx, "Neblina: fim (tiles; 0 = sem)", li.optDouble("fogEnd", 0), 0, 500, 1,
                    ObjectTypesDialog.setter(li, "fogEnd")));
            // Luz do céu e do chão, raios de sol e distância de desenho.
            into.addView(Ui.check(ctx, "Luz do céu e do chão (em cima recebe a cor do céu; embaixo, a do chão)",
                    li.optBoolean("hemisphere", false), new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(li, "hemisphere", v);
                        }
                    }));
            into.addView(Ui.textField(ctx, "Cor da luz que vem do chão (#rrggbb)", li.optString("groundColor", "#8c7359"),
                    new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(li, "groundColor", v.trim());
                        }
                    }));
            into.addView(Ui.stepper(ctx, "Raios de sol (feixes de luz quando o sol aparece; 0 = sem)", li.optDouble("godRays", 0),
                    0, 1, 0.1, ObjectTypesDialog.setter(li, "godRays")));
            into.addView(Ui.stepper(ctx, "Distância de desenho (tiles; objetos mais longe não aparecem; 0 = sem limite)",
                    li.optDouble("drawDistance", 0), 0, 500, 1, ObjectTypesDialog.setter(li, "drawDistance")));
            into.addView(Ui.hint(ctx, "Dica: com distância de desenho, use neblina terminando perto dela para os objetos "
                    + "não 'surgirem' do nada. Fases grandes ficam bem mais leves."));
        }
        into.addView(Ui.hint(ctx, "Isométrica: use tilesets com o losango na base do quadro (quadro com o dobro da "
                + "largura do tile) e o modelo 'Personagem visto de cima'. Física e colisões continuam na grade normal."));
        final int[] size = {s.optInt("cols", 40), s.optInt("rows", 12)};
        into.addView(Ui.stepper(ctx, "Colunas (largura em tiles)", size[0], 1, 1000, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                size[0] = v.intValue();
                resize(s, size[0], size[1]);
                refreshLabels();
            }
        }));
        into.addView(Ui.stepper(ctx, "Linhas (altura em tiles)", size[1], 1, 1000, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                size[1] = v.intValue();
                resize(s, size[0], size[1]);
                refreshLabels();
            }
        }));
        into.addView(Ui.stepper(ctx, "Tamanho do tile (px)", s.optInt("tileSize", 32), 4, 512, 4, ObjectTypesDialog.setter(s, "tileSize")));
        into.addView(Ui.stepper(ctx, "Altura visível pela câmera (px do mundo)", s.optDouble("viewHeight", 288), 32, 4096, 16,
                ObjectTypesDialog.setter(s, "viewHeight")));
        into.addView(Ui.stepper(ctx, "Nível dos monstros (RPG)", s.optDouble("level", 1), 1, 999, 1, ObjectTypesDialog.setter(s, "level")));
        into.addView(Ui.choice(ctx, "Cor de fundo", COLORS, COLOR_NAMES, s.optString("bgColor"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "bgColor", v);
            }
        }));
        into.addView(Proj.refChoice(ctx, project, "Música (loop)", "sound", s.optString("music"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "music", v);
            }
        }));

        // ---- Camadas
        into.addView(Ui.header(ctx, "Camadas (de trás para a frente)"));
        into.addView(Ui.hint(ctx, "Paralaxe: 1 = acompanha o mapa; menor que 1 = fica ao fundo e se move mais devagar (2.5D)."));
        final JSONArray layers = Proj.list(s, "layers");
        for (int i = 0; i < layers.length(); i++) {
            final int li = i;
            final JSONObject l = layers.optJSONObject(i);
            LinearLayout box = Ui.vbox(ctx);
            box.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 6);
            box.setPadding(p, p, p, p);
            LinearLayout head = Ui.hbox(ctx);
            head.addView(Ui.label(ctx, l.optString("name") + "  · " + kindName(l.optString("kind"))), Ui.weight(1));
            head.addView(Ui.button(ctx, openLayer == i ? "Fechar" : "Editar", new Runnable() {
                @Override
                public void run() {
                    openLayer = openLayer == li ? -1 : li;
                    select(selected);
                }
            }));
            head.addView(Ui.button(ctx, "▲", new Runnable() {
                @Override
                public void run() {
                    Proj.move(layers, li, li - 1);
                    openLayer = -1;
                    select(selected);
                }
            }));
            head.addView(Ui.button(ctx, "▼", new Runnable() {
                @Override
                public void run() {
                    Proj.move(layers, li, li + 1);
                    openLayer = -1;
                    select(selected);
                }
            }));
            box.addView(head);
            if (openLayer == i) buildLayer(s, layers, li, l, box);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 4);
            into.addView(box, lp);
        }
        LinearLayout add = Ui.hbox(ctx);
        add.addView(Ui.button(ctx, "+ Tiles", new Runnable() {
            @Override
            public void run() {
                layers.put(newLayer("tiles", "Tiles " + (layers.length() + 1)));
                select(selected);
            }
        }));
        add.addView(Ui.button(ctx, "+ Objetos", new Runnable() {
            @Override
            public void run() {
                layers.put(newLayer("objects", "Objetos " + (layers.length() + 1)));
                select(selected);
            }
        }));
        add.addView(Ui.button(ctx, "+ Imagem / paralaxe", new Runnable() {
            @Override
            public void run() {
                JSONObject l = newLayer("image", "Imagem " + (layers.length() + 1));
                Proj.put(l, "parallaxX", 0.5);
                Proj.put(l, "parallaxY", 0.0);
                Proj.insertAt(layers, 0, l);
                select(selected);
            }
        }));
        into.addView(add);
        if (items().length() > 1) addDeleteButton(into, "fase");
    }

    static String kindName(String k) {
        switch (k) {
            case "tiles": return "tiles";
            case "objects": return "objetos";
            case "image": return "imagem";
            default: return k;
        }
    }

    private void buildLayer(JSONObject scene, final JSONArray layers, final int li, final JSONObject l, LinearLayout box) {
        box.addView(Ui.textField(ctx, "Nome", l.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(l, "name", v);
            }
        }));
        box.addView(Ui.check(ctx, "Visível", l.optBoolean("visible", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(l, "visible", v);
            }
        }));
        box.addView(Ui.stepper(ctx, "Opacidade", l.optDouble("opacity", 1), 0, 1, 0.1, ObjectTypesDialog.setter(l, "opacity")));
        box.addView(Ui.stepper(ctx, "Paralaxe horizontal", l.optDouble("parallaxX", 1), 0, 4, 0.05, ObjectTypesDialog.setter(l, "parallaxX")));
        box.addView(Ui.stepper(ctx, "Paralaxe vertical", l.optDouble("parallaxY", 1), 0, 4, 0.05, ObjectTypesDialog.setter(l, "parallaxY")));
        String kind = l.optString("kind");
        if (kind.equals("tiles")) {
            box.addView(Proj.refChoice(ctx, project, "Tileset", "sheet", l.optString("tileset"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(l, "tileset", v);
                }
            }));
            box.addView(Ui.check(ctx, "Sólido (colide)", l.optBoolean("solid"), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(l, "solid", v);
                }
            }));
            box.addView(Ui.check(ctx, "Plataforma de mão única (atravessa por baixo)", l.optBoolean("oneWay"), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(l, "oneWay", v);
                }
            }));
            if ("3d".equals(scene.optString("projection"))) {
                box.addView(Ui.stepper(ctx, "3D: altura dos blocos (tiles; 0 = chão)", l.optDouble("height3d", l.optBoolean("solid") ? 1 : 0),
                        0, 20, 0.25, ObjectTypesDialog.setter(l, "height3d")));
                box.addView(Ui.stepper(ctx, "3D: elevação da base (tiles)", l.optDouble("elevation3d", 0), 0, 20, 0.25,
                        ObjectTypesDialog.setter(l, "elevation3d")));
                box.addView(Ui.check(ctx, "3D: relevo (morros e vales; esculpa com a ferramenta Relevo)", l.optBoolean("terrain", false),
                        new Ui.Callback<Boolean>() {
                            @Override
                            public void on(Boolean v) {
                                Proj.put(l, "terrain", v);
                            }
                        }));
                box.addView(Ui.check(ctx, "3D: água (transparente, reflete e ondula; use opacidade < 1 e elevação ~0,05)",
                        l.optBoolean("water", false), new Ui.Callback<Boolean>() {
                            @Override
                            public void on(Boolean v) {
                                Proj.put(l, "water", v);
                            }
                        }));
                if (l.optBoolean("water", false)) {
                    box.addView(Ui.stepper(ctx, "Água: profundidade (tiles; rasa na margem, funda no meio)",
                            l.optDouble("waterDepth", 1.5), 0, 20, 0.5, ObjectTypesDialog.setter(l, "waterDepth")));
                    box.addView(Ui.textField(ctx, "Água: cor do fundo (#rrggbb)", l.optString("waterColor", "#10384f"),
                            new Ui.Callback<String>() {
                                @Override
                                public void on(String v) {
                                    Proj.put(l, "waterColor", v.trim());
                                }
                            }));
                    box.addView(Ui.check(ctx, "Água: cáusticas (luz dançando no fundo)", l.optBoolean("caustics", true),
                            new Ui.Callback<Boolean>() {
                                @Override
                                public void on(Boolean v) {
                                    Proj.put(l, "caustics", v);
                                }
                            }));
                }
                box.addView(Ui.hint(ctx, "Em 3D, opacidade menor que 1 deixa a camada transparente (vidro, gelo, água)."));
            }
        } else if (kind.equals("objects")) {
            box.addView(Ui.check(ctx, "Ordenar por Y (2.5D: quem está mais abaixo fica na frente)", l.optBoolean("ySort"),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(l, "ySort", v);
                        }
                    }));
        } else if (kind.equals("image")) {
            box.addView(Proj.refChoice(ctx, project, "Imagem", "sheet", l.optString("sheet"), new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    Proj.put(l, "sheet", v);
                }
            }));
            box.addView(Ui.check(ctx, "Repetir na horizontal", l.optBoolean("repeatX", true), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(l, "repeatX", v);
                }
            }));
            box.addView(Ui.check(ctx, "Repetir na vertical", l.optBoolean("repeatY", false), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(l, "repeatY", v);
                }
            }));
            box.addView(Ui.stepper(ctx, "Escala da imagem", l.optDouble("scale", 1), 0.05, 32, 0.25, ObjectTypesDialog.setter(l, "scale")));
            box.addView(Ui.stepper(ctx, "Deslocamento X", l.optDouble("offsetX", 0), -100000, 100000, 8, ObjectTypesDialog.setter(l, "offsetX")));
            box.addView(Ui.stepper(ctx, "Deslocamento Y", l.optDouble("offsetY", 0), -100000, 100000, 8, ObjectTypesDialog.setter(l, "offsetY")));
        }
        box.addView(Ui.button(ctx, "Excluir camada", new Runnable() {
            @Override
            public void run() {
                Ui.confirm(ctx, "Excluir camada", "Excluir a camada e tudo que está nela?", new Runnable() {
                    @Override
                    public void run() {
                        String id = l.optString("id");
                        Proj.removeAt(layers, li);
                        JSONObject sc = items().optJSONObject(selected);
                        JSONArray ins = Proj.list(sc, "instances");
                        for (int i = ins.length() - 1; i >= 0; i--)
                            if (id.equals(ins.optJSONObject(i).optString("layer"))) Proj.removeAt(ins, i);
                        openLayer = -1;
                        select(selected);
                    }
                });
            }
        }));
    }
}
