package com.motorgrafico.editor;

import android.app.ActivityManager;
import android.app.AlertDialog;
import android.app.Dialog;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.util.TypedValue;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.NativeBridge;
import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * ✨ Estúdio de Criação: personagens, criaturas, monstros, NPCs, animais, armas, armaduras e cenário em 3D e 2D.
 *
 * Tudo com os dedos: escreva o pedido, escolha 3D/2D e o estilo, toque em Gerar, gire a prévia arrastando, veja as
 * animações, mude cores/roupas/armas/proporções (a prévia atualiza sozinha), peça uma nova versão, ponha no jogo ou
 * exporte. O núcleo (C++) faz o trabalho de verdade: ficha, malha, esqueleto, animações, spritesheet e importação.
 *
 * Economia: o gerador local é grátis, roda sem internet e sem conta (procedural, sem rede neural). A nuvem
 * (ex.: Tripo AI) é opcional, usa a chave do próprio usuário, mostra o custo antes e pede confirmação (StudioCloud).
 */
public class StudioDialog {
    private static final String[][] ANIMS = {{"Idle", "Parado"}, {"Walk", "Andar"}, {"Run", "Correr"}, {"Jump", "Pular"},
            {"Attack", "Atacar"}, {"Defend", "Defender"}, {"Hit", "Dano"}, {"Die", "Morrer"}, {"Special", "Especial"}, {"Climb", "Subir"}};
    private static final String[][] STYLES = {{"lowpoly", "Low poly"}, {"cartoon", "Cartoon"}, {"realista", "Realista"}, {"pixel", "Pixel art"}};
    private static final String[][] ROLES = {{"jogador", "🦸 Herói (jogador)"}, {"inimigo", "👾 Inimigo"}, {"npc", "🧑 NPC"},
            {"item", "🪙 Item"}, {"cenario", "🌳 Cenário"}};

    private final EditorActivity act;
    private final File work;
    private final ExecutorService exec = Executors.newSingleThreadExecutor();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private Dialog dialog;
    private JSONObject catalog = new JSONObject(), profile = new JSONObject();
    private JSONObject spec;            // ficha atual (null quando o modelo veio de arquivo/auto-rig/nuvem)
    private String modelPath;           // .glb atual (prévia)
    private String sourceName = "Modelo";
    private String mode = "3d", style = "";
    private JSONArray refColors = new JSONArray();
    private float yaw = 30;
    private boolean busy, rerenderPending;
    private int serial;

    private EditText prompt;
    private ImageView preview;
    private TextView report, status;
    private LinearLayout editBox, animRow, actionsRow;
    private final List<Button> modeButtons = new ArrayList<>(), styleButtons = new ArrayList<>();
    private Runnable animTick;
    private final Runnable regen = new Runnable() {
        @Override
        public void run() {
            generate(false);
        }
    };

    public StudioDialog(EditorActivity act) {
        this.act = act;
        this.work = new File(act.getCacheDir(), "estudio");
        //noinspection ResultOfMethodCallIgnored
        work.mkdirs();
        try {
            catalog = new JSONObject(NativeBridge.studio("{\"acao\":\"catalogo\"}"));
            ActivityManager am = (ActivityManager) act.getSystemService(Context.ACTIVITY_SERVICE);
            ActivityManager.MemoryInfo mi = new ActivityManager.MemoryInfo();
            am.getMemoryInfo(mi);
            profile = new JSONObject(NativeBridge.studio("{\"acao\":\"perfil\",\"memoriaMB\":" + (mi.totalMem / (1024 * 1024)) + "}"));
        } catch (Exception ignored) {
        }
    }

    private JSONObject call(JSONObject q) {
        try {
            Proj.put(q, "pasta", work.getAbsolutePath());
            return new JSONObject(NativeBridge.studio(q.toString()));
        } catch (Exception e) {
            JSONObject r = new JSONObject();
            Proj.put(r, "erro", String.valueOf(e.getMessage()));
            return r;
        }
    }

    private static JSONObject obj(Object... kv) {
        JSONObject o = new JSONObject();
        for (int i = 0; i + 1 < kv.length; i += 2) Proj.put(o, (String) kv[i], kv[i + 1]);
        return o;
    }

    // ------------------------------------------------------------------ tela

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
        t.setText("✨ Estúdio de Criação");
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

