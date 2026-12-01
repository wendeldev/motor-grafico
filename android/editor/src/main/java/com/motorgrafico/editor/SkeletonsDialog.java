package com.motorgrafico.editor;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.widget.LinearLayout;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * Animação 2D por ossos: o personagem é montado com peças (cada uma um quadro de uma imagem) presas em ossos que
 * giram. Em vez de desenhar cada quadro da caminhada, você gira braços e pernas — ou usa as animações automáticas.
 */
public class SkeletonsDialog extends EditDialog {
    private int previewAnim = 0, selBone = -1;

    public SkeletonsDialog(EditorActivity act) {
        super(act, "Animação por ossos");
    }

    @Override
    protected JSONArray items() {
        return Proj.list(project, "skeletons");
    }

    @Override
    protected String itemLabel(JSONObject item, int index) {
        return item.optString("name") + " (" + Proj.list(item, "bones").length() + " ossos)";
    }

    @Override
    protected String emptyHint() {
        return "Comece com \"+ Boneco pronto\": cria um personagem de peças com animações de parado, andar, pular, "
                + "atacar e dano. Depois troque as peças pelos seus desenhos (uma imagem com cada peça num quadro).";
    }

    @Override
    protected void buildListButtons(LinearLayout into) {
        into.addView(Ui.button(ctx, "+ Boneco pronto", new Runnable() {
            @Override
            public void run() {
                makeDummy();
            }
        }));
        into.addView(Ui.button(ctx, "+ Esqueleto vazio", new Runnable() {
            @Override
            public void run() {
                JSONObject s = new JSONObject();
                Proj.put(s, "id", Proj.nextId(project, "skel"));
                Proj.put(s, "name", "Esqueleto " + (items().length() + 1));
                Proj.put(s, "sheet", "");
                Proj.put(s, "bones", new JSONArray());
                Proj.put(s, "anims", new JSONArray());
                items().put(s);
                refresh();
                select(items().length() - 1);
            }
        }));
        addDuplicateButton(into, "skel");
    }

    // ------------------------------------------------------------------ boneco pronto

    private static JSONObject bone(String name, int parent, double x, double y, int frame, double px, double py, int z) {
        JSONObject b = new JSONObject();
        Proj.put(b, "name", name);
        Proj.put(b, "parent", parent);
        Proj.put(b, "x", x);
        Proj.put(b, "y", y);
        Proj.put(b, "rot", 0.0);
        Proj.put(b, "frame", frame);
        Proj.put(b, "px", px);
        Proj.put(b, "py", py);
        Proj.put(b, "z", z);
        return b;
    }

