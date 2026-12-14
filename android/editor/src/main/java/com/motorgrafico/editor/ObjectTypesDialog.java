package com.motorgrafico.editor;

import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Iterator;
import java.util.List;

/**
 * Tipos de objeto: aparência, caixa de colisão, animações por estado, comportamentos
 * prontos (com parâmetros) e variáveis.
 */
public class ObjectTypesDialog extends EditDialog {
    public ObjectTypesDialog(EditorActivity act) {
        super(act, "Objetos");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "objectTypes");
    }

    @Override
    protected String itemLabel(JSONObject t, int i) {
        return t.optString("name");
    }

    @Override
    protected android.view.View itemIcon(JSONObject t) {
        List<Integer> f = new ArrayList<>();
        f.add(t.optInt("frame"));
        String idle = t.optJSONObject("anims") != null ? t.optJSONObject("anims").optString("idle") : "";
        JSONObject anim = Proj.findById(Proj.list(project, "animations"), idle);
        if (anim != null && anim.optString("sheet").equals(t.optString("sheet")) && anim.optJSONArray("frames").length() > 0)
            return thumb(t.optString("sheet"), AnimationsDialog.frames(anim), (float) anim.optDouble("fps", 8));
        return thumb(t.optString("sheet"), f, 1);
    }

    @Override
    protected String emptyHint() {
        return "Crie um objeto a partir de um modelo pronto (personagem de plataforma, inimigo, coletável…) "
                + "e ajuste velocidade, gravidade, pulo, vida e dano.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo a partir de modelo…", new Runnable() {
            @Override
            public void run() {
                Ui.pick(ctx, "Modelo", Arrays.asList(Presets.LABELS), null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(final Integer which) {
                        Ui.prompt(ctx, "Nome do objeto", "Objeto " + (items().length() + 1), new Ui.Callback<String>() {
                            @Override
                            public void on(String name) {
                                JSONObject t = Presets.create(project, Presets.IDS[which], name.isEmpty() ? "Objeto" : name);
                                JSONArray sheets = Proj.list(project, "sheets");
                                if (sheets.length() > 0) Proj.put(t, "sheet", sheets.optJSONObject(sheets.length() - 1).optString("id"));
                                select(items().length() - 1);
                            }
                        });
                    }
                });
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject t, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", t.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(t, "name", v);
                refreshLabels();
            }
        }));
        buildGroupsAndLayers(t, into);

        // ---- Aparência
        into.addView(Ui.header(ctx, "Aparência"));
        into.addView(Proj.refChoice(ctx, project, "Spritesheet", "sheet", t.optString("sheet"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(t, "sheet", v);
                Proj.put(t, "frame", 0);
                select(selected);
            }
        }));
        JSONObject sheet = Proj.findById(Proj.list(project, "sheets"), t.optString("sheet"));
        if (sheet != null) {
            into.addView(Ui.hint(ctx, "Toque no quadro que representa o objeto parado / no editor:"));
            final SheetView sv = new SheetView(ctx);
            sv.setSheet(act.absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"));
            sv.setSelected(t.optInt("frame"));
            sv.setOnFrameTap(new Ui.Callback<Integer>() {
                @Override
                public void on(Integer f) {
                    Proj.put(t, "frame", f);
                    sv.setSelected(f);
                }
            });
            HorizontalScrollView hs = new HorizontalScrollView(ctx);
            hs.addView(sv);
            into.addView(hs);
        }
        into.addView(Ui.stepper(ctx, "Escala do desenho", t.optDouble("scale", 1), 0.1, 16, 0.25, setter(t, "scale")));
        into.addView(Ui.check(ctx, "Sombra no chão (2.5D; em 3D com sombras reais, todos projetam sombra)", t.optBoolean("shadow", false), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(t, "shadow", v);
            }
        }));
        into.addView(Ui.stepper(ctx, "Tamanho da sombra", t.optDouble("shadowScale", 1), 0.1, 5, 0.1, setter(t, "shadowScale")));
        into.addView(Ui.check(ctx, "Invisível no jogo (áreas de gatilho; no editor aparece apagado)", t.optBoolean("invisible", false),
                new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(t, "invisible", v);
                    }
                }));
        into.addView(Proj.refChoice(ctx, project, "Som ambiente (em loop, mais alto perto)", "sound", t.optString("ambientSound"),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(t, "ambientSound", v);
                    }
                }));
        into.addView(Ui.stepper(ctx, "Alcance do som ambiente (tiles)", t.optDouble("ambientRange", 8), 1, 100, 1,
                setter(t, "ambientRange")));
        into.addView(Ui.choice(ctx, "Marca no minimapa", Arrays.asList("auto", "player", "enemy", "item", "goal", "npc", "hide"),
                Arrays.asList("Automática (jogador e inimigos)", "Jogador", "Inimigo", "Item", "Saída / objetivo", "Personagem",
                        "Nenhuma"), t.optString("minimap", "auto"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(t, "minimap", v);
                    }
                }));

        // ---- Modelo 3D
        into.addView(Ui.header(ctx, "Modelo 3D (fases 3D)"));
        into.addView(Ui.hint(ctx, "Em fases 3D o objeto aparece como este modelo, virado para onde anda. Em fases 2D, "
                + "continua usando o sprite. Importe modelos no botão \"Modelos 3D\"."));
        into.addView(Proj.refChoice(ctx, project, "Modelo", "model", t.optString("model"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(t, "model", v);
            }
        }));
        into.addView(Ui.stepper(ctx, "Escala do modelo (1 = altura da caixa)", t.optDouble("modelScale", 1), 0.05, 50, 0.1,
                setter(t, "modelScale")));
        into.addView(Ui.stepper(ctx, "Girar modelo (graus)", t.optDouble("modelYaw", 0), -180, 180, 15, setter(t, "modelYaw")));
        into.addView(Ui.stepper(ctx, "Balanço ao vento (0 = parado; 1 = grama; 0,3 = árvore)", t.optDouble("wind", 0),
                0, 2, 0.05, setter(t, "wind")));
        into.addView(Ui.check(ctx, "Enfeite (some na qualidade baixa, metade na média: grama, flores, pedrinhas)",
                t.optBoolean("detail", false), new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(t, "detail", v);
                    }
                }));
        into.addView(Ui.check(ctx, "Colisão pela forma do modelo (sólidos em 3D; senão, a caixa)", t.optBoolean("modelCollision", true),
                new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(t, "modelCollision", v);
                    }
                }));
        JSONObject model = Proj.findById(Proj.list(project, "models"), t.optString("model"));
        if (model != null) {
            JSONObject c = new JSONObject();
            Proj.put(c, "cmd", "modelInfo");
            Proj.put(c, "file", model.optString("file"));
            JSONArray anims = act.cmd(c).optJSONArray("animations");
            if (anims != null && anims.length() > 0) {
                into.addView(Ui.hint(ctx, "Animação do modelo em cada estado (\"automático\" reconhece Idle, Walk/Run, "
                        + "Jump, Attack, Hit, Climb pelo nome):"));
                List<String> values = new ArrayList<>(), labels = new ArrayList<>();
                values.add("");
                labels.add("(automático)");
                for (int i = 0; i < anims.length(); i++) {
                    values.add(anims.optJSONObject(i).optString("name"));
                    labels.add(anims.optJSONObject(i).optString("name"));
                }
                into.addView(Ui.stepper(ctx, "Transição entre animações (s; 0 = imediata)", t.optDouble("modelBlend", 0.18),
                        0, 2, 0.05, setter(t, "modelBlend")));
                final JSONObject ma = Proj.obj(t, "modelAnims");
                JSONArray states = Proj.catalog().optJSONArray("animStates");
                for (int i = 0; states != null && i < states.length(); i++) {
                    final String st = states.optJSONObject(i).optString("value");
                    into.addView(Ui.choice(ctx, "  " + states.optJSONObject(i).optString("label"), values, labels,
                            ma.optString(st, ""), new Ui.Callback<String>() {
                                @Override
                                public void on(String v) {
                                    if (v.isEmpty()) ma.remove(st);
                                    else Proj.put(ma, st, v);
                                }
                            }));
                }
            }
        }

        // ---- Colisão
        into.addView(Ui.header(ctx, "Caixa de colisão"));
        into.addView(Ui.hint(ctx, "A posição do objeto é o centro da base (os pés). A caixa verde no editor mostra o tamanho."));
        into.addView(Ui.stepper(ctx, "Largura", t.optDouble("w", 24), 1, 2048, 1, setter(t, "w")));
        into.addView(Ui.stepper(ctx, "Altura", t.optDouble("h", 24), 1, 2048, 1, setter(t, "h")));

        // ---- Animações por estado
        into.addView(Ui.header(ctx, "Animações por estado"));
        into.addView(Ui.hint(ctx, "Os comportamentos trocam o estado sozinhos; sem animação, usa a de 'Parado' ou o quadro fixo."));
        final JSONObject anims = Proj.obj(t, "anims");
        JSONArray states = Proj.catalog().optJSONArray("animStates");
        for (int i = 0; states != null && i < states.length(); i++) {
            final String st = states.optJSONObject(i).optString("value");
            into.addView(Proj.refChoice(ctx, project, states.optJSONObject(i).optString("label"), "anim", anims.optString(st),
                    new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            if (v.isEmpty()) anims.remove(st);
                            else Proj.put(anims, st, v);
                        }
                    }));
        }

        // ---- Comportamentos
        into.addView(Ui.header(ctx, "Comportamentos prontos"));
        final JSONArray bs = Proj.list(t, "behaviors");
        if (bs.length() == 0) into.addView(Ui.hint(ctx, "Nenhum. Objetos sem comportamento ficam parados (use regras de eventos)."));
        for (int i = 0; i < bs.length(); i++) {
            final int bi = i;
            JSONObject b = bs.optJSONObject(i);
            LinearLayout box = Ui.vbox(ctx);
            box.setBackgroundColor(Ui.PANEL);
            int p = Ui.dp(ctx, 8);
            box.setPadding(p, p, p, p);
            LinearLayout head = Ui.hbox(ctx);
            head.addView(Ui.label(ctx, "● " + Proj.label("behaviors", b.optString("type"))), Ui.weight(1));
            head.addView(Ui.button(ctx, "Remover", new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(bs, bi);
                    select(selected);
                }
            }));
            box.addView(head);
            Proj.buildForm(ctx, box, project, "behaviors", b);
            if ("enemyAI".equals(b.optString("type"))) {
                final JSONObject eb = b;
                int ns = Proj.list(b, "states").length();
                box.addView(Ui.button(ctx, "Máquina de estados" + (ns > 0 ? " (" + ns + " estados)" : "") + "…", new Runnable() {
                    @Override
                    public void run() {
                        StateMachineDialog.show(ctx, project, eb, new Runnable() {
                            @Override
                            public void run() {
                                select(selected);
                            }
                        });
                    }
                }));
                if ("states".equals(b.optString("mode")))
                    box.addView(Ui.hint(ctx, "Usando a máquina de estados: as velocidades e a perseguição vêm dos estados; "
                            + "gravidade, dano ao encostar e alvo continuam valendo daqui."));
            }
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.topMargin = Ui.dp(ctx, 6);
            into.addView(box, lp);
        }
        into.addView(Ui.button(ctx, "+ Adicionar comportamento…", new Runnable() {
            @Override
            public void run() {
                Proj.pickFromCatalog(ctx, "Comportamento", "behaviors", new Ui.Callback<String>() {
                    @Override
                    public void on(String type) {
                        bs.put(Proj.newBlock("behaviors", type));
                        select(selected);
                    }
                });
            }
        }));

        // ---- Variáveis
        into.addView(Ui.header(ctx, "Variáveis do objeto"));
        final JSONObject vars = Proj.obj(t, "vars");
        List<String> keys = new ArrayList<>();
        for (Iterator<String> it = vars.keys(); it.hasNext(); ) keys.add(it.next());
        for (final String k : keys) {
            LinearLayout row = Ui.hbox(ctx);
            row.addView(Ui.stepper(ctx, k, vars.optDouble(k), -1e9, 1e9, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(vars, k, v);
                }
            }), Ui.weight(1));
            row.addView(Ui.button(ctx, "✕", new Runnable() {
                @Override
                public void run() {
                    vars.remove(k);
                    select(selected);
                }
            }));
            into.addView(row);
        }
        into.addView(Ui.button(ctx, "+ Variável", new Runnable() {
            @Override
            public void run() {
                Ui.prompt(ctx, "Nome da variável", "contador", new Ui.Callback<String>() {
                    @Override
                    public void on(String name) {
                        if (!name.isEmpty()) Proj.put(vars, name, 0);
                        select(selected);
                    }
                });
            }
        }));
        into.addView(Ui.divider(ctx));
        addDuplicateButton(into, "type");
        addDeleteButton(into, "objeto");
    }

    @Override
    protected boolean onFinish() {
        // Instâncias de tipos excluídos são removidas das fases.
        JSONArray types = items();
        JSONArray scenes = Proj.list(project, "scenes");
        for (int s = 0; s < scenes.length(); s++) {
            JSONArray ins = Proj.list(scenes.optJSONObject(s), "instances");
            for (int i = ins.length() - 1; i >= 0; i--)
                if (Proj.findById(types, ins.optJSONObject(i).optString("type")) == null) Proj.removeAt(ins, i);
        }
        return true;
    }

    static Ui.Callback<Double> setter(final JSONObject o, final String key) {
        return new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(o, key, v);
            }
        };
    }

    /** Grupos (usados nas regras como "grupo:nome") e camadas de colisão (quem bate em quem). */
    private static boolean isControlledPlayer(JSONObject t) {
        JSONArray bs = t.optJSONArray("behaviors");
        for (int i = 0; bs != null && i < bs.length(); i++) {
            JSONObject b = bs.optJSONObject(i);
            if (b == null) continue;
            String ty = b.optString("type");
            if ((ty.equals("platformer") || ty.equals("topdown")) && b.optBoolean("controlled", true)) return true;
        }
        return false;
    }

    private void buildGroupsAndLayers(final JSONObject t, LinearLayout into) {
        JSONArray gs = t.optJSONArray("groups");
        StringBuilder sb = new StringBuilder();
        for (int i = 0; gs != null && i < gs.length(); i++) sb.append(i > 0 ? ", " : "").append(gs.optString(i));
        into.addView(Ui.textField(ctx, "Grupos (separe por vírgula)", sb.toString(), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                JSONArray a = new JSONArray();
                for (String g : v.split(",")) if (!g.trim().isEmpty()) a.put(g.trim());
                Proj.put(t, "groups", a);
            }
        }));
        into.addView(Ui.hint(ctx, "Ex.: inimigos, coletáveis. Nas regras, \"grupo: inimigos\" vale para todos desse grupo."));
        if (isControlledPlayer(t)) {
            into.addView(Ui.check(ctx, "👥 Jogador 2 (segundo controle / metade direita da tela)", t.optBoolean("player2"),
                    new Ui.Callback<Boolean>() {
                        @Override
                        public void on(Boolean v) {
                            Proj.put(t, "player2", v);
                        }
                    }));
            into.addView(Ui.hint(ctx, "Coloque os dois personagens na fase. A câmera fica no meio deles. Em Botões na tela → "
                    + "\"Botões para 2 jogadores\" divide a tela; com dois controles bluetooth, o segundo comanda o jogador 2."));
        }
        into.addView(Ui.check(ctx, "Piscar branco ao levar dano", t.optBoolean("flashOnHit", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(t, "flashOnHit", v);
            }
        }));
        into.addView(Ui.choice(ctx, "Efeito fixo no desenho", java.util.Arrays.asList("", "hologram", "gray", "invert", "tint"),
                java.util.Arrays.asList("Nenhum", "Holograma (fantasma)", "Preto e branco", "Negativo", "Tom vermelho"),
                t.optString("effect"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(t, "effect", v);
                    }
                }));
        into.addView(Ui.check(ctx, "Animação de andar acompanha a velocidade", t.optBoolean("animBySpeed"), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(t, "animBySpeed", v);
            }
        }));
        if (Ui.simpleMode(ctx)) return;
        into.addView(Ui.stepper(ctx, "Camada de colisão (1 a 8)", t.optInt("collisionLayer", 1), 1, 8, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(t, "collisionLayer", v.intValue());
            }
        }));
        into.addView(Ui.label(ctx, "Colide com as camadas:"));
        final JSONArray mask = t.optJSONArray("collisionMask");
        LinearLayout row = Ui.hbox(ctx);
        for (int k = 1; k <= 8; k++) {
            final int layer = k;
            boolean on = mask == null;
            for (int i = 0; mask != null && i < mask.length(); i++) if (mask.optInt(i) == k) on = true;
            row.addView(Ui.check(ctx, String.valueOf(k), on, new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    JSONArray m = t.optJSONArray("collisionMask");
                    if (m == null) {
                        m = new JSONArray();
                        for (int i = 1; i <= 8; i++) m.put(i);
                    }
                    JSONArray out = new JSONArray();
                    for (int i = 0; i < m.length(); i++) if (m.optInt(i) != layer) out.put(m.optInt(i));
                    if (v) out.put(layer);
                    Proj.put(t, "collisionMask", out);
                }
            }));
        }
        into.addView(row);
        into.addView(Ui.hint(ctx, "Ex.: fantasma na camada 3 sem marcar a 2 (paredes mágicas) atravessa elas."));
    }
}
