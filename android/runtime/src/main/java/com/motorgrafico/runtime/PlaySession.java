package com.motorgrafico.runtime;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.HashMap;
import java.util.Map;

import java.io.File;

/**
 * Modo Jogar: coloca por cima do GameView os botões touch, o HUD configurável, a caixa de
 * diálogo (com escolhas), a tela de fim e, opcionalmente, a tela de título. Consulta o estado
 * do jogo ~15x por segundo e toca os sons pedidos pelas regras. Usado pelo editor (testar a
 * fase) e pelo app exportado.
 */
public class PlaySession {
    /** Chamado pelo botão "Sair" da tela de fim/título (null = sem botão). */
    public interface ExitListener {
        void onExit();
    }

    private final GameView view;
    private final FrameLayout container;
    private final Context ctx;
    private final float dp;
    private final TouchControlsView controls;
    private final HudView hud;
    private final TextView message;
    private final LinearLayout dialogBox;
    private final TextView dialogSpeaker, dialogText;
    private final LinearLayout dialogChoices;
    private final LinearLayout endScreen;
    private final TextView endText;
    private final SoundPlayer sound = new SoundPlayer();
    private final Handler handler = new Handler(Looper.getMainLooper());
    private boolean running;
    private String shownDialogKey = "";
    private ExitListener exitListener;
    /** Mostra o contador de desempenho (FPS, tempo da engine, chamadas de desenho). */
    public static boolean showStats = false;
    private final TextView stats;
    private final TextView errorText;      // erro de script (ou do jogo) por alguns segundos
    private String lastError = "";
    private long errorUntil;
    private final Button gear;
    private LinearLayout pauseMenu;
    private final View fadeView;           // escurecer/clarear das cutscenes
    private final TextView narration;      // textos da cutscene com a tela escura: por cima do escuro (abertura)
    private final LevelUpView levelUpView;  // menu de subir de nível (bullet heaven)
    private final TransitionView transitionView;   // transição entre fases
    private boolean transitionActive;
    private final Button skipBtn;          // "Pular" cutscene
    private boolean inCutscene;
    private JSONObject lastHud = new JSONObject();
    // Controle bluetooth e teclado: botões/eixos viram entradas do jogo.
    private final InputMapper pad = new InputMapper(new InputMapper.Sink() {
        @Override
        public void set(String action, boolean down) {
            NativeBridge.setInput(action, down);
        }

        @Override
        public void axis(float x, float y) {
            NativeBridge.setAxis(x, y);
        }
    });
    // Segundo controle bluetooth = jogador 2 (quando o jogo tem um personagem marcado "Jogador 2").
    private final Map<String, Boolean> p2Dirs = new HashMap<>();
    private final InputMapper pad2 = new InputMapper(new InputMapper.Sink() {
        @Override
        public void set(String action, boolean down) {
            NativeBridge.setInput("p2:" + action, down);
        }

        @Override
        public void axis(float x, float y) {   // analógico do 2: vira direcional (o núcleo só tem analógico do 1)
            p2Dir("left", x < -0.4f);
            p2Dir("right", x > 0.4f);
            p2Dir("up", y < -0.4f);
            p2Dir("down", y > 0.4f);
        }
    });
    private boolean twoPlayers;
    private int p1Device = -1, p2Device = -1;
    private JSONObject project = new JSONObject();

    private void p2Dir(String a, boolean down) {
        Boolean was = p2Dirs.get(a);
        if (was != null && was == down) return;
        p2Dirs.put(a, down);
        NativeBridge.setInput("p2:" + a, down);
    }

    /** Qual controle mandou o evento: o primeiro que aparece é o 1; outro aparelho, o 2. */
    private InputMapper padFor(int source, int device) {
        boolean gamepad = (source & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD
                || (source & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK;
        if (!twoPlayers || !gamepad) return pad;
        if (p1Device == -1) p1Device = device;
        else if (device != p1Device && p2Device == -1) p2Device = device;
        return device == p2Device ? pad2 : pad;
    }

    // ---------------------------------------------------------------- qualidade gráfica
    /** Rótulos dos níveis (0 baixa, 1 média, 2 alta, 3 automática pelo FPS). */
    public static final String[] QUALITY_LABELS = {"Baixa (mais rápida)", "Média", "Alta (mais bonita)",
            "Automática (ajusta sozinha pelo FPS)"};
    public static final int QUALITY_AUTO = 3;
    /** Qualidade automática da partida atual (null = nível fixo escolhido). */
    private AutoQuality auto;
    private String lang = "";

    /** Opções de quem joga: volume da música e dos efeitos, e idioma (se o jogo tiver traduções). */
    private void showSoundOptions() {
        final android.content.SharedPreferences sp = ctx.getSharedPreferences("motorgrafico", android.content.Context.MODE_PRIVATE);
        android.widget.LinearLayout box = new android.widget.LinearLayout(ctx);
        box.setOrientation(android.widget.LinearLayout.VERTICAL);
        int p = (int) (20 * dp);
        box.setPadding(p, p / 2, p, 0);
        final String[][] chans = {{"volMusica", "Música"}, {"volEfeitos", "Efeitos sonoros"}};
        for (final String[] ch : chans) {
            TextView l = new TextView(ctx);
            l.setText(ch[1]);
            box.addView(l);
            android.widget.SeekBar bar = new android.widget.SeekBar(ctx);
            bar.setMax(100);
            bar.setProgress((int) (sp.getFloat(ch[0], 1) * 100));
            bar.setOnSeekBarChangeListener(new android.widget.SeekBar.OnSeekBarChangeListener() {
                @Override
                public void onProgressChanged(android.widget.SeekBar b, int v, boolean user) {
                    sp.edit().putFloat(ch[0], v / 100f).apply();
                    sound.setUserVolumes(sp.getFloat("volMusica", 1), sp.getFloat("volEfeitos", 1));
                }
                @Override public void onStartTrackingTouch(android.widget.SeekBar b) {}
                @Override public void onStopTrackingTouch(android.widget.SeekBar b) {}
            });
            box.addView(bar);
        }
        final JSONArray langs = GameText.languages(project);
        if (langs.length() > 1) {
            TextView l = new TextView(ctx);
            l.setText("Idioma / Language");
            l.setPadding(0, p / 2, 0, 0);
            box.addView(l);
            for (int i = 0; i < langs.length(); i++) {
                final String code = langs.optString(i);
                android.widget.Button b = new android.widget.Button(ctx);
                b.setAllCaps(false);
                b.setText((code.equals(lang) ? "● " : "") + GameText.label(code));
                b.setOnClickListener(new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        lang = code;
                        GameText.choose(ctx, project, code);
                        command("{\"cmd\":\"language\",\"language\":" + JSONObject.quote(code) + "}");
                        hud.setLanguage(code);
                    }
                });
                box.addView(b);
            }
        }
        new android.app.AlertDialog.Builder(ctx).setTitle("Som e idioma").setView(box).setPositiveButton("OK", null).show();
    }