    /** Desenha a folha de peças do boneco (6 quadros de 32x32) e cria esqueleto + animações + objeto. */
    private void makeDummy() {
        int fw = 32, fh = 32;
        Bitmap bmp = Bitmap.createBitmap(fw * 6, fh, Bitmap.Config.ARGB_8888);
        Canvas cv = new Canvas(bmp);
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        Paint o = new Paint(Paint.ANTI_ALIAS_FLAG);
        o.setStyle(Paint.Style.STROKE);
        o.setStrokeWidth(1.5f);
        o.setColor(0xFF1B1B26);
        int[] colors = {0xFF3E7BD6, 0xFFF2C29B, 0xFFF2C29B, 0xFFF2C29B, 0xFF5A4636, 0xFF5A4636};
        RectF[] shapes = {new RectF(9, 4, 23, 28), new RectF(6, 4, 26, 26), new RectF(13, 2, 19, 24),
                new RectF(13, 2, 19, 24), new RectF(12, 2, 20, 28), new RectF(12, 2, 20, 28)};
        for (int i = 0; i < 6; i++) {
            RectF r = new RectF(shapes[i]);
            r.offset(i * fw, 0);
            p.setColor(colors[i]);
            if (i == 1) {
                cv.drawOval(r, p);
                cv.drawOval(r, o);
                Paint eye = new Paint(Paint.ANTI_ALIAS_FLAG);
                eye.setColor(0xFF1B1B26);
                cv.drawCircle(i * fw + 20, 14, 2, eye);
            } else {
                cv.drawRoundRect(r, 4, 4, p);
                cv.drawRoundRect(r, 4, 4, o);
            }
        }
        File dir = new File(act.projectDir(), "images");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        String fileName = "boneco_pecas_" + System.currentTimeMillis() % 100000 + ".png";
        try (FileOutputStream fo = new FileOutputStream(new File(dir, fileName))) {
            bmp.compress(Bitmap.CompressFormat.PNG, 100, fo);
        } catch (Exception e) {
            Ui.error(ctx, "Não consegui criar a imagem das peças: " + e.getMessage());
            return;
        }
        JSONObject sheet = new JSONObject();
        String sheetId = Proj.nextId(project, "sheet");
        Proj.put(sheet, "id", sheetId);
        Proj.put(sheet, "name", "Peças do boneco");
        Proj.put(sheet, "file", "images/" + fileName);
        Proj.put(sheet, "imgW", fw * 6);
        Proj.put(sheet, "imgH", fh);
        Proj.put(sheet, "frameW", fw);
        Proj.put(sheet, "frameH", fh);
        Proj.list(project, "sheets").put(sheet);

        JSONObject s = new JSONObject();
        String id = Proj.nextId(project, "skel");
        Proj.put(s, "id", id);
        Proj.put(s, "name", "Boneco");
        Proj.put(s, "sheet", sheetId);
        JSONArray bones = new JSONArray();
        bones.put(bone("tronco", -1, 0, -38, 0, 16, 16, 2));
        bones.put(bone("cabeça", 0, 0, -12, 1, 16, 24, 4));
        bones.put(bone("braço esquerdo", 0, -1, -9, 2, 16, 4, 1));
        bones.put(bone("braço direito", 0, 1, -9, 3, 16, 4, 5));
        bones.put(bone("perna esquerda", 0, -2, 10, 4, 16, 4, 0));
        bones.put(bone("perna direita", 0, 2, 10, 5, 16, 4, 3));
        Proj.put(s, "bones", bones);
        Proj.put(s, "anims", new JSONArray());
        for (String k : new String[]{"parado", "andar", "pular", "atacar", "dano"}) Proj.list(s, "anims").put(autoAnim(s, k));
        items().put(s);

        // Objeto pronto para colocar: personagem de plataforma com o esqueleto.
        JSONObject t = Presets.create(project, "platformPlayer", "Boneco (ossos)");
        Proj.put(t, "skeleton", id);
        Proj.put(t, "skelAnims", defaultMapping(s));
        Proj.put(t, "w", 16);
        Proj.put(t, "h", 46);
        refresh();
        select(items().length() - 1);
        Ui.toast(ctx, "Boneco criado! Coloque o objeto \"Boneco (ossos)\" na fase e toque em ▶ Jogar.");
    }

    // ------------------------------------------------------------------ animações automáticas

    private static boolean has(String name, String... words) {
        String n = name.toLowerCase(Locale.ROOT);
        for (String w : words) if (n.contains(w)) return true;
        return false;
    }

    private static JSONObject k(double t, double rot, double y) {
        JSONObject o = new JSONObject();
        Proj.put(o, "t", t);
        Proj.put(o, "rot", rot);
        Proj.put(o, "x", 0.0);
        Proj.put(o, "y", y);
        return o;
    }

