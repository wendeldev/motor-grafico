package com.motorgrafico.editor;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.widget.LinearLayout;
import android.widget.ScrollView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/**
 * Configurações do RPG (project.rpg): ligar, classes (atributos do nível 1 e ganho por nível), curva de EXP,
 * fórmula de dano e força dos inimigos por nível. Inimigos ganham atributos com o comportamento "Atributos de RPG".
 */
public class RpgDialog {
    public static void show(final EditorActivity act) {
        final JSONObject project = act.projectCopy();
        final JSONObject r = Proj.obj(project, "rpg");
        final LinearLayout box = Ui.vbox(act);
        int p = Ui.dp(act, 14);
        box.setPadding(p, p, p, p);
        final Runnable[] rebuild = new Runnable[1];
        rebuild[0] = new Runnable() {
            @Override
            public void run() {
                box.removeAllViews();
                box.addView(Ui.check(act, "Ligar o RPG (nível, EXP, atributos, MP e fórmula de dano)", r.optBoolean("enabled"),
                        new Ui.Callback<Boolean>() {
                            @Override
                            public void on(Boolean v) {
                                Proj.put(r, "enabled", v);
                            }
                        }));
                box.addView(Ui.hint(act, "Com o RPG ligado: o jogador tem nível, EXP e MP; golpes usam ataque contra defesa "
                        + "(a² ÷ (a + defesa × peso)), com crítico; inimigos com \"Atributos de RPG\" ficam mais fortes conforme "
                        + "o \"Nível dos monstros\" da fase e dão EXP e ouro sozinhos."));
                box.addView(Ui.header(act, "Classes"));
                final JSONArray cls = Proj.list(r, "classes");
                List<String> ids = new ArrayList<>(), names = new ArrayList<>();
                for (int i = 0; i < cls.length(); i++) {
                    ids.add(cls.optJSONObject(i).optString("id"));
                    names.add(cls.optJSONObject(i).optString("name"));
                }
                if (!ids.isEmpty()) box.addView(Ui.choice(act, "Classe inicial", ids, names, r.optString("startClass", ids.get(0)),
                        new Ui.Callback<String>() {
                            @Override
                            public void on(String v) {
                                Proj.put(r, "startClass", v);
                            }
                        }));
                for (int i = 0; i < cls.length(); i++) {
                    final int ci = i;
                    final JSONObject c = cls.optJSONObject(i);
                    LinearLayout cb = Ui.vbox(act);
                    cb.setBackgroundColor(Ui.PANEL);
                    int q = Ui.dp(act, 8);
                    cb.setPadding(q, q, q, q);
                    LinearLayout h = Ui.hbox(act);
                    h.addView(Ui.textField(act, "Nome", c.optString("name"), new Ui.Callback<String>() {
                        @Override
                        public void on(String v) {
                            Proj.put(c, "name", v);
                        }
                    }), Ui.weight(1));
                    if (cls.length() > 1) h.addView(Ui.button(act, "✕", new Runnable() {
                        @Override
                        public void run() {
                            Proj.removeAt(cls, ci);
                            rebuild[0].run();
                        }
                    }));
                    cb.addView(h);
                    cb.addView(Ui.hint(act, "id: " + c.optString("id") + " (ação \"Trocar classe\")"));
                    String[][] f = {{"hp", "Vida", "10"}, {"hpLv", "Vida por nível", "1"}, {"mp", "MP", "5"}, {"mpLv", "MP por nível", "1"},
                            {"atk", "Ataque", "1"}, {"atkLv", "Ataque por nível", "0.1"}, {"def", "Defesa", "1"},
                            {"defLv", "Defesa por nível", "0.1"}, {"crit", "Crítico (0,05 = 5%)", "0.01"}};
                    for (String[] k : f)
                        cb.addView(Ui.stepper(act, k[1], c.optDouble(k[0]), 0, 100000, Double.parseDouble(k[2]),
                                ObjectTypesDialog.setter(c, k[0])));
                    // Poderes nos botões Poder 1..4 desta classe.
                    JSONArray sk = Proj.list(project, "skills");
                    final List<String> sIds = new ArrayList<>(), sNames = new ArrayList<>();
                    sIds.add(""); sNames.add("(nenhum)");
                    for (int k = 0; k < sk.length(); k++) {
                        sIds.add(sk.optJSONObject(k).optString("id"));
                        sNames.add(sk.optJSONObject(k).optString("name"));
                    }
                    final JSONArray slots = Proj.list(c, "slots");
                    for (int sl = 0; sl < 4; sl++) {
                        final int si = sl;
                        cb.addView(Ui.choice(act, "Poder " + (sl + 1), sIds, sNames, slots.optString(sl, ""), new Ui.Callback<String>() {
                            @Override
                            public void on(String v) {
                                while (slots.length() <= si) slots.put("");
                                Proj.put(slots, si, v);
                            }
                        }));
                    }
                    LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
                    lp.topMargin = Ui.dp(act, 6);
                    box.addView(cb, lp);
                }
                box.addView(Ui.button(act, "+ Classe", new Runnable() {
                    @Override
                    public void run() {
                        JSONObject c = new JSONObject();
                        Proj.put(c, "id", "classe" + (cls.length() + 1));
                        Proj.put(c, "name", "Classe " + (cls.length() + 1));
                        String[][] d = {{"hp", "100"}, {"mp", "40"}, {"atk", "10"}, {"def", "3"}, {"crit", "0.05"}, {"hpLv", "11"},
                                {"mpLv", "4"}, {"atkLv", "1.5"}, {"defLv", "0.5"}};
                        for (String[] k : d) Proj.put(c, k[0], Double.parseDouble(k[1]));
                        cls.put(c);
                        rebuild[0].run();
                    }
                }));
                box.addView(Ui.header(act, "Nível e EXP"));
                box.addView(Ui.hint(act, "EXP para o próximo nível = base × nível ^ expoente."));
                box.addView(Ui.stepper(act, "Base", r.optDouble("expBase", 34), 1, 100000, 1, ObjectTypesDialog.setter(r, "expBase")));
                box.addView(Ui.stepper(act, "Expoente", r.optDouble("expPow", 1.27), 0.5, 4, 0.01, ObjectTypesDialog.setter(r, "expPow")));
                box.addView(Ui.stepper(act, "Nível máximo", r.optDouble("maxLevel", 99), 1, 999, 1, ObjectTypesDialog.setter(r, "maxLevel")));
                box.addView(Ui.stepper(act, "MP recuperado por segundo (fração)", r.optDouble("mpRegen", 0.02), 0, 1, 0.005,
                        ObjectTypesDialog.setter(r, "mpRegen")));
                box.addView(Ui.header(act, "Dano"));
                box.addView(Ui.stepper(act, "Peso da defesa", r.optDouble("defWeight", 0.9), 0, 10, 0.05, ObjectTypesDialog.setter(r, "defWeight")));
                box.addView(Ui.stepper(act, "Multiplicador do crítico", r.optDouble("critMul", 2), 1, 10, 0.1, ObjectTypesDialog.setter(r, "critMul")));
                box.addView(Ui.header(act, "Inimigos por nível"));
                box.addView(Ui.hint(act, "Força = 1 + (nível − 1) × ganho. Vida = base × força ^ expoente (idem ataque, EXP e ouro)."));
                String[][] e = {{"enemyPerLevel", "Ganho por nível", "0.005"}, {"enemyHpPow", "Expoente da vida", "0.01"},
                        {"enemyAtkPow", "Expoente do ataque", "0.01"}, {"enemyExpPow", "Expoente da EXP", "0.01"},
                        {"enemyGoldPow", "Expoente do ouro", "0.01"}};
                for (String[] k : e)
                    box.addView(Ui.stepper(act, k[1], r.optDouble(k[0]), 0, 10, Double.parseDouble(k[2]), ObjectTypesDialog.setter(r, k[0])));
                box.addView(Proj.refChoice(act, project, "Item do ouro", "item", r.optString("goldItem", "ouro"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(r, "goldItem", v);
                    }
                }));
            }
        };
        rebuild[0].run();
        ScrollView sv = new ScrollView(act);
        sv.addView(box);
        new AlertDialog.Builder(act)
                .setTitle("Configurações do RPG")
                .setView(sv)
                .setPositiveButton("Concluir", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int w) {
                        act.applyProject(project);
                    }
                })
                .setNegativeButton("Cancelar", null)
                .show();
    }
}
