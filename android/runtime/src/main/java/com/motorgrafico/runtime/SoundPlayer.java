package com.motorgrafico.runtime;

import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.media.SoundPool;
import android.util.Log;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;

/** Efeitos sonoros (SoundPool) e música de fundo em loop (MediaPlayer). */
public class SoundPlayer {
    private final SoundPool pool;
    private final Map<String, Integer> ids = new HashMap<>();
    private final Set<Integer> loaded = new HashSet<>();
    private final Set<Integer> playWhenLoaded = new HashSet<>();
    private MediaPlayer music;
    private String musicPath = "";

    public SoundPlayer() {
        AudioAttributes attrs = new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION)
                .build();
        pool = new SoundPool.Builder().setMaxStreams(8).setAudioAttributes(attrs).build();
        pool.setOnLoadCompleteListener(new SoundPool.OnLoadCompleteListener() {
            @Override
            public void onLoadComplete(SoundPool p, int sampleId, int status) {
                if (status != 0) return;
                loaded.add(sampleId);
                if (playWhenLoaded.remove(sampleId)) p.play(sampleId, 1, 1, 1, 0, 1);
            }
        });
    }

    /** Carrega antes de precisar (evita o atraso do primeiro toque). */
    public void preload(String path) {
        if (!ids.containsKey(path)) ids.put(path, pool.load(path, 1));
    }

    public void play(String path) {
        play(path, 1, 0);
    }

    /** Volume dos dois lados a partir do volume (0..1) e do lado (-1 esquerda .. 1 direita). */
    static float[] stereo(float vol, float pan) {
        pan = Math.max(-1, Math.min(1, pan));
        vol = Math.max(0, Math.min(1, vol));
        return new float[]{vol * Math.min(1, 1 - pan), vol * Math.min(1, 1 + pan)};
    }

    /** Som posicional: volume e lado vêm do motor (distância e posição). */
    public void play(String path, float vol, float pan) {
        Integer id = ids.get(path);
        if (id == null) {
            id = pool.load(path, 1);
            ids.put(path, id);
        }
        float[] lr = stereo(vol, pan);
        if (loaded.contains(id)) pool.play(id, lr[0], lr[1], 1, 0, 1);
        else playWhenLoaded.add(id);
    }

    // ---------------------------------------------------------------- sons ambiente em loop
    private final Map<Integer, Integer> loopStreams = new HashMap<>();   // uid do objeto -> stream

    /** Lista do motor ([{id, file, vol, pan}]): começa os novos, ajusta volume/lado, para os que saíram. */
    public void updateLoops(org.json.JSONArray list) {
        Set<Integer> seen = new HashSet<>();
        for (int i = 0; list != null && i < list.length(); i++) {
            org.json.JSONObject o = list.optJSONObject(i);
            if (o == null) continue;
            int uid = o.optInt("id");
            String path = o.optString("file");
            float[] lr = stereo((float) o.optDouble("vol", 0), (float) o.optDouble("pan", 0));
            seen.add(uid);
            Integer stream = loopStreams.get(uid);
            if (stream != null) {
                pool.setVolume(stream, lr[0], lr[1]);
                continue;
            }
            Integer id = ids.get(path);
            if (id == null) {
                id = pool.load(path, 1);
                ids.put(path, id);
            }
            if (!loaded.contains(id)) continue;   // começa quando terminar de carregar
            int s = pool.play(id, lr[0], lr[1], 0, -1, 1);
            if (s != 0) loopStreams.put(uid, s);
        }
        for (java.util.Iterator<Map.Entry<Integer, Integer>> it = loopStreams.entrySet().iterator(); it.hasNext(); ) {
            Map.Entry<Integer, Integer> e = it.next();
            if (!seen.contains(e.getKey())) {
                pool.stop(e.getValue());
                it.remove();
            }
        }
    }

    public void stopLoops() {
        for (int s : loopStreams.values()) pool.stop(s);
        loopStreams.clear();
    }

    public void setMusic(String path) {
        if (path == null) path = "";
        if (path.equals(musicPath)) return;
        stopMusic();
        musicPath = path;
        if (path.isEmpty()) return;
        try {
            music = new MediaPlayer();
            music.setDataSource(path);
            music.setLooping(true);
            music.setVolume(0.6f, 0.6f);
            music.prepare();
            music.start();
        } catch (Exception e) {
            Log.w("MotorGrafico", "Música não tocou: " + path, e);
            stopMusic();
        }
    }

    public void stopMusic() {
        if (music != null) {
            try {
                music.stop();
            } catch (IllegalStateException ignored) {
            }
            music.release();
            music = null;
        }
        musicPath = "";
    }

    public void pause() {
        if (music != null && music.isPlaying()) music.pause();
        pool.autoPause();
    }

    public void resume() {
        if (music != null) music.start();
        pool.autoResume();
    }

    public void release() {
        stopLoops();
        stopMusic();
        pool.release();
    }
}
