// Grava as músicas do Illusia (geradas por código com Web Audio) num OfflineAudioContext, usando o próprio
// tocador do jogo. Cada faixa toca 2 voltas do loop de 8 compassos; guardamos a 2ª (sem a entrada em fade e já
// com o eco da volta anterior), que emenda sem corte quando repetida.
import { Music } from '@il/engine/music';
import { TRACKS } from '@il/data/music';

const RATE = 22050;

function toWavBase64(samples: Float32Array): string {
  // normaliza o pico em -1 dB
  let peak = 0;
  for (let i = 0; i < samples.length; i++) peak = Math.max(peak, Math.abs(samples[i]));
  const k = peak > 0 ? 0.89 / peak : 1;
  const n = samples.length, buf = new ArrayBuffer(44 + n * 2), v = new DataView(buf);
  const w = (o: number, s: string) => { for (let i = 0; i < s.length; i++) v.setUint8(o + i, s.charCodeAt(i)); };
  w(0, 'RIFF'); v.setUint32(4, 36 + n * 2, true); w(8, 'WAVE'); w(12, 'fmt '); v.setUint32(16, 16, true);
  v.setUint16(20, 1, true); v.setUint16(22, 1, true); v.setUint32(24, RATE, true); v.setUint32(28, RATE * 2, true);
  v.setUint16(32, 2, true); v.setUint16(34, 16, true); w(36, 'data'); v.setUint32(40, n * 2, true);
  for (let i = 0; i < n; i++) v.setInt16(44 + i * 2, Math.max(-32767, Math.min(32767, Math.round(samples[i] * k * 32767))), true);
  const bytes = new Uint8Array(buf);
  let bin = '';
  for (let i = 0; i < bytes.length; i += 0x8000) bin += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(bin);
}

async function render(id: string): Promise<string> {
  const def = (TRACKS as Record<string, { bpm: number }>)[id];
  const loop = (8 * 16 * 60) / def.bpm / 4;   // 8 compassos de 16 passos
  const total = loop * 2 + 2;
  const off = new OfflineAudioContext(1, Math.ceil(total * RATE), RATE);
  let now = 0;
  const ctx = new Proxy(off, {
    get(t, p) {
      if (p === 'currentTime') return now;
      const v = (t as unknown as Record<string | symbol, unknown>)[p];
      return typeof v === 'function' ? (v as (...a: unknown[]) => unknown).bind(t) : v;
    },
  }) as unknown as AudioContext;
  const music = new Music({ onUnlock: (cb: (c: AudioContext) => void) => cb(ctx) } as never);
  music.play(def as never);
  // Agenda as notas avançando o relógio aos poucos (o tocador ignora atrasos grandes, como numa aba parada).
  const player = (music as unknown as { current: { schedule(): void } }).current;
  for (now = 0; now < total - 0.3; now += 0.1) player.schedule();
  music.dispose();
  const buf = await off.startRendering();
  const data = buf.getChannelData(0);
  const a = Math.round((loop + 0.1) * RATE), b = Math.round((loop * 2 + 0.1) * RATE);
  return toWavBase64(data.slice(a, b));
}

(async () => {
  const out: Record<string, string> = {};
  for (const id of Object.keys(TRACKS)) out['music_' + id] = await render(id);
  (window as unknown as { __out: Record<string, string>; __done: boolean }).__out = out;
  (window as unknown as { __done: boolean }).__done = true;
})();
