package com.motorgrafico.editor;

import android.app.Dialog;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.media.MediaPlayer;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.Button;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Iterator;

/**
 * Biblioteca grátis: personagens, inimigos, itens, blocos, fundos, sons e músicas prontos (arte e sons originais,
 * livres para qualquer uso). Um toque em "Adicionar" copia para o jogo e já cria o objeto com animações e
 * comportamento — o herói anda e pula, a moeda soma no inventário, o tileset já pinta com bordas automáticas.
 */
public class LibraryDialog {
    private static final String BASE = "biblioteca/";
    private static final String[][] CATS = {{"personagens", "🧍 Personagens"}, {"inimigos", "👾 Inimigos"}, {"itens", "🪙 Itens"}, {"cenario", "🌳 Cenário"},
            {"blocos", "🧱 Blocos"}, {"fundos", "🌄 Fundos"}, {"sons", "🔊 Efeitos sonoros"}, {"musicas", "🎵 Músicas"}};

    private final EditorActivity act;
    private JSONArray all = new JSONArray();
    private LinearLayout grid;
    private String cat = "personagens";
    private MediaPlayer player;
    private Dialog dialog;

    public LibraryDialog(EditorActivity act) {
        this.act = act;
        try (InputStream in = act.getAssets().open(BASE + "indice.json")) {
            java.io.ByteArrayOutputStream bo = new java.io.ByteArrayOutputStream();
            ProjectFiles.copy(in, bo);
            all = new JSONObject(bo.toString("UTF-8")).optJSONArray("itens");
        } catch (Exception e) {
            all = new JSONArray();
        }
    }