    /** Cria uma animação pelo nome dos ossos (braço/arm, perna/leg, cabeça/head, tronco/corpo/body). */
    static JSONObject autoAnim(JSONObject skel, String kind) {
        JSONArray bones = Proj.list(skel, "bones");
        JSONObject a = new JSONObject();
        Proj.put(a, "id", "anim_" + kind);
        String[] names = {"parado", "Parado", "andar", "Andar", "pular", "Pular", "atacar", "Atacar", "dano", "Levando dano"};
        for (int i = 0; i < names.length; i += 2) if (names[i].equals(kind)) Proj.put(a, "name", names[i + 1]);
        double len = kind.equals("parado") ? 1.6 : kind.equals("andar") ? 0.7 : kind.equals("pular") ? 0.4 : kind.equals("atacar") ? 0.35 : 0.3;
        Proj.put(a, "length", len);
        Proj.put(a, "loop", kind.equals("parado") || kind.equals("andar"));
        JSONArray tracks = new JSONArray();
        int arm = 0, leg = 0;
        for (int i = 0; i < bones.length(); i++) {
            String n = bones.optJSONObject(i).optString("name");
            JSONArray keys = new JSONArray();
            boolean isArm = has(n, "braç", "brac", "arm"), isLeg = has(n, "pern", "leg", "pé"), isHead = has(n, "cabe", "head");
            boolean isBody = has(n, "tronc", "corpo", "body", "torso") || bones.optJSONObject(i).optInt("parent", -1) < 0;
            double side = 0;
            if (isArm) side = (arm++ % 2 == 0) ? 1 : -1;
            if (isLeg) side = (leg++ % 2 == 0) ? 1 : -1;
            switch (kind) {
                case "parado":
                    if (isHead) { keys.put(k(0, 0, 0)); keys.put(k(0.8, 4, 0)); }
                    else if (isBody) { keys.put(k(0, 0, 0)); keys.put(k(0.8, 0, 1.2)); }
                    else if (isArm) { keys.put(k(0, 3 * side, 0)); keys.put(k(0.8, 7 * side, 0)); }
                    break;
                case "andar":
                    if (isLeg) { keys.put(k(0, 28 * side, 0)); keys.put(k(0.35, -28 * side, 0)); }
                    else if (isArm) { keys.put(k(0, -24 * side, 0)); keys.put(k(0.35, 24 * side, 0)); }
                    else if (isBody) { keys.put(k(0, 0, 0)); keys.put(k(0.175, 0, -1.5)); keys.put(k(0.35, 0, 0)); keys.put(k(0.525, 0, -1.5)); }
                    break;
                case "pular":
                    if (isLeg) { keys.put(k(0, 0, 0)); keys.put(k(0.2, 25 * side, 0)); }
                    else if (isArm) { keys.put(k(0, 0, 0)); keys.put(k(0.2, 150 * side, 0)); }
                    break;
                case "atacar":
                    if (isArm && side > 0) { keys.put(k(0, -110, 0)); keys.put(k(0.12, -120, 0)); keys.put(k(0.3, 60, 0)); }
                    else if (isBody) { keys.put(k(0, -6, 0)); keys.put(k(0.3, 8, 0)); }
                    break;
                default:   // dano
                    if (isBody) { keys.put(k(0, 0, 0)); keys.put(k(0.1, -14, 0)); keys.put(k(0.3, 0, 0)); }
                    else if (isHead) { keys.put(k(0, 0, 0)); keys.put(k(0.1, 12, 0)); keys.put(k(0.3, 0, 0)); }
                    break;
            }
            if (keys.length() == 0) continue;
            JSONObject tr = new JSONObject();
            Proj.put(tr, "bone", i);
            Proj.put(tr, "keys", keys);
            tracks.put(tr);
        }
        Proj.put(a, "tracks", tracks);
        return a;
    }

    static JSONObject defaultMapping(JSONObject skel) {
        JSONObject m = new JSONObject();
        JSONArray anims = Proj.list(skel, "anims");
        String[][] pairs = {{"idle", "parado"}, {"walk", "andar"}, {"jump", "pular"}, {"fall", "pular"}, {"attack", "atacar"},
                {"hurt", "dano"}, {"climb", "andar"}};
        for (String[] p : pairs)
            for (int i = 0; i < anims.length(); i++)
                if (anims.optJSONObject(i).optString("id").equals("anim_" + p[1])) Proj.put(m, p[0], "anim_" + p[1]);
        return m;
    }

    // ------------------------------------------------------------------ edição

