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
    private Button undoBtn, redoBtn, sceneBtn, saveBtn, playBtn, artBtn, gameBtn, publishBtn, helpBtn, fpsBtn;
    private TextView hintBar, undoText;
    private LinearLayout undoBar;
    private final Map<String, Button> toolButtons = new LinkedHashMap<>();
    private Button gridBtn, snapBtn, boxBtn, dimBtn, view3dBtn, navBtn;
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
        // Primeira vez no editor: tour guiado pelas partes da tela.
        if (Ui.firstTime(this, "tourEditor")) {
            gameView.post(new Runnable() {
                @Override
                public void run() {
                    startTour();
                }
            });
        }
    }

    // ------------------------------------------------------------------ interface

    private void buildUi() {
        LinearLayout root = Ui.vbox(this);
        root.setBackgroundColor(Ui.BG);

        // Barra de cima: poucos botões, agrupados. Cada grupo abre um menu que explica o que cada opção faz.
        topBar = Ui.hbox(this);
        topBar.setBackgroundColor(Ui.PANEL);
        int p = Ui.dp(this, 4);
        topBar.setPadding(p, p, p, p);
        topBar.addView(Ui.button(this, "‹ Meus jogos", new Runnable() {
            @Override
            public void run() {
                onBackPressed();
            }
        }));
        title = Ui.label(this, "");
        title.setPadding(Ui.dp(this, 10), 0, Ui.dp(this, 10), 0);
        topBar.addView(title);
        undoBtn = Ui.button(this, "↶ Desfazer", new Runnable() {
            @Override
            public void run() {
                undo();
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
        sceneBtn = Ui.button(this, "Fase", new Runnable() {
            @Override
            public void run() {
                pickScene();
            }
        });
        topBar.addView(sceneBtn);
        playBtn = Ui.button(this, "▶ Jogar", new Runnable() {
            @Override
            public void run() {
                startPlay();
            }
        });
        Ui.setActive(playBtn, true);
        topBar.addView(playBtn);
        artBtn = Ui.button(this, "🎨 Arte", new Runnable() {
            @Override
            public void run() {
                artMenu();
            }
        });
        topBar.addView(artBtn);
        gameBtn = Ui.button(this, "🎮 Jogo", new Runnable() {
            @Override
            public void run() {
                gameMenu();
            }
        });
        topBar.addView(gameBtn);
        publishBtn = Ui.button(this, "📦 Publicar", new Runnable() {
            @Override
            public void run() {
                publishMenu();
            }
        });
        topBar.addView(publishBtn);
        saveBtn = Ui.button(this, "Salvo ✓", new Runnable() {
            @Override
            public void run() {
                save(true);
            }
        });
        topBar.addView(saveBtn);
        helpBtn = Ui.button(this, "❓ Ajuda", new Runnable() {
            @Override
            public void run() {
                helpMenu();
            }
        });
        topBar.addView(helpBtn);
        HorizontalScrollView ts = new HorizontalScrollView(this);
        ts.addView(topBar);
        topScroll = ts;
        root.addView(ts);

        LinearLayout body = Ui.hbox(this);
        body.setGravity(Gravity.TOP);

        // Ferramentas (ícone + nome). Segurar o dedo num botão explica a ferramenta.
        leftBar = Ui.vbox(this);
        leftBar.setBackgroundColor(Ui.PANEL);
        leftBar.setPadding(p, p, p, p);
        for (String id : HelpTexts.TOOLS.keySet()) addTool(id);
        leftBar.addView(Ui.divider(this));
        LinearLayout zoom = Ui.hbox(this);
        zoom.addView(Ui.toolButton(this, "＋", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"zoomBy\",\"factor\":1.25}");
            }
        }), Ui.weight(1));
        zoom.addView(Ui.toolButton(this, "－", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"zoomBy\",\"factor\":0.8}");
            }
        }), Ui.weight(1));
        leftBar.addView(zoom);
        leftBar.addView(Ui.toolButton(this, "🔍 Ver tudo", new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"centerView\"}");
            }
        }));
        gridBtn = option("▦ Grade", "grid");
        snapBtn = option("🧲 Encaixar", "snap");
        boxBtn = option("⬚ Caixas", "hitboxes");
        dimBtn = option("◐ Destacar camada", "dim");
        view3dBtn = option("🧊 Ver em 3D", "view3d");
        navBtn = option("🧭 Onde os inimigos andam", "navmesh");
        fpsBtn = Ui.toolButton(this, "FPS ao jogar", null);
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
                String[] names = {"baixa", "média", "alta", "automática"};
                qualityBtn.setText("⚙ Qualidade: " + names[PlaySession.savedQuality(EditorActivity.this, projectCopy())]);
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
        body.addView(lsv, new LinearLayout.LayoutParams(Ui.dp(this, 140), -1));

        // Mapa
        center = new FrameLayout(this);
        gameView = new GameView(this);
        PlaySession.applyQuality(gameView, PlaySession.savedQuality(this, projectCopy()));
        gameView.setOnGestureEnd(new Runnable() {
            @Override
            public void run() {
                refreshState(false);
                scheduleAutosave();
            }
        });
        center.addView(gameView, new FrameLayout.LayoutParams(-1, -1));
        // Dica da ferramenta atual, no pé do mapa (toque para ver a explicação completa).
        hintBar = Ui.label(this, "");
        hintBar.setTextColor(0xFFFFFFFF);
        hintBar.setBackground(Ui.rounded(this, 0xB0101216, 10));
        hintBar.setPadding(Ui.dp(this, 12), Ui.dp(this, 6), Ui.dp(this, 12), Ui.dp(this, 6));
        hintBar.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                explainTool(state.optString("tool"));
            }
        });
        FrameLayout.LayoutParams hl = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        hl.bottomMargin = Ui.dp(this, 10);
        hl.leftMargin = hl.rightMargin = Ui.dp(this, 10);
        center.addView(hintBar, hl);
        // Barra "Desfazer" depois de excluir algo (some sozinha).
        undoBar = Ui.hbox(this);
        undoBar.setBackground(Ui.rounded(this, 0xF0303440, 10));
        undoBar.setPadding(Ui.dp(this, 12), 0, Ui.dp(this, 4), 0);
        undoText = Ui.label(this, "");
        undoBar.addView(undoText);
        Button ub = Ui.button(this, "↶ Desfazer", new Runnable() {
            @Override
            public void run() {
                undoBar.setVisibility(View.GONE);
                undo();
            }
        });
        ub.setTextColor(Ui.ACCENT);
        undoBar.addView(ub);
        undoBar.setVisibility(View.GONE);
        FrameLayout.LayoutParams ubl = new FrameLayout.LayoutParams(-2, -2, Gravity.TOP | Gravity.CENTER_HORIZONTAL);
        ubl.topMargin = Ui.dp(this, 10);
        center.addView(undoBar, ubl);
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
        play.setDebugTools(true);   // 🐞 ao testar pelo editor
        applySimpleMode();
    }

    private void addTool(final String id) {
        String[] info = HelpTexts.TOOLS.get(id);
        Button b = Ui.toolButton(this, info[0] + " " + info[1], new Runnable() {
            @Override
            public void run() {
                cmd("{\"cmd\":\"setTool\",\"tool\":\"" + id + "\"}");
                refreshState(true);
            }
        });
        b.setGravity(Gravity.START | Gravity.CENTER_VERTICAL);
        b.setOnLongClickListener(new View.OnLongClickListener() {
            @Override
            public boolean onLongClick(View v) {
                explainTool(id);
                return true;
            }
        });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.bottomMargin = Ui.dp(this, 4);
        leftBar.addView(b, lp);
        toolButtons.put(id, b);
    }

    private void explainTool(String id) {
        String[] info = HelpTexts.TOOLS.get(id);
        if (info != null) Ui.explain(this, info[0] + " " + info[1], info[2]);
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

    // ------------------------------------------------------------------ modo simples, menus e ajuda

    /** Modo simples: esconde ferramentas e opções avançadas (continuam funcionando no projeto). */
    private void applySimpleMode() {
        boolean simple = Ui.simpleMode(this);
        int adv = simple ? View.GONE : View.VISIBLE;
        toolButtons.get("path").setVisibility(adv);
        toolButtons.get("sculpt").setVisibility(adv);
        boxBtn.setVisibility(adv);
        dimBtn.setVisibility(adv);
        fpsBtn.setVisibility(adv);
        // Se a ferramenta atual sumiu, volta para Selecionar.
        String tool = state.optString("tool");
        if (simple && (tool.equals("path") || tool.equals("sculpt"))) cmd("{\"cmd\":\"setTool\",\"tool\":\"select\"}");
    }

    private void artMenu() {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("✨", "Estúdio de Criação", "Descreva um personagem, monstro, animal, arma ou objeto: "
                + "vira modelo 3D com esqueleto e animações ou sprite 2D, pronto no jogo. Grátis, no aparelho.",
                new Runnable() { @Override public void run() { new StudioDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("📚", "Biblioteca grátis", "Personagens, inimigos, itens, blocos, fundos, sons e músicas "
                + "prontos: um toque e já estão no jogo.", new Runnable() { @Override public void run() { new LibraryDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🖼", "Imagens (sprites)", "Traga desenhos de personagens, blocos e cenários (PNG/JPG) "
                + "ou desenhe em pixel art.", new Runnable() { @Override public void run() { new SpritesDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🎞", "Animações", "Junte quadros para o personagem andar, pular e atacar.",
                new Runnable() { @Override public void run() { new AnimationsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🦴", "Animação por ossos", "Personagem de peças que giram (braços, pernas): anima sem "
                + "desenhar cada quadro. Tem boneco pronto.", new Runnable() { @Override public void run() { new SkeletonsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🔊", "Sons e música", "Importe áudios ou crie efeitos sonoros sem arquivo.",
                new Runnable() { @Override public void run() { new SoundsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🎬", "Vídeos", "Abertura, cenas e final em vídeo (MP4), tocados por uma regra.",
                new Runnable() { @Override public void run() { new VideosDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🔤", "Fontes de texto", "Troque a letra do jogo: importe fontes .ttf/.otf para o HUD, "
                + "diálogos, menus e títulos.", new Runnable() { @Override public void run() { new FontsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🧊", "Modelos 3D", "Importe modelos .glb/.gltf/.obj para usar nas fases 3D.",
                new Runnable() { @Override public void run() { new ModelsDialog(EditorActivity.this).show(); } }).advanced());
        Ui.menu(this, "🎨 Arte", "Tudo o que aparece e se ouve no jogo.", items);
    }

    private void gameMenu() {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("🧍", "Personagens e objetos", "Herói, inimigos, moedas, portas... e como cada um se comporta.",
                new Runnable() { @Override public void run() { new ObjectTypesDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("📜", "Regras", "O que acontece quando: \"QUANDO o herói tocar na moeda → ENTÃO somar 1\".",
                new Runnable() { @Override public void run() { new EventsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🧩", "Blueprint (blocos ligados)", "Lógica com blocos que você liga com o dedo: eventos, "
                + "se/senão, contas, variáveis, repetir, objetos, IA. Sem código; tem exemplos prontos.",
                new Runnable() { @Override public void run() { new BlueprintsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("📦", "Objetos compostos", "Grupos de objetos reutilizáveis (casa com porta e luz...): "
                + "mude um, mudam todas as cópias.", new Runnable() { @Override public void run() { new PrefabsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🎁", "Pacotes (levar para outro jogo)", "Exporte personagens e objetos com as regras, "
                + "imagens e sons deles; importe em outro jogo.", new Runnable() { @Override public void run() { PacksDialog.show(EditorActivity.this); } }));
        items.add(new Ui.MenuItem("🗺", "Fases e camadas", "Crie fases, mude o tamanho, a música, a câmera e o estilo (2D, isométrico, 3D).",
                new Runnable() { @Override public void run() { new ScenesDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🎞", "Linhas do tempo", "Animações por quadros-chave: porta que abre, moeda que pula e some, "
                + "câmera que aproxima; com ações no momento certo.", new Runnable() { @Override public void run() { new TimelinesDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🌈", "Efeitos de tela e luzes", "Noite, filme antigo, retrô, TV antiga, brilho mágico, "
                + "fase escura com tochas (luzes 2D) e shaders.", new Runnable() { @Override public void run() { new PostFxDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🪟", "Telas de interface", "Menus, lojas, placares e telas de vitória com botões que fazem "
                + "coisas (comprar, salvar, voltar).", new Runnable() { @Override public void run() { new UiScreensDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("❤️", "Tela do jogo (vida, pontos)", "Corações, barra de vida, contador de moedas e textos na tela.",
                new Runnable() { @Override public void run() { new HudDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🏁", "Tela de título e transições", "Tela inicial com Jogar/Continuar e efeitos ao trocar de fase.",
                new Runnable() { @Override public void run() { TitleDialog.show(EditorActivity.this); } }));
        items.add(new Ui.MenuItem("🌍", "Idiomas", "Traduza o jogo: ele abre no idioma do celular. Coleta todos os textos sozinho.",
                new Runnable() { @Override public void run() { new LanguagesDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🕹", "Botões na tela", "Posição e tamanho dos botões de andar, pular e atacar.",
                new Runnable() { @Override public void run() { new ControlsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🎒", "Itens", "Objetos que o jogador guarda e equipa (espada, poção, chave...).",
                new Runnable() { @Override public void run() { new ItemsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("💬", "Diálogos", "Conversas com personagens, com escolhas.",
                new Runnable() { @Override public void run() { new DialogsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("⭐", "Missões", "Objetivos com recompensa (ex.: pegar 10 moedas).",
                new Runnable() { @Override public void run() { new QuestsDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("🎬", "Cutscenes", "Cenas de história: câmera, falas e movimentos em sequência.",
                new Runnable() { @Override public void run() { new CutscenesDialog(EditorActivity.this).show(); } }).advanced());
        items.add(new Ui.MenuItem("⚔️", "RPG", "Classes, nível, experiência e atributos.",
                new Runnable() { @Override public void run() { RpgDialog.show(EditorActivity.this); } }).advanced());
        items.add(new Ui.MenuItem("✨", "Poderes", "Magias e habilidades com recarga e MP.",
                new Runnable() { @Override public void run() { new SkillsDialog(EditorActivity.this).show(); } }).advanced());
        items.add(new Ui.MenuItem("🧩", "Scripts (Lua)", "Para quem programa: funções chamadas pelas regras.",
                new Runnable() { @Override public void run() { new ScriptsDialog(EditorActivity.this).show(); } }).advanced());
        Ui.menu(this, "🎮 Jogo", "Como o jogo funciona: personagens, regras, fases e telas.", items);
    }

    private void publishMenu() {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("▶", "Testar agora", "Jogue a fase atual (■ Parar volta a editar).",
                new Runnable() { @Override public void run() { startPlay(); } }));
        items.add(new Ui.MenuItem("📱", "Exportar APK", "Gera o instalador do seu jogo para instalar ou enviar para amigos.",
                new Runnable() { @Override public void run() { new ExportDialog(EditorActivity.this).show(); } }));
        items.add(new Ui.MenuItem("💾", "Salvar agora", "O editor já salva sozinho, mas você pode salvar quando quiser.",
                new Runnable() { @Override public void run() { save(true); } }));
        Ui.menu(this, "📦 Publicar", null, items);
    }

    private void helpMenu() {
        List<Ui.MenuItem> items = new ArrayList<>();
        items.add(new Ui.MenuItem("🧭", "Tour guiado", "Mostra, passo a passo, cada parte do editor.",
                new Runnable() { @Override public void run() { startTour(); } }));
        items.add(new Ui.MenuItem("📖", "Como fazer…", "Receitas rápidas: trocar o personagem, criar inimigo, moedas, fases...",
                new Runnable() { @Override public void run() { recipesMenu(); } }));
        items.add(new Ui.MenuItem("🛠", "O que faz cada ferramenta", "Dica: segure o dedo num botão de ferramenta para ver a explicação dele.",
                new Runnable() {
                    @Override
                    public void run() {
                        StringBuilder sb = new StringBuilder();
                        for (String[] t : HelpTexts.TOOLS.values()) sb.append(t[0]).append(' ').append(t[1]).append('\n').append(t[2]).append("\n\n");
                        Ui.explain(EditorActivity.this, "Ferramentas", sb.toString().trim());
                    }
                }));
        final boolean simple = Ui.simpleMode(this);
        items.add(new Ui.MenuItem(simple ? "🧰" : "🌱", simple ? "Mostrar opções avançadas" : "Voltar ao modo simples",
                simple ? "Mostra tudo: RPG, poderes, scripts, caminhos, relevo, caixas de colisão, FPS..."
                        : "Esconde as opções avançadas para deixar a tela mais limpa.", new Runnable() {
            @Override
            public void run() {
                Ui.setSimpleMode(EditorActivity.this, !simple);
                applySimpleMode();
                refreshState(true);
                Ui.toast(EditorActivity.this, simple ? "Opções avançadas visíveis" : "Modo simples ligado");
            }
        }));
        Ui.menu(this, "❓ Ajuda", null, items);
    }

    private void recipesMenu() {
        List<Ui.MenuItem> items = new ArrayList<>();
        for (final Map.Entry<String, String> e : HelpTexts.RECIPES.entrySet()) {
            String k = e.getKey();
            int sp = k.indexOf(' ');
            items.add(new Ui.MenuItem(k.substring(0, sp), k.substring(sp + 1), null, new Runnable() {
                @Override
                public void run() {
                    Ui.explain(EditorActivity.this, e.getKey(), e.getValue());
                }
            }));
        }
        Ui.menu(this, "📖 Como fazer…", null, items);
    }

    private void startTour() {
        new GuidedTour(this)
                .step(null, "Bem-vindo ao editor! 👋", "Vamos conhecer as partes da tela em 1 minuto. Você pode rever este "
                        + "tour quando quiser em ❓ Ajuda.")
                .step(center, "Seu jogo", "Este é o mapa da fase. Use dois dedos para mover a visão e a pinça para aproximar "
                        + "ou afastar.")
                .step(leftBar, "Ferramentas", "Escolha o que o dedo faz no mapa: pintar o chão, colocar objetos, apagar... "
                        + "Segure o dedo num botão para ver a explicação dele.")
                .step(rightScroll, "Painel de opções", "Aqui aparecem as opções da ferramenta escolhida: a paleta de blocos "
                        + "para pintar, a lista de objetos para colocar, os ajustes do objeto selecionado.")
                .step(hintBar, "Dica do momento", "Esta faixa sempre diz o que fazer com a ferramenta atual. Toque nela para "
                        + "mais detalhes.")
                .step(playBtn, "▶ Jogar", "Teste o jogo a qualquer momento. ■ Parar volta exatamente para onde você estava.")
                .step(artBtn, "🎨 Arte", "Imagens, animações e sons do jogo.")
                .step(gameBtn, "🎮 Jogo", "Personagens, regras (\"quando… então…\"), fases, a tela de vida e pontos e mais.")
                .step(publishBtn, "📦 Publicar", "Quando estiver pronto, gere o APK para instalar o jogo em qualquer celular.")
                .step(undoBtn, "Desfazer", "Errou? Desfaça. Tudo é salvo sozinho enquanto você edita.")
                .step(helpBtn, "❓ Ajuda", "Receitas passo a passo (\"como criar um inimigo\", \"como trocar de fase\"...), "
                        + "este tour e as opções avançadas.")
                .start(this, null);
    }

    // ------------------------------------------------------------------ dica, desfazer e salvamento automático

    private void updateHint() {
        if (hintBar == null) return;
        String tool = state.optString("tool");
        String[] info = HelpTexts.TOOLS.get(tool);
        String text = info == null ? "" : info[0] + "  " + info[3];
        if (state.optBoolean("view3d") && state.optBoolean("is3dScene"))
            text += "  ·  Um dedo no vazio gira a câmera.";
        hintBar.setText(text + "   ⓘ");
        hintBar.setVisibility(text.isEmpty() ? View.GONE : View.VISIBLE);
    }

    private final Runnable hideUndo = new Runnable() {
        @Override
        public void run() {
            undoBar.setVisibility(View.GONE);
        }
    };

    void showUndoBar(String msg) {
        undoText.setText(msg);
        undoBar.setVisibility(View.VISIBLE);
        undoBar.bringToFront();
        undoBar.removeCallbacks(hideUndo);
        undoBar.postDelayed(hideUndo, 5000);
    }

    private void undo() {
        cmd("{\"cmd\":\"undo\"}");
        SheetView.clearCache();
        refreshState(true);
    }

    private final android.os.Handler handler = new android.os.Handler(android.os.Looper.getMainLooper());
    private final Runnable autosave = new Runnable() {
        @Override
        public void run() {
            if (dir == null || (play != null && play.isRunning())) return;
            cmd("{\"cmd\":\"state\"}");
            if (state.optBoolean("unsaved") && NativeBridge.saveProject().isEmpty()) {
                refreshState(false);
                autoBackup(false);
            }
        }
    };

    /** Versão automática do project.json (no máximo uma a cada 10 min; Projetos → ⋮ → Versões anteriores). */
    private void autoBackup(boolean force) {
        try {
            AutoBackup.snapshot(new File(ProjectFiles.projectsRoot(this).getParentFile(), "backups"), new File(dir),
                    System.currentTimeMillis(), force);
        } catch (Exception ignored) {
            // sem espaço ou sem permissão: o jogo continua salvo normalmente
        }
    }

    /** Salva sozinho alguns segundos depois da última mudança (não perde nada se o app fechar). */
    private void scheduleAutosave() {
        handler.removeCallbacks(autosave);
        handler.postDelayed(autosave, 8000);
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
        Ui.setActive(navBtn, state.optBoolean("navmesh"));
        navBtn.setVisibility(state.optBoolean("view3d") && state.optBoolean("is3dScene") && !Ui.simpleMode(this) ? View.VISIBLE : View.GONE);
        undoBtn.setEnabled(state.optBoolean("canUndo"));
        redoBtn.setEnabled(state.optBoolean("canRedo"));
        undoBtn.setAlpha(state.optBoolean("canUndo") ? 1f : 0.4f);
        redoBtn.setAlpha(state.optBoolean("canRedo") ? 1f : 0.4f);
        // Nome do projeto e da fase vêm do estado (sem copiar o projeto a cada toque).
        boolean unsaved = state.optBoolean("unsaved");
        title.setText(state.optString("projectName"));
        saveBtn.setText(unsaved ? "💾 Salvar" : "Salvo ✓");
        saveBtn.setAlpha(unsaved ? 1f : 0.6f);
        if (unsaved) scheduleAutosave();
        sceneBtn.setText("🗺 " + state.optString("sceneName") + " ▾");
        updateHint();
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
        rightPanel.addView(Ui.check(this, "Curvo (passa suave pelos pontos)", activePath.optBoolean("curve"), new Ui.Callback<Boolean>() {
            @Override
            public void on(Boolean v) {
                editPath(activeId, "curve", v);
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
        rightPanel.addView(Ui.header(this, "Paleta de blocos"));
        if (layer == null || !"tiles".equals(layer.optString("kind"))) {
            rightPanel.addView(Ui.hint(this, "A camada escolhida guarda objetos ou uma imagem de fundo: não dá para pintar "
                    + "blocos nela."));
            // Atalho: pular direto para a primeira camada de blocos da fase.
            JSONObject sc = Proj.findById(project.optJSONArray("scenes"), state.optString("scene"));
            JSONArray ls = Proj.list(sc, "layers");
            for (int i = 0; i < ls.length(); i++) {
                if (!"tiles".equals(ls.optJSONObject(i).optString("kind"))) continue;
                final int li = i;
                Button go = Ui.button(this, "Pintar na camada \"" + ls.optJSONObject(i).optString("name") + "\"", new Runnable() {
                    @Override
                    public void run() {
                        cmd("{\"cmd\":\"setLayer\",\"layer\":" + li + "}");
                        refreshState(true);
                    }
                });
                Ui.setActive(go, true);
                rightPanel.addView(go);
                break;
            }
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
        if (types.length() == 0)
            rightPanel.addView(Ui.hint(this, "Ainda não há personagens nem objetos neste jogo. Crie o primeiro em "
                    + "\"+ Novo objeto…\" (herói, inimigo, moeda...) ou pegue prontos em 🎨 Arte → 📚 Biblioteca grátis."));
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
        JSONArray prefabs = Proj.list(project, "prefabs");
        if (prefabs.length() > 0) rightPanel.addView(Ui.header(this, "Compostos"));
        for (int i = 0; i < prefabs.length(); i++) {
            final JSONObject pf = prefabs.optJSONObject(i);
            final String key = "prefab:" + pf.optString("id");
            Button b = Ui.button(this, "📦 " + pf.optString("name"), new Runnable() {
                @Override
                public void run() {
                    JSONObject c = new JSONObject();
                    Proj.put(c, "cmd", "setPlaceType");
                    Proj.put(c, "type", key);
                    cmd(c);
                    refreshState(true);
                }
            });
            Ui.setActive(b, key.equals(current));
            rightPanel.addView(b);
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
        Button del = Ui.button(this, "🗑 Excluir", new Runnable() {
            @Override
            public void run() {
                String name = state.optJSONObject("selected") == null ? "Objeto"
                        : state.optJSONObject("selected").optString("typeName", "Objeto");
                cmd("{\"cmd\":\"deleteSelected\"}");
                refreshState(true);
                showUndoBar("\"" + name + "\" excluído");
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
        buildParentChoice(project, scene, sel);
        buildPhysicsPanel(project, scene, sel);
        buildPrefabPanel(sel);
        buildInstanceVars(project, sel);
        if (!sel.has("prefab"))
            rightPanel.addView(Ui.button(this, "Editar o tipo \"" + sel.optString("typeName") + "\"…", new Runnable() {
                @Override
                public void run() {
                    new ObjectTypesDialog(EditorActivity.this).show();
                }
            }));
    }

    private double prefabRadius = 3;

    /** Composto selecionado: editar ou desmontar. Objeto solto: juntar com os de perto num composto. */
    private void buildPrefabPanel(JSONObject sel) {
        rightPanel.addView(Ui.header(this, "📦 Objeto composto"));
        if (sel.has("prefab")) {
            rightPanel.addView(Ui.hint(this, "Este é uma cópia de um composto: mudar o composto muda todas as cópias."));
            rightPanel.addView(Ui.button(this, "Editar o composto…", new Runnable() {
                @Override
                public void run() {
                    new PrefabsDialog(EditorActivity.this).show();
                }
            }));
            rightPanel.addView(Ui.button(this, "Desmontar (só esta cópia vira objetos soltos)", new Runnable() {
                @Override
                public void run() {
                    cmd("{\"cmd\":\"explodePrefab\"}");
                    refreshState(true);
                    showUndoBar("Composto desmontado");
                }
            }));
            return;
        }
        rightPanel.addView(Ui.stepper(this, "Juntar objetos até (tiles daqui)", prefabRadius, 0.5, 30, 0.5, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                prefabRadius = v;
            }
        }));
        rightPanel.addView(Ui.button(this, "📦 Juntar com os objetos perto num composto", new Runnable() {
            @Override
            public void run() {
                Ui.prompt(EditorActivity.this, "Nome do composto", "Casa", new Ui.Callback<String>() {
                    @Override
                    public void on(String name) {
                        JSONObject c = new JSONObject();
                        Proj.put(c, "cmd", "makePrefab");
                        Proj.put(c, "radius", prefabRadius * 32);
                        Proj.put(c, "name", name.isEmpty() ? "Composto" : name);
                        JSONObject r = cmd(c);
                        refreshState(true);
                        if (r.optBoolean("ok", true))
                            Ui.toast(EditorActivity.this, "Composto com " + r.optInt("parts") + " peças. Coloque mais cópias com ➕ Colocar.");
                        else Ui.error(EditorActivity.this, r.optString("error", "Não foi possível."));
                    }
                });
            }
        }));
    }

    /** Preso em outro objeto (filho): segue o pai — chapéu na cabeça, tocha na mão, arma do inimigo. */
    private void buildParentChoice(JSONObject project, JSONObject scene, final JSONObject sel) {
        if (sel.has("prefab")) return;
        List<String> vals = new ArrayList<>(), labels = new ArrayList<>();
        vals.add("0");
        labels.add("(solto)");
        JSONArray ins = Proj.list(scene, "instances");
        for (int i = 0; i < ins.length(); i++) {
            JSONObject o = ins.optJSONObject(i);
            if (o.optInt("uid") == sel.optInt("uid") || o.has("prefab")) continue;
            JSONObject ot = Proj.findById(project.optJSONArray("objectTypes"), o.optString("type"));
            vals.add(String.valueOf(o.optInt("uid")));
            labels.add((ot == null ? "?" : ot.optString("name")) + " #" + o.optInt("uid"));
        }
        rightPanel.addView(Ui.choice(this, "Preso em (segue)", vals, labels, String.valueOf(sel.optInt("parent", 0)),
                new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        sendSelected("parent", v.equals("0") ? null : (Object) Integer.parseInt(v));
                    }
                }));
    }

    private static boolean hasBehavior(JSONObject type, String b) {
        JSONArray bs = type == null ? null : type.optJSONArray("behaviors");
        for (int i = 0; bs != null && i < bs.length(); i++) if (b.equals(bs.optJSONObject(i).optString("type"))) return true;
        return false;
    }

    private void sendSelected(String key, Object value) {
        JSONObject c = new JSONObject();
        Proj.put(c, "cmd", "updateSelected");
        Proj.put(c, key, value == null ? JSONObject.NULL : value);
        cmd(c);
    }

    /** Corpo físico: giro inicial e junta (dobradiça, haste, corda, mola) presa no lugar ou em outro objeto. */
    private void buildPhysicsPanel(JSONObject project, JSONObject scene, final JSONObject sel) {
        JSONObject type = Proj.findById(project.optJSONArray("objectTypes"), sel.optString("type"));
        if (!hasBehavior(type, "physics")) return;
        final float h = (float) (type == null ? 32 : type.optDouble("h", 32));
        rightPanel.addView(Ui.header(this, "⚙ Física"));
        rightPanel.addView(Ui.stepper(this, "Giro inicial (graus)", sel.optDouble("rot", 0), -360, 360, 15, new Ui.Callback<Double>() {
            @Override
            public void on(Double v) {
                sendSelected("rot", v);
                refreshStateKeepPanel();
            }
        }));
        final JSONObject joint = sel.optJSONObject("joint") == null ? new JSONObject() : Proj.copy(sel.optJSONObject("joint"));
        final String kind = joint.optString("kind", "");
        rightPanel.addView(Ui.choice(this, "Junta", java.util.Arrays.asList("", "hinge", "rod", "rope", "spring"),
                java.util.Arrays.asList("Nenhuma (solto)", "Dobradiça (gira em volta de um ponto)", "Haste (distância fixa)",
                        "Corda (até um comprimento)", "Mola (estica e volta)"), kind, new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        if (v.isEmpty()) sendSelected("joint", null);
                        else {
                            Proj.put(joint, "kind", v);
                            if (!joint.has("ay")) Proj.put(joint, "ay", v.equals("hinge") ? -h * 0.5 : 0);
                            sendSelected("joint", joint);
                        }
                        refreshState(true);
                    }
                }));
        if (kind.isEmpty()) {
            rightPanel.addView(Ui.hint(this, "Exemplos: placa pendurada = dobradiça no topo; lampião = corda; trampolim = "
                    + "mola; ponte = várias tábuas com dobradiças umas nas outras."));
            return;
        }
        // Ligar a: preso no lugar ou outro objeto com corpo físico desta fase.
        List<String> vals = new ArrayList<>(), labels = new ArrayList<>();
        vals.add("0");
        labels.add("Preso no lugar (no cenário)");
        JSONArray ins = Proj.list(scene, "instances");
        for (int i = 0; i < ins.length(); i++) {
            JSONObject o = ins.optJSONObject(i);
            if (o.optInt("uid") == sel.optInt("uid")) continue;
            JSONObject ot = Proj.findById(project.optJSONArray("objectTypes"), o.optString("type"));
            if (!hasBehavior(ot, "physics")) continue;
            vals.add(String.valueOf(o.optInt("uid")));
            labels.add((ot == null ? "?" : ot.optString("name")) + " #" + o.optInt("uid"));
        }
        rightPanel.addView(Ui.choice(this, "Ligar a", vals, labels, String.valueOf(joint.optInt("to", 0)), new Ui.Callback<String>() {
            @Override
            public void on(String v) {
                Proj.put(joint, "to", Integer.parseInt(v));
                sendSelected("joint", joint);
            }
        }));
        rightPanel.addView(Ui.choice(this, "Ponto do objeto", java.util.Arrays.asList("top", "center", "bottom"),
                java.util.Arrays.asList("Topo", "Centro", "Base"),
                joint.optDouble("ay", 0) < -1 ? "top" : joint.optDouble("ay", 0) > 1 ? "bottom" : "center", new Ui.Callback<String>() {
                    @Override
                    public void on(String v) {
                        Proj.put(joint, "ay", v.equals("top") ? -h * 0.5 : v.equals("bottom") ? h * 0.5 : 0);
                        sendSelected("joint", joint);
                    }
                }));
        if (!kind.equals("hinge")) {
            final double ts = scene.optInt("tileSize", 32);
            rightPanel.addView(Ui.stepper(this, "Comprimento (tiles; 0 = a distância de agora)", joint.optDouble("length", 0) / ts,
                    0, 50, 0.5, new Ui.Callback<Double>() {
                        @Override
                        public void on(Double v) {
                            Proj.put(joint, "length", v * ts);
                            sendSelected("joint", joint);
                        }
                    }));
        }
        if (kind.equals("spring")) {
            rightPanel.addView(Ui.stepper(this, "Rigidez da mola", joint.optDouble("stiffness", 30), 1, 400, 5, new Ui.Callback<Double>() {
                @Override
                public void on(Double v) {
                    Proj.put(joint, "stiffness", v);
                    sendSelected("joint", joint);
                }
            }));
        }
        rightPanel.addView(Ui.hint(this, "Preso no lugar: o ponto fixo fica onde o objeto está agora (corda/mola: o "
                + "comprimento acima dele). Teste com ▶ Jogar."));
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

    /** Depois de importar um pacote: o projeto mudou por fora dos painéis. */
    void refreshAfterImport() {
        refreshState(true);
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
        if (feedback) Ui.toast(this, "Salvo ✓");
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
            if (state.optBoolean("unsaved") && NativeBridge.saveProject().isEmpty()) autoBackup(false);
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
        handler.removeCallbacks(autosave);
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
