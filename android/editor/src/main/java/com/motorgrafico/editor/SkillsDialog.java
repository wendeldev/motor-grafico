package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.Arrays;
import java.util.List;

/**
 * Poderes (project.skills): custo de MP, recarga, nível para liberar, classe e o efeito. Os botões Poder 1..4
 * usam os poderes da classe (RPG → Classes → Poderes nos botões).
 */
public class SkillsDialog extends EditDialog {
    static final List<String> KINDS = Arrays.asList("slash", "dash", "projectile", "area", "rain", "heal", "shield", "fury",
            "orbit", "aura", "chain");
    static final List<String> KIND_LABELS = Arrays.asList("Corte (área na frente)", "Investida (avança batendo)",
            "Projétil (um ou vários em leque)", "Área (em volta ou à frente)", "Chuva (várias explosões à frente)",
            "Cura (parte da vida)", "Escudo (reduz o dano)", "Fúria (ataque maior por um tempo)",
            "Órbita (lâminas girando em volta)", "Aura (dano contínuo em volta)", "Raio em cadeia (pula de inimigo em inimigo)");

    public SkillsDialog(EditorActivity act) {
        super(act, "Poderes");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "skills");
    }

    @Override
    protected String itemLabel(JSONObject s, int i) {
        return s.optString("name") + "  (" + KIND_LABELS.get(Math.max(0, KINDS.indexOf(s.optString("kind", "slash"))))
                .replaceAll(" \\(.*", "") + ")";
    }

    @Override
    protected String emptyHint() {
        return "Poderes usam os botões Poder 1 a 6 (adicione botões em Controles com a ação Poder 1..6). Escolha quais "
                + "poderes cada classe tem em RPG → Classes. Com o RPG ligado gastam MP; o dano é o ataque × multiplicador. "
                + "Poderes automáticos atacam sozinhos; com o menu de escolhas (RPG), sobem de nível ao serem escolhidos.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo poder", new Runnable() {
            @Override
            public void run() {
                JSONObject s = new JSONObject();
                Proj.put(s, "id", Proj.nextId(project, "poder"));
                Proj.put(s, "name", "Poder " + (items().length() + 1));
                Proj.put(s, "kind", "slash");
                Proj.put(s, "mp", 10);
                Proj.put(s, "cooldown", 3);
                Proj.put(s, "damageMul", 1.8);
                Proj.put(s, "range", 70);
                Proj.put(s, "radius", 30);
                Proj.put(s, "duration", 0.3);
                items().put(s);
                select(items().length() - 1);
            }
        }));
    }

    private void num(LinearLayout into, JSONObject s, String key, String label, double def, double min, double max, double step) {
        if (!s.has(key)) Proj.put(s, key, def);
        into.addView(Ui.stepper(ctx, label, s.optDouble(key, def), min, max, step, ObjectTypesDialog.setter(s, key)));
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
        into.addView(Ui.hint(ctx, "id: " + s.optString("id")));
        into.addView(Ui.choice(ctx, "Efeito", KINDS, KIND_LABELS, s.optString("kind", "slash"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "kind", v);
                select(selected);
            }
        }));
        into.addView(Ui.check(ctx, "Automático (ataca sozinho quando a recarga acaba; não ocupa botão)", s.optBoolean("auto"),
                new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        Proj.put(s, "auto", v);
                    }
                }));
        num(into, s, "mp", "Custo de MP", 10, 0, 100000, 1);
        num(into, s, "cooldown", "Recarga (s)", 3, 0, 600, 0.5);
        num(into, s, "unlockLevel", "Libera no nível", 1, 1, 999, 1);
        String k = s.optString("kind", "slash");
        boolean damages = !k.equals("heal") && !k.equals("shield");
        if (damages) num(into, s, "damageMul", k.equals("fury") ? "Multiplicador do ataque" : "Dano (× ataque)", 1.8, 0, 100, 0.1);
        if (k.equals("slash") || k.equals("dash") || k.equals("projectile") || k.equals("area") || k.equals("rain")
                || k.equals("orbit") || k.equals("chain"))
            num(into, s, "range", k.equals("area") ? "Distância à frente (px; 0 = em volta)" : k.equals("orbit")
                    ? "Raio da órbita (px)" : "Alcance (px)", 70, 0, 2000, 10);
        if (k.equals("slash") || k.equals("projectile") || k.equals("area") || k.equals("rain") || k.equals("orbit")
                || k.equals("aura") || k.equals("chain"))
            num(into, s, "radius", k.equals("chain") ? "Distância de cada salto (÷3, px)" : "Raio / altura (px)", 30, 2, 1000, 2);
        if (k.equals("dash") || k.equals("projectile") || k.equals("orbit"))
            num(into, s, "speed", k.equals("orbit") ? "Velocidade do giro (px/s)" : "Velocidade (px/s)", 400, 10, 5000, 20);
        if (k.equals("projectile") || k.equals("rain") || k.equals("orbit") || k.equals("chain"))
            num(into, s, "count", k.equals("chain") ? "Saltos" : "Quantidade", 1, 1, 30, 1);
        if (k.equals("projectile")) {
            num(into, s, "spread", "Abertura do leque (rad)", 0.3, 0, 3, 0.05);
            into.addView(Ui.check(ctx, "Atravessa inimigos", s.optBoolean("pierce"), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(s, "pierce", v);
                }
            }));
        }
        if (k.equals("slash") || k.equals("area") || k.equals("aura")) num(into, s, "hits", "Acertos ao longo do efeito", 1, 1, 30, 1);
        if (!k.equals("dash")) num(into, s, "duration", k.equals("shield") || k.equals("fury") ? "Duração (s)" : "Duração do efeito (s)",
                0.4, 0.05, 60, 0.05);
        if (k.equals("heal")) num(into, s, "heal", "Cura (fração da vida máxima)", 0.3, 0, 1, 0.05);
        if (damages) num(into, s, "knockback", "Empurrão", 160, 0, 2000, 20);
        into.addView(Ui.header(ctx, "Subir de nível (menu de escolhas)"));
        into.addView(Ui.textField(ctx, "Descrição na carta", s.optString("description"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "description", v);
            }
        }));
        into.addView(Ui.textField(ctx, "Ícone (emoji ou letra)", s.optString("icon"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "icon", v);
            }
        }));
        into.addView(Ui.textField(ctx, "Cor do efeito e da carta (#rrggbb)", s.optString("color", "#ffbf59"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "color", v);
            }
        }));
        num(into, s, "maxLevel", "Nível máximo do poder", 5, 1, 20, 1);
        num(into, s, "levelDamage", "Dano a mais por nível (fração)", 0.25, 0, 5, 0.05);
        num(into, s, "levelCooldown", "Recarga a menos por nível (fração)", 0.07, 0, 0.5, 0.01);
        num(into, s, "levelArea", "Área a mais por nível (fração)", 0.1, 0, 2, 0.05);
        num(into, s, "levelCount", "Quantidade a mais por nível", 0, 0, 10, 1);
        into.addView(Ui.header(ctx, "Visual"));
        into.addView(Proj.refChoice(ctx, project, "Animação do efeito", "anim", s.optString("fx"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(s, "fx", v);
            }
        }));
        num(into, s, "fxScale", "Tamanho do efeito", 1, 0.1, 10, 0.1);
        addDeleteButton(into, "poder");
    }
}
