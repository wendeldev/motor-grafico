package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/** Botões touch do jogo: rótulo, ação associada (andar, pular, atacar…), posição e tamanho. */
public class ControlsDialog extends EditDialog {
    public ControlsDialog(EditorActivity act) {
        super(act, "Controles touch");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "touchControls");
    }

    @Override
    protected String itemLabel(JSONObject b, int i) {
        if (isStick(b)) return b.optString("label") + "  →  Joystick analógico (andar em 360°)";
        return b.optString("label") + "  →  " + Proj.nameOfInput(b.optString("action"));
    }

    static boolean isStick(JSONObject b) {
        return "stick".equals(b.optString("kind"));
    }

    @Override
    protected String emptyHint() {
        return "Cada botão envia uma ação. 'Personagem de plataforma' usa Esquerda, Direita e Pular; "
                + "'Ataque' usa Atacar; Ação 1 e 2 servem para regras de eventos. O joystick analógico anda em "
                + "qualquer ângulo (visto de cima, isométrico e 3D), mais rápido quanto mais longe do centro.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo botão", new Runnable() {
            @Override
            public void run() {
                JSONObject b = new JSONObject();
                Proj.put(b, "label", "C");
                Proj.put(b, "action", "action1");
                Proj.put(b, "x", 0.9);
                Proj.put(b, "y", 0.55);
                Proj.put(b, "r", 0.07);
                items().put(b);
                select(items().length() - 1);
            }
        }));
        into.addView(Ui.button(ctx, "+ Joystick analógico", new Runnable() {
            @Override
            public void run() {
                JSONObject b = new JSONObject();
                Proj.put(b, "kind", "stick");
                Proj.put(b, "label", "◎");
                Proj.put(b, "action", "left");
                Proj.put(b, "x", 0.15);
                Proj.put(b, "y", 0.78);
                Proj.put(b, "r", 0.13);
                items().put(b);
                select(items().length() - 1);
            }
        }));
        into.addView(Ui.button(ctx, "👥 Botões para 2 jogadores (metade da tela cada)", new Runnable() {
            @Override
            public void run() {
                Proj.put(project, "touchControls", Proj.twoPlayerControls());
                selected = -1;
                refresh();
                Ui.explain(ctx, "2 jogadores", "Agora a metade direita da tela controla o JOGADOR 2. Em Personagens, abra o "
                        + "personagem do segundo jogador e marque \"Jogador 2\". Com dois controles bluetooth, o segundo "
                        + "controle ligado comanda o jogador 2.");
            }
        }));
        into.addView(Ui.button(ctx, "Restaurar padrão", new Runnable() {
            @Override
            public void run() {
                Proj.put(project, "touchControls", Proj.defaultControls());
                selected = -1;
                refresh();
            }
        }));
    }

    @Override
    protected void refresh() {
        super.refresh();
        // Pré-visualização no topo do painel da direita (também quando nada está selecionado).
        ControlsPreviewView pv = new ControlsPreviewView(ctx);
        pv.set(items(), selected, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                if (i != selected) select(i);
            }
        }, new Runnable() {
            @Override
            public void run() {
                select(selected);   // atualiza os campos de posição
            }
        });
        detail.addView(Ui.hint(ctx, "Pré-visualização: toque num botão para selecionar e arraste para mover."), 0);
        detail.addView(pv, 1);
    }

    @Override
    protected void buildDetail(final JSONObject b, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Texto do botão", b.optString("label"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(b, "label", v);
                refreshLabels();
            }
        }));
        if (isStick(b)) {
            into.addView(Ui.hint(ctx, "Joystick: arraste a bolinha para andar em qualquer direção. Funciona junto com os "
                    + "botões e com o analógico do controle bluetooth. Dica: tire os botões ◀ ▶ se usar o joystick."));
        } else
        {
            final boolean[] p2 = {b.optString("action").startsWith("p2:")};
            final String[] base = {p2[0] ? b.optString("action").substring(3) : b.optString("action")};
            into.addView(Proj.refChoice(ctx, project, "Ação", "input", base[0], new Ui.Callback<String>() {
                @Override
                public void on(String v) {
                    base[0] = v;
                    Proj.put(b, "action", (p2[0] ? "p2:" : "") + v);
                    refreshLabels();
                }
            }));
            into.addView(Ui.check(ctx, "Botão do jogador 2", p2[0], new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    p2[0] = v;
                    Proj.put(b, "action", (v ? "p2:" : "") + base[0]);
                    refreshLabels();
                }
            }));
        }
        into.addView(Ui.hint(ctx, "Posição em fração da tela: 0 = esquerda/topo, 1 = direita/base."));
        into.addView(Ui.stepper(ctx, "Posição horizontal", b.optDouble("x"), 0, 1, 0.02, ObjectTypesDialog.setter(b, "x")));
        into.addView(Ui.stepper(ctx, "Posição vertical", b.optDouble("y"), 0, 1, 0.02, ObjectTypesDialog.setter(b, "y")));
        into.addView(Ui.stepper(ctx, "Raio", b.optDouble("r"), 0.02, 0.3, 0.01, ObjectTypesDialog.setter(b, "r")));
        addDeleteButton(into, "botão");
    }
}