    /** Telas de interface do criador (menus, lojas, placares). */
    private UiScreensView uiScreens;
    /** Depurador visual: ligado pelo editor (nunca no jogo exportado). */
    private boolean debugTools;
    private DebugPanel debugPanel;
    private android.widget.Button debugBtn;

    public void setDebugTools(boolean on) {
        debugTools = on;
    }

    /** Fontes do jogo (settings.font / settings.titleFont); null = a do Android. */
    private android.graphics.Typeface fontBody, fontTitle;
    /** Partida em andamento (a janela de opções liga/desliga a automática dela). */
    private static PlaySession activeSession;
    private long lastAutoSample, lastThermalCheck;

    /** Nível inicial do projeto (settings.export.graphicsQuality: "baixa", "media", "alta" ou "auto"; padrão auto). */
    public static int projectQuality(JSONObject project) {
        JSONObject s = project == null ? null : project.optJSONObject("settings");
        JSONObject e = s == null ? null : s.optJSONObject("export");
        String q = e == null ? "auto" : e.optString("graphicsQuality", "auto");
        return "baixa".equals(q) ? 0 : "media".equals(q) ? 1 : "alta".equals(q) ? 2 : QUALITY_AUTO;
    }

    /** Nível escolhido neste aparelho (vale para todos os jogos deste app); sem escolha, o do projeto. */
    public static int savedQuality(Context ctx, JSONObject project) {
        SharedPreferences sp = ctx.getSharedPreferences("motorgrafico", Context.MODE_PRIVATE);
        return sp.getInt("graphicsQuality", projectQuality(project));
    }

    public static void saveQuality(Context ctx, int q) {
        ctx.getSharedPreferences("motorgrafico", Context.MODE_PRIVATE).edit().putInt("graphicsQuality", q).apply();
    }

    /**
     * Aplica: efeitos (engine) e resolução de desenho (alta 100%, média 85%, baixa 70%; no máximo 1080/900/720 linhas).
     * Automática: começa na alta (o jogo ajusta durante a partida).
     */
    public static void applyQuality(GameView view, int q) {
        if (q >= QUALITY_AUTO) q = autoStart(view.getContext());
        try {
            NativeBridge.gameCommand(new JSONObject().put("cmd", "graphics").put("quality", q).toString());
        } catch (Exception ignored) {
        }
        view.setResolutionScale(q >= 2 ? 1f : q == 1 ? 0.85f : 0.7f);
        view.setMaxRenderHeight(q >= 2 ? 1080 : q == 1 ? 900 : 720);   // telas muito densas: limite de linhas
    }

    /** Por que a automática começou no nível que começou (aparece no contador de FPS). */
    static String autoReason = "";

    /**
     * Automática: o nível inicial vem do aparelho (memória, núcleos, GPU, tela, temperatura; ver DeviceTier) e depois
     * o FPS ajusta durante a partida (AutoQuality).
     */
    public static int autoStart(Context ctx) {
        DeviceTier.Choice c = DeviceTier.choose(DeviceInfo.read(ctx));
        autoReason = c.reason;
        return c.level;
    }