        ScrollView sv = new ScrollView(act);
        LinearLayout body = Ui.vbox(act);
        body.setPadding(p * 2, p, p * 2, p * 4);
        sv.addView(body);
        root.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1));

        body.addView(Ui.hint(act, "💡 Gerador local: grátis, sem internet e sem conta (monta o modelo por regras, sem rede "
                + "neural). " + profile.optString("texto")));

        prompt = new EditText(act);
        prompt.setHint("Descreva: \"cavaleiro de armadura dourada com espada\", \"lobo cinza gigante\", \"baú de tesouro\"…");
        prompt.setTextColor(Ui.TEXT);
        prompt.setHintTextColor(Ui.MUTED);
        prompt.setMinLines(2);
        prompt.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES);
        body.addView(prompt);

        LinearLayout modes = Ui.hbox(act);
        for (final String m : new String[]{"3d", "2d"}) {
            Button b = Ui.button(act, m.equals("3d") ? "🧊 3D (modelo)" : "🖼 2D (spritesheet)", new Runnable() {
                @Override
                public void run() {
                    mode = m;
                    if (spec != null) Proj.put(spec, "modo", m);
                    refreshChips();
                }
            });
            b.setTag(m);
            modeButtons.add(b);
            modes.addView(b, Ui.weight(1));
        }
        body.addView(modes);
        HorizontalScrollView hs = new HorizontalScrollView(act);
        LinearLayout styles = Ui.hbox(act);
        for (final String[] s : STYLES) {
            Button b = Ui.button(act, s[1], new Runnable() {
                @Override
                public void run() {
                    style = style.equals(s[0]) ? "" : s[0];
                    refreshChips();
                    if (spec != null && !style.isEmpty()) {
                        Proj.put(spec, "estilo", style);
                        scheduleRegen();
                    }
                }
            });
            b.setTag(s[0]);
            styleButtons.add(b);
            styles.addView(b);
        }
        hs.addView(styles);
        body.addView(hs);
        refreshChips();

        LinearLayout gen = Ui.hbox(act);
        Button g = Ui.button(act, "✨ Gerar", new Runnable() {
            @Override
            public void run() {
                planAndGenerate();
            }
        });
        Ui.setActive(g, true);
        gen.addView(g, Ui.weight(1));
        gen.addView(Ui.button(act, "📷 Referência", new Runnable() {
            @Override
            public void run() {
                pickReference();
            }
        }), Ui.weight(1));
        body.addView(gen);

        status = Ui.hint(act, "");
        body.addView(status);
        preview = new ImageView(act);
        preview.setBackgroundColor(0xFF2E3440);
        preview.setScaleType(ImageView.ScaleType.FIT_CENTER);
        preview.setAdjustViewBounds(false);
        preview.setOnTouchListener(new View.OnTouchListener() {
            float lastX;

            @Override
            public boolean onTouch(View v, MotionEvent e) {
                if (modelPath == null) return false;
                if (e.getAction() == MotionEvent.ACTION_DOWN) {
                    stopAnim();
                    lastX = e.getX();
                    v.getParent().requestDisallowInterceptTouchEvent(true);
                } else if (e.getAction() == MotionEvent.ACTION_MOVE) {
                    yaw -= (e.getX() - lastX) * 0.6f;
                    lastX = e.getX();
                    renderPreview();
                }
                return true;
            }
        });
        body.addView(preview, new LinearLayout.LayoutParams(-1, Ui.dp(act, 300)));
        body.addView(Ui.hint(act, "👆 Arraste a imagem para girar. Toque numa animação para ver o movimento."));
        HorizontalScrollView ah = new HorizontalScrollView(act);
        animRow = Ui.hbox(act);
        ah.addView(animRow);
        body.addView(ah);
        report = Ui.hint(act, "");
        body.addView(report);

        actionsRow = Ui.vbox(act);
        body.addView(actionsRow);
        editBox = Ui.vbox(act);
        body.addView(editBox);

        body.addView(Ui.divider(act));
        body.addView(Ui.header(act, "Mais"));
        body.addView(Ui.button(act, "🦴 Animar um modelo do jogo (auto-rig)", new Runnable() {
            @Override
            public void run() {
                autoRigMenu();
            }
        }));
        body.addView(Ui.button(act, "📜 Versões criadas neste jogo", new Runnable() {
            @Override
            public void run() {
                versions();
            }
        }));
        body.addView(Ui.button(act, "☁️ Nuvem (opcional, paga)", new Runnable() {
            @Override
            public void run() {
                cloudMenu();
            }
        }));
        body.addView(Ui.hint(act, "Formatos: GLB e glTF (com esqueleto, animações, materiais e texturas — abrem no Blender, "
                + "Godot e Unity), OBJ + MTL (só a forma, parada) e spritesheet PNG. FBX não é gerado (formato fechado): use GLB."));

        dialog.setContentView(root);
        dialog.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() {
            @Override
            public void onDismiss(android.content.DialogInterface d) {
                stopAnim();
                ui.removeCallbacks(regen);
                exec.shutdown();
            }
        });
        dialog.show();
        updateActions();
    }

    private void refreshChips() {
        for (Button b : modeButtons) Ui.setActive(b, b.getTag().equals(mode));
        for (Button b : styleButtons) Ui.setActive(b, b.getTag().equals(style));
    }

    private void setStatus(final String s) {
        ui.post(new Runnable() {
            @Override
            public void run() {
                status.setText(s);
            }
        });
    }

    // ------------------------------------------------------------------ gerar e prévia

    private void planAndGenerate() {
        String text = prompt.getText().toString().trim();
        if (text.isEmpty()) {
            Ui.toast(act, "Escreva o que quer criar (ex.: \"mago roxo com cajado\")");
            return;
        }
        JSONObject r = call(obj("acao", "plano", "texto", text, "modo", mode, "estilo", style));
        if (r.has("erro")) {
            Ui.error(act, r.optString("erro"));
            return;
        }
        spec = r;
        Proj.put(spec, "qualidade", Math.min(spec.optInt("qualidade", 1), profile.optInt("qualidade", 1)));
        for (int i = 0; i < refColors.length() && i < 2; i++)
            Proj.put(spec.optJSONObject("cores"), i == 0 ? "principal" : "secundaria", refColors.optString(i));
        if (r.has("aviso")) Ui.toast(act, r.optString("aviso"));
        generate(true);
    }

    private void scheduleRegen() {
        ui.removeCallbacks(regen);
        ui.postDelayed(regen, 350);
    }

    private void generate(final boolean rebuildEditor) {
        if (spec == null) return;
        stopAnim();
        final JSONObject q = obj("acao", "gerar", "ficha", spec, "arquivo", "previa_" + (++serial), "giro", yaw,
                "largura", 384, "altura", 384);
        setStatus("Gerando…");
        exec.execute(new Runnable() {
            @Override
            public void run() {
                final JSONObject r = call(q);
                final Bitmap bmp = r.has("imagem") ? BitmapFactory.decodeFile(r.optString("imagem")) : null;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        if (r.has("erro")) {
                            status.setText("❌ " + r.optString("erro"));
                            return;
                        }
                        modelPath = r.optString("modelo");
                        sourceName = spec.optString("nome", "Modelo");
                        if (bmp != null) preview.setImageBitmap(bmp);
                        JSONObject rep = r.optJSONObject("relatorio");
                        if (rep == null) rep = new JSONObject();
                        report.setText(spec.optString("nome") + " • " + rep.optInt("triangulos") + " triângulos • "
                                + rep.optInt("ossos") + " ossos • " + rep.optJSONArray("animacoes").length()
                                + " animações • feito no aparelho, grátis");
                        status.setText("✓ Pronto. Mude o que quiser abaixo: a prévia atualiza sozinha.");
                        buildAnimRow(rep.optJSONArray("animacoes"));
                        updateActions();
                        if (rebuildEditor) buildEditor();
                    }
                });
            }
        });
    }

    private void renderPreview() {
        if (busy) {
            rerenderPending = true;
            return;
        }
        busy = true;
        final String model = modelPath;
        final JSONObject q = obj("acao", "previa", "modelo", model, "giro", yaw, "largura", 384, "altura", 384,
                "estilo", spec != null ? spec.optString("estilo") : "lowpoly", "saida", new File(work, "giro.png").getAbsolutePath());
        exec.execute(new Runnable() {
            @Override
            public void run() {
                JSONObject r = call(q);
                final Bitmap bmp = r.has("imagem") ? BitmapFactory.decodeFile(r.optString("imagem")) : null;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        busy = false;
                        if (bmp != null) preview.setImageBitmap(bmp);
                        if (rerenderPending) {
                            rerenderPending = false;
                            renderPreview();
                        }
                    }
                });
            }
        });
    }

    private void buildAnimRow(JSONArray names) {
        animRow.removeAllViews();
        if (names == null) return;
        for (final String[] a : ANIMS) {
            boolean has = false;
            for (int i = 0; i < names.length(); i++) if (names.optString(i).equals(a[0])) has = true;
            if (!has) continue;
            animRow.addView(Ui.button(act, a[1], new Runnable() {
                @Override
                public void run() {
                    playAnim(a[0]);
                }
            }));
        }
    }

    private void stopAnim() {
        if (animTick != null) ui.removeCallbacks(animTick);
        animTick = null;
    }

    /** Mostra a animação: o núcleo desenha os quadros (mesma função do spritesheet) e a tela os alterna. */
    private void playAnim(final String name) {
        if (modelPath == null) return;
        stopAnim();
        setStatus("Preparando \"" + name + "\"…");
        final JSONObject q = obj("acao", "spritesheet", "modelo", modelPath, "animacoes", new JSONArray(Arrays.asList(name)),
                "quadros", 10, "altura", 256, "quadro", 256, "estilo", spec != null ? spec.optString("estilo") : "cartoon",
                "saida", new File(work, "anim.png").getAbsolutePath());
        exec.execute(new Runnable() {
            @Override
            public void run() {
                final JSONObject meta = call(q);
                final Bitmap sheet = meta.has("imagem") ? BitmapFactory.decodeFile(meta.optString("imagem")) : null;
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        if (sheet == null || meta.has("erro")) {
                            status.setText("❌ " + meta.optString("erro"));
                            return;
                        }
                        final int fw = meta.optInt("frameW"), fh = meta.optInt("frameH"), cols = meta.optInt("colunas");
                        JSONObject a = meta.optJSONArray("animacoes").optJSONObject(0);
                        final JSONArray frames = a.optJSONArray("quadros");
                        final List<Bitmap> bm = new ArrayList<>();
                        for (int i = 0; i < frames.length(); i++) {
                            int idx = frames.optInt(i);
                            bm.add(Bitmap.createBitmap(sheet, (idx % cols) * fw, (idx / cols) * fh, fw, fh));
                        }
                        final boolean loop = a.optBoolean("repete");
                        final long delay = (long) (1000 / Math.max(4, a.optDouble("fps", 8)));
                        status.setText("▶ " + name + (loop ? " (repete)" : ""));
                        animTick = new Runnable() {
                            int k = 0;

                            @Override
                            public void run() {
                                preview.setImageBitmap(bm.get(k));
                                k++;
                                if (k >= bm.size()) {
                                    if (!loop) {
                                        animTick = null;
                                        return;
                                    }
                                    k = 0;
                                }
                                ui.postDelayed(this, delay);
                            }
                        };
                        ui.post(animTick);
                    }
                });
            }
        });
    }

    // ------------------------------------------------------------------ ações

    private void updateActions() {
        actionsRow.removeAllViews();
        if (modelPath == null) return;
        LinearLayout r1 = Ui.hbox(act);
        Button put = Ui.button(act, "➕ Pôr no jogo", new Runnable() {
            @Override
            public void run() {
                putInGame();
            }
        });
        Ui.setActive(put, true);
        r1.addView(put, Ui.weight(1));
        if (spec != null) r1.addView(Ui.button(act, "🎲 Nova versão", new Runnable() {
            @Override
            public void run() {
                JSONObject r = call(obj("acao", "variar", "ficha", spec));
                if (!r.has("erro")) {
                    spec = r;
                    generate(false);
                }
            }
        }), Ui.weight(1));
        r1.addView(Ui.button(act, "💾 Exportar", new Runnable() {
            @Override
            public void run() {
                exportMenu();
            }
        }), Ui.weight(1));
        actionsRow.addView(r1);
    }

    private void putInGame() {
        final List<String> labels = new ArrayList<>();
        for (String[] r : ROLES) labels.add(r[1]);
        Ui.pick(act, "Como entra no jogo?", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(final Integer roleIdx) {
                List<String> how = Arrays.asList("🧊 Em 3D (modelo animado + sprite para fases 2D)", "🖼 Em 2D (spritesheet com todas as animações)");
                Ui.pick(act, "Formato", how, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer h) {
                        doImport(ROLES[roleIdx][0], h == 0 ? "3d" : "2d");
                    }
                });
            }
        });
    }

    private void doImport(String role, String how) {
        final JSONObject q = obj("acao", "importar", "papel", role, "modo", how, "nome", sourceName);
        if (spec != null) Proj.put(q, "ficha", spec);
        else Proj.put(q, "modelo", modelPath);
        if (how.equals("2d") && spec != null && spec.optString("estilo").equals("pixel")) Proj.put(q, "quadro", 64);
        setStatus("Pondo no jogo…");
        exec.execute(new Runnable() {
            @Override
            public void run() {
                final JSONObject r = call(q);
                ui.post(new Runnable() {
                    @Override
                    public void run() {
                        if (r.has("erro")) {
                            status.setText("❌ " + r.optString("erro"));
                            return;
                        }
                        act.refreshAfterImport();
                        status.setText("✓ \"" + r.optString("nomeTipo") + "\" está no jogo (versão " + r.optInt("versao") + ").");
                        Ui.explain(act, "Pronto!", "\"" + r.optString("nomeTipo") + "\" virou um objeto do jogo com "
                                + "animações (parado, andar, pular, atacar, dano...) e comportamento de "
                                + r.optString("comportamento") + ".\n\nColoque na fase com a ferramenta de objetos. "
                                + "Para mudar depois: 🎮 Jogo → Personagens e objetos. Dá para desfazer (↶).");
                    }
                });
            }
        });
    }

    private void exportMenu() {
        final List<String> labels = Arrays.asList("GLB (Blender, Godot, Unity — com animações)", "glTF (arquivo único)",
                "OBJ + MTL (pasta exportado/ do jogo)", "Spritesheet PNG (+ .json com os quadros)");
        Ui.pick(act, "Exportar como", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                final String fmt = new String[]{"glb", "gltf", "obj", "png"}[i];
                final String name = sourceName.replaceAll("[^A-Za-z0-9À-ú_-]+", "_");
                if (fmt.equals("obj")) {
                    File dest = new File(act.projectDir(), "exportado");
                    JSONObject r = call(obj("acao", "exportar", "formato", "obj", "modelo", modelPath, "nome", name,
                            "destino", dest.getAbsolutePath()));
                    if (r.has("erro")) Ui.error(act, r.optString("erro"));
                    else Ui.explain(act, "Exportado", "Arquivos em exportado/ dentro do jogo: " + r.optJSONArray("arquivos")
                            + "\n\n" + r.optString("aviso"));
                    return;
                }
                JSONObject q = obj("acao", "exportar", "formato", fmt, "modelo", modelPath, "nome", name,
                        "destino", new File(work, "export").getAbsolutePath(), "quadro", 128);
                if (spec != null) Proj.put(q, "estilo", spec.optString("estilo"));
                final JSONObject r = call(q);
                if (r.has("erro")) {
                    Ui.error(act, r.optString("erro"));
                    return;
                }
                final File f = new File(r.optString("arquivo"));
                String mime = fmt.equals("png") ? "image/png" : fmt.equals("gltf") ? "model/gltf+json" : "model/gltf-binary";
                act.createDocument(f.getName(), mime, new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        try (InputStream in = new FileInputStream(f); OutputStream os = act.getContentResolver().openOutputStream(uri)) {
                            if (os == null) throw new Exception("sem acesso");
                            ProjectFiles.copy(in, os);
                            Ui.toast(act, "Exportado ✓");
                        } catch (Exception e) {
                            Ui.error(act, "Não exportou: " + e.getMessage());
                        }
                    }
                });
            }
        });
    }

    // ------------------------------------------------------------------ edição (atualiza a prévia sozinha)

    private List<String> strings(JSONArray a, String key) {
        List<String> out = new ArrayList<>();
        for (int i = 0; a != null && i < a.length(); i++) out.add(key == null ? a.optString(i) : a.optJSONObject(i).optString(key));
        return out;
    }

    private void buildEditor() {
        editBox.removeAllViews();
        if (spec == null) return;
        editBox.addView(Ui.divider(act));
        editBox.addView(Ui.header(act, "Editar"));
        editBox.addView(Ui.textField(act, "Nome", spec.optString("nome"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(spec, "nome", v);
                sourceName = v;
            }
        }));
        JSONArray kinds = catalog.optJSONArray("tipos");
        editBox.addView(Ui.choice(act, "Tipo", strings(kinds, "id"), strings(kinds, "nome"), spec.optString("tipo"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(spec, "tipo", v);
                generate(true);
            }
        }));
        List<String> rv = new ArrayList<>(), rl = new ArrayList<>();
        for (String[] r : ROLES) {
            rv.add(r[0]);
            rl.add(r[1]);
        }
        editBox.addView(Ui.choice(act, "Papel no jogo", rv, rl, spec.optString("papel"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(spec, "papel", v);
            }
        }));
        // cores
        final String[][] colorKeys = {{"principal", "Cor principal"}, {"secundaria", "Cor secundária"}, {"pele", "Pele"}, {"detalhe", "Detalhe / brilho"}};
        for (final String[] ck : colorKeys) {
            LinearLayout row = Ui.hbox(act);
            row.addView(Ui.label(act, ck[1]), Ui.weight(1));
            final Button sw = new Button(act);
            final String cur = spec.optJSONObject("cores").optString(ck[0], "#888888");
            sw.setText(cur);
            sw.setAllCaps(false);
            try {
                sw.setBackgroundColor(Color.parseColor(cur));
            } catch (Exception ignored) {
            }
            sw.setTextColor(Color.WHITE);
            sw.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    pickColor(ck[0]);
                }
            });
            row.addView(sw, Ui.weight(1.4f));
            editBox.addView(row);
        }
        // proporções
        final String[][] props = {{"altura", "Tamanho"}, {"largura", "Largura / força"}, {"cabeca", "Cabeça"}, {"bracos", "Braços"}, {"pernas", "Pernas"}};
        for (final String[] pr : props)
            editBox.addView(Ui.stepper(act, pr[1], spec.optJSONObject("proporcoes").optDouble(pr[0], 1), 0.4, 2.5, 0.1, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(spec.optJSONObject("proporcoes"), pr[0], v);
                    scheduleRegen();
                }
            }));
        // acessórios (roupas, armas, armaduras)
        editBox.addView(Ui.label(act, "Armas, armaduras e acessórios"));
        JSONArray accs = catalog.optJSONArray("acessorios");
        LinearLayout grid = null;
        for (int i = 0; accs != null && i < accs.length(); i++) {
            if (i % 3 == 0) {
                grid = Ui.hbox(act);
                editBox.addView(grid);
            }
            final String a = accs.optString(i);
            boolean on = false;
            JSONArray cur = spec.optJSONArray("acessorios");
            for (int k = 0; cur != null && k < cur.length(); k++) if (cur.optString(k).equals(a)) on = true;
            CheckBox cb = Ui.check(act, a, on, new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    JSONArray cur = spec.optJSONArray("acessorios");
                    JSONArray out = new JSONArray();
                    for (int k = 0; cur != null && k < cur.length(); k++) if (!cur.optString(k).equals(a)) out.put(cur.optString(k));
                    if (v) out.put(a);
                    Proj.put(spec, "acessorios", out);
                    scheduleRegen();
                }
            });
            if (grid != null) grid.addView(cb, Ui.weight(1));
        }
        editBox.addView(Ui.choice(act, "Material", strings(catalog.optJSONArray("materiais"), null), strings(catalog.optJSONArray("materiais"), null),
                spec.optString("material"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(spec, "material", v);
                        scheduleRegen();
                    }
                }));
        editBox.addView(Ui.choice(act, "Textura (padrão)", strings(catalog.optJSONArray("padroes"), null), strings(catalog.optJSONArray("padroes"), null),
                spec.optString("padrao"), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(spec, "padrao", v);
                        scheduleRegen();
                    }
                }));
        int maxQ = profile.optInt("qualidade", 1);
        List<String> qv = new ArrayList<>(), ql = new ArrayList<>();
        String[] qn = {"Leve (aparelhos fracos)", "Normal", "Alta (4 GB de memória ou mais)"};
        for (int q = 0; q <= maxQ; q++) {
            qv.add(String.valueOf(q));
            ql.add(qn[q]);
        }
        editBox.addView(Ui.choice(act, "Detalhe", qv, ql, String.valueOf(spec.optInt("qualidade", 1)), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(spec, "qualidade", Integer.parseInt(v));
                scheduleRegen();
            }
        }));
    }

    private void pickColor(final String key) {
        final JSONArray palette = catalog.optJSONArray("cores");
        final List<String> labels = new ArrayList<>(), values = new ArrayList<>();
        for (int i = 0; i < refColors.length(); i++) {
            labels.add("📷 da referência " + refColors.optString(i));
            values.add(refColors.optString(i));
        }
        for (int i = 0; palette != null && i < palette.length(); i++) {
            labels.add(palette.optJSONObject(i).optString("nome"));
            values.add(palette.optJSONObject(i).optString("cor"));
        }
        labels.add("Digitar #rrggbb…");
        Ui.pick(act, "Cor", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                if (i < values.size()) {
                    Proj.put(spec.optJSONObject("cores"), key, values.get(i));
                    buildEditor();
                    generate(false);
                    return;
                }
                Ui.prompt(act, "Cor (#rrggbb)", spec.optJSONObject("cores").optString(key), new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(spec.optJSONObject("cores"), key, v);
                        JSONObject n = call(obj("acao", "normalizar", "ficha", spec));
                        if (!n.has("erro")) spec = n;
                        buildEditor();
                        generate(false);
                    }
                });
            }
        });
    }

    // ------------------------------------------------------------------ referência, auto-rig, versões

    private void pickReference() {
        act.pickFile("image/*", new Ui.Callback<Uri>() {
            @Override
            public void on(Uri uri) {
                File f = new File(work, "referencia");
                try (InputStream in = act.getContentResolver().openInputStream(uri); OutputStream os = new FileOutputStream(f)) {
                    if (in == null) throw new Exception("sem acesso");
                    ProjectFiles.copy(in, os);
                } catch (Exception e) {
                    Ui.error(act, "Não abri a imagem: " + e.getMessage());
                    return;
                }
                JSONObject r = call(obj("acao", "cores", "imagem", f.getAbsolutePath(), "quantas", 4));
                if (r.has("erro")) {
                    Ui.error(act, r.optString("erro"));
                    return;
                }
                refColors = r.optJSONArray("cores");
                if (refColors == null) refColors = new JSONArray();
                Ui.explain(act, "Cores da referência", "Peguei " + refColors.length() + " cores da imagem: " + refColors
                        + ".\n\nNo aparelho, a referência dá as CORES; a forma vem do tipo (cavaleiro, lobo...). "
                        + "Criar a forma a partir da foto precisa de IA na nuvem (opcional e paga).");
                if (spec != null) {
                    for (int i = 0; i < refColors.length() && i < 2; i++)
                        Proj.put(spec.optJSONObject("cores"), i == 0 ? "principal" : "secundaria", refColors.optString(i));
                    buildEditor();
                    generate(false);
                }
            }
        });
    }

    private void autoRigMenu() {
        JSONObject p = act.projectCopy();
        final JSONArray models = Proj.list(p, "models");
        if (models.length() == 0) {
            Ui.toast(act, "O jogo ainda não tem modelos 3D (🎨 Arte → Modelos 3D)");
            return;
        }
        List<String> labels = new ArrayList<>();
        for (int i = 0; i < models.length(); i++) labels.add(models.optJSONObject(i).optString("name", models.optJSONObject(i).optString("file")));
        Ui.pick(act, "Qual modelo animar?", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(final Integer mi) {
                final JSONObject m = models.optJSONObject(mi);
                List<String> kinds = Arrays.asList("Descobrir sozinho", "Humanoide (2 braços, 2 pernas)", "Quadrúpede (4 patas)", "Simples (pula e amassa)");
                Ui.pick(act, "Tipo de esqueleto", kinds, null, new Ui.Callback<Integer>() {
                    @Override
                    public void on(Integer k) {
                        String sk = new String[]{"auto", "humanoide", "quadrupede", "simples"}[k];
                        String src = new File(act.projectDir(), m.optString("file")).getAbsolutePath();
                        JSONObject r = call(obj("acao", "autorig", "modelo", src, "esqueleto", sk, "nome", m.optString("name"),
                                "saida", new File(work, "animado_" + (++serial) + ".glb").getAbsolutePath()));
                        if (r.has("erro")) {
                            Ui.error(act, r.optString("erro"));
                            return;
                        }
                        spec = null;
                        editBox.removeAllViews();
                        modelPath = r.optString("modelo");
                        sourceName = m.optString("name", "Modelo") + " animado";
                        report.setText(sourceName + " • esqueleto " + r.optString("esqueleto") + " (" + r.optJSONArray("ossos").length()
                                + " ossos) • " + r.optJSONArray("animacoes").length() + " animações"
                                + (r.optJSONArray("avisos").length() > 0 ? "\n⚠ " + r.optJSONArray("avisos").optString(0) : ""));
                        buildAnimRow(r.optJSONArray("animacoes"));
                        updateActions();
                        renderPreview();
                        playAnim("Walk");
                    }
                });
            }
        });
    }

    private void versions() {
        JSONObject r = call(obj("acao", "historico"));
        final JSONArray v = r.optJSONArray("versoes");
        if (v == null || v.length() == 0) {
            Ui.toast(act, "Nenhuma versão ainda: cada \"Pôr no jogo\" guarda uma.");
            return;
        }
        List<String> labels = new ArrayList<>();
        for (int i = 0; i < v.length(); i++) labels.add(v.optJSONObject(i).optString("nome") + " — versão " + v.optJSONObject(i).optInt("versao"));
        Ui.pick(act, "Abrir versão", labels, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                JSONObject e = v.optJSONObject(i);
                try (InputStream in = new FileInputStream(new File(act.projectDir(), e.optString("ficha")))) {
                    JSONObject f = new JSONObject(StudioCloud.readAll(in));
                    if (f.has("tipo")) {
                        spec = f;
                        mode = spec.optString("modo", "3d");
                        refreshChips();
                        generate(true);
                    } else {
                        spec = null;
                        modelPath = new File(act.projectDir(), e.optString("modelo")).getAbsolutePath();
                        sourceName = e.optString("nome");
                        editBox.removeAllViews();
                        updateActions();
                        renderPreview();
                    }
                } catch (Exception ex) {
                    Ui.error(act, "Não abri a versão: " + ex.getMessage());
                }
            }
        });
    }

    // ------------------------------------------------------------------ nuvem (opcional)

    private void cloudMenu() {
        final JSONObject prov = StudioCloud.cloudProvider(act);
        final JSONObject led = StudioCloud.ledger(act);
        LinearLayout box = Ui.vbox(act);
        int p = Ui.dp(act, 12);
        box.setPadding(p, p, p, p);
        if (prov == null) {
            box.addView(Ui.hint(act, "Nenhum provedor de nuvem configurado."));
        } else {
            box.addView(Ui.hint(act, prov.optString("descricao") + "\n\nO Estúdio funciona inteiro sem nuvem. A nuvem só serve "
                    + "para formas mais complexas; cada geração custa créditos da SUA conta no provedor."));
            final EditText key = new EditText(act);
            key.setHint("Sua chave de " + prov.optString("nome"));
            key.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
            key.setText(StudioCloud.key(act, prov.optString("id")));
            key.setTextColor(Ui.TEXT);
            box.addView(key);
            box.addView(Ui.hint(act, "A chave fica só neste aparelho (memória privada do app). Não vai para o jogo, o APK ou o projeto."));
            final CheckBox allow = Ui.check(act, "Permitir gastos na nuvem", !led.optBoolean("bloqueado", true), new Ui.Callback<Boolean>() {
                @Override
                public void on(Boolean v) {
                    Proj.put(led, "bloqueado", !v);
                }
            });
            box.addView(allow);
            box.addView(Ui.stepper(act, "Limite por mês", led.optDouble("limiteMes", 100), 0, 100000, 10, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(led, "limiteMes", v);
                }
            }));
            box.addView(Ui.stepper(act, "Limite por geração", led.optDouble("limiteGeracao", 40), 0, 10000, 5, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(led, "limiteGeracao", v);
                }
            }));
            boolean sameMonth = led.optString("mes").equals(StudioCloud.month());
            box.addView(Ui.hint(act, "Gasto neste mês: " + Ui.fmt(sameMonth ? led.optDouble("gastoMes", 0) : 0) + " " + prov.optString("unidade")));
            box.addView(Ui.button(act, "Trocar arquivo de provedores (.json)…", new Runnable() {
                @Override
                public void run() {
                    act.pickFile("application/json", new Ui.Callback<Uri>() {
                        @Override
                        public void on(Uri uri) {
                            try (InputStream in = act.getContentResolver().openInputStream(uri);
                                 OutputStream os = new FileOutputStream(new File(act.getFilesDir(), StudioCloud.PROVIDERS_FILE))) {
                                if (in == null) throw new Exception("sem acesso");
                                ProjectFiles.copy(in, os);
                                Ui.toast(act, "Provedores trocados ✓");
                            } catch (Exception e) {
                                Ui.error(act, "Não li o arquivo: " + e.getMessage());
                            }
                        }
                    });
                }
            }));
            AlertDialog.Builder b = new AlertDialog.Builder(act).setTitle("☁️ Nuvem (opcional)").setView(wrap(box))
                    .setPositiveButton("Salvar", new android.content.DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(android.content.DialogInterface d, int w) {
                            StudioCloud.setKey(act, prov.optString("id"), key.getText().toString());
                            StudioCloud.saveLedger(act, led);
                        }
                    })
                    .setNeutralButton("Gerar na nuvem…", new android.content.DialogInterface.OnClickListener() {
                        @Override
                        public void onClick(android.content.DialogInterface d, int w) {
                            StudioCloud.setKey(act, prov.optString("id"), key.getText().toString());
                            StudioCloud.saveLedger(act, led);
                            cloudGenerate(prov);
                        }
                    })
                    .setNegativeButton("Cancelar", null);
            b.show();
            return;
        }
        new AlertDialog.Builder(act).setTitle("☁️ Nuvem").setView(box).setPositiveButton("OK", null).show();
    }

    private View wrap(View v) {
        ScrollView s = new ScrollView(act);
        s.addView(v);
        return s;
    }

    private void cloudGenerate(final JSONObject prov) {
        final String text = prompt.getText().toString().trim();
        if (text.isEmpty()) {
            Ui.toast(act, "Escreva o pedido primeiro");
            return;
        }
        if (StudioCloud.key(act, prov.optString("id")).isEmpty()) {
            Ui.error(act, "Falta a sua chave de " + prov.optString("nome") + ".");
            return;
        }
        JSONObject est = call(obj("acao", "estimar", "provedor", prov, "operacao", "texto3d"));
        final double cost = est.optDouble("creditos", 0);
        final JSONObject led = StudioCloud.ledger(act);
        JSONObject chk = call(obj("acao", "orcamento", "registro", led, "custo", cost, "mes", StudioCloud.month(), "confirmado", false));
        if (!chk.optBoolean("permitido") && !chk.optBoolean("precisaConfirmar")) {
            Ui.error(act, "Bloqueado: " + chk.optString("motivo"));
            return;
        }
        // operação paga: só com o "sim" do usuário
        Ui.confirm(act, "Gerar na nuvem?", est.optString("texto") + "\n\nRestam " + Ui.fmt(chk.optDouble("restante"))
                + " do seu limite deste mês. Continuar?", new Runnable() {
            @Override
            public void run() {
                JSONObject ok = call(obj("acao", "orcamento", "registro", led, "custo", cost, "mes", StudioCloud.month(), "confirmado", true));
                if (!ok.optBoolean("permitido")) {
                    Ui.error(act, ok.optString("motivo"));
                    return;
                }
                setStatus("☁️ Enviando para " + prov.optString("nome") + "…");
                exec.execute(new Runnable() {
                    @Override
                    public void run() {
                        try {
                            File f = StudioCloud.run(act, prov, "texto3d", obj("prompt", text), work, new StudioCloud.Progress() {
                                @Override
                                public void on(String msg) {
                                    setStatus(msg);
                                }
                            });
                            JSONObject l2 = call(obj("acao", "gastar", "registro", StudioCloud.ledger(act), "custo", cost,
                                    "oque", "texto3d: " + text, "mes", StudioCloud.month()));
                            if (!l2.has("erro")) StudioCloud.saveLedger(act, l2);
                            final String path = f.getAbsolutePath();
                            ui.post(new Runnable() {
                                @Override
                                public void run() {
                                    spec = null;
                                    editBox.removeAllViews();
                                    modelPath = path;
                                    sourceName = text.length() > 24 ? text.substring(0, 24) : text;
                                    report.setText("☁️ Feito na nuvem (" + Ui.fmt(cost) + " créditos). Sem esqueleto? Use 🦴 Animar "
                                            + "depois de pôr no jogo.");
                                    updateActions();
                                    renderPreview();
                                }
                            });
                        } catch (final Exception e) {
                            setStatus("❌ Nuvem: " + e.getMessage());
                        }
                    }
                });
            }
        });
    }
}
