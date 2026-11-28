package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.text.Normalizer;

/** Itens do inventário e equipamentos (encaixe + bônus de dano/vida). */
public class ItemsDialog extends EditDialog {
    public ItemsDialog(EditorActivity act) {
        super(act, "Itens e equipamentos");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "items");
    }

    @Override
    protected String itemLabel(JSONObject it, int i) {
        String slot = it.optString("slot");
        return it.optString("name") + (slot.isEmpty() ? "" : "  [" + slot + "]");
    }

    @Override
    protected String emptyHint() {
        return "Itens são contados no inventário (ação 'Adicionar item'). Um item com 'encaixe' (ex.: arma) pode ser "
                + "equipado pela ação 'Equipar' e dá bônus ao jogador.";
    }

    static String slug(String name) {
        String s = Normalizer.normalize(name.toLowerCase(), Normalizer.Form.NFD).replaceAll("\\p{M}", "");
        s = s.replaceAll("[^a-z0-9]+", "_").replaceAll("^_|_$", "");
        return s.isEmpty() ? "item" : s;
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Novo item", new Runnable() {
            @Override
            public void run() {
                Ui.prompt(ctx, "Nome do item", "Poção", new Ui.Callback<String>() {
                    @Override
                    public void on(String name) {
                        if (name.isEmpty()) return;
                        String id = slug(name), base = id;
                        for (int n = 2; Proj.findById(items(), id) != null; n++) id = base + "_" + n;
                        JSONObject it = new JSONObject();
                        Proj.put(it, "id", id);
                        Proj.put(it, "name", name);
                        Proj.put(it, "slot", "");
                        Proj.put(it, "damage", 0);
                        Proj.put(it, "maxHp", 0);
                        items().put(it);
                        select(items().length() - 1);
                    }
                });
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject it, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", it.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(it, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.hint(ctx, "Identificador: " + it.optString("id")));
        into.addView(Ui.header(ctx, "Ícone (aparece no HUD)"));
        into.addView(Proj.refChoice(ctx, project, "Imagem", "sheet", it.optString("sheet"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(it, "sheet", v);
                Proj.put(it, "frame", 0);
                select(selected);
            }
        }));
        JSONObject sheet = Proj.findById(Proj.list(project, "sheets"), it.optString("sheet"));
        if (sheet != null) {
            final SheetView sv = new SheetView(ctx);
            sv.setSheet(act.absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"));
            sv.setSelected(it.optInt("frame"));
            sv.setOnFrameTap(new Ui.Callback<Integer>() {
                @Override
                public void on(Integer f) {
                    Proj.put(it, "frame", f);
                    sv.setSelected(f);
                }
            });
            android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(ctx);
            hs.addView(sv);
            into.addView(hs);
        }
        into.addView(Ui.header(ctx, "Equipamento (opcional)"));
        into.addView(Ui.textField(ctx, "Encaixe (ex.: arma, armadura)", it.optString("slot"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(it, "slot", v.trim());
                refreshLabels();
            }
        }));
        into.addView(Ui.stepper(ctx, "Bônus de dano", it.optDouble("damage"), -100, 1000, 1, ObjectTypesDialog.setter(it, "damage")));
        into.addView(Ui.stepper(ctx, "Bônus de vida máxima", it.optDouble("maxHp"), -100, 1000, 1, ObjectTypesDialog.setter(it, "maxHp")));
        into.addView(Ui.hint(ctx, "Com o RPG ligado, o bônus de dano soma no ataque, e estes também contam:"));
        into.addView(Ui.stepper(ctx, "Defesa (RPG)", it.optDouble("def"), -1000, 100000, 1, ObjectTypesDialog.setter(it, "def")));
        into.addView(Ui.stepper(ctx, "MP (RPG)", it.optDouble("mp"), -1000, 100000, 5, ObjectTypesDialog.setter(it, "mp")));
        into.addView(Ui.stepper(ctx, "Crítico (RPG; 0,05 = +5%)", it.optDouble("crit"), 0, 1, 0.01, ObjectTypesDialog.setter(it, "crit")));
        into.addView(Ui.check(ctx, "Pode ser usado no inventário (botão Usar)", it.optBoolean("usable", false), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(it, "usable", v);
            }
        }));
        into.addView(Ui.stepper(ctx, "Cura ao usar (vida)", it.optDouble("heal", 0), 0, 1000, 1, ObjectTypesDialog.setter(it, "heal")));
        into.addView(Ui.check(ctx, "Gasta ao usar (consumível)", it.optBoolean("consume", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(it, "consume", v);
            }
        }));
        into.addView(Ui.hint(ctx, "Itens com encaixe (arma, armadura) podem ser equipados no inventário do menu de pausa (\u23F8). "
                + "Use o gatilho 'Quando usar item' para efeitos próprios (ex.: abrir uma porta com a chave)."));
        addDeleteButton(into, "item");
    }
}