    /** Janela de opções do jogo: qualidade gráfica e contador de FPS. */
    public static void showOptions(final Context ctx, final GameView view, final JSONObject project, final Runnable after) {
        int cur = savedQuality(ctx, project);
        new AlertDialog.Builder(ctx)
                .setTitle("Qualidade gráfica")
                .setSingleChoiceItems(QUALITY_LABELS, cur, new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        saveQuality(ctx, which);
                        int lv = which == QUALITY_AUTO ? autoStart(ctx) : which;
                        applyQuality(view, lv);
                        if (activeSession != null) activeSession.auto = which == QUALITY_AUTO ? new AutoQuality(lv) : null;
                        d.dismiss();
                        if (after != null) after.run();
                    }
                })
                .setNeutralButton(showStats ? "Esconder FPS" : "Mostrar FPS", new DialogInterface.OnClickListener() {
                    @Override
                    public void onClick(DialogInterface d, int which) {
                        showStats = !showStats;
                        if (after != null) after.run();
                    }
                })
                .setNegativeButton("Fechar", null)
                .show();
    }

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            if (!running) return;
            update();
            // Durante a transição entre fases, a cada quadro (animação lisa); no resto, 15 vezes por segundo.
            handler.postDelayed(this, transitionActive ? 16 : 66);
        }
    };

    public PlaySession(GameView view, FrameLayout container) {
        this.view = view;
        this.container = container;
        this.ctx = view.getContext();
        this.dp = ctx.getResources().getDisplayMetrics().density;
        controls = new TouchControlsView(ctx);
        hud = new HudView(ctx);
        message = new TextView(ctx);
        message.setTextColor(Color.WHITE);
        message.setShadowLayer(6, 2, 2, Color.BLACK);
        message.setTextSize(TypedValue.COMPLEX_UNIT_SP, 26);
        message.setGravity(Gravity.CENTER);

        // Caixa de diálogo: toque para continuar; na última fala, botões de escolha.
        dialogBox = new LinearLayout(ctx);
        dialogBox.setOrientation(LinearLayout.VERTICAL);
        int p = (int) (16 * dp);
        dialogBox.setPadding(p, p, p, p);
        dialogBox.setBackground(rounded(0xE6141A2A, 0xFFFFFFFF));
        dialogSpeaker = new TextView(ctx);
        dialogSpeaker.setTextColor(0xFFFFD21F);
        dialogSpeaker.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
        dialogSpeaker.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        dialogSpeaker.setTag("titulo");
        dialogText = new TextView(ctx);
        dialogText.setTextColor(Color.WHITE);
        dialogText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        dialogChoices = new LinearLayout(ctx);
        dialogChoices.setOrientation(LinearLayout.HORIZONTAL);
        dialogBox.addView(dialogSpeaker);
        dialogBox.addView(dialogText);
        dialogBox.addView(dialogChoices);
        dialogBox.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                if (dialogChoices.getChildCount() == 0) command("{\"cmd\":\"dialog\",\"choice\":-1}");
            }
        });

        levelUpView = new LevelUpView(ctx);
        levelUpView.setListener(new LevelUpView.Listener() {
            @Override
            public void onChoose(int index) {
                command("{\"cmd\":\"levelUp\",\"choice\":" + index + "}");
            }
        });
        endScreen = new LinearLayout(ctx);
        endScreen.setOrientation(LinearLayout.VERTICAL);
        endScreen.setGravity(Gravity.CENTER);
        endScreen.setBackgroundColor(0xCC000000);
        endScreen.setClickable(true);
        stats = new TextView(ctx);
        stats.setTextColor(0xFFFFFF00);
        stats.setBackgroundColor(0x99000000);
        stats.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        stats.setPadding(p / 2, p / 4, p / 2, p / 4);
        // Botão de pausa (⏸) no canto: menu com inventário, qualidade gráfica, FPS, recomeçar e sair.
        gear = new Button(ctx);
        gear.setText("\u23F8");
        gear.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        gear.setAlpha(0.75f);
        gear.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                showPause();
            }
        });
        transitionView = new TransitionView(ctx);
        fadeView = new View(ctx);
        fadeView.setBackgroundColor(Color.BLACK);
        fadeView.setAlpha(0);
        narration = new TextView(ctx);
        narration.setTextColor(0xFFF2E6D0);
        narration.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        narration.setGravity(Gravity.CENTER);
        narration.setLineSpacing(0, 1.25f);
        narration.setTypeface(android.graphics.Typeface.SERIF, android.graphics.Typeface.ITALIC);
        int np = (int) (48 * dp);
        narration.setPadding(np, np, np, np);
        errorText = new TextView(ctx);
        errorText.setTextColor(0xFFFF6B6B);
        errorText.setBackgroundColor(0xAA000000);
        errorText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        errorText.setPadding((int) (8 * dp), (int) (4 * dp), (int) (8 * dp), (int) (4 * dp));
        errorText.setVisibility(View.GONE);
        skipBtn = new Button(ctx);
        skipBtn.setText("Pular \u23ED");
        skipBtn.setAllCaps(false);
        skipBtn.setAlpha(0.85f);
        skipBtn.setOnClickListener(new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                command("{\"cmd\":\"skipCutscene\"}");
            }
        });
        endText = new TextView(ctx);
        endText.setTextColor(Color.WHITE);
        endText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 34);
        endText.setGravity(Gravity.CENTER);
        endText.setPadding(p, p, p, p);
    }

    private GradientDrawable rounded(int fill, int stroke) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(12 * dp);
        d.setStroke((int) (2 * dp), stroke);
        return d;
    }

    private Button bigButton(String text, View.OnClickListener l) {
        Button b = new Button(ctx);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        b.setMinWidth((int) (180 * dp));
        b.setOnClickListener(l);
        return b;
    }

    public void setExitListener(ExitListener l) {
        exitListener = l;
    }

    /** Arquivo onde as ações Salvar/Carregar progresso gravam (um por jogo). */
    public static void setSavePath(String path) {
        try {
            NativeBridge.gameCommand(new JSONObject().put("cmd", "setSavePath").put("path", path).toString());
        } catch (Exception ignored) {
        }
    }

    /**
     * Tela de título (project.settings.title): "Jogar" começa do zero; "Continuar" aparece
     * quando existe progresso salvo. Se a tela estiver desligada, começa direto.
     */
    public String startWithTitle(final JSONObject project, final String dir, final String savePath) {
        JSONObject title = project.optJSONObject("settings") == null ? null
                : project.optJSONObject("settings").optJSONObject("title");
        setSavePath(savePath);
        if (title == null || !title.optBoolean("enabled", false)) return start("", project, dir);
        final LinearLayout screen = new LinearLayout(ctx);
        screen.setOrientation(LinearLayout.VERTICAL);
        screen.setGravity(Gravity.CENTER);
        screen.setBackgroundColor(parse(title.optString("bgColor", "#1e3a5f"), 0xFF1E3A5F));
        TextView t = new TextView(ctx);
        String tl = GameText.current(ctx, project);
        t.setText(GameText.tr(project, tl, title.optString("title", project.optString("name"))));
        t.setTextColor(Color.WHITE);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 44);
        t.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        t.setTag("titulo");
        t.setGravity(Gravity.CENTER);
        screen.addView(t);
        if (!title.optString("subtitle").isEmpty()) {
            TextView s = new TextView(ctx);
            s.setText(GameText.tr(project, tl, title.optString("subtitle")));
            s.setTextColor(0xFFDDDDDD);
            s.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
            s.setGravity(Gravity.CENTER);
            s.setPadding(0, 0, 0, (int) (24 * dp));
            screen.addView(s);
        }
        screen.addView(bigButton("Jogar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                container.removeView(screen);
                start("", project, dir);
            }
        }));
        if (savePath != null && new File(savePath).exists()) {
            screen.addView(bigButton("Continuar", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    container.removeView(screen);
                    if (start("", project, dir).isEmpty()) command("{\"cmd\":\"load\"}");
                }
            }));
        }
        container.addView(screen, new FrameLayout.LayoutParams(-1, -1));
        GameFonts.apply(screen, GameFonts.body(project, dir), GameFonts.title(project, dir));
        return "";
    }

    private static int parse(String hex, int def) {
        try {
            return Color.parseColor(hex);
        } catch (Exception e) {
            return def;
        }
    }

    /** Inicia o jogo na fase indicada ("" = fase atual do editor / fase inicial). */
    public String start(String sceneId, JSONObject project, String dir) {
        this.project = project == null ? new JSONObject() : project;
        twoPlayers = false;
        p1Device = p2Device = -1;
        JSONArray tys = this.project.optJSONArray("objectTypes");
        for (int i = 0; tys != null && i < tys.length(); i++)
            if (tys.optJSONObject(i) != null && tys.optJSONObject(i).optBoolean("player2")) twoPlayers = true;
        int q = savedQuality(ctx, this.project);
        int startLevel = q >= QUALITY_AUTO ? autoStart(ctx) : q;   // automática: começa pelo aparelho
        applyQuality(view, startLevel);
        // Volumes de quem joga e idioma (do aparelho ou escolhido antes).
        android.content.SharedPreferences sp = ctx.getSharedPreferences("motorgrafico", android.content.Context.MODE_PRIVATE);
        sound.setUserVolumes(sp.getFloat("volMusica", 1), sp.getFloat("volEfeitos", 1));
        lang = GameText.current(ctx, this.project);
        fontBody = GameFonts.body(this.project, dir);
        fontTitle = GameFonts.title(this.project, dir);
        auto = q == QUALITY_AUTO ? new AutoQuality(startLevel) : null;
        lastThermalCheck = 0;
        lastAutoSample = 0;
        activeSession = this;
        String err = NativeBridge.startPlay(sceneId == null ? "" : sceneId);
        if (!err.isEmpty()) return err;
        if (!lang.isEmpty()) command("{\"cmd\":\"language\",\"language\":" + JSONObject.quote(lang) + "}");
        view.setEditorTouch(false);
        controls.setControls(project.optJSONArray("touchControls"));
        hud.setProject(project, dir);
        hud.setLanguage(lang);
        container.addView(controls, new FrameLayout.LayoutParams(-1, -1));
        container.addView(hud, new FrameLayout.LayoutParams(-1, -1));
        uiScreens = new UiScreensView(ctx);
        uiScreens.setProject(this.project, dir);
        container.addView(uiScreens, new FrameLayout.LayoutParams(-1, -1));
        container.addView(message, new FrameLayout.LayoutParams(-1, -2, Gravity.CENTER));
        FrameLayout.LayoutParams dl = new FrameLayout.LayoutParams(-1, -2, Gravity.BOTTOM);
        int m = (int) (24 * dp);
        dl.setMargins(m, m, m, m);
        container.addView(dialogBox, dl);
        dialogBox.setVisibility(View.GONE);
        container.addView(levelUpView, new FrameLayout.LayoutParams(-1, -1));
        container.addView(endScreen, new FrameLayout.LayoutParams(-1, -1));
        endScreen.setVisibility(View.GONE);
        container.addView(stats, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL));
        stats.setVisibility(showStats ? View.VISIBLE : View.GONE);
        int gs = (int) (48 * dp);
        FrameLayout.LayoutParams gl = new FrameLayout.LayoutParams(gs, gs, Gravity.TOP | Gravity.END);
        gl.setMargins(0, (int) (8 * dp), (int) (8 * dp), 0);
        container.addView(fadeView, new FrameLayout.LayoutParams(-1, -1));
        container.addView(narration, new FrameLayout.LayoutParams(-1, -1));
        narration.setVisibility(View.GONE);
        container.addView(transitionView, new FrameLayout.LayoutParams(-1, -1));
        container.addView(errorText, new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.START));
        if (debugTools) {
            // Depurador (só ao testar pelo editor): botão 🐞 no alto, painel à esquerda.
            debugPanel = new DebugPanel(ctx);
            debugPanel.setVisibility(View.GONE);
            container.addView(debugPanel, DebugPanel.layout(dp));
            debugBtn = new android.widget.Button(ctx);
            debugBtn.setText("🐞");
            debugBtn.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    boolean show = debugPanel.getVisibility() != View.VISIBLE;
                    debugPanel.setVisibility(show ? View.VISIBLE : View.GONE);
                    if (show) debugPanel.update();
                    else debugPanel.resetGame();
                }
            });
            FrameLayout.LayoutParams bl = new FrameLayout.LayoutParams((int) (48 * dp), (int) (48 * dp), Gravity.TOP | Gravity.START);
            bl.setMargins((int) (8 * dp), (int) (8 * dp), 0, 0);
            container.addView(debugBtn, bl);
        }
        errorText.setVisibility(View.GONE);
        lastError = "";
        fadeView.setAlpha(0);
        FrameLayout.LayoutParams sl = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.END);
        sl.setMargins(0, 0, (int) (16 * dp), (int) (16 * dp));
        container.addView(skipBtn, sl);
        skipBtn.setVisibility(View.GONE);
        inCutscene = false;
        container.addView(gear, gl);
        // Tocar na tela traz de volta os botões de toque escondidos pelo uso do controle.
        container.setOnTouchListener(new View.OnTouchListener() {
            @Override
            public boolean onTouch(View v, MotionEvent e) {
                if (running && !inCutscene && controls.getVisibility() != View.VISIBLE) controls.setVisibility(View.VISIBLE);
                return false;
            }
        });
        controls.setVisibility(View.VISIBLE);
        running = true;
        shownDialogKey = "";
        handler.post(poll);
        return "";
    }

    /** Compatibilidade: iniciar só com os controles (sem HUD do projeto). */
    public String start(String sceneId, JSONArray touchControls) {
        JSONObject p = new JSONObject();
        try {
            p.put("touchControls", touchControls);
        } catch (Exception ignored) {
        }
        return start(sceneId, p, "");
    }

    public boolean isRunning() {
        return running;
    }

    public void stop() {
        if (!running) return;
        running = false;
        if (activeSession == this) activeSession = null;
        if (uiScreens != null) {
            container.removeView(uiScreens);
            uiScreens = null;
        }
        if (debugPanel != null) {
            container.removeView(debugPanel);
            container.removeView(debugBtn);
            debugPanel = null;
            debugBtn = null;
        }
        handler.removeCallbacks(poll);
        controls.releaseAll();
        container.removeView(controls);
        container.removeView(hud);
        container.removeView(message);
        container.removeView(dialogBox);
        container.removeView(levelUpView);
        container.removeView(endScreen);
        container.removeView(stats);
        container.removeView(gear);
        container.removeView(fadeView);
        container.removeView(narration);
        container.removeView(transitionView);
        container.removeView(errorText);
        container.removeView(skipBtn);
        container.setOnTouchListener(null);
        pad.releaseAll();
        pad2.releaseAll();
        hidePause(false);
        sound.stopMusic();
        sound.stopLoops();
        NativeBridge.stopPlay();
        view.setEditorTouch(true);
    }

    public void onPause() {
        controls.releaseAll();
        pad.releaseAll();
        pad2.releaseAll();
        sound.pause();
    }

    public void onResume() {
        if (running) sound.resume();
    }

    public void release() {
        stop();
        sound.release();
    }

    // ---------------------------------------------------------------- pausa e inventário

    /** Botão "voltar" do Android durante o jogo: abre/fecha a pausa. Retorna true se tratou. */
    public boolean onBackPressed() {
        if (!running) return false;
        if (pauseMenu != null) hidePause(true);
        else showPause();
        return true;
    }

    /**
     * Tecla de controle/teclado (chamar em dispatchKeyEvent da Activity). Nos menus (pausa, diálogo, fim) o
     * direcional move o foco, A confirma, B volta, Start fecha a pausa. Retorna true se usou a tecla.
     */
    public boolean handleKey(KeyEvent e) {
        if (!running) return false;
        int code = e.getKeyCode();
        boolean down = e.getAction() == KeyEvent.ACTION_DOWN, repeat = e.getRepeatCount() > 0;
        String action = InputMapper.actionFor(code);
        if (levelUpView.isShowing() && pauseMenu == null) {   // menu de subir de nível: ◀ ▶ e A/Enter
            if (down && !repeat) {
                boolean confirm = code == InputMapper.KEYCODE_BUTTON_A || code == InputMapper.KEYCODE_ENTER
                        || "jump".equals(action) || "attack".equals(action);
                levelUpView.key(action, confirm);
            }
            return action != null || code == InputMapper.KEYCODE_ENTER;
        }
        View menu = pauseMenu != null ? pauseMenu : endScreen.getVisibility() == View.VISIBLE ? endScreen
                  : dialogBox.getVisibility() == View.VISIBLE ? dialogBox : null;
        if (menu != null) {
            if (!down || repeat) return action != null && !"left".equals(action) && !"right".equals(action)
                    && !"up".equals(action) && !"down".equals(action);
            if ("pause".equals(action) && pauseMenu != null) { hidePause(true); return true; }
            if (code == InputMapper.KEYCODE_BUTTON_B && pauseMenu != null) { onBackPressed(); return true; }
            if (code == InputMapper.KEYCODE_BUTTON_A || code == InputMapper.KEYCODE_ENTER) {
                View f = menu.findFocus();
                if (f != null) f.performClick();
                else if (menu == dialogBox && dialogChoices.getChildCount() == 0) command("{\"cmd\":\"dialog\",\"choice\":-1}");
                else focusFirst(menu);
                return true;
            }
            if (action != null && !action.equals("left") && !action.equals("right") && !action.equals("up") && !action.equals("down"))
                return true;   // outros botões não vazam para o jogo
            if (menu.findFocus() == null) { focusFirst(menu); return true; }
            return false;      // direcional: o Android move o foco entre os botões
        }
        InputMapper which = padFor(e.getSource(), e.getDeviceId());
        String a = which.key(code, down, repeat);
        if (a == null) return false;
        if (a.equals("pause")) {
            if (down && !repeat) showPause();
            return true;
        }
        if (pad.takeUsed() && controls.getVisibility() == View.VISIBLE) controls.setVisibility(View.GONE);
        return true;
    }

    private float padLookX, padLookY;

    /**
     * Analógico direito -> giro por quadro (fração de tela, como o arrasto). Zona morta de 0,15 e curva ao quadrado
     * para mirar com precisão; no máximo ~3,6° por quadro (216°/s com sensibilidade 1). Puro, para o teste.
     */
    static float[] padLook(float x, float y) {
        if (Float.isNaN(x) || Float.isNaN(y) || x * x + y * y < 0.15f * 0.15f) return new float[] {0, 0};
        return new float[] {Math.signum(x) * x * x * 0.02f, Math.signum(y) * y * y * 0.02f};
    }

    /** Analógico/direcional do controle (chamar em dispatchGenericMotionEvent da Activity). */
    public boolean handleMotion(MotionEvent e) {
        if (!running || pauseMenu != null) return false;
        if ((e.getSource() & InputDevice.SOURCE_JOYSTICK) != InputDevice.SOURCE_JOYSTICK || e.getAction() != MotionEvent.ACTION_MOVE)
            return false;
        padFor(e.getSource(), e.getDeviceId()).axes(e.getAxisValue(MotionEvent.AXIS_X), e.getAxisValue(MotionEvent.AXIS_Y),
                e.getAxisValue(MotionEvent.AXIS_HAT_X), e.getAxisValue(MotionEvent.AXIS_HAT_Y));
        // Analógico direito: olhar em primeira pessoa (aplicado a cada quadro em update()).
        padLookX = e.getAxisValue(MotionEvent.AXIS_Z);
        padLookY = e.getAxisValue(MotionEvent.AXIS_RZ);
        pad2.takeUsed();
        if (pad.takeUsed() && controls.getVisibility() == View.VISIBLE) controls.setVisibility(View.GONE);
        return true;
    }

    private static boolean focusFirst(View v) {
        if (v instanceof Button && v.isShown()) {
            v.setFocusableInTouchMode(true);
            return v.requestFocus();
        }
        if (v instanceof android.view.ViewGroup) {
            android.view.ViewGroup g = (android.view.ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); i++) if (focusFirst(g.getChildAt(i))) return true;
        }
        return false;
    }

    public boolean isPaused() {
        return pauseMenu != null;
    }

    /** Abre o menu de pausa (o jogo para até "Continuar"). */
    public void showPause() {
        if (!running || pauseMenu != null) return;
        command("{\"cmd\":\"pause\",\"on\":true}");
        controls.releaseAll();
        pad.releaseAll();
        pad2.releaseAll();
        pauseMenu = overlay();
        pauseMenu.addView(title("Pausa"));
        pauseMenu.addView(bigButton("Continuar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                hidePause(true);
            }
        }));
        pauseMenu.addView(bigButton("Inventário", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                showInventory();
            }
        }));
        JSONArray qs = lastHud.optJSONArray("quests");
        if (qs != null && qs.length() > 0) pauseMenu.addView(bigButton("Missões", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                showQuests();
            }
        }));
        pauseMenu.addView(bigButton("Qualidade gráfica e FPS", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                showOptions(ctx, view, project, new Runnable() {
                    @Override
                    public void run() {
                        stats.setVisibility(showStats ? View.VISIBLE : View.GONE);
                    }
                });
            }
        }));
        pauseMenu.addView(bigButton("Som e idioma", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                showSoundOptions();
            }
        }));
        pauseMenu.addView(bigButton("Recomeçar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                hidePause(true);
                command("{\"cmd\":\"restart\"}");
            }
        }));
        if (exitListener != null) {
            pauseMenu.addView(bigButton("Sair", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    hidePause(false);
                    exitListener.onExit();
                }
            }));
        }
        container.addView(pauseMenu, new FrameLayout.LayoutParams(-1, -1));
    }

    private void hidePause(boolean resume) {
        if (pauseMenu == null) return;
        container.removeView(pauseMenu);
        pauseMenu = null;
        if (resume) command("{\"cmd\":\"pause\",\"on\":false}");
    }

    private LinearLayout overlay() {
        LinearLayout box = new LinearLayout(ctx);
        box.setOrientation(LinearLayout.VERTICAL);
        box.setGravity(Gravity.CENTER);
        box.setBackgroundColor(0xD9000000);
        box.setClickable(true);   // não deixa o toque passar para o jogo
        return box;
    }

    private TextView title(String text) {
        TextView t = new TextView(ctx);
        t.setText(text);
        t.setTextColor(Color.WHITE);
        t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 34);
        t.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        t.setGravity(Gravity.CENTER);
        t.setPadding(0, 0, 0, (int) (16 * dp));
        return t;
    }

    /** Diário de missões (dentro da pausa): nome, descrição e objetivos com contador. */
    private void showQuests() {
        if (pauseMenu == null) return;
        pauseMenu.removeAllViews();
        pauseMenu.addView(title("Missões"));
        LinearLayout list = new LinearLayout(ctx);
        list.setOrientation(LinearLayout.VERTICAL);
        JSONArray qs = lastHud.optJSONArray("quests");
        for (int i = 0; qs != null && i < qs.length(); i++) {
            JSONObject q = qs.optJSONObject(i);
            boolean done = q.optBoolean("done");
            TextView n = new TextView(ctx);
            n.setText((done ? "✔ " : "• ") + q.optString("name") + (done ? "  (concluída)" : ""));
            n.setTextColor(done ? 0xFF9BE59B : 0xFFFFFFFF);
            n.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
            n.setPadding(0, (int) (10 * dp), 0, 0);
            list.addView(n);
            StringBuilder b = new StringBuilder();
            if (!q.optString("description").isEmpty()) b.append(q.optString("description"));
            JSONArray ob = q.optJSONArray("objectives");
            for (int k = 0; ob != null && k < ob.length(); k++) {
                JSONObject o = ob.optJSONObject(k);
                if (b.length() > 0) b.append('\n');
                b.append(o.optBoolean("done") ? "   ✔ " : "   ○ ").append(o.optString("text")).append(": ")
                        .append((long) o.optDouble("value")).append(" / ").append((long) o.optDouble("target"));
            }
            if (b.length() > 0) {
                TextView dsc = new TextView(ctx);
                dsc.setText(b.toString());
                dsc.setTextColor(0xFFCCCCCC);
                dsc.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
                list.addView(dsc);
            }
        }
        ScrollView sv = new ScrollView(ctx);
        sv.addView(list);
        pauseMenu.addView(sv, new LinearLayout.LayoutParams((int) (520 * dp), 0, 1));
        pauseMenu.addView(bigButton("Voltar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                container.removeView(pauseMenu);
                pauseMenu = null;
                showPause();
            }
        }));
    }

    /** Inventário (dentro da pausa): ícone, nome, quantidade; Usar e Equipar/Desequipar. */
    private void showInventory() {
        if (pauseMenu == null) return;
        pauseMenu.removeAllViews();
        pauseMenu.addView(title("Inventário"));
        if (lastHud.optBoolean("rpg")) {   // atributos do personagem (RPG)
            TextView st = new TextView(ctx);
            st.setText("Nv " + lastHud.optInt("level") + "  " + lastHud.optString("className") + "   ATQ " + lastHud.optInt("atk")
                    + "   DEF " + lastHud.optInt("def") + "   CRIT " + lastHud.optDouble("crit") + "%   Vida "
                    + (int) lastHud.optDouble("maxHealth") + "   MP " + lastHud.optInt("maxMp"));
            st.setTextColor(0xFFBFD8FF);
            st.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
            pauseMenu.addView(st);
        }
        LinearLayout list = new LinearLayout(ctx);
        list.setOrientation(LinearLayout.VERTICAL);
        JSONArray items = sortedItems(lastHud.optJSONArray("items"));
        if (items == null || items.length() == 0) {
            TextView t = new TextView(ctx);
            t.setText("Nenhum item ainda.");
            t.setTextColor(0xFFCCCCCC);
            t.setTextSize(TypedValue.COMPLEX_UNIT_SP, 18);
            t.setGravity(Gravity.CENTER);
            list.addView(t);
        }
        for (int i = 0; items != null && i < items.length(); i++) {
            final JSONObject it = items.optJSONObject(i);
            LinearLayout row = new LinearLayout(ctx);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            int pad = (int) (8 * dp);
            row.setPadding(pad, pad / 2, pad, pad / 2);
            ImageView icon = new ImageView(ctx);
            android.graphics.Bitmap bmp = hud.itemIcon(it.optString("id"));
            if (bmp != null) icon.setImageBitmap(bmp);
            icon.setScaleType(ImageView.ScaleType.FIT_CENTER);
            row.addView(icon, new LinearLayout.LayoutParams((int) (40 * dp), (int) (40 * dp)));
            TextView name = new TextView(ctx);
            if (it.optBoolean("loot")) {
                // Item gerado: nome na cor da raridade, nível/raridade, atributos e comparação com o equipado.
                if (bmp == null) {
                    icon.setImageDrawable(null);
                }
                String cmp = "";
                if (it.has("better")) {
                    double b = it.optDouble("better");
                    cmp = b > 0.5 ? "   ▲ melhor que o equipado" : b < -0.5 ? "   ▼ pior que o equipado" : "   = parecido";
                }
                android.text.SpannableStringBuilder sb = new android.text.SpannableStringBuilder();
                int c = parse(it.optString("color", "#ffffff"), Color.WHITE);
                sb.append(it.optString("icon")).append(" ").append(it.optString("name"));
                sb.setSpan(new android.text.style.ForegroundColorSpan(c), 0, sb.length(), 0);
                sb.setSpan(new android.text.style.StyleSpan(android.graphics.Typeface.BOLD), 0, sb.length(), 0);
                if (it.optBoolean("equipped")) sb.append("  (equipado)");
                int s0 = sb.length();
                sb.append("\n").append(it.optString("rarityName")).append(" · nível ").append(String.valueOf(it.optInt("level")))
                        .append("   ").append(it.optString("stats"));
                sb.setSpan(new android.text.style.RelativeSizeSpan(0.75f), s0, sb.length(), 0);
                sb.setSpan(new android.text.style.ForegroundColorSpan(0xFFCFC6B4), s0, sb.length(), 0);
                if (!cmp.isEmpty()) {
                    int c0 = sb.length();
                    sb.append(cmp);
                    sb.setSpan(new android.text.style.RelativeSizeSpan(0.75f), c0, sb.length(), 0);
                    sb.setSpan(new android.text.style.ForegroundColorSpan(cmp.contains("▲") ? 0xFF7DFF9A
                            : cmp.contains("▼") ? 0xFFFF7A7A : 0xFFCCCCCC), c0, sb.length(), 0);
                }
                name.setText(sb);
            } else {
                name.setText(it.optString("name") + "  ×" + it.optInt("count") + (it.optBoolean("equipped") ? "  (equipado)" : "")
                        + (it.optString("stats").isEmpty() ? "" : "\n" + it.optString("stats")));
            }
            name.setTextColor(Color.WHITE);
            name.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
            name.setPadding(pad, 0, pad, 0);
            row.addView(name, new LinearLayout.LayoutParams(0, -2, 1));
            if (it.optBoolean("usable")) {
                row.addView(smallButton("Usar", new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        itemCommand("useItem", it.optString("id"), true);
                    }
                }));
            }
            if (!it.optString("slot").isEmpty()) {
                final boolean eq = it.optBoolean("equipped");
                row.addView(smallButton(eq ? "Desequipar" : "Equipar", new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        itemCommand("equip", it.optString("id"), !eq);
                    }
                }));
            }
            if (it.optBoolean("loot") && !it.optBoolean("equipped")) {
                row.addView(smallButton("Vender " + it.optInt("price") + "◉", new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        itemCommand("sell", it.optString("id"), true);
                    }
                }));
            }
            list.addView(row);
        }
        ScrollView sv = new ScrollView(ctx);
        sv.addView(list);
        pauseMenu.addView(sv, new LinearLayout.LayoutParams((int) (520 * dp), 0, 1));
        pauseMenu.addView(bigButton("Voltar", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                container.removeView(pauseMenu);
                pauseMenu = null;
                showPause();   // continua pausado: volta ao menu
            }
        }));
    }

    /** Inventário: equipados primeiro, depois do mais raro ao comum (itens comuns do projeto no fim). */
    private static JSONArray sortedItems(JSONArray in) {
        if (in == null) return null;
        java.util.List<JSONObject> l = new java.util.ArrayList<>();
        for (int i = 0; i < in.length(); i++) if (in.optJSONObject(i) != null) l.add(in.optJSONObject(i));
        java.util.Collections.sort(l, new java.util.Comparator<JSONObject>() {
            @Override
            public int compare(JSONObject a, JSONObject b) {
                int ea = a.optBoolean("equipped") ? 1 : 0, eb = b.optBoolean("equipped") ? 1 : 0;
                if (ea != eb) return eb - ea;
                int ra = a.optBoolean("loot") ? a.optInt("rarity") : -1, rb = b.optBoolean("loot") ? b.optInt("rarity") : -1;
                if (ra != rb) return rb - ra;
                return Integer.compare(b.optInt("level"), a.optInt("level"));
            }
        });
        JSONArray out = new JSONArray();
        for (JSONObject o : l) out.put(o);
        return out;
    }

    private Button smallButton(String text, View.OnClickListener l) {
        Button b = new Button(ctx);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        b.setOnClickListener(l);
        return b;
    }

    private void itemCommand(String cmd, String id, boolean on) {
        try {
            JSONObject c = new JSONObject().put("cmd", cmd).put("item", id).put("on", on);
            NativeBridge.gameCommand(c.toString());
        } catch (Exception ignored) {
        }
        update();          // atualiza os dados (quantidade, equipado) mesmo pausado
        showInventory();
    }

    // ---------------------------------------------------------------- vídeo em tela cheia

    private FrameLayout videoBox;

    /** Toca um vídeo por cima do jogo (que fica pausado); no fim, ao pular ou se não abrir, o jogo continua. */
    private void playVideo(String file, boolean skippable) {
        if (videoBox != null) return;
        controls.releaseAll();
        pad.releaseAll();
        pad2.releaseAll();
        sound.pause();
        videoBox = new FrameLayout(ctx);
        videoBox.setBackgroundColor(Color.BLACK);
        videoBox.setClickable(true);   // toques não vão para o jogo
        final android.widget.VideoView vv = new android.widget.VideoView(ctx);
        videoBox.addView(vv, new FrameLayout.LayoutParams(-1, -1, Gravity.CENTER));
        final Runnable finish = new Runnable() {
            @Override
            public void run() {
                if (videoBox == null) return;
                vv.stopPlayback();
                container.removeView(videoBox);
                videoBox = null;
                sound.resume();
                command("{\"cmd\":\"pause\",\"on\":false}");
            }
        };
        if (skippable) {
            android.widget.Button skip = new android.widget.Button(ctx);
            skip.setText("Pular ›");
            skip.setAllCaps(false);
            skip.setOnClickListener(new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    finish.run();
                }
            });
            FrameLayout.LayoutParams sl = new FrameLayout.LayoutParams(-2, -2, Gravity.BOTTOM | Gravity.END);
            sl.setMargins(0, 0, (int) (16 * dp), (int) (16 * dp));
            videoBox.addView(skip, sl);
        }
        vv.setOnCompletionListener(new android.media.MediaPlayer.OnCompletionListener() {
            @Override
            public void onCompletion(android.media.MediaPlayer mp) {
                finish.run();
            }
        });
        vv.setOnErrorListener(new android.media.MediaPlayer.OnErrorListener() {
            @Override
            public boolean onError(android.media.MediaPlayer mp, int what, int extra) {
                finish.run();   // formato que o aparelho não toca: segue o jogo
                return true;
            }
        });
        container.addView(videoBox, new FrameLayout.LayoutParams(-1, -1));
        vv.setVideoPath(file);
        vv.start();
    }

    private void command(String json) {
        NativeBridge.gameCommand(json);
        update();
    }

    /** Ação "Vibrar o aparelho": sem vibrador (ou sem permissão) não faz nada. */
    @SuppressWarnings("deprecation")
    private void vibrate(int ms) {
        try {
            android.os.Vibrator v = (android.os.Vibrator) ctx.getSystemService(Context.VIBRATOR_SERVICE);
            if (v != null && v.hasVibrator()) v.vibrate(Math.max(1, Math.min(2000, ms)));
        } catch (RuntimeException ignored) {
            // aparelho sem vibração ou permissão negada
        }
    }

    private void update() {
        JSONObject g;
        try {
            g = new JSONObject(NativeBridge.pollGame());
        } catch (Exception e) {
            return;
        }
        if (!g.optBoolean("playing")) return;
        boolean fp = g.optBoolean("firstPerson");
        controls.setFirstPerson(fp);
        if (fp) {
            float[] d = padLook(padLookX, padLookY);
            if (d[0] != 0 || d[1] != 0) NativeBridge.gameCommand("{\"cmd\":\"look\",\"dx\":" + d[0] + ",\"dy\":" + d[1] + "}");
        }
        JSONArray sounds = g.optJSONArray("sounds");
        for (int i = 0; sounds != null && i < sounds.length(); i++) {
            JSONObject so = sounds.optJSONObject(i);
            if (so != null) sound.play(so.optString("file"), (float) so.optDouble("vol", 1), (float) so.optDouble("pan", 0));
            else sound.play(sounds.optString(i));
        }
        sound.updateLoops(g.optJSONArray("loops"));
        JSONArray vib = g.optJSONArray("vibrate");
        if (vib != null && vib.length() > 0) vibrate(vib.optInt(vib.length() - 1, 60));
        sound.setBuses(g.optJSONArray("buses"));
        sound.setMusic(g.optString("music", ""), (float) g.optDouble("musicFade", 0));
        sound.setEffect(g.optString("audioEffect", ""));
        JSONObject video = g.optJSONObject("video");
        if (video != null) playVideo(video.optString("file"), video.optBoolean("skippable", true));
        String err = g.optString("error", "");
        if (!err.isEmpty() && !err.equals(lastError)) {
            errorText.setText(err);
            errorText.setVisibility(View.VISIBLE);
            errorUntil = System.currentTimeMillis() + 6000;
        }
        lastError = err;
        if (errorText.getVisibility() == View.VISIBLE && System.currentTimeMillis() > errorUntil) errorText.setVisibility(View.GONE);
        hud.setData(g.optJSONObject("hud"));
        hud.setMinimap(g.optJSONObject("minimap"));
        hud.addPops(g.optJSONArray("pops"));
        JSONObject hj = g.optJSONObject("hud");
        if (hj != null) controls.setSkillState(hj.optJSONArray("skills"));
        if (g.optJSONObject("hud") != null) lastHud = g.optJSONObject("hud");
        // Cutscene: sem botões de toque (o jogador não controla), "Pular" se puder; escurecer a tela.
        boolean cs = g.optBoolean("cutscene");
        if (cs != inCutscene) {
            inCutscene = cs;
            controls.releaseAll();
            pad.releaseAll();
        pad2.releaseAll();
            controls.setVisibility(cs ? View.GONE : View.VISIBLE);
            gear.setVisibility(cs ? View.GONE : View.VISIBLE);
        }
        skipBtn.setVisibility(cs && g.optBoolean("cutsceneSkippable") ? View.VISIBLE : View.GONE);
        fadeView.setAlpha((float) g.optDouble("fade", 0));
        JSONObject tr = g.optJSONObject("transition");
        transitionActive = tr != null && !"none".equals(tr.optString("type", "none"));
        if (tr != null) transitionView.set(tr.optString("type", "none"), (float) tr.optDouble("amount", 0),
                (float) tr.optDouble("cx", 0.5), (float) tr.optDouble("cy", 0.5),
                parse(tr.optString("color", "#000000"), Color.BLACK), tr.optBoolean("closing"));
        fadeView.setBackgroundColor(parse(g.optString("fadeColor", "#000000"), Color.BLACK));

        JSONArray msgs = g.optJSONArray("messages");
        StringBuilder m = new StringBuilder();
        if (msgs != null) for (int i = 0; i < msgs.length(); i++) m.append(msgs.optString(i)).append('\n');
        // Cutscene com a tela escurecida: o texto vira narração, centralizada por cima do escuro.
        boolean narrate = cs && g.optDouble("fade", 0) > 0.5 && m.length() > 0;
        narration.setText(narrate ? m.toString().trim() : "");
        narration.setVisibility(narrate ? View.VISIBLE : View.GONE);
        message.setText(m.toString().trim());
        message.setVisibility(m.length() > 0 && !narrate ? View.VISIBLE : View.GONE);

        if (uiScreens != null) uiScreens.update(g.optJSONArray("screens"));
        if (debugPanel != null && debugPanel.getVisibility() == View.VISIBLE) debugPanel.update();
        GameFonts.apply(container, fontBody, fontTitle);   // diálogos, menus, mensagens (só muda o que ainda não tem)
        JSONObject st = g.optJSONObject("stats");
        // Qualidade automática: mede o FPS e troca o nível quando precisa (fora de pausas, menus e diálogos).
        if (auto != null && st != null && !g.optBoolean("paused") && g.optJSONObject("dialog") == null) {
            long now = android.os.SystemClock.uptimeMillis();
            float dt = lastAutoSample == 0 ? 0 : (now - lastAutoSample) / 1000f;
            lastAutoSample = now;
            int nq = auto.sample((float) st.optDouble("fps"), Math.min(dt, 0.5f));
            if (nq >= 0) applyQuality(view, nq);
            // Temperatura (Android 10+), a cada 5 s: aparelho quente desce a qualidade antes de travar.
            if (now - lastThermalCheck > 5000) {
                lastThermalCheck = now;
                int tq = auto.cap(DeviceTier.thermalCap(DeviceInfo.thermalStatus(ctx)));
                if (tq >= 0) applyQuality(view, tq);
            }
        }
        if (showStats && st != null) {
            stats.setText(String.format(java.util.Locale.US, "%.0f FPS · engine %.1f ms · lógica %.1f ms · %d chamadas · %d quads · %d objetos%s",
                    st.optDouble("fps"), st.optDouble("workMs"), st.optDouble("stepMs"), st.optInt("drawCalls"),
                    st.optInt("quads"), st.optInt("instances"),
                    auto == null ? "" : " · qualidade auto: " + new String[]{"baixa", "média", "alta"}[auto.level()]
                            + (autoReason.isEmpty() ? "" : " (" + autoReason + ")")));
        }
        updateDialog(g.optJSONObject("dialog"));
        updateEnd(g.optBoolean("ended"), g.optString("endedText"));
        JSONObject lu = g.optJSONObject("levelUp");
        if (lu != null && !levelUpView.isShowing()) {   // o jogo pausou: solta os botões e o joystick
            controls.releaseAll();
            pad.releaseAll();
        pad2.releaseAll();
        }
        levelUpView.update(lu);
    }

    private void updateDialog(JSONObject d) {
        if (d == null) {
            dialogBox.setVisibility(View.GONE);
            shownDialogKey = "";
            return;
        }
        String key = d.optString("id") + "|" + d.optInt("line") + "|" + d.optString("text") + "|" + d.optBoolean("last")
                + "|" + d.optJSONArray("choices");
        dialogBox.setVisibility(View.VISIBLE);
        controls.releaseAll();
        if (key.equals(shownDialogKey)) return;
        shownDialogKey = key;
        dialogSpeaker.setText(d.optString("speaker"));
        dialogSpeaker.setVisibility(d.optString("speaker").isEmpty() ? View.GONE : View.VISIBLE);
        JSONArray ch = d.optJSONArray("choices");
        dialogChoices.removeAllViews();
        boolean hasChoices = ch != null && ch.length() > 0;
        dialogText.setText(RichText.parse(d.optString("text") + (hasChoices ? "" : "   ▼")));
        for (int i = 0; hasChoices && i < ch.length(); i++) {
            final int idx = i;
            Button b = bigButton(ch.optString(i), new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    command("{\"cmd\":\"dialog\",\"choice\":" + idx + "}");
                }
            });
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-2, -2);
            lp.setMargins(0, (int) (8 * dp), (int) (8 * dp), 0);
            dialogChoices.addView(b, lp);
        }
    }

    private void updateEnd(boolean ended, String text) {
        if (!ended) {
            endScreen.setVisibility(View.GONE);
            return;
        }
        if (endScreen.getVisibility() == View.VISIBLE) return;
        controls.releaseAll();
        endScreen.removeAllViews();
        endText.setText(text.isEmpty() ? "Fim" : text);
        endScreen.addView(endText);
        endScreen.addView(bigButton("Jogar de novo", new View.OnClickListener() {
            @Override
            public void onClick(View v) {
                command("{\"cmd\":\"restart\"}");
            }
        }));
        if (exitListener != null) {
            endScreen.addView(bigButton("Sair", new View.OnClickListener() {
                @Override
                public void onClick(View v) {
                    exitListener.onExit();
                }
            }));
        }
        endScreen.setVisibility(View.VISIBLE);
        endScreen.bringToFront();
    }
}