    @Override
    protected void buildDetail(final JSONObject skel, final int index, LinearLayout into) {
        final JSONObject sheet = Proj.findById(project.optJSONArray("sheets"), skel.optString("sheet"));
        final SkeletonView view = new SkeletonView(ctx);
        final Runnable redraw = new Runnable() {
            @Override
            public void run() {
                view.set(skel, sheet == null ? null : new File(act.projectDir(), sheet.optString("file")).getAbsolutePath(),
                        sheet == null ? 32 : sheet.optInt("frameW", 32), sheet == null ? 32 : sheet.optInt("frameH", 32), previewAnim, selBone);
            }
        };
        redraw.run();
        into.addView(view);
        final JSONArray anims = Proj.list(skel, "anims");
        LinearLayout ar = Ui.hbox(ctx);
        for (int i = 0; i < anims.length(); i++) {
            final int ai = i;
            android.widget.Button b = Ui.button(ctx, anims.optJSONObject(i).optString("name"), new Runnable() {
                @Override
                public void run() {
                    previewAnim = ai;
                    select(index);
                }
            });
            Ui.setActive(b, i == previewAnim);
            ar.addView(b);
        }
        android.widget.HorizontalScrollView hs = new android.widget.HorizontalScrollView(ctx);
        hs.addView(ar);
        into.addView(hs);
        into.addView(Ui.textField(ctx, "Nome", skel.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(skel, "name", v);
                refreshLabels();
            }
        }));
        into.addView(Proj.refChoice(ctx, project, "Imagem das peças", "sheet", skel.optString("sheet"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(skel, "sheet", v);
                select(index);
            }
        }));
        into.addView(Ui.hint(ctx, "Uma imagem com cada peça (cabeça, tronco, braço...) num quadro da grade (ajuste a grade em Imagens)."));

        // Usar num objeto: liga o esqueleto e as animações aos estados (parado, andar...).
        List<String> tv = new ArrayList<>(), tl = new ArrayList<>();
        JSONArray types = Proj.list(project, "objectTypes");
        for (int i = 0; i < types.length(); i++) {
            tv.add(types.optJSONObject(i).optString("id"));
            tl.add(types.optJSONObject(i).optString("name"));
        }
        into.addView(Ui.choice(ctx, "Usar no objeto", tv, tl, "", new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                JSONObject t = Proj.findById(project.optJSONArray("objectTypes"), v);
                if (t == null) return;
                Proj.put(t, "skeleton", skel.optString("id"));
                Proj.put(t, "skelAnims", defaultMapping(skel));
                Ui.toast(ctx, "\"" + t.optString("name") + "\" agora usa este esqueleto");
            }
        }));

        into.addView(Ui.header(ctx, "Animações automáticas"));
        into.addView(Ui.hint(ctx, "Pelo nome dos ossos: braço, perna, cabeça, tronco. Refaz as animações parado, andar, pular, atacar e dano."));
        into.addView(Ui.button(ctx, "✨ Gerar animações", new Runnable() {
            @Override
            public void run() {
                JSONArray fresh = new JSONArray();
                for (String k : new String[]{"parado", "andar", "pular", "atacar", "dano"}) fresh.put(autoAnim(skel, k));
                Proj.put(skel, "anims", fresh);
                previewAnim = 1;
                select(index);
            }
        }));

        into.addView(Ui.header(ctx, "Ossos"));
        final JSONArray bones = Proj.list(skel, "bones");
        for (int i = 0; i < bones.length(); i++) buildBone(skel, bones, i, index, into, redraw);
        into.addView(Ui.button(ctx, "+ Osso", new Runnable() {
            @Override
            public void run() {
                bones.put(bone("osso " + (bones.length() + 1), bones.length() > 0 ? 0 : -1, 0, bones.length() > 0 ? -10 : -30, 0, 16, 16,
                        bones.length()));
                selBone = bones.length() - 1;
                select(index);
                refreshLabels();
            }
        }));
        if (previewAnim >= 0 && previewAnim < anims.length()) buildAnimEditor(skel, anims.optJSONObject(previewAnim), bones, index, into);
        addDeleteButton(into, "esqueleto");
    }

    private void buildBone(final JSONObject skel, final JSONArray bones, final int bi, final int index, LinearLayout into,
                           final Runnable redraw) {
        final JSONObject b = bones.optJSONObject(bi);
        LinearLayout head = Ui.hbox(ctx);
        android.widget.Button sel = Ui.button(ctx, (bi + 1) + ". " + b.optString("name"), new Runnable() {
            @Override
            public void run() {
                selBone = selBone == bi ? -1 : bi;
                select(index);
            }
        });
        Ui.setActive(sel, bi == selBone);
        head.addView(sel, Ui.weight(1));
        into.addView(head);
        if (bi != selBone) return;
        into.addView(Ui.textField(ctx, "Nome", b.optString("name"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(b, "name", v);
            }
        }));
        List<String> pv = new ArrayList<>(), pl = new ArrayList<>();
        pv.add("-1");
        pl.add("(nenhum: raiz, nos pés)");
        for (int i = 0; i < bi; i++) {
            pv.add(String.valueOf(i));
            pl.add((i + 1) + ". " + bones.optJSONObject(i).optString("name"));
        }
        into.addView(Ui.choice(ctx, "Preso em", pv, pl, String.valueOf(b.optInt("parent", -1)), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(b, "parent", Integer.parseInt(v));
                redraw.run();
            }
        }));
        Object[][] f = {{"frame", "Peça (quadro da imagem)", 0.0, 999.0, 1.0}, {"x", "Posição X do pino", -500.0, 500.0, 1.0},
                {"y", "Posição Y do pino", -500.0, 500.0, 1.0}, {"rot", "Giro (graus)", -360.0, 360.0, 5.0},
                {"px", "Pino na peça: X", 0.0, 512.0, 1.0}, {"py", "Pino na peça: Y", 0.0, 512.0, 1.0},
                {"z", "Na frente de (ordem)", -50.0, 50.0, 1.0}};
        for (final Object[] o : f) {
            into.addView(Ui.stepper(ctx, (String) o[1], b.optDouble((String) o[0], 0), (Double) o[2], (Double) o[3], (Double) o[4],
                    new Ui.Callback<Double>() {
                        @Override
                        public void on(Double v) {
                            if (o[0].equals("frame") || o[0].equals("z")) Proj.put(b, (String) o[0], v.intValue());
                            else Proj.put(b, (String) o[0], v);
                            redraw.run();
                        }
                    }));
        }
        into.addView(Ui.button(ctx, "Remover osso", new Runnable() {
            @Override
            public void run() {
                // Filhos deste osso passam a ficar presos no pai dele; índices acima descem um.
                int parent = b.optInt("parent", -1);
                for (int i = 0; i < bones.length(); i++) {
                    JSONObject o = bones.optJSONObject(i);
                    int p = o.optInt("parent", -1);
                    if (p == bi) Proj.put(o, "parent", parent);
                    else if (p > bi) Proj.put(o, "parent", p - 1);
                }
                Proj.removeAt(bones, bi);
                for (int i = 0; i < Proj.list(skel, "anims").length(); i++) {
                    JSONArray tr = Proj.list(Proj.list(skel, "anims").optJSONObject(i), "tracks");
                    for (int k = tr.length() - 1; k >= 0; k--) {
                        int bb = tr.optJSONObject(k).optInt("bone");
                        if (bb == bi) Proj.removeAt(tr, k);
                        else if (bb > bi) Proj.put(tr.optJSONObject(k), "bone", bb - 1);
                    }
                }
                selBone = -1;
                select(index);
                refreshLabels();
            }
        }));
    }

    /** Quadros-chave do osso selecionado na animação mostrada. */
    private void buildAnimEditor(final JSONObject skel, final JSONObject an, JSONArray bones, final int index, LinearLayout into) {
        into.addView(Ui.header(ctx, "Animação: " + an.optString("name")));
        into.addView(Ui.stepper(ctx, "Duração (s)", an.optDouble("length", 1), 0.05, 20, 0.05, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(an, "length", v);
            }
        }));
        into.addView(Ui.check(ctx, "Repetir", an.optBoolean("loop", true), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                Proj.put(an, "loop", v);
            }
        }));
        if (selBone < 0 || selBone >= bones.length()) {
            into.addView(Ui.hint(ctx, "Toque num osso acima para editar como ele se move nesta animação."));
            return;
        }
        JSONArray tracks = Proj.list(an, "tracks");
        JSONObject track = null;
        for (int i = 0; i < tracks.length(); i++) if (tracks.optJSONObject(i).optInt("bone") == selBone) track = tracks.optJSONObject(i);
        if (track == null) {
            track = new JSONObject();
            Proj.put(track, "bone", selBone);
            Proj.put(track, "keys", new JSONArray());
            tracks.put(track);
        }
        final JSONArray keys = Proj.list(track, "keys");
        into.addView(Ui.label(ctx, "Quadros-chave de \"" + bones.optJSONObject(selBone).optString("name") + "\" (giro somado ao de descanso):"));
        for (int i = 0; i < keys.length(); i++) {
            final JSONObject kf = keys.optJSONObject(i);
            final int ki = i;
            LinearLayout row = Ui.hbox(ctx);
            row.addView(Ui.stepper(ctx, "t (s)", kf.optDouble("t"), 0, 20, 0.05, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(kf, "t", v);
                }
            }), Ui.weight(1));
            row.addView(Ui.stepper(ctx, "giro", kf.optDouble("rot"), -360, 360, 5, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(kf, "rot", v);
                }
            }), Ui.weight(1));
            into.addView(row);
            into.addView(Ui.button(ctx, "Tirar quadro-chave " + (i + 1), new Runnable() {
                @Override
                public void run() {
                    Proj.removeAt(keys, ki);
                    select(index);
                }
            }));
        }
        into.addView(Ui.button(ctx, "+ Quadro-chave", new Runnable() {
            @Override
            public void run() {
                double last = keys.length() > 0 ? keys.optJSONObject(keys.length() - 1).optDouble("t") : -0.25;
                keys.put(k(Math.min(an.optDouble("length", 1), last + 0.25), 0, 0));
                select(index);
            }
        }));
    }
}
