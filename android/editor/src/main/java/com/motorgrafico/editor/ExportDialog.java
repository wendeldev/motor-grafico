package com.motorgrafico.editor;

import android.app.Dialog;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.net.Uri;
import android.util.TypedValue;
import android.view.View;
import android.view.Window;
import android.widget.Button;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.export.ApkExporter;
import com.motorgrafico.export.SigningKey;
import com.motorgrafico.runtime.NativeBridge;
import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.text.DateFormat;
import java.util.Date;

/**
 * Exportar o jogo como APK independente, no próprio tablet (sem internet e sem compilar código).
 * As escolhas ficam salvas no projeto em settings.export.
 */
public class ExportDialog {
    private final EditorActivity act;
    private final JSONObject project;
    private final JSONObject cfg;
    private Dialog dialog;
    private TextView status;
    private LinearLayout results;
    private Button generate;
    private File lastApk;

    public ExportDialog(EditorActivity act) {
        this.act = act;
        this.project = act.projectCopy();
        this.cfg = Proj.obj(Proj.obj(project, "settings"), "export");
        String name = project.optString("name", "Meu jogo");
        if (!cfg.has("label")) Proj.put(cfg, "label", name);
        if (!cfg.has("packageName")) Proj.put(cfg, "packageName", ApkExporter.suggestPackage(name));
        if (!cfg.has("versionCode")) Proj.put(cfg, "versionCode", 1);
        if (!cfg.has("versionName")) Proj.put(cfg, "versionName", "1.0");
        if (!cfg.has("iconSheet")) {
            JSONArray types = Proj.list(project, "objectTypes");
            JSONObject t = types.length() > 0 ? types.optJSONObject(0) : null;
            Proj.put(cfg, "iconSheet", t == null ? "" : t.optString("sheet"));
            Proj.put(cfg, "iconFrame", t == null ? 0 : t.optInt("frame"));
        }
    }

    static File keyDir(EditorActivity a) {
        return new File(a.getFilesDir(), "assinatura");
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
        TextView t = Ui.label(act, "Exportar APK do jogo");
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
        int d16 = Ui.dp(act, 16);
        body.setPadding(d16, p, d16, Ui.dp(act, 120));
        sv.addView(body);
        root.addView(sv, new LinearLayout.LayoutParams(-1, 0, 1));
        build(body);
        dialog.setContentView(root);
        dialog.show();
        if (dialog.getWindow() != null) dialog.getWindow().setLayout(-1, -1);
    }

