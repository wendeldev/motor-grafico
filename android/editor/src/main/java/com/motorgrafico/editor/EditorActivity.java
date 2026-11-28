package com.motorgrafico.editor;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.os.Bundle;
import android.provider.OpenableColumns;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import com.motorgrafico.runtime.GameView;
import com.motorgrafico.runtime.NativeBridge;
import com.motorgrafico.runtime.PlaySession;
import com.motorgrafico.runtime.ProjectFiles;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Editor visual: mapa no centro (desenhado pelo C++), ferramentas à esquerda,
 * camadas/paleta/propriedades à direita, menus de recursos no topo.
 */
public class EditorActivity extends Activity {
    public static final String EXTRA_DIR = "dir";
    private static final int REQ_PICK = 42;
    private static final int REQ_CREATE = 43;
    private static final int REQ_PICK_MANY = 44;
    private Ui.Callback<List<Uri>> pickManyCallback;

    private String dir;
    private GameView gameView;
    private FrameLayout center;
    private PlaySession play;
    private LinearLayout topBar, leftBar, rightPanel;
    private View topScroll, rightScroll;
    private Button stopButton;
    private TextView title;
    private Button undoBtn, redoBtn, sceneBtn, saveBtn;
    private final Map<String, Button> toolButtons = new LinkedHashMap<>();
    private Button gridBtn, snapBtn, boxBtn, dimBtn, view3dBtn;
    private JSONObject state = new JSONObject();
    private String lastPanelKey = "";
    private Ui.Callback<Uri> pickCallback;
    private String pendingScene;

