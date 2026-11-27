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
        Integer id = ids.get(path);
        if (id == null) {
            id = pool.load(path, 1);
            ids.put(path, id);
        }
        if (loaded.contains(id)) pool.play(id, 1, 1, 1, 0, 1);
        else playWhenLoaded.add(id);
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
    }

    public void resume() {
        if (music != null) music.start();
    }

    public void release() {
        stopMusic();
        pool.release();
    }
}
