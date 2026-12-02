package com.motorgrafico.editor;

import android.app.Dialog;
import android.content.Context;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Base dos painéis de edição em tela cheia: lista à esquerda, detalhes à direita.
 * Trabalha numa cópia do projeto; "Concluir" envia a cópia ao núcleo (entra no desfazer),
 * "Cancelar" descarta.
 */
public abstract class EditDialog {
    protected final EditorActivity act;
    protected final Context ctx;
    protected final JSONObject project;
    private final String title;
    private Dialog dialog;
    private LinearLayout listBox;
    protected LinearLayout detail;
    protected int selected = -1;

    protected EditDialog(EditorActivity act, String title) {
        this.act = act;
        this.ctx = act;
        this.title = title;
        this.project = act.projectCopy();
    }

    /** Lista mostrada à esquerda. */
    protected abstract JSONArray items();

    protected abstract String itemLabel(JSONObject item, int index);

    /** Formulário do item selecionado. */
    protected abstract void buildDetail(JSONObject item, int index, LinearLayout into);

    /** Botões abaixo da lista (ex.: "Novo"). */
    protected abstract void buildListButtons(LinearLayout into);

    /** Miniatura opcional ao lado do item na lista. */
    protected View itemIcon(JSONObject item) {
        return null;
    }

    /** Miniatura de um quadro (ou animação) de uma spritesheet do projeto. */
    protected View thumb(String sheetId, java.util.List<Integer> frames, float fps) {
        JSONObject sheet = Proj.findById(Proj.list(project, "sheets"), sheetId);
        if (sheet == null || frames == null || frames.isEmpty()) return null;
        AnimPreviewView pv = new AnimPreviewView(ctx) {
            @Override
            protected void onMeasure(int w, int h) {
                setMeasuredDimension(Ui.dp(getContext(), 44), Ui.dp(getContext(), 44));
            }
        };
        pv.set(act.absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"), frames, fps, true);
        return pv;
    }

    /** Mensagem quando nada está selecionado. */
    protected String emptyHint() {
        return "Toque num item da lista ou crie um novo.";
    }

    public void show() {
        dialog = new Dialog(ctx, android.R.style.Theme_DeviceDefault_NoActionBar);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout root = Ui.vbox(ctx);
        root.setBackgroundColor(Ui.BG);

        LinearLayout top = Ui.hbox(ctx);
        top.setBackgroundColor(Ui.PANEL);
        int p = Ui.dp(ctx, 8);
        top.setPadding(p, p, p, p);
        TextView t = new TextView(ctx);
        t.setText(title);
        t.setTextColor(Ui.TEXT);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        top.addView(t, Ui.weight(1));
        top.addView(Ui.button(ctx, "Cancelar", new Runnable() {
            @Override
            public void run() {
                dialog.dismiss();
            }
        }));
        Button ok = Ui.button(ctx, "Concluir", new Runnable() {
            @Override
            public void run() {
                if (onFinish() && act.applyProject(project)) dialog.dismiss();
            }
        });
        Ui.setActive(ok, true);
        top.addView(ok);
        root.addView(top);

        LinearLayout body = Ui.hbox(ctx);
        body.setGravity(Gravity.TOP);
        LinearLayout left = Ui.vbox(ctx);
        left.setBackgroundColor(Ui.PANEL);
        ScrollView ls = new ScrollView(ctx);
        listBox = Ui.vbox(ctx);
        listBox.setPadding(p, p, p, p);
        ls.addView(listBox);
        left.addView(ls, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout buttons = Ui.vbox(ctx);
        buttons.setPadding(p, p, p, p);
        buildListButtons(buttons);
        left.addView(buttons);
        body.addView(left, new LinearLayout.LayoutParams(Ui.dp(ctx, 290), -1));

        ScrollView ds = new ScrollView(ctx);
        detail = Ui.vbox(ctx);
        int dp16 = Ui.dp(ctx, 16);
        detail.setPadding(dp16, p, dp16, Ui.dp(ctx, 200));
        ds.addView(detail);
        body.addView(ds, new LinearLayout.LayoutParams(0, -1, 1));
        root.addView(body, new LinearLayout.LayoutParams(-1, 0, 1));

        dialog.setContentView(root);
        dialog.show();
        if (dialog.getWindow() != null)
            dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
        refresh();
        if (items().length() > 0 && selected < 0) select(0);
    }

    /** Validação/ajustes finais antes de aplicar. Retorne false para não fechar. */
    protected boolean onFinish() {
        return true;
    }

    protected void refresh() {
        listBox.removeAllViews();
        JSONArray a = items();
        for (int i = 0; i < a.length(); i++) {
            final int idx = i;
            Button b = Ui.button(ctx, itemLabel(a.optJSONObject(i), i), new Runnable() {
                @Override
                public void run() {
                    select(idx);
                }
            });
            b.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
            Ui.setActive(b, i == selected);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.bottomMargin = Ui.dp(ctx, 4);
            View icon = itemIcon(a.optJSONObject(i));
            if (icon == null) {
                listBox.addView(b, lp);
            } else {
                LinearLayout row = Ui.hbox(ctx);
                row.addView(icon);
                row.addView(b, Ui.weight(1));
                listBox.addView(row, lp);
            }
        }
        detail.removeAllViews();
        if (selected >= 0 && selected < a.length()) {
            buildDetail(a.optJSONObject(selected), selected, detail);
        } else {
            detail.addView(Ui.hint(ctx, emptyHint()));
        }
    }

    protected void select(int i) {
        selected = i;
        refresh();
    }

    /** Atualiza só os rótulos da lista (ex.: depois de renomear), sem recriar o formulário. */
    protected void refreshLabels() {
        JSONArray a = items();
        for (int i = 0; i < listBox.getChildCount() && i < a.length(); i++) {
            View v = listBox.getChildAt(i);
            if (v instanceof LinearLayout && ((LinearLayout) v).getChildCount() == 2) v = ((LinearLayout) v).getChildAt(1);
            if (v instanceof Button) ((Button) v).setText(itemLabel(a.optJSONObject(i), i));
        }
    }

    /** Botão "Duplicar": copia o item com novo id e o coloca logo abaixo. */
    protected void addDuplicateButton(LinearLayout into, final String idPrefix) {
        into.addView(Ui.button(ctx, "Duplicar", new Runnable() {
            @Override
            public void run() {
                JSONObject copy = Proj.copy(items().optJSONObject(selected));
                Proj.put(copy, "id", Proj.nextId(project, idPrefix));
                Proj.put(copy, "name", copy.optString("name") + " (cópia)");
                Proj.insertAt(items(), selected + 1, copy);
                select(selected + 1);
            }
        }));
    }

    protected void addDeleteButton(LinearLayout into, final String what) {
        into.addView(Ui.divider(ctx));
        Button del = Ui.button(ctx, "Excluir " + what, new Runnable() {
            @Override
            public void run() {
                Ui.confirm(ctx, "Excluir", "Excluir " + what + "?", new Runnable() {
                    @Override
                    public void run() {
                        Proj.removeAt(items(), selected);
                        selected = Math.min(selected, items().length() - 1);
                        refresh();
                    }
                });
            }
        });
        del.setTextColor(0xFFFF6B6B);
        into.addView(del);
    }
}