    @Override
    protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        dir = getIntent().getStringExtra(EXTRA_DIR);
        String err = NativeBridge.openProject(dir);
        if (!err.isEmpty()) {
            Ui.toast(this, err);
            finish();
            return;
        }
        SheetView.clearCache();
        buildUi();
        refreshState(true);
    }

    // ------------------------------------------------------------------ interface

    private void buildUi() {
        LinearLayout root = Ui.vbox(this);
        root.setBackgroundColor(Ui.BG);

        topBar = Ui.hbox(this);
        topBar.setBackgroundColor(Ui.PANEL);
        int p = Ui.dp(this, 4);
        topBar.setPadding(p, p, p, p);
        topBar.addView(Ui.button(this, "‹ Projetos", new Runnable() {
            @Override
            public void run() {
                onBackPressed();
            }
        }));
        title = Ui.label(this, "");
        title.setPadding(Ui.dp(this, 10), 0, Ui.dp(this, 10), 0);
        topBar.addView(title);
        saveBtn = Ui.button(this, "Salvar", new Runnable() {
            @Override
            public void run() {
                save(true);
            }
        });
        topBar.addView(saveBtn);
        undoBtn = Ui.button(this, "↶ Desfazer", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"undo\"}");
                SheetView.clearCache();
                refreshState(true);
            }
        });
        topBar.addView(undoBtn);
        redoBtn = Ui.button(this, "↷ Refazer", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"redo\"}");
                refreshState(true);
            }
        });
        topBar.addView(redoBtn);
        Button playBtn = Ui.button(this, "▶ Jogar", new Runnable() {
            @Override
            public void run() {
                startPlay();
            }
        });
        Ui.setActive(playBtn, true);
        topBar.addView(playBtn);
        sceneBtn = Ui.button(this, "Fase", new Runnable() {
            @Override
            public void run() {
                pickScene();
            }
        });
        topBar.addView(sceneBtn);
        addMenu("Sprites", new Runnable() { @Override public void run() { new SpritesDialog(EditorActivity.this).show(); } });
        addMenu("Animações", new Runnable() { @Override public void run() { new AnimationsDialog(EditorActivity.this).show(); } });
        addMenu("Objetos", new Runnable() { @Override public void run() { new ObjectTypesDialog(EditorActivity.this).show(); } });
        addMenu("Eventos", new Runnable() { @Override public void run() { new EventsDialog(EditorActivity.this).show(); } });
        addMenu("Fases/Camadas", new Runnable() { @Override public void run() { new ScenesDialog(EditorActivity.this).show(); } });
        addMenu("Sons", new Runnable() { @Override public void run() { new SoundsDialog(EditorActivity.this).show(); } });
        addMenu("Itens", new Runnable() { @Override public void run() { new ItemsDialog(EditorActivity.this).show(); } });
        addMenu("Missões", new Runnable() { @Override public void run() { new QuestsDialog(EditorActivity.this).show(); } });
        addMenu("Diálogos", new Runnable() { @Override public void run() { new DialogsDialog(EditorActivity.this).show(); } });
        addMenu("Cutscenes", new Runnable() { @Override public void run() { new CutscenesDialog(EditorActivity.this).show(); } });
        addMenu("RPG", new Runnable() { @Override public void run() { RpgDialog.show(EditorActivity.this); } });
        addMenu("Poderes", new Runnable() { @Override public void run() { new SkillsDialog(EditorActivity.this).show(); } });
        addMenu("Scripts (Lua)", new Runnable() { @Override public void run() { new ScriptsDialog(EditorActivity.this).show(); } });
        addMenu("HUD", new Runnable() { @Override public void run() { new HudDialog(EditorActivity.this).show(); } });
        addMenu("Título e transições", new Runnable() { @Override public void run() { TitleDialog.show(EditorActivity.this); } });
        addMenu("Controles", new Runnable() { @Override public void run() { new ControlsDialog(EditorActivity.this).show(); } });
        addMenu("Modelos 3D", new Runnable() { @Override public void run() { new ModelsDialog(EditorActivity.this).show(); } });
        addMenu("Exportar APK", new Runnable() { @Override public void run() { new ExportDialog(EditorActivity.this).show(); } });
        HorizontalScrollView ts = new HorizontalScrollView(this);
        ts.addView(topBar);
        topScroll = ts;
        root.addView(ts);

        LinearLayout body = Ui.hbox(this);
        body.setGravity(Gravity.TOP);

        // Ferramentas
        leftBar = Ui.vbox(this);
        leftBar.setBackgroundColor(Ui.PANEL);
        leftBar.setPadding(p, p, p, p);
        addTool("select", "Selecionar");
        addTool("paint", "Pintar");
        addTool("rect", "Retângulo");
        addTool("fill", "Balde");
        addTool("pick", "Conta-gotas");
        addTool("erase", "Apagar");
        addTool("place", "Colocar");
        addTool("path", "Caminho");
        addTool("sculpt", "Relevo");
        addTool("pan", "Mover visão");
        leftBar.addView(Ui.divider(this));
        leftBar.addView(Ui.toolButton(this, "Zoom +", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"zoomBy\",\"factor\":1.25}");
            }
        }));
        leftBar.addView(Ui.toolButton(this, "Zoom −", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"zoomBy\",\"factor\":0.8}");
            }
        }));
        leftBar.addView(Ui.toolButton(this, "Ver tudo", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"centerView\"}");
            }
        }));
        gridBtn = option("Grade", "grid");
        snapBtn = option("Encaixar", "snap");
        boxBtn = option("Caixas", "hitboxes");
        dimBtn = option("Destacar camada", "dim");
        view3dBtn = option("Ver em 3D", "view3d");
        final Button fpsBtn = Ui.toolButton(this, "FPS ao jogar", null);
        fpsBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                PlaySession.showStats = !PlaySession.showStats;
                Ui.setActive(fpsBtn, PlaySession.showStats);
            }
        });
        Ui.setActive(fpsBtn, PlaySession.showStats);
        LinearLayout.LayoutParams fl = new LinearLayout.LayoutParams(-1, -2);
        fl.topMargin = Ui.dp(this, 4);
        leftBar.addView(fpsBtn, fl);
        // Qualidade gráfica deste aparelho (jogo e "Ver em 3D"): baixa, média ou alta.
        final Button qualityBtn = Ui.toolButton(this, "", null);
        final Runnable showQuality = new Runnable() {
            @Override
            public void run() {
                String[] names = {"baixa", "média", "alta"};
                qualityBtn.setText("Qualidade: " + names[PlaySession.savedQuality(EditorActivity.this, projectCopy())]);
                Ui.setActive(fpsBtn, PlaySession.showStats);
            }
        };
        qualityBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                PlaySession.showOptions(EditorActivity.this, gameView, projectCopy(), showQuality);
            }
        });
        showQuality.run();
        LinearLayout.LayoutParams ql = new LinearLayout.LayoutParams(-1, -2);
        ql.topMargin = Ui.dp(this, 4);
        leftBar.addView(qualityBtn, ql);
        ScrollView lsv = new ScrollView(this);
        lsv.addView(leftBar);
        body.addView(lsv, new LinearLayout.LayoutParams(Ui.dp(this, 128), -1));

        // Mapa
        center = new FrameLayout(this);
        gameView = new GameView(this);
        PlaySession.applyQuality(gameView, PlaySession.savedQuality(this, projectCopy()));
        gameView.setOnGestureEnd(new Runnable() {
            @Override
            public void run() {
                refreshState(false);
            }
        });
        center.addView(gameView, new FrameLayout.LayoutParams(-1, -1));
        stopButton = Ui.button(this, "■ Parar", new Runnable() {
            @Override
            public void run() {
                stopPlay();
            }
        });
        stopButton.setVisibility(View.GONE);
        center.addView(stopButton, new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.END));
        body.addView(center, new LinearLayout.LayoutParams(0, -1, 1));

        // Painel da direita
        ScrollView rsv = new ScrollView(this);
        rightPanel = Ui.vbox(this);
        rightPanel.setPadding(Ui.dp(this, 8), p, Ui.dp(this, 8), Ui.dp(this, 80));
        rsv.addView(rightPanel);
        rsv.setBackgroundColor(Ui.PANEL);
        rightScroll = rsv;
        body.addView(rsv, new LinearLayout.LayoutParams(Ui.dp(this, 300), -1));

        root.addView(body, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(root);
        play = new PlaySession(gameView, center);
    }

    private void addMenu(String text, Runnable r) {
        topBar.addView(Ui.button(this, text, r));
    }

    private void addTool(final String id, String text) {
        Button b = Ui.toolButton(this, text, new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"setTool\",\"tool\":\"" + id + "\"}");
                refreshState(true);
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = Ui.dp(this, 4);
        leftBar.addView(b, lp);
        toolButtons.put(id, b);
    }

    private Button option(String text, final String key) {
        final Button b = Ui.toolButton(this, text, new Runnable() {
            @Override
            public void run() {
                boolean v = !state.optBoolean(key);
                cmd("{\"cmd\":\"setOption\",\"" + key + "\":" + v + "}");
                refreshState(false);
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = Ui.dp(this, 4);
        leftBar.addView(b, lp);
        return b;
    }

    // ------------------------------------------------------------------ comunicação com o núcleo

    JSONObject cmd(String json) {
        try {
            JSONObject r = new JSONObject(NativeBridge.command(json));
            JSONObject s = r.optJSONObject("state");
            if (s != null) state = s;
            return r;
        } catch (JSONException e) {
            return new JSONObject();
        }
    }

    JSONObject cmd(JSONObject o) {
        return cmd(o.toString());
    }

    JSONObject projectCopy() {
        try {
            // Cópia leve (sem os tiles das fases): bem mais rápida em projetos grandes; ao aplicar, o núcleo
            // recoloca os tiles.
            return new JSONObject(NativeBridge.getProjectLite());
        } catch (JSONException e) {
            throw new RuntimeException(e);
        }
    }

    /** Envia o projeto editado por um painel. Retorna false (e mostra o erro) se o núcleo recusar. */
    boolean applyProject(JSONObject project) {
        String err = NativeBridge.setProject(project.toString());
        if (!err.isEmpty()) {
            Ui.error(this, err);
            return false;
        }
        SheetView.clearCache();
        if (pendingScene != null) {
            JSONObject c = new JSONObject();
            Proj.put(c, "cmd", "setScene");
            Proj.put(c, "scene", pendingScene);
            cmd(c);
            pendingScene = null;
        }
        refreshState(true);
        return true;
    }

    int currentTile() {
        return state.optInt("tile");
    }

    /** Refaz o painel da direita (depois de um diálogo mudar algo). */
    void refreshPanel() {
        refreshState(true);
    }

    void setPendingScene(String id) {
        pendingScene = id;
    }

    String currentSceneId() {
        return state.optString("scene");
    }

    String absPath(String rel) {
        return new File(dir, rel).getAbsolutePath();
    }

    int[] imageSize(String rel) {
        BitmapFactory.Options o = new BitmapFactory.Options();
        o.inJustDecodeBounds = true;
        BitmapFactory.decodeFile(absPath(rel), o);
        return new int[]{o.outWidth, o.outHeight};
    }

    private void refreshState(boolean forcePanel) {
        cmd("{\"cmd\":\"state\"}");
        String tool = state.optString("tool");
        for (Map.Entry<String, Button> e : toolButtons.entrySet()) Ui.setActive(e.getValue(), e.getKey().equals(tool));
        Ui.setActive(gridBtn, state.optBoolean("grid"));
        Ui.setActive(snapBtn, state.optBoolean("snap"));
        Ui.setActive(boxBtn, state.optBoolean("hitboxes"));
        Ui.setActive(dimBtn, state.optBoolean("dim"));
        Ui.setActive(view3dBtn, state.optBoolean("view3d"));
        view3dBtn.setVisibility(state.optBoolean("is3dScene") ? View.VISIBLE : View.GONE);
        undoBtn.setEnabled(state.optBoolean("canUndo"));
        redoBtn.setEnabled(state.optBoolean("canRedo"));
        undoBtn.setAlpha(state.optBoolean("canUndo") ? 1f : 0.4f);
        redoBtn.setAlpha(state.optBoolean("canRedo") ? 1f : 0.4f);
        // Nome do projeto e da fase vêm do estado (sem copiar o projeto a cada toque).
        title.setText(state.optString("projectName") + (state.optBoolean("unsaved") ? " •" : ""));
        sceneBtn.setText("Fase: " + state.optString("sceneName") + " ▾");
        JSONObject sel = state.optJSONObject("selected");
        String key = tool + "|" + state.optString("scene") + "|" + state.optInt("layer") + "|" + state.optString("placeType")
                + "|" + (sel == null ? "-" : sel.optInt("uid") + "@" + sel.optDouble("x") + "," + sel.optDouble("y"));
        if (forcePanel || !key.equals(lastPanelKey)) {
            lastPanelKey = key;
            buildRightPanel(projectCopy());   // o painel só é refeito quando algo dele muda
        }
    }

    // ------------------------------------------------------------------ painel da direita

    private void buildRightPanel(final JSONObject project) {
        rightPanel.removeAllViews();
        final JSONObject scene = Proj.findById(project.optJSONArray("scenes"), state.optString("scene"));
        if (scene == null) return;
        final JSONArray layers = Proj.list(scene, "layers");
        int active = state.optInt("layer");
        rightPanel.addView(Ui.header(this, "Camadas"));
        for (int i = layers.length() - 1; i >= 0; i--) {
            final int li = i;
            JSONObject l = layers.optJSONObject(i);
            String vis = l.optBoolean("visible", true) ? "" : " (oculta)";
            Button b = Ui.button(this, l.optString("name") + " · " + ScenesDialog.kindName(l.optString("kind")) + vis, new Runnable() {
                @Override
                public void run() {
                    cmd("{\"cmd\":\"setLayer\",\"layer\":" + li + "}");
                    refreshState(true);
                }
            });
            b.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
            Ui.setActive(b, i == active);
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
            lp.bottomMargin = Ui.dp(this, 3);
            rightPanel.addView(b, lp);
        }
        rightPanel.addView(Ui.button(this, "Gerenciar camadas…", new Runnable() {
            @Override
            public void run() {
                new ScenesDialog(EditorActivity.this).show();
            }
        }));
        rightPanel.addView(Ui.divider(this));

        String tool = state.optString("tool");
        final JSONObject layer = layers.optJSONObject(Math.max(0, Math.min(active, layers.length() - 1)));
        if (state.optBoolean("view3d") && state.optBoolean("is3dScene")) {
            rightPanel.addView(Ui.hint(this, "Editando em 3D: pinte, apague, coloque e selecione tocando direto nos blocos e "
                    + "objetos. Dois dedos: pinça aproxima, arrastar gira. Com Mover (ou arrastando no vazio com Selecionar), "
                    + "um dedo gira a câmera."));
        }
        switch (tool) {
            case "paint":
            case "rect":
            case "fill":
            case "pick":
                buildPalette(project, layer);
                break;
            case "place":
                buildPlaceList(project);
                break;
            case "select":
                buildProperties(project, scene);
                break;
            case "path":
                buildPathPanel(project);
                break;
            case "sculpt":
                buildSculptPanel();
                break;
            case "erase":
                rightPanel.addView(Ui.hint(this, "Apagar: arraste sobre os tiles da camada selecionada, ou toque num objeto para removê-lo."));
                rightPanel.addView(brushStepper());
                break;
            default:
                rightPanel.addView(Ui.hint(this, "Arraste com um dedo para mover a visão. Use dois dedos (pinça) para zoom em qualquer ferramenta."));
        }
    }

    /** Ferramenta Relevo: subir, descer, suavizar, nivelar; raio e força; zerar. */
    private void buildSculptPanel() {
        rightPanel.addView(Ui.hint(this, "Arraste no mapa (melhor em \"Ver em 3D\") para esculpir morros e vales. A camada do "
                + "chão precisa estar marcada como \"3D: relevo\" em Fases/Camadas. Na vista de cima, os pontos mostram as "
                + "alturas: azul = vale, vermelho = morro."));
        String[] modes = {"Subir", "Descer", "Suavizar", "Nivelar"};
        int cur = state.optInt("sculptMode");
        LinearLayout row = Ui.hbox(this);
        for (int i = 0; i < modes.length; i++) {
            final int m = i;
            Button b = Ui.button(this, modes[i], new Runnable() {
                @Override
                public void run() {
                    cmd("{\"cmd\":\"setSculpt\",\"mode\":" + m + "}");
                    refreshState(true);
                }
            });
            Ui.setActive(b, i == cur);
            row.addView(b, Ui.weight(1));
        }
        rightPanel.addView(row);
        rightPanel.addView(Ui.stepper(this, "Raio (tiles)", state.optDouble("sculptRadius", 2.5), 0.5, 12, 0.5, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                cmd("{\"cmd\":\"setSculpt\",\"radius\":" + v + "}");
            }
        }));
        rightPanel.addView(Ui.stepper(this, "Força (tiles por toque)", state.optDouble("sculptStrength", 0.15), 0.05, 2, 0.05,
                new Ui.Callback<Double>() {
                    @Override
                    public void on(Double v) {
                        cmd("{\"cmd\":\"setSculpt\",\"strength\":" + v + "}");
                    }
                }));
        rightPanel.addView(Ui.button(this, "Zerar relevo desta fase", new Runnable() {
            @Override
            public void run() {
                Ui.confirm(EditorActivity.this, "Zerar relevo", "Deixar o chão desta fase todo plano de novo?", new Runnable() {
                    @Override
                    public void run() {
                        cmd("{\"cmd\":\"resetTerrain\"}");
                        refreshState(true);
                    }
                });
            }
        }));
    }

    /** Ferramenta Caminho: caminhos de patrulha desta fase (criar, escolher, fechar, apagar ponto, excluir). */
    private void buildPathPanel(final JSONObject project) {
        final String sceneId = state.optString("scene");
        final String active = state.optString("path");
        rightPanel.addView(Ui.hint(this, "Toque no mapa para adicionar pontos ao caminho escolhido; arraste um ponto para "
                + "movê-lo. Depois dê a um objeto o comportamento 'Seguir caminho' (plataformas, inimigos, NPCs)."));
        final JSONArray paths = Proj.list(project, "paths");
        JSONObject activePath = null;
        for (int i = 0; i < paths.length(); i++) {
            final JSONObject pa = paths.optJSONObject(i);
            String sc = pa.optString("scene");
            if (!sc.isEmpty() && !sc.equals(sceneId)) continue;
            final String id = pa.optString("id");
            if (id.equals(active)) activePath = pa;
            JSONArray pts = pa.optJSONArray("points");
            Button b = Ui.button(this, pa.optString("name") + " (" + (pts == null ? 0 : pts.length()) + " pontos)", new Runnable() {
                @Override
                public void run() {
                    cmd("{\"cmd\":\"setPath\",\"path\":" + JSONObject.quote(id) + "}");
                    refreshState(true);
                }
            });
            Ui.setActive(b, id.equals(active));
            rightPanel.addView(b);
        }
        rightPanel.addView(Ui.button(this, "+ Novo caminho", new Runnable() {
            @Override
            public void run() {
                JSONObject p = projectCopy();
                JSONArray list = Proj.list(p, "paths");
                String id = "path_" + System.currentTimeMillis();
                JSONObject pa = new JSONObject();
                Proj.put(pa, "id", id);
                Proj.put(pa, "name", "Caminho " + (list.length() + 1));
                Proj.put(pa, "scene", sceneId);
                Proj.put(pa, "points", new JSONArray());
                Proj.put(pa, "loop", false);
                list.put(pa);
                if (applyProject(p)) {
                    cmd("{\"cmd\":\"setPath\",\"path\":" + JSONObject.quote(id) + "}");
                    refreshState(true);
                }
            }
        }));
        if (activePath == null) return;
        final String activeId = activePath.optString("id");
        rightPanel.addView(Ui.divider(this));
        rightPanel.addView(Ui.check(this, "Fechado (o último ponto liga ao primeiro)", activePath.optBoolean("loop"),
                new Ui.Callback<Boolean>() {
                    @Override
                    public void on(Boolean v) {
                        editPath(activeId, "loop", v);
                    }
                }));
        rightPanel.addView(Ui.button(this, "Apagar último ponto", new Runnable() {
            @Override
            public void run() {
                editPath(activeId, "removeLast", null);
            }
        }));
        rightPanel.addView(Ui.button(this, "Renomear", new Runnable() {
            @Override
            public void run() {
                Ui.prompt(EditorActivity.this, "Nome do caminho", "", new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        if (!v.trim().isEmpty()) editPath(activeId, "name", v.trim());
                    }
                });
            }
        }));
        rightPanel.addView(Ui.button(this, "Excluir caminho", new Runnable() {
            @Override
            public void run() {
                Ui.confirm(EditorActivity.this, "Excluir caminho", "Excluir este caminho? Objetos que o seguem vão parar.",
                        new Runnable() {
                            @Override
                            public void run() {
                                editPath(activeId, "delete", null);
                            }
                        });
            }
        }));
    }

    private void editPath(String id, String what, Object value) {
        JSONObject p = projectCopy();
        JSONArray list = Proj.list(p, "paths");
        for (int i = 0; i < list.length(); i++) {
            JSONObject pa = list.optJSONObject(i);
            if (!pa.optString("id").equals(id)) continue;
            if (what.equals("delete")) list.remove(i);
            else if (what.equals("removeLast")) {
                JSONArray pts = pa.optJSONArray("points");
                if (pts != null && pts.length() > 0) pts.remove(pts.length() - 1);
            } else Proj.put(pa, what, value);
            break;
        }
        applyProject(p);
    }

    private void buildPalette(final JSONObject project, final JSONObject layer) {
        rightPanel.addView(Ui.header(this, "Paleta de tiles"));
        if (layer == null || !"tiles".equals(layer.optString("kind"))) {
            rightPanel.addView(Ui.hint(this, "Selecione uma camada de tiles acima para pintar."));
            return;
        }
        rightPanel.addView(Proj.refChoice(this, project, "Tileset", "sheet", layer.optString("tileset"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                JSONObject p = projectCopy();
                JSONObject sc = Proj.findById(p.optJSONArray("scenes"), state.optString("scene"));
                JSONObject l = Proj.findById(Proj.list(sc, "layers"), layer.optString("id"));
                Proj.put(l, "tileset", v);
                applyProject(p);
            }
        }));
        JSONObject sheet = Proj.findById(project.optJSONArray("sheets"), layer.optString("tileset"));
        if (sheet == null) {
            rightPanel.addView(Ui.hint(this, "Escolha o tileset da camada (importe imagens em Sprites)."));
            return;
        }
        String tool = state.optString("tool");
        String how = tool.equals("rect") ? "Toque num tile e arraste no mapa para desenhar um retângulo (aplica ao soltar)."
                : tool.equals("fill") ? "Toque num tile e depois numa área do mapa: a região contínua igual é preenchida."
                : tool.equals("pick") ? "Toque num tile do mapa para pegá-lo; a ferramenta volta para Pintar."
                : "Toque num tile e depois arraste o dedo no mapa para pintar.";
        rightPanel.addView(Ui.hint(this, how));
        if (tool.equals("paint")) rightPanel.addView(brushStepper());
        final SheetView sv = new SheetView(this);
        sv.setSheet(absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"));
        sv.setSelected(state.optInt("tile"));
        sv.setOnFrameTap(new Ui.Callback<Integer>() {
            @Override
            public void on(Integer f) {
                boolean hadTerrain = !state.optString("terrain").isEmpty();
                cmd("{\"cmd\":\"setTile\",\"tile\":" + f + "}");
                sv.setSelected(f);
                if (hadTerrain) refreshState(true);   // tira a marca do terreno
            }
        });
        HorizontalScrollView hs = new HorizontalScrollView(this);
        hs.addView(sv);
        rightPanel.addView(hs);
        // Terrenos automáticos: pintar com bordas e cantos escolhidos sozinhos pelos vizinhos.
        rightPanel.addView(Ui.header(this, "Terreno automático"));
        final String sheetId = sheet.optString("id");
        final String curTerrain = state.optString("terrain");
        JSONArray terrains = Proj.list(sheet, "autotiles");
        if (terrains.length() == 0)
            rightPanel.addView(Ui.hint(this, "Pinte o chão sem se preocupar com bordas: crie um terreno com as peças "
                    + "(cantos, bordas, centro) e o editor escolhe a certa sozinho."));
        for (int i = 0; i < terrains.length(); i++) {
            final JSONObject t = terrains.optJSONObject(i);
            LinearLayout row = Ui.hbox(this);
            Button b = Ui.button(this, (t.optString("id").equals(curTerrain) ? "● " : "") + t.optString("name"), new Runnable() {
                @Override
                public void run() {
                    cmd("{\"cmd\":\"setTerrain\",\"terrain\":" + JSONObject.quote(t.optString("id")) + "}");
                    refreshState(true);
                }
            });
            Ui.setActive(b, t.optString("id").equals(curTerrain));
            row.addView(b, Ui.weight(1));
            row.addView(Ui.button(this, "Editar", new Runnable() {
                @Override
                public void run() {
                    TerrainDialog.show(EditorActivity.this, sheetId, t.optString("id"));
                }
            }));
            rightPanel.addView(row);
        }
        rightPanel.addView(Ui.button(this, "+ Novo terreno", new Runnable() {
            @Override
            public void run() {
                TerrainDialog.show(EditorActivity.this, sheetId, null);
            }
        }));
        if (!curTerrain.isEmpty())
            rightPanel.addView(Ui.hint(this, "Pintando com o terreno (pincel, retângulo, balde e borracha). "
                    + "Toque num tile da paleta para voltar a pintar tile a tile."));
        rightPanel.addView(Ui.hint(this, "Camada " + (layer.optBoolean("solid") ? "sólida" : "decorativa (não colide)")
                + (layer.optBoolean("oneWay") ? ", mão única" : "") + ". Altere em Gerenciar camadas."));
    }

    private void buildPlaceList(JSONObject project) {
        rightPanel.addView(Ui.header(this, "Objeto para colocar"));
        JSONArray types = Proj.list(project, "objectTypes");
        if (types.length() == 0) rightPanel.addView(Ui.hint(this, "Nenhum objeto ainda."));
        String current = state.optString("placeType");
        for (int i = 0; i < types.length(); i++) {
            final JSONObject t = types.optJSONObject(i);
            LinearLayout row = Ui.hbox(this);
            JSONObject sheet = Proj.findById(project.optJSONArray("sheets"), t.optString("sheet"));
            if (sheet != null) {
                AnimPreviewView pv = new AnimPreviewView(this) {
                    @Override
                    protected void onMeasure(int w, int h) {
                        setMeasuredDimension(Ui.dp(getContext(), 48), Ui.dp(getContext(), 48));
                    }
                };
                List<Integer> f = new ArrayList<>();
                f.add(t.optInt("frame"));
                pv.set(absPath(sheet.optString("file")), sheet.optInt("frameW"), sheet.optInt("frameH"), f, 1, false);
                row.addView(pv);
            }
            Button b = Ui.button(this, t.optString("name"), new Runnable() {
                @Override
                public void run() {
                    JSONObject c = new JSONObject();
                    Proj.put(c, "cmd", "setPlaceType");
                    Proj.put(c, "type", t.optString("id"));
                    cmd(c);
                    refreshState(true);
                }
            });
            Ui.setActive(b, t.optString("id").equals(current));
            row.addView(b, Ui.weight(1));
            rightPanel.addView(row);
        }
        rightPanel.addView(Ui.hint(this, "Toque no mapa para colocar; continue arrastando para ajustar a posição."));
        rightPanel.addView(Ui.button(this, "+ Novo objeto…", new Runnable() {
            @Override
            public void run() {
                new ObjectTypesDialog(EditorActivity.this).show();
            }
        }));
    }

    private void buildProperties(JSONObject project, JSONObject scene) {
        rightPanel.addView(Ui.header(this, "Propriedades"));
        final JSONObject sel = state.optJSONObject("selected");
        if (sel == null) {
            rightPanel.addView(Ui.hint(this, "Toque num objeto no mapa para selecionar e arrastar. Arrastar no vazio move a visão."));
            if (state.optBoolean("hasClipboard")) rightPanel.addView(pasteButton());
            return;
        }
        rightPanel.addView(Ui.label(this, sel.optString("typeName") + "  (#" + sel.optInt("uid") + ")"));
        rightPanel.addView(Ui.stepper(this, "X", sel.optDouble("x"), -1e6, 1e6, 4, update("x")));
        rightPanel.addView(Ui.stepper(this, "Y (base)", sel.optDouble("y"), -1e6, 1e6, 4, update("y")));
        rightPanel.addView(Ui.stepper(this, "Altura Z (2.5D)", sel.optDouble("z"), -1e4, 1e4, 4, update("z")));
        rightPanel.addView(Ui.check(this, "Virado para a esquerda", sel.optBoolean("flip"), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                JSONObject c = new JSONObject();
                Proj.put(c, "cmd", "updateSelected");
                Proj.put(c, "flip", v);
                cmd(c);
            }
        }));
        List<String> lv = new ArrayList<>(), ll = new ArrayList<>();
        JSONArray layers = Proj.list(scene, "layers");
        for (int i = 0; i < layers.length(); i++) {
            JSONObject l = layers.optJSONObject(i);
            if (!"objects".equals(l.optString("kind"))) continue;
            lv.add(l.optString("id"));
            ll.add(l.optString("name"));
        }
        rightPanel.addView(Ui.choice(this, "Camada", lv, ll, sel.optString("layer"), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                JSONObject c = new JSONObject();
                Proj.put(c, "cmd", "updateSelected");
                Proj.put(c, "layer", v);
                cmd(c);
            }
        }));
        LinearLayout row = Ui.hbox(this);
        row.addView(Ui.button(this, "Duplicar", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"duplicateSelected\"}");
                refreshState(true);
            }
        }), Ui.weight(1));
        Button del = Ui.button(this, "Excluir", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"deleteSelected\"}");
                refreshState(true);
            }
        });
        del.setTextColor(0xFFFF6B6B);
        row.addView(del, Ui.weight(1));
        rightPanel.addView(row);
        LinearLayout clip = Ui.hbox(this);
        clip.addView(Ui.button(this, "Copiar", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"copySelected\"}");
                Ui.toast(EditorActivity.this, "Objeto copiado");
                refreshState(true);
            }
        }), Ui.weight(1));
        if (state.optBoolean("hasClipboard")) clip.addView(pasteButton(), Ui.weight(1));
        rightPanel.addView(clip);
        buildInstanceVars(project, sel);
        rightPanel.addView(Ui.button(this, "Editar o tipo \"" + sel.optString("typeName") + "\"…", new Runnable() {
            @Override
            public void run() {
                new ObjectTypesDialog(EditorActivity.this).show();
            }
        }));
    }

    private View brushStepper() {
        return Ui.stepper(this, "Tamanho do pincel", state.optInt("brush", 1), 1, 5, 1, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                cmd("{\"cmd\":\"setOption\",\"brush\":" + v.intValue() + "}");
            }
        });
    }

    private Button pasteButton() {
        return Ui.button(this, "Colar (no centro da tela)", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"paste\"}");
                refreshState(true);
            }
        });
    }

    /** Variáveis do tipo, com valor próprio por instância (vazio = usa o do tipo). */
    private void buildInstanceVars(JSONObject project, JSONObject sel) {
        JSONObject type = Proj.findById(project.optJSONArray("objectTypes"), sel.optString("type"));
        JSONObject tvars = type == null ? null : type.optJSONObject("vars");
        final JSONObject ivars = sel.optJSONObject("vars") == null ? new JSONObject() : Proj.copy(sel.optJSONObject("vars"));
        List<String> keys = new ArrayList<>();
        if (tvars != null) for (java.util.Iterator<String> it = tvars.keys(); it.hasNext(); ) keys.add(it.next());
        for (java.util.Iterator<String> it = ivars.keys(); it.hasNext(); ) {
            String k = it.next();
            if (!keys.contains(k)) keys.add(k);
        }
        if (keys.isEmpty()) return;
        rightPanel.addView(Ui.header(this, "Variáveis desta instância"));
        for (final String k : keys) {
            final boolean own = ivars.has(k);
            double v = own ? ivars.optDouble(k) : (tvars != null ? tvars.optDouble(k) : 0);
            rightPanel.addView(Ui.stepper(this, k + (own ? "" : " (do tipo)"), v, -1e9, 1e9, 1, new Ui.Callback<Double>() {
                @Override
                public void on(Double nv) {
                    Proj.put(ivars, k, nv);
                    JSONObject c = new JSONObject();
                    Proj.put(c, "cmd", "updateSelected");
                    Proj.put(c, "vars", ivars);
                    cmd(c);
                    refreshStateKeepPanel();
                }
            }));
            if (own) {
                rightPanel.addView(Ui.button(this, "Usar o valor do tipo em \"" + k + "\"", new Runnable() {
                    @Override
                    public void run() {
                        ivars.remove(k);
                        JSONObject c = new JSONObject();
                        Proj.put(c, "cmd", "updateSelected");
                        Proj.put(c, "vars", ivars);
                        cmd(c);
                        refreshState(true);
                    }
                }));
            }
        }
    }

    private Ui.Callback<Double> update(final String key) {
        return new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                JSONObject c = new JSONObject();
                Proj.put(c, "cmd", "updateSelected");
                Proj.put(c, key, v);
                cmd(c);
                lastPanelKey = "";  // posição mudou pelo painel: não reconstruir no próximo refresh
                refreshStateKeepPanel();
            }
        };
    }

    private void refreshStateKeepPanel() {
        JSONObject sel = state.optJSONObject("selected");
        lastPanelKey = state.optString("tool") + "|" + state.optString("scene") + "|" + state.optInt("layer") + "|"
                + state.optString("placeType") + "|"
                + (sel == null ? "-" : sel.optInt("uid") + "@" + sel.optDouble("x") + "," + sel.optDouble("y"));
        undoBtn.setEnabled(state.optBoolean("canUndo"));
        undoBtn.setAlpha(state.optBoolean("canUndo") ? 1f : 0.4f);
    }

    private void pickScene() {
        JSONObject project = projectCopy();
        final JSONArray scenes = Proj.list(project, "scenes");
        List<String> names = new ArrayList<>();
        for (int i = 0; i < scenes.length(); i++) names.add(scenes.optJSONObject(i).optString("name"));
        names.add("+ Gerenciar fases…");
        Ui.pick(this, "Fase", names, null, new Ui.Callback<Integer>() {
            @Override
            public void on(Integer i) {
                if (i == scenes.length()) {
                    new ScenesDialog(EditorActivity.this).show();
                    return;
                }
                JSONObject c = new JSONObject();
                Proj.put(c, "cmd", "setScene");
                Proj.put(c, "scene", scenes.optJSONObject(i).optString("id"));
                cmd(c);
                refreshState(true);
            }
        });
    }

    // ------------------------------------------------------------------ jogar

    private void startPlay() {
        JSONObject project = projectCopy();
        // Progresso de teste separado por projeto (não mistura com o jogo exportado).
        PlaySession.setSavePath(new File(dir, ".progresso-teste.json").getAbsolutePath());
        play.setExitListener(new PlaySession.ExitListener() {
            @Override
            public void onExit() {
                stopPlay();
            }
        });
        String err = play.start("", project, dir);
        if (!err.isEmpty()) {
            Ui.error(this, err);
            return;
        }
        topScroll.setVisibility(View.GONE);
        ((View) leftBar.getParent()).setVisibility(View.GONE);
        rightScroll.setVisibility(View.GONE);
        stopButton.setVisibility(View.VISIBLE);
        stopButton.bringToFront();
    }

    private void stopPlay() {
        play.stop();
        topScroll.setVisibility(View.VISIBLE);
        ((View) leftBar.getParent()).setVisibility(View.VISIBLE);
        rightScroll.setVisibility(View.VISIBLE);
        stopButton.setVisibility(View.GONE);
        refreshState(true);
    }

    // ------------------------------------------------------------------ arquivos

    private boolean save(boolean feedback) {
        String err = NativeBridge.saveProject();
        if (!err.isEmpty()) {
            Ui.error(this, "Não foi possível salvar: " + err);
            return false;
        }
        if (feedback) Ui.toast(this, "Projeto salvo");
        refreshState(false);
        return true;
    }

    void pickFile(String mime, Ui.Callback<Uri> cb) {
        pickCallback = cb;
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(mime);
        startActivityForResult(i, REQ_PICK);
    }

    /** Escolher vários arquivos de uma vez (ex.: .obj + .mtl + texturas). */
    void pickFiles(String mime, Ui.Callback<List<Uri>> cb) {
        pickManyCallback = cb;
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(mime);
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        startActivityForResult(i, REQ_PICK_MANY);
    }

    /** Nome de exibição de um arquivo escolhido. */
    String displayName(Uri uri) {
        String name = "arquivo";
        try (Cursor c = getContentResolver().query(uri, null, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) name = c.getString(idx);
            }
        } catch (Exception ignored) {
        }
        return name.replace('/', '_').replace('\\', '_');
    }

    /** Copia mantendo o nome original (o .mtl e o .gltf citam os outros arquivos pelo nome). */
    boolean copyInto(Uri uri, File folder, String name) {
        //noinspection ResultOfMethodCallIgnored
        folder.mkdirs();
        try (InputStream in = getContentResolver().openInputStream(uri); OutputStream os = new FileOutputStream(new File(folder, name))) {
            if (in == null) return false;
            ProjectFiles.copy(in, os);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    /** Pede ao usuário onde salvar um arquivo novo (seletor do sistema). */
    void createDocument(String name, String mime, Ui.Callback<Uri> cb) {
        pickCallback = cb;
        Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE);
        i.setType(mime);
        i.putExtra(Intent.EXTRA_TITLE, name);
        startActivityForResult(i, REQ_CREATE);
    }

    String projectDir() {
        return dir;
    }

    @Override
    protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if ((req == REQ_PICK || req == REQ_CREATE) && res == RESULT_OK && data != null && data.getData() != null
                && pickCallback != null) {
            pickCallback.on(data.getData());
        }
        if (req == REQ_PICK_MANY && res == RESULT_OK && data != null && pickManyCallback != null) {
            List<Uri> uris = new ArrayList<>();
            if (data.getClipData() != null) {
                for (int i = 0; i < data.getClipData().getItemCount(); i++) uris.add(data.getClipData().getItemAt(i).getUri());
            } else if (data.getData() != null) {
                uris.add(data.getData());
            }
            pickManyCallback.on(uris);
        }
        pickCallback = null;
        pickManyCallback = null;
    }

    /** Copia um arquivo escolhido pelo usuário para dentro do projeto. Retorna o caminho relativo. */
    String importFile(Uri uri, String subdir) {
        String name = "arquivo";
        try (Cursor c = getContentResolver().query(uri, null, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                int idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (idx >= 0) name = c.getString(idx);
            }
        } catch (Exception ignored) {
        }
        name = name.replaceAll("[^A-Za-z0-9._-]", "_");
        File folder = new File(dir, subdir);
        //noinspection ResultOfMethodCallIgnored
        folder.mkdirs();
        String base = name, ext = "";
        int dot = name.lastIndexOf('.');
        if (dot > 0) {
            base = name.substring(0, dot);
            ext = name.substring(dot);
        }
        File out = new File(folder, name);
        for (int n = 2; out.exists(); n++) out = new File(folder, base + "_" + n + ext);
        try (InputStream in = getContentResolver().openInputStream(uri); OutputStream os = new FileOutputStream(out)) {
            if (in == null) throw new java.io.IOException("sem dados");
            ProjectFiles.copy(in, os);
        } catch (Exception e) {
            Ui.error(this, "Falha ao importar: " + e.getMessage());
            return null;
        }
        return subdir + "/" + out.getName();
    }

    // ------------------------------------------------------------------ ciclo de vida

    @Override
    protected void onPause() {
        super.onPause();
        if (play != null) play.onPause();
        if (gameView != null) gameView.onPause();
        // Salvamento automático: trocar de app no tablet não perde o trabalho.
        if (dir != null) {
            cmd("{\"cmd\":\"state\"}");
            if (state.optBoolean("unsaved")) NativeBridge.saveProject();
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (gameView != null) gameView.onResume();
        if (play != null) play.onResume();
    }

    @Override
    protected void onDestroy() {
        if (play != null) play.release();
        super.onDestroy();
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent e) {
        // Controle bluetooth / teclado durante o jogo.
        if (play != null && play.handleKey(e)) return true;
        return super.dispatchKeyEvent(e);
    }

    @Override
    public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (play != null && play.handleMotion(e)) return true;
        return super.dispatchGenericMotionEvent(e);
    }

    @Override
    public void onBackPressed() {
        if (play != null && play.isRunning()) {
            if (play.isPaused()) play.onBackPressed();   // fecha o menu de pausa e continua
            else stopPlay();
            return;
        }
        if (state.optBoolean("unsaved")) save(false);
        finish();
    }
}
