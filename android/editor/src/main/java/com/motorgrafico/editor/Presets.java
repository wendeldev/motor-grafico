package com.motorgrafico.editor;

import org.json.JSONArray;
import org.json.JSONObject;

/**
 * Modelos prontos de objetos (mesma lógica de addPresetType no C++).
 * Cada modelo já vem com os comportamentos configurados com valores padrão do catálogo.
 */
public final class Presets {
    private Presets() {}

    public static final String[] IDS = {"platformPlayer", "topdownPlayer", "enemy", "collectible", "solidBlock", "decoration", "physicsBox", "physicsBall"};
    public static final String[] LABELS = {
            "Personagem de plataforma (anda, pula, ataca, câmera)",
            "Personagem visto de cima (8 direções, 2.5D)",
            "Inimigo (patrulha, persegue, causa dano)",
            "Coletável (moeda, item — use uma regra de evento)",
            "Bloco sólido",
            "Decoração / gatilho (sem comportamento)",
            "Caixa com física (cai, tomba, o herói empurra)",
            "Bola com física (rola e quica)"};

    public static JSONObject create(JSONObject project, String preset, String name) {
        JSONObject t = new JSONObject();
        Proj.put(t, "id", Proj.nextId(project, "type"));
        Proj.put(t, "name", name);
        Proj.put(t, "sheet", "");
        Proj.put(t, "frame", 0);
        Proj.put(t, "scale", 1.0);
        Proj.put(t, "anims", new JSONObject());
        Proj.put(t, "vars", new JSONObject());
        JSONArray bs = new JSONArray();
        int w = 16, h = 16;
        switch (preset) {
            case "platformPlayer":
                w = 18; h = 28;
                bs.put(Proj.newBlock("behaviors", "platformer"));
                bs.put(Proj.newBlock("behaviors", "health"));
                bs.put(Proj.newBlock("behaviors", "meleeAttack"));
                bs.put(Proj.newBlock("behaviors", "cameraFollow"));
                break;
            case "topdownPlayer":
                w = 18; h = 14;
                bs.put(Proj.newBlock("behaviors", "topdown"));
                bs.put(Proj.newBlock("behaviors", "health"));
                bs.put(Proj.newBlock("behaviors", "meleeAttack"));
                bs.put(Proj.newBlock("behaviors", "cameraFollow"));
                break;
            case "enemy": {
                w = 24; h = 18;
                bs.put(Proj.newBlock("behaviors", "enemyAI"));
                JSONObject hp = Proj.newBlock("behaviors", "health");
                Proj.put(hp, "team", "enemy");
                Proj.put(hp, "max", 2);
                Proj.put(hp, "invulnTime", 0.3);
                bs.put(hp);
                break;
            }
            case "collectible":
                w = 14; h = 14;
                break;
            case "solidBlock":
                w = 32; h = 32;
                bs.put(Proj.newBlock("behaviors", "solid"));
                break;
            case "physicsBox": {
                w = 32; h = 32;
                bs.put(Proj.newBlock("behaviors", "physics"));
                break;
            }
            case "physicsBall": {
                w = 24; h = 24;
                JSONObject b = Proj.newBlock("behaviors", "physics");
                Proj.put(b, "shape", "circle");
                Proj.put(b, "bounce", 0.6);
                bs.put(b);
                break;
            }
            default:
                break;
        }
        Proj.put(t, "w", w);
        Proj.put(t, "h", h);
        Proj.put(t, "behaviors", bs);
        Proj.list(project, "objectTypes").put(t);
        return t;
    }
}
