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
    private MediaPlayer music, fading;
    private String musicPath = "";
    /** Canais do jogo (regras) e do jogador (opções): geral, música e efeitos. */
    private float gameMaster = 1, gameMusic = 1, gameSfx = 1, userMusic = 1, userSfx = 1;
    private float musicLevel = 1;   // 0..1 durante a troca suave
    private final android.os.Handler handler = new android.os.Handler(android.os.Looper.getMainLooper());
    private String effect = "";
    private android.media.audiofx.AudioEffect fx;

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
        float[] lr = stereo(vol * sfxGain(), pan);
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
            float[] lr = stereo((float) o.optDouble("vol", 0) * sfxGain(), (float) o.optDouble("pan", 0));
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

    private float sfxGain() {
        return gameMaster * gameSfx * userSfx;
    }

    private float musicGain() {
        return 0.6f * gameMaster * gameMusic * userMusic;
    }

    /** Canais vindos do motor: [geral, música, efeitos]. */
    public void setBuses(org.json.JSONArray b) {
        if (b == null || b.length() < 3) return;
        gameMaster = (float) b.optDouble(0, 1);
        gameMusic = (float) b.optDouble(1, 1);
        gameSfx = (float) b.optDouble(2, 1);
        applyMusicVolume();
    }

    /** Volumes escolhidos por quem joga (opções do jogo). */
    public void setUserVolumes(float musicV, float sfxV) {
        userMusic = musicV;
        userSfx = sfxV;
        applyMusicVolume();
    }

    private void applyMusicVolume() {
        if (music != null) {
            float v = musicGain() * musicLevel;
            music.setVolume(v, v);
        }
    }

    public void setMusic(String path) {
        setMusic(path, 0);
    }

    /** Troca a música; com fadeSeconds > 0 a atual some enquanto a nova entra. */
    public void setMusic(String path, float fadeSeconds) {
        if (path == null) path = "";
        if (path.equals(musicPath)) return;
        final MediaPlayer old = music;
        music = null;
        musicPath = path;
        if (old != null) {
            if (fadeSeconds > 0.05f) fadeOut(old, fadeSeconds);
            else releasePlayer(old);
        }
        if (path.isEmpty()) return;
        try {
            music = new MediaPlayer();
            music.setDataSource(path);
            music.setLooping(true);
            music.prepare();
            musicLevel = fadeSeconds > 0.05f ? 0 : 1;
            applyMusicVolume();
            music.start();
            attachEffect();
            if (fadeSeconds > 0.05f) fadeIn(fadeSeconds);
        } catch (Exception e) {
            Log.w("MotorGrafico", "Música não tocou: " + path, e);
            if (music != null) releasePlayer(music);
            music = null;
            musicPath = "";
        }
    }

    private void fadeIn(final float seconds) {
        final long t0 = android.os.SystemClock.uptimeMillis();
        handler.post(new Runnable() {
            @Override
            public void run() {
                if (music == null) return;
                musicLevel = Math.min(1, (android.os.SystemClock.uptimeMillis() - t0) / (seconds * 1000f));
                applyMusicVolume();
                if (musicLevel < 1) handler.postDelayed(this, 50);
            }
        });
    }

    private void fadeOut(final MediaPlayer p, final float seconds) {
        if (fading != null) releasePlayer(fading);
        fading = p;
        final long t0 = android.os.SystemClock.uptimeMillis();
        final float start = musicGain() * musicLevel;
        handler.post(new Runnable() {
            @Override
            public void run() {
                if (fading != p) return;
                float k = 1 - Math.min(1, (android.os.SystemClock.uptimeMillis() - t0) / (seconds * 1000f));
                try {
                    p.setVolume(start * k, start * k);
                } catch (IllegalStateException ignored) {
                }
                if (k > 0) handler.postDelayed(this, 50);
                else {
                    releasePlayer(p);
                    fading = null;
                }
            }
        });
    }

    private static void releasePlayer(MediaPlayer p) {
        try {
            p.stop();
        } catch (IllegalStateException ignored) {
        }
        p.release();
    }

    /** Efeito de ambiente na música: "cave" (eco), "hall" (salão), "muffled" (abafado), "" = nenhum. */
    public void setEffect(String e) {
        if (e == null) e = "";
        if (e.equals(effect)) return;
        effect = e;
        attachEffect();
    }

    private void attachEffect() {
        if (fx != null) {
            try {
                fx.release();
            } catch (Exception ignored) {
            }
            fx = null;
        }
        if (music == null || effect.isEmpty()) return;
        try {
            int session = music.getAudioSessionId();
            if (effect.equals("muffled")) {
                // Abafado: corta os agudos (equalizador com as faixas altas no mínimo).
                android.media.audiofx.Equalizer eq = new android.media.audiofx.Equalizer(0, session);
                short[] range = eq.getBandLevelRange();
                for (short b = 0; b < eq.getNumberOfBands(); b++) {
                    int center = eq.getCenterFreq(b) / 1000;   // Hz
                    eq.setBandLevel(b, center > 900 ? range[0] : center > 400 ? (short) (range[0] / 2) : 0);
                }
                eq.setEnabled(true);
                fx = eq;
            } else {
                android.media.audiofx.PresetReverb rv = new android.media.audiofx.PresetReverb(0, session);
                rv.setPreset(effect.equals("hall") ? android.media.audiofx.PresetReverb.PRESET_LARGEHALL
                        : android.media.audiofx.PresetReverb.PRESET_LARGEROOM);
                rv.setEnabled(true);
                fx = rv;
            }
        } catch (Exception ex) {
            Log.w("MotorGrafico", "Efeito de som indisponível neste aparelho: " + effect, ex);
            fx = null;
        }
    }

    public void stopMusic() {
        if (fx != null) {
            try {
                fx.release();
            } catch (Exception ignored) {
            }
            fx = null;
        }
        if (music != null) {
            releasePlayer(music);
            music = null;
        }
        if (fading != null) {
            releasePlayer(fading);
            fading = null;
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
