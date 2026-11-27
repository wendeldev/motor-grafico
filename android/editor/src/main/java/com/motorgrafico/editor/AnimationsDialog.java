package com.motorgrafico.editor;

import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.List;

/** Editor de animações: escolher a spritesheet e tocar nos quadros na ordem desejada. */
public class AnimationsDialog extends EditDialog {
    public AnimationsDialog(EditorActivity act) {
        super(act, "Animações");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "animations");
    }

    @Override
    protected String itemLabel(JSONObject a, int i) {
        return a.optString("name") + "  (" + a.optJSONArray("frames").length() + " quadros)";
    }

    @Override
    protected android.view.View itemIcon(JSONObject a) {
        return thumb(a.optString("sheet"), frames(a), (float) a.optDouble("fps", 8));
    }

    @Override
    protected String emptyHint() {
        return "Crie uma animação, escolha a spritesheet e toque nos quadros na ordem. "
                + "Depois, em Objetos, associe as animações aos estados (parado, andando, pulando, atacando…).";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Nova animação", new Runnable() {
            @Override
            public void run() {
                JSONObject a = new JSONObject();
                Proj.put(a, "id", Proj.nextId(project, "anim"));
                Proj.put(a, "name", "animação " + (items().length() + 1));
                JSONArray sheets = Proj.list(project, "sheets");
                Proj.put(a, "sheet", sheets.length() > 0 ? sheets.optJSONObject(0).optString("id") : "");
                Proj.put(a, "frames", new JSONArray());
                Proj.put(a, "fps", 8);
                Proj.put(a, "loop", true);
                items().put(a);
                select(items().length() - 1);
            }
        }));
    }

    static List<Integer> frames(JSONObject a) {
        List<Integer> l = new ArrayList<>();
        JSONArray f = a.optJSONArray("frames");
        for (int i = 0; f != null && i < f.length(); i++) l.add(f.optInt(i));
        return l;
    }

    @Override
    protected void buildDetail(final JSONObject a, int index, LinearLayout into) {
        into.addView(Ui.textField(ctx, "Nome", a.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(a, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Proj.refChoice(ctx, project, "Spritesheet", "sheet", a.optString("sheet"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(a, "sheet", v);
                Proj.put(a, "frames", new JSONArray());
                select(selected);
            }
        }));
        final JSONObject sheet = Proj.findById(Proj.list(project, "sheets"), a.optString("sheet"));
        final AnimPreviewView preview = new AnimPreviewView(ctx);
        final TextView framesText = Ui.hint(ctx, "");
        final SheetView sv = new SheetView(ctx);
        final Runnable update = new Runnable() {
            @Override
            public void run() {
                List<Integer> fr = frames(a);
                framesText.setText(fr.isEmpty() ? "Toque nos quadros abaixo, na ordem da animação." : "Quadros: " + fr);
                sv.setMarked(fr);
                if (sheet != null)
                    preview.set(act.absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"), fr,
                            (float) a.optDouble("fps", 8), a.optBoolean("loop", true));
                refreshLabels();
            }
        };
        into.addView(Ui.stepper(ctx, "Velocidade (quadros por segundo)", a.optDouble("fps", 8), 0.5, 60, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(a, "fps", v);
                update.run();
            }
        }));
        into.addView(Ui.check(ctx, "Repetir (loop)", a.optBoolean("loop", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(a, "loop", v);
                update.run();
            }
        }));
        LinearLayout row = Ui.hbox(ctx);
        row.addView(preview);
        LinearLayout side = Ui.vbox(ctx);
        side.addView(framesText);
        LinearLayout btns = Ui.hbox(ctx);
        btns.addView(Ui.button(ctx, "Remover último", new Runnable() {
            @Override
            public void run() {
                JSONArray f = a.optJSONArray("frames");
                if (f.length() > 0) Proj.removeAt(f, f.length() - 1);
                update.run();
            }
        }));
        btns.addView(Ui.button(ctx, "Limpar", new Runnable() {
            @Override
            public void run() {
                Proj.put(a, "frames", new JSONArray());
                update.run();
            }
        }));
        side.addView(btns);
        row.addView(side, Ui.weight(1));
        into.addView(row);
        if (sheet == null) {
            into.addView(Ui.hint(ctx, "Escolha uma spritesheet (importe imagens em Sprites)."));
        } else {
            sv.setSheet(act.absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"));
            sv.setOnFrameTap(new Ui.Callback<Integer>() {
                @Override
                public void on(Integer f) {
                    a.optJSONArray("frames").put(f);
                    update.run();
                }
            });
            HorizontalScrollView hs = new HorizontalScrollView(ctx);
            hs.addView(sv);
            into.addView(hs);
        }
        update.run();
        addDuplicateButton(into, "anim");
        addDeleteButton(into, "animação");
    }
}
