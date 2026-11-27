package com.motorgrafico.editor;

import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

/** Missões: iniciadas e concluídas por ações de eventos; aparecem no HUD. */
public class QuestsDialog extends EditDialog {
    public QuestsDialog(EditorActivity act) {
        super(act, "Missões");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "quests");
    }

    @Override
    protected String itemLabel(JSONObject q, int i) {
        return q.optString("name");
    }

    @Override
    protected String emptyHint() {
        return "Use as ações 'Iniciar missão' e 'Concluir missão' e a condição 'Estado da missão' nas regras.";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Nova missão", new Runnable() {
            @Override
            public void run() {
                JSONObject q = new JSONObject();
                Proj.put(q, "id", Proj.nextId(project, "q"));
                Proj.put(q, "name", "Missão " + (items().length() + 1));
                Proj.put(q, "description", "");
                items().put(q);
                select(items().length() - 1);
            }
        }));
    }

    @Override
    protected void buildDetail(final JSONObject q, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", q.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(q, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Ui.textField(ctx, "Descrição", q.optString("description"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(q, "description", v);
            }
        }));
        addDeleteButton(into, "missão");
    }
}