    private void build(LinearLayout body) {
        body.addView(Ui.hint(act, "Gera um app instalável só com o seu jogo (sem o editor). Tudo acontece no tablet: "
                + "o jogo é colocado dentro de um APK modelo e assinado com a sua chave pessoal."));
        body.addView(Ui.header(act, "Identificação"));
        body.addView(Ui.textField(act, "Nome do jogo (na tela inicial)", cfg.optString("label"), setter("label")));
        body.addView(Ui.textField(act, "Identificador (único)", cfg.optString("packageName"), setter("packageName")));
        body.addView(Ui.hint(act, "O identificador não deve mudar depois de instalar: é ele que o Android usa para "
                + "reconhecer atualizações. Ex.: com.meunome.meujogo"));
        body.addView(Ui.textField(act, "Versão (texto)", cfg.optString("versionName"), setter("versionName")));
        body.addView(Ui.choice(act, "Qualidade gráfica inicial", java.util.Arrays.asList("auto", "alta", "media", "baixa"),
                java.util.Arrays.asList("Automática (pelo FPS)", "Alta", "Média", "Baixa"), cfg.optString("graphicsQuality", "auto"),
                setter("graphicsQuality")));
        body.addView(Ui.hint(act, "Quem joga pode mudar no botão \u2699 durante o jogo (fica salvo no aparelho)."));
        body.addView(Ui.stepper(act, "Número da versão", cfg.optInt("versionCode", 1), 1, 2000000000, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                Proj.put(cfg, "versionCode", v.intValue());
            }
        }));
        body.addView(Ui.hint(act, "Para atualizar um jogo já instalado, o número precisa ser maior que o anterior "
                + "(ele aumenta sozinho a cada exportação)."));

        body.addView(Ui.header(act, "Ícone"));
        body.addView(Proj.refChoice(act, project, "Imagem", "sheet", cfg.optString("iconSheet"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(cfg, "iconSheet", v);
                Proj.put(cfg, "iconFrame", 0);
                rebuild();
            }
        }));
        JSONObject sheet = Proj.findById(Proj.list(project, "sheets"), cfg.optString("iconSheet"));
        if (sheet != null) {
            body.addView(Ui.hint(act, "Toque no quadro que vira o ícone:"));
            final SheetView sv = new SheetView(act);
            sv.setSheet(act.absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"));
            sv.setSelected(cfg.optInt("iconFrame"));
            sv.setOnFrameTap(new Ui.Callback<Integer>() {
                @Override
                public void on(Integer f) {
                    Proj.put(cfg, "iconFrame", f);
                    sv.setSelected(f);
                }
            });
            HorizontalScrollView hs = new HorizontalScrollView(act);
            hs.addView(sv);
            body.addView(hs);
        } else {
            body.addView(Ui.hint(act, "Sem imagem: usa o ícone padrão."));
        }

        body.addView(Ui.header(act, "Assinatura"));
        File kd = keyDir(act);
        String keyInfo;
        if (SigningKey.exists(kd)) {
            keyInfo = "Chave pessoal criada em "
                    + DateFormat.getDateInstance().format(new Date(SigningKey.keyFile(kd).lastModified()))
                    + ". Faça backup: sem ela, você não consegue publicar atualizações dos jogos já instalados.";
        } else {
            keyInfo = "Uma chave pessoal será criada na primeira exportação. Depois, faça o backup dela.";
        }
        body.addView(Ui.hint(act, keyInfo));
        LinearLayout kb = Ui.hbox(act);
        kb.addView(Ui.button(act, "Backup da chave…", new Runnable() {
            @Override
            public void run() {
                backupKey();
            }
        }));
        kb.addView(Ui.button(act, "Restaurar chave…", new Runnable() {
            @Override
            public void run() {
                restoreKey();
            }
        }));
        body.addView(kb);

        body.addView(Ui.divider(act));
        generate = Ui.button(act, "Gerar APK", new Runnable() {
            @Override
            public void run() {
                startExport();
            }
        });
        Ui.setActive(generate, true);
        body.addView(generate);
        status = Ui.label(act, "");
        body.addView(status);
        results = Ui.hbox(act);
        body.addView(results);
    }

    private void rebuild() {
        dialog.dismiss();
        // Mantém as escolhas atuais (cfg) num novo diálogo.
        ExportDialog d = new ExportDialog(act, project);
        d.show();
    }

    private ExportDialog(EditorActivity act, JSONObject project) {
        this.act = act;
        this.project = project;
        this.cfg = Proj.obj(Proj.obj(project, "settings"), "export");
    }

    private Ui.Callback<String> setter(final String key) {
        return new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(cfg, key, v.trim());
            }
        };
    }

    private ApkExporter.Options options() {
        ApkExporter.Options o = new ApkExporter.Options();
        o.packageName = cfg.optString("packageName");
        o.label = cfg.optString("label");
        o.versionCode = cfg.optInt("versionCode", 1);
        o.versionName = cfg.optString("versionName", "1.0");
        o.iconPng = iconPng();
        return o;
    }

    /** Recorta o quadro escolhido e amplia (sem borrar o pixel art) para 192×192. */
    private byte[] iconPng() {
        JSONObject sheet = Proj.findById(Proj.list(project, "sheets"), cfg.optString("iconSheet"));
        if (sheet == null) return null;
        Bitmap src = SheetView.load(act.absPath(sheet.optString("file")));
        if (src == null) return null;
        int fw = Math.max(1, sheet.optInt("frameW")), fh = Math.max(1, sheet.optInt("frameH"));
        int cols = Math.max(1, src.getWidth() / fw);
        int f = cfg.optInt("iconFrame");
        int sx = (f % cols) * fw, sy = (f / cols) * fh;
        Bitmap icon = Bitmap.createBitmap(192, 192, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(icon);
        float s = Math.min(176f / fw, 176f / fh);
        float w = fw * s, h = fh * s;
        Paint paint = new Paint();
        paint.setFilterBitmap(false);
        c.drawBitmap(src, new Rect(sx, sy, sx + fw, sy + fh),
                new android.graphics.RectF((192 - w) / 2, (192 - h) / 2, (192 + w) / 2, (192 + h) / 2), paint);
        ByteArrayOutputStream bo = new ByteArrayOutputStream();
        icon.compress(Bitmap.CompressFormat.PNG, 100, bo);
        return bo.toByteArray();
    }

    private void startExport() {
        final ApkExporter.Options o = options();
        String problem = ApkExporter.validate(o);
        if (problem != null) {
            Ui.error(act, problem);
            return;
        }
        // Grava as escolhas no projeto e salva tudo antes de empacotar.
        if (!act.applyProject(project)) return;
        String err = NativeBridge.saveProject();
        if (!err.isEmpty()) {
            Ui.error(act, err);
            return;
        }
        generate.setEnabled(false);
        results.removeAllViews();
        status.setText("Exportando…");
        final File projectDir = new File(act.projectDir());
        final File out = new File(ExportProvider.dir(act), o.packageName + "-" + o.versionCode + ".apk");
        new Thread(new Runnable() {
            @Override
            public void run() {
                String error = null;
                try {
                    File template = new File(act.getCacheDir(), "player-modelo.apk");
                    try (InputStream in = act.getAssets().open("export/player-modelo.apk");
                         OutputStream os = new FileOutputStream(template)) {
                        ProjectFiles.copy(in, os);
                    }
                    SigningKey key = SigningKey.loadOrCreate(keyDir(act));
                    ApkExporter.export(template, projectDir, o, key, out, new File(act.getCacheDir(), "export"),
                            new ApkExporter.Progress() {
                                @Override
                                public void on(final String step) {
                                    act.runOnUiThread(new Runnable() {
                                        @Override
                                        public void run() {
                                            status.setText(step);
                                        }
                                    });
                                }
                            });
                } catch (Throwable e) {
                    error = e.getMessage() == null ? e.toString() : e.getMessage();
                }
                final String finalError = error;
                act.runOnUiThread(new Runnable() {
                    @Override
                    public void run() {
                        generate.setEnabled(true);
                        if (finalError != null) {
                            status.setText("Falhou: " + finalError);
                            return;
                        }
                        lastApk = out;
                        // Próxima exportação já com número de versão maior.
                        Proj.put(cfg, "versionCode", o.versionCode + 1);
                        act.applyProject(project);
                        NativeBridge.saveProject();
                        status.setText("APK pronto: " + out.getName() + " (" + out.length() / 1024 + " KB). "
                                + "Próxima versão: " + (o.versionCode + 1));
                        showResults();
                    }
                });
            }
        }).start();
    }

    private void showResults() {
        results.removeAllViews();
        results.addView(Ui.button(act, "Instalar", new Runnable() {
            @Override
            public void run() {
                Intent i = new Intent(Intent.ACTION_VIEW);
                i.setDataAndType(ExportProvider.uriFor(lastApk), ExportProvider.APK_MIME);
                i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK);
                try {
                    act.startActivity(i);
                } catch (Exception e) {
                    Ui.error(act, "Não foi possível abrir o instalador: " + e.getMessage());
                }
            }
        }));
        results.addView(Ui.button(act, "Compartilhar", new Runnable() {
            @Override
            public void run() {
                Intent i = new Intent(Intent.ACTION_SEND);
                i.setType(ExportProvider.APK_MIME);
                i.putExtra(Intent.EXTRA_STREAM, ExportProvider.uriFor(lastApk));
                i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                act.startActivity(Intent.createChooser(i, "Enviar APK"));
            }
        }));
        results.addView(Ui.button(act, "Salvar em…", new Runnable() {
            @Override
            public void run() {
                act.createDocument(lastApk.getName(), ExportProvider.APK_MIME, new Ui.Callback<Uri>() {
                    @Override
                    public void on(Uri uri) {
                        try (InputStream in = new FileInputStream(lastApk);
                             OutputStream os = act.getContentResolver().openOutputStream(uri)) {
                            ProjectFiles.copy(in, os);
                            Ui.toast(act, "APK salvo");
                        } catch (Exception e) {
                            Ui.error(act, e.toString());
                        }
                    }
                });
            }
        }));
    }

    private void backupKey() {
        final File kd = keyDir(act);
        if (!SigningKey.exists(kd)) {
            Ui.toast(act, "Ainda não há chave: ela é criada na primeira exportação.");
            return;
        }
        act.createDocument("chave-motor-grafico.zip", "application/zip", new Ui.Callback<Uri>() {
            @Override
            public void on(Uri uri) {
                try (OutputStream os = act.getContentResolver().openOutputStream(uri)) {
                    ProjectFiles.zipDir(kd, os);
                    Ui.toast(act, "Backup da chave salvo. Guarde em lugar seguro.");
                } catch (Exception e) {
                    Ui.error(act, e.toString());
                }
            }
        });
    }

    private void restoreKey() {
        act.pickFile("application/zip", new Ui.Callback<Uri>() {
            @Override
            public void on(final Uri uri) {
                Ui.confirm(act, "Restaurar chave", "Substituir a chave atual pela do backup?", new Runnable() {
                    @Override
                    public void run() {
                        File tmp = new File(act.getCacheDir(), "chave-restaurar");
                        ProjectFiles.deleteRecursive(tmp);
                        try (InputStream in = act.getContentResolver().openInputStream(uri)) {
                            ProjectFiles.unzip(in, tmp);
                            SigningKey.load(tmp);   // valida antes de substituir
                            File kd = keyDir(act);
                            ProjectFiles.copyFile(SigningKey.keyFile(tmp), SigningKey.keyFile(kd));
                            ProjectFiles.copyFile(SigningKey.certFile(tmp), SigningKey.certFile(kd));
                            Ui.toast(act, "Chave restaurada");
                            rebuild();
                        } catch (Exception e) {
                            Ui.error(act, "Backup de chave inválido: " + e.getMessage());
                        }
                    }
                });
            }
        });
    }
}
