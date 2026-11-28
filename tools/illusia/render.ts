// Desenha, num canvas do navegador, as construções e o portal do Illusia com o próprio código de desenho do jogo
// (são vetoriais, não estão no atlas). O conversor roda isto no Chromium e grava PNGs.
import { house, forge, tower, gate } from '@il/game/art/structures';
import { glow } from '@il/game/art/scene3d';
import { VIEW_W } from '@il/engine/view';

const OUTLINE = '#1d1a24';

function canvas(w: number, h: number): [HTMLCanvasElement, CanvasRenderingContext2D] {
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  return [c, c.getContext('2d')!];
}

/** Construção com a base em (centro da tela): as funções desenham em perspectiva a partir do meio da tela. */
function landmark(kind: string, variant: number, w: number): string {
  const H = 220, pad = 40;
  const [c, g] = canvas(w + pad * 2, H);
  const x0 = VIEW_W / 2 - w / 2;
  g.translate(pad - x0, 0);
  const yb = H - 6;
  if (kind === 'house') house(g, x0, yb, variant, 0);
  else if (kind === 'clinic') house(g, x0, yb, 1, 0, true);
  else if (kind === 'forge') forge(g, x0, yb, 0);
  else if (kind === 'tower') tower(g, x0, yb, 0);
  else if (kind === 'gate') gate(g, x0, yb, 0);
  return c.toDataURL('image/png');
}

/** Quadros do portal (mesmo desenho de World.drawPortal), lado a lado. */
function portal(frames: number): string {
  const fw = 64, fh = 80;
  const [c, g] = canvas(fw * frames, fh);
  for (let f = 0; f < frames; f++) {
    const time = (f / frames) * (Math.PI * 2 / 1.5);
    const x = f * fw + fw / 2, y = fh - 8, col = '#8fd8ff';
    g.fillStyle = 'rgba(0,0,0,0.25)';
    g.beginPath(); g.ellipse(x, y, 20, 6, 0, 0, Math.PI * 2); g.fill();
    g.fillStyle = '#8a8478'; g.strokeStyle = OUTLINE; g.lineWidth = 1.2;
    g.beginPath(); g.ellipse(x, y - 1, 17, 5, 0, 0, Math.PI * 2); g.fill(); g.stroke();
    glow(g, x, y - 26, 30, col, 0.35 + Math.sin(time * 3) * 0.08);
    for (let k = 0; k < 3; k++) {
      const ph = time * (1.5 + k * 0.5) + k * 2;
      g.globalAlpha = 0.85 - k * 0.2;
      g.strokeStyle = k === 0 ? '#ffffff' : col;
      g.lineWidth = 2.5 - k * 0.6;
      g.beginPath(); g.ellipse(x, y - 26, 12 + k * 3 + Math.sin(ph) * 1.5, 24 - k * 2, 0, ph, ph + Math.PI * 1.4); g.stroke();
    }
    g.globalAlpha = 0.55; g.fillStyle = col;
    g.beginPath(); g.ellipse(x, y - 26, 10, 21, 0, 0, Math.PI * 2); g.fill();
    g.globalAlpha = 1; g.fillStyle = '#ffffff';
    for (let k = 0; k < 4; k++) {
      const ph = (time * 0.8 + k / 4) % 1;
      g.globalAlpha = 1 - ph;
      g.fillRect(x + Math.sin(k * 2 + time) * 8, y - 6 - ph * 44, 1.6, 1.6);
    }
    g.globalAlpha = 1;
  }
  return c.toDataURL('image/png');
}

const LANDMARK_W: Record<string, number> = { house: 100, clinic: 92, forge: 112, tower: 50, gate: 96 };
(window as unknown as { __out: Record<string, string> }).__out = {
  house0: landmark('house', 0, LANDMARK_W.house),
  house1: landmark('house', 1, LANDMARK_W.house),
  house2: landmark('house', 2, LANDMARK_W.house),
  clinic: landmark('clinic', 0, LANDMARK_W.clinic),
  forge: landmark('forge', 0, LANDMARK_W.forge),
  tower: landmark('tower', 0, LANDMARK_W.tower),
  gate: landmark('gate', 0, LANDMARK_W.gate),
  portal: portal(8),
};
