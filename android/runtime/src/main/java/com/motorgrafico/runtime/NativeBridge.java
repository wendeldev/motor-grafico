package com.motorgrafico.runtime;

/**
 * Ponte JNI para o núcleo C++ (engine/src/api/JniBridge.cpp).
 *
 * Esta classe não usa nenhuma API do Android de propósito: ela também é carregada
 * numa JVM de desktop nos testes (engine/tests/jni) para validar a ponte.
 * Strings de retorno vazias significam sucesso; caso contrário, contêm a mensagem de erro.
 * Os dados do projeto trafegam como JSON.
 */
public final class NativeBridge {
    static {
        System.loadLibrary("motorgrafico");
    }

    private NativeBridge() {}

    public static final int TOUCH_DOWN = 0;
    public static final int TOUCH_MOVE = 1;
    public static final int TOUCH_UP = 2;
    public static final int TOUCH_CANCEL = 3;

    // Projeto
    public static native String createProject(String dir, String name);
    public static native String createDemo(String dir);
    /** Projeto já jogável a partir de um modelo: "platform", "topdown" ou "3d" (arquivos do exemplo já copiados). */
    public static native String createTemplate(String dir, String kind, String name);
    /** Assistente: frase -> plano JSON (summary, style, files [{from (em assets/biblioteca), to (no projeto)}]...). */
    public static native String assistantPlan(String text, String defaultStyle);
    /** Blueprint: {nodes, categories}; conferência [{level,node,message}]; exemplos [{id,name,help,blueprint}]. */
    /** Estúdio de Criação: pedido JSON {"acao": "plano"|"gerar"|"importar"|...} (ver EngineApi::studio). */
    public static native String studio(String json);
    public static native String blueprintCatalog();
    public static native String blueprintCheck(String blueprintJson, String allBlueprintsJson);
    public static native String blueprintExamples();
    /** Conserta o que der: {blueprint, fixes:[frases]}. */
    public static native String blueprintRepair(String blueprintJson);
    /** Cria o jogo do plano (arquivos do exemplo e do plano já copiados) e o abre no editor. "" = ok. */
    public static native String createAssistant(String dir, String planJson, String name);
    public static native String openProject(String dir);
    public static native String saveProject();
    public static native String getProject();

    /** Projeto sem os tiles das fases e o relevo (bem menor); setProject recoloca essas partes. */
    public static native String getProjectLite();
    public static native String setProject(String json);
    public static native String catalog();

    // Editor
    public static native String command(String json);
    public static native void touch(int action, int pointerId, float x, float y);

    // Superfície GL (chamar na thread do GLSurfaceView)
    public static native String surfaceCreated();
    public static native void surfaceChanged(int width, int height, float density);
    public static native void drawFrame();

    // Jogo
    public static native String startPlay(String sceneId);
    public static native void stopPlay();
    public static native void setInput(String action, boolean down);
    /** Analógico (joystick virtual / controle): x direita, y baixo, -1 a 1; o comprimento é a intensidade. */
    public static native void setAxis(float x, float y);
    public static native String pollGame();
    /** Comandos do jogo: {"cmd":"dialog","choice":n|-1}, load, save, hasSave, restart, setSavePath. */
    public static native String gameCommand(String json);

    // Utilidades
    public static native String imageInfo(String path);
}