    public void show() {
        dialog = new Dialog(act, android.R.style.Theme_DeviceDefault_NoActionBar);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        LinearLayout root = Ui.vbox(act);
        root.setBackgroundColor(Ui.BG);
        LinearLayout top = Ui.hbox(act);
        top.setBackgroundColor(Ui.PANEL);
        int p = Ui.dp(act, 8);
        top.setPadding(p, p, p, p);
        TextView t = new TextView(act);
        t.setText("📚 Biblioteca grátis");
        t.setTextColor(Ui.TEXT);
        t.setTypeface(Typeface.DEFAULT_BOLD);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        top.addView(t, Ui.weight(1));
        top.addView(Ui.button(act, "Fechar", new Runnable() {
            @Override
            public void run() {
                dialog.dismiss();
            }
        }));
        root.addView(top);
        final LinearLayout tabs = Ui.hbox(act);
        HorizontalScrollView hs = new HorizontalScrollView(act);
        hs.addView(tabs);
        root.addView(hs);
        root.addView(Ui.hint(act, "Arte e sons originais, livres para usar em qualquer jogo (até nos que você vender)."));
        ScrollView sv = new ScrollView(act);
        grid = Ui.vbox(act);
        grid.setPadding(p, p, p, Ui.dp(act, 60));
        sv.addView(grid);
        root.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1));
        final Runnable[] buildTabs = new Runnable[1];
        buildTabs[0] = new Runnable() {
            @Override
            public void run() {
                tabs.removeAllViews();
                for (final String[] c : CATS) {
                    Button b = Ui.button(act, c[1], new Runnable() {
                        @Override
                        public void run() {
                            cat = c[0];
                            buildTabs[0].run();
                            fill();
                        }
                    });
                    Ui.setActive(b, c[0].equals(cat));
                    tabs.addView(b);
                }
            }
        };
        buildTabs[0].run();
        fill();
        dialog.setContentView(root);
        dialog.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(android.content.DialogInterface d) {
                stopSound();
            }
        });
        dialog.show();
        if (dialog.getWindow() != null) dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }

    private void fill() {
        grid.removeAllViews();
        LinearLayout row = null;
        int n = 0;
        final int perRow = 3;
        for (int i = 0; i < all.length(); i++) {
            final JSONObject it = all.optJSONObject(i);
            if (!cat.equals(it.optString("cat"))) continue;
            if (n % perRow == 0) {
                row = Ui.hbox(act);
                row.setGravity(Gravity.TOP);
                grid.addView(row);
            }
            n++;
            row.addView(card(it), cardParams());
        }
        if (row != null) for (int k = n % perRow; k > 0 && k < perRow; k++) row.addView(new View(act), cardParams());
    }

    private LinearLayout.LayoutParams cardParams() {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, -2, 1);
        int m = Ui.dp(act, 4);
        lp.setMargins(m, m, m, m);
        return lp;
    }

    private View card(final JSONObject it) {
        LinearLayout c = Ui.vbox(act);
        c.setBackground(Ui.rounded(act, 0xFF353841, 12));
        int p = Ui.dp(act, 8);
        c.setPadding(p, p, p, p);
        c.setGravity(Gravity.CENTER_HORIZONTAL);
        boolean sound = it.optBoolean("som");
        if (!sound) {
            ImageView iv = new ImageView(act);
            Bitmap thumb = thumb(it);
            if (thumb != null) {
                BitmapDrawable d = new BitmapDrawable(act.getResources(), thumb);
                d.setFilterBitmap(false);
                iv.setImageDrawable(d);
            }
            iv.setScaleType(ImageView.ScaleType.FIT_CENTER);
            iv.setBackgroundColor(0xFF6EC6FF);
            c.addView(iv, new LinearLayout.LayoutParams(-1, Ui.dp(act, 96)));
        } else {
            c.addView(Ui.button(act, "▶ Ouvir", new Runnable() {
                @Override
                public void run() {
                    play(it.optString("arquivo"));
                }
            }), new LinearLayout.LayoutParams(-1, -2));
        }
        TextView name = Ui.label(act, it.optString("nome"));
        name.setGravity(Gravity.CENTER);
        name.setTypeface(Typeface.DEFAULT_BOLD);
        c.addView(name, new LinearLayout.LayoutParams(-1, -2));
        Button add = Ui.button(act, "＋ Adicionar", new Runnable() {
            @Override
            public void run() {
                add(it);
            }
        });
        Ui.setActive(add, true);
        c.addView(add, new LinearLayout.LayoutParams(-1, -2));
        return c;
    }

    private Bitmap thumb(JSONObject it) {
        try (InputStream in = act.getAssets().open(BASE + it.optString("arquivo"))) {
            Bitmap all = BitmapFactory.decodeStream(in);
            if (all == null) return null;
            if (it.optBoolean("fundo")) return all;
            int fw = it.optInt("frameW", 32), fh = it.optInt("frameH", 32);
            // Blocos: mostra a folha toda; os outros, o primeiro quadro.
            if (it.optBoolean("tileset")) return all;
            return Bitmap.createBitmap(all, 0, 0, Math.min(fw, all.getWidth()), Math.min(fh, all.getHeight()));
        } catch (Exception e) {
            return null;
        }
    }

    private void play(String rel) {
        stopSound();
        try {
            // .wav vai comprimido dentro do APK (openFd não abre): toca a partir de uma cópia temporária.
            File tmp = new File(act.getCacheDir(), "biblioteca_ouvir" + rel.substring(rel.lastIndexOf('.')));
            try (InputStream in = act.getAssets().open(BASE + rel); OutputStream os = new FileOutputStream(tmp)) {
                ProjectFiles.copy(in, os);
            }
            player = new MediaPlayer();
            player.setDataSource(tmp.getAbsolutePath());
            player.prepare();
            player.start();
        } catch (Exception e) {
            Ui.toast(act, "Não consegui tocar este som");
        }
    }

    private void stopSound() {
        if (player != null) {
            try {
                player.stop();
            } catch (Exception ignored) {
            }
            player.release();
            player = null;
        }
    }

    /** Copia o arquivo da biblioteca para o projeto (images/ ou sounds/) e devolve o caminho relativo. */
    private String copy(String rel, String subdir) {
        String name = rel.substring(rel.lastIndexOf('/') + 1);
        File folder = new File(act.projectDir(), subdir);
        //noinspection ResultOfMethodCallIgnored
        folder.mkdirs();
        File out = new File(folder, name);
        if (out.exists()) return subdir + "/" + name;   // já foi adicionado antes: reaproveita o arquivo
        try (InputStream in = act.getAssets().open(BASE + rel); OutputStream os = new FileOutputStream(out)) {
            ProjectFiles.copy(in, os);
        } catch (Exception e) {
            Ui.error(act, "Falha ao copiar: " + e.getMessage());
            return null;
        }
        return subdir + "/" + name;
    }

    private void add(JSONObject it) {
        JSONObject p = act.projectCopy();
        String nome = it.optString("nome");
        if (it.optBoolean("som")) {
            String file = copy(it.optString("arquivo"), "sounds");
            if (file == null) return;
            final JSONObject snd = new JSONObject();
            final String sid = Proj.nextId(p, "snd");
            Proj.put(snd, "id", sid);
            Proj.put(snd, "name", nome);
            Proj.put(snd, "file", file);
            Proj.list(p, "sounds").put(snd);
            if (it.optBoolean("musica")) {
                JSONObject sc = Proj.findById(p.optJSONArray("scenes"), act.currentSceneId());
                if (sc != null) Proj.put(sc, "music", sid);
                if (act.applyProject(p)) Ui.toast(act, "\"" + nome + "\" é a música desta fase agora");
                return;
            }
            if (act.applyProject(p)) Ui.toast(act, "Som \"" + nome + "\" adicionado (use na ação \"Tocar som\")");
            return;
        }
        String file = copy(it.optString("arquivo"), "images");
        if (file == null) return;
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(new File(act.projectDir(), file).getAbsolutePath(), o);
        JSONObject sheet = new JSONObject();
        String sheetId = Proj.nextId(p, "sheet");
        Proj.put(sheet, "id", sheetId);
        Proj.put(sheet, "name", nome);
        Proj.put(sheet, "file", file);
        Proj.put(sheet, "imgW", o.outWidth);
        Proj.put(sheet, "imgH", o.outHeight);
        Proj.put(sheet, "frameW", it.optInt("frameW", 32));
        Proj.put(sheet, "frameH", it.optInt("frameH", 32));
        if (it.optBoolean("tileset")) {
            Proj.put(sheet, "tileCollision", it.optJSONObject("colisao") == null ? new JSONObject() : it.optJSONObject("colisao"));
            JSONObject terr = it.optJSONObject("terreno");
            if (terr != null) {
                JSONObject t = Proj.copy(terr);
                Proj.put(t, "id", "terreno_" + sheetId);
                JSONArray at = new JSONArray();
                at.put(t);
                Proj.put(sheet, "autotiles", at);
            }
        }
        Proj.list(p, "sheets").put(sheet);
        String msg;
        if (it.optBoolean("tileset")) {
            // Já vira o tileset da camada de chão da fase atual, se ela não tiver um.
            JSONObject sc = Proj.findById(p.optJSONArray("scenes"), act.currentSceneId());
            JSONArray ls = sc == null ? null : sc.optJSONArray("layers");
            for (int i = 0; ls != null && i < ls.length(); i++) {
                JSONObject l = ls.optJSONObject(i);
                if ("tiles".equals(l.optString("kind")) && l.optString("tileset").isEmpty()) {
                    Proj.put(l, "tileset", sheetId);
                    break;
                }
            }
            msg = "Blocos \"" + nome + "\" adicionados: escolha 🖌 Pintar e toque num bloco da paleta.";
        } else if (it.optBoolean("fundo")) {
            JSONObject sc = Proj.findById(p.optJSONArray("scenes"), act.currentSceneId());
            JSONArray ls = sc == null ? null : sc.optJSONArray("layers");
            boolean set = false;
            for (int i = 0; ls != null && i < ls.length() && !set; i++) {
                JSONObject l = ls.optJSONObject(i);
                if ("image".equals(l.optString("kind"))) {
                    Proj.put(l, "sheet", sheetId);
                    // Cobre a altura da tela do jogo e anda devagar (paralaxe), como o fundo do exemplo.
                    double viewH = sc.optDouble("viewHeight", sc.optInt("tileSize", 32) * 9.0);
                    Proj.put(l, "scale", viewH / Math.max(1, it.optInt("frameH", 216)));
                    Proj.put(l, "parallaxX", 0.3);
                    Proj.put(l, "parallaxY", 0.0);
                    set = true;
                }
            }
            msg = set ? "\"" + nome + "\" é o fundo desta fase agora." : "Fundo adicionado: escolha em Fases e camadas (camada de imagem).";
        } else {
            msg = addObject(p, it, sheetId, nome);
        }
        if (act.applyProject(p)) Ui.toast(act, msg);
    }

    /** Personagem, inimigo ou item: animações + objeto pronto (e, para itens, a regra de pegar). */
    private String addObject(JSONObject p, JSONObject it, String sheetId, String nome) {
        String preset = it.optString("preset", "decoration");
        JSONObject type = Presets.create(p, preset, nome);
        Proj.put(type, "sheet", sheetId);
        Proj.put(type, "frame", 0);
        if (it.has("w")) Proj.put(type, "w", it.optInt("w"));
        if (it.has("h")) Proj.put(type, "h", it.optInt("h"));
        JSONObject anims = it.optJSONObject("anims");
        JSONObject map = new JSONObject();
        for (Iterator<String> k = anims == null ? null : anims.keys(); k != null && k.hasNext(); ) {
            String state = k.next();
            JSONObject a = anims.optJSONObject(state);
            JSONObject an = new JSONObject();
            String aid = Proj.nextId(p, "anim");
            Proj.put(an, "id", aid);
            Proj.put(an, "name", nome + " " + state);
            Proj.put(an, "sheet", sheetId);
            Proj.put(an, "frames", a.optJSONArray("frames"));
            Proj.put(an, "fps", a.optDouble("fps", 8));
            Proj.put(an, "loop", a.optBoolean("loop", true));
            Proj.list(p, "animations").put(an);
            Proj.put(map, state, aid);
        }
        Proj.put(type, "anims", map);
        // Inimigo que voa: sem gravidade.
        if (it.optBoolean("voa")) {
            JSONArray bs = Proj.list(type, "behaviors");
            for (int i = 0; i < bs.length(); i++)
                if ("enemyAI".equals(bs.optJSONObject(i).optString("type"))) Proj.put(bs.optJSONObject(i), "gravity", 0);
        }
        // Item que se pega: regra "QUANDO o herói tocar → +1 no inventário e some".
        String coleta = it.optString("coleta");
        if (!coleta.isEmpty()) {
            String hero = null;
            JSONArray types = Proj.list(p, "objectTypes");
            for (int i = 0; i < types.length() && hero == null; i++) {
                JSONArray bs = types.optJSONObject(i).optJSONArray("behaviors");
                for (int k = 0; bs != null && k < bs.length(); k++) {
                    String b = bs.optJSONObject(k).optString("type");
                    if (b.equals("platformer") || b.equals("topdown")) hero = types.optJSONObject(i).optString("id");
                }
            }
            if (hero != null) {
                JSONObject r = new JSONObject();
                Proj.put(r, "id", Proj.nextId(p, "ev"));
                Proj.put(r, "name", "Pegar " + nome.toLowerCase(java.util.Locale.ROOT));
                Proj.put(r, "enabled", true);
                Proj.put(r, "scene", "");
                JSONObject tr = Proj.newBlock("triggers", "collision");
                Proj.put(tr, "a", hero);
                Proj.put(tr, "b", type.optString("id"));
                Proj.put(r, "trigger", tr);
                Proj.put(r, "conditions", new JSONArray());
                JSONArray acts = new JSONArray();
                JSONObject addIt = Proj.newBlock("actions", "addItem");
                Proj.put(addIt, "item", coleta);
                Proj.put(addIt, "amount", 1);
                acts.put(addIt);
                JSONObject del = Proj.newBlock("actions", "destroy");
                Proj.put(del, "target", "other");
                acts.put(del);
                Proj.put(r, "actions", acts);
                Proj.list(p, "events").put(r);
                return "\"" + nome + "\" adicionado, com a regra de pegar. Coloque com ➕ Colocar.";
            }
        }
        return "\"" + nome + "\" adicionado com animações. Coloque com ➕ Colocar.";
    }
}
