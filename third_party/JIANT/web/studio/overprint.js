// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Juan Ignacio Antonucci (Juan Jiant)
// JIANT EYES, OVERPRINT: motion graphics as print, in the dark. Flat fields of colour that add where they cross (on black
// they lighten, as light does), frames out of register, crossing bars, stacked wave lines, a thick worm in a gradient,
// a stack of discs, a halftone. Drawn at full size (no dither), a soft grain over all. Each scene listens: the six
// tracks' levels move and size the shapes, the hits (1 kick, 2 snare, 4 any) snap them.

export const OVERPRINT = ["oballs", "oframes", "obars", "owaves", "oworm", "odiscs", "odots"];
const C = ["#ffd21a", "#ff3d2e", "#ff8fd8", "#17b26a", "#5cc8ff", "#b9a2ff"];   // the six tracks (JIANT EAR)
const COBALT = "#1f3cff", CREAM = "#f2ecdc", BG = "#08080a";
const ease = (a, b, k) => a + (b - a) * k;

let grainTile = null;
export function grain(g, W, H, t) {
  if (!grainTile) {
    grainTile = document.createElement("canvas"); grainTile.width = grainTile.height = 128;
    const x = grainTile.getContext("2d"), im = x.createImageData(128, 128);
    for (let i = 0; i < im.data.length; i += 4) { const v = Math.random() * 255; im.data[i] = im.data[i + 1] = im.data[i + 2] = v; im.data[i + 3] = 255; }
    x.putImageData(im, 0, 0);
  }
  const p = g.createPattern(grainTile, "repeat"), o = ((t * 37) | 0) % 128;
  g.save(); g.globalCompositeOperation = "overlay"; g.globalAlpha = 0.12; g.translate(-o, -((o * 7) % 128)); g.fillStyle = p; g.fillRect(0, 0, W + 128, H + 128); g.restore();
}

function state(e) {
  if (e.op) return e.op;
  const r = e.r;
  return (e.op = {
    hits: 0, kick: 0, snare: 0, any: 0, t: 0,
    balls: C.map((c, i) => ({ c, ph: r() * 6.28, fx: 0.11 + r() * 0.12, fy: 0.09 + r() * 0.13 })),
    frames: [], bars: [0.3, 0.6, 0.45, 0.7].map((v) => ({ v, to: v })),
    hist: Array.from({ length: 6 }, () => new Float32Array(96)), hi: 0, hacc: 0,
    discs: Array.from({ length: 14 }, (_, k) => ({ y: 0, v: 0, c: C[k % 6] })), spin: 0,
    blobs: [0, 1, 2].map(() => ({ x: r(), y: r(), vx: (r() - 0.5) * 0.08, vy: (r() - 0.5) * 0.08 })),
  });
}

export function drawOverprint(e, dt) {
  const s = state(e), g = e.og, W = e.W, H = e.H, S = Math.min(W, H), lv = e.lv, h = e.ohits | 0; e.ohits = 0;
  s.t += dt;
  if (h & 1) s.kick = 1; if (h & 2) s.snare = 1; if (h) s.any = 1;
  const mood = (lv[0] + lv[1] + lv[2] + lv[3] + lv[4] + lv[5]) / 6;
  g.save(); g.globalCompositeOperation = "source-over"; g.globalAlpha = 1; const LIGHT = !!e.light, ADD = LIGHT ? "multiply" : "lighter";
  g.fillStyle = LIGHT ? CREAM : BG; g.fillRect(0, 0, W, H);
  g.globalCompositeOperation = ADD;
  const sc = e.scene, t = s.t, CY = H * (e.ocy ?? 0.5);

  if (sc === "oballs") {                                      // six balls on their own paths; overlaps add up
    s.balls.forEach((b, i) => {
      const x = W / 2 + Math.sin(t * b.fx * 6.28 + b.ph) * W * 0.3, y = CY + Math.cos(t * b.fy * 6.28 + b.ph * 1.3) * H * 0.28;
      const r = S * (0.1 + lv[i] * 0.16 + s.kick * 0.04);
      g.globalAlpha = 0.82; g.fillStyle = b.c; g.beginPath(); g.arc(x, y, r, 0, 6.283); g.fill();
    });
    g.globalAlpha = 1; g.globalCompositeOperation = LIGHT ? "multiply" : "source-over";   // the pink hopping ball, a full stop
    const k = (t * 1.3) % 1, bx = W * (0.15 + ((t * 0.13) % 0.7)), by = H * 0.86 - Math.sin(k * Math.PI) * H * (0.18 + s.kick * 0.2);
    g.fillStyle = "#ff8fd8"; g.beginPath(); g.arc(bx, by, S * 0.025, 0, 6.283); g.fill();
  } else if (sc === "oframes") {                              // squares out of register, born on each hit, growing outward
    if ((h & 3) || !s.frames.length) s.frames.push({ r: 0.04, c: s.frames.length % 6 });
    for (const f of s.frames) f.r += dt * (0.12 + mood * 0.4);
    s.frames = s.frames.filter((f) => f.r < 0.9).slice(-8);
    const ink = [COBALT, "#ff3d2e", "#17b26a", "#ffd21a"];
    for (const f of s.frames) {
      const side = f.r * S * 1.6, lw = Math.max(3, S * 0.045 * (1 - f.r * 0.6));
      ink.forEach((col, j) => {
        const ox = Math.sin(t * 0.9 + j * 1.7) * S * (0.012 + lv[j] * 0.04), oy = Math.cos(t * 0.7 + j * 2.1) * S * (0.012 + lv[j + 1] * 0.04);
        g.globalAlpha = 0.78 * (1 - f.r); g.strokeStyle = col; g.lineWidth = lw; g.strokeRect(W / 2 - side / 2 + ox, CY - side / 2 + oy, side, side);
      });
    }
  } else if (sc === "obars") {                                // crossing bars, snapping to new places on the hits
    if (h & 1) s.bars[0].to = 0.2 + e.r() * 0.6; if (h & 2) s.bars[1].to = 0.2 + e.r() * 0.6; if (h & 4) { s.bars[2].to = 0.2 + e.r() * 0.6; s.bars[3].to = 0.2 + e.r() * 0.6; }
    for (const b of s.bars) b.v = ease(b.v, b.to, Math.min(1, dt * 7));
    g.globalAlpha = 0.9;
    const bw = S * (0.16 + lv[0] * 0.08), bh = S * (0.14 + lv[1] * 0.08);
    g.fillStyle = COBALT; g.fillRect(W * s.bars[0].v - bw / 2, -10, bw, H + 20);
    g.fillStyle = "#ff3d2e"; g.fillRect(-10, H * s.bars[1].v - bh / 2, W + 20, bh);
    g.fillStyle = "#17b26a"; g.beginPath(); const wx = W * s.bars[2].v, wy = H * s.bars[3].v, wl = S * (0.35 + lv[3] * 0.3);
    g.moveTo(wx - wl * 0.6, wy - wl * 0.55); g.lineTo(wx + wl * 0.6, wy); g.lineTo(wx - wl * 0.6, wy + wl * 0.55); g.fill();
    g.fillStyle = "#ff8fd8"; g.save(); g.translate(W * (1 - s.bars[0].v), H * (1 - s.bars[1].v)); g.rotate(Math.PI / 4 + t * 0.05);
    g.fillRect(-S * 0.06, -S * 0.5, S * 0.12 * (0.6 + lv[2]), S); g.restore();
  } else if (sc === "owaves") {                               // stacked lines with hills: the levels' recent past
    s.hacc += dt; while (s.hacc > 1 / 30) { s.hacc -= 1 / 30; s.hi = (s.hi + 1) % 96; for (let i = 0; i < 6; i++) s.hist[i][s.hi] = lv[i]; }
    const N = 18, top = H * 0.16, step = (H * 0.7) / N;
    g.globalCompositeOperation = LIGHT ? "multiply" : "source-over"; g.lineWidth = Math.max(2, S * 0.008); g.lineJoin = "round";
    for (let k = 0; k < N; k++) {
      const tr = k % 6, hs = s.hist[tr], y0 = top + k * step, lit = s.any > 0.3 && k === ((t * 5) | 0) % N;
      g.strokeStyle = lit ? "#ffd21a" : COBALT; g.beginPath();
      for (let x = 0; x <= 96; x++) {
        const v = hs[(s.hi - 96 + x + 1 + 96 * 2) % 96], sm = v * v, yy = y0 - sm * step * 3.2;
        const px = (x / 96) * W; x ? g.lineTo(px, yy) : g.moveTo(px, yy);
      }
      g.stroke();
    }
  } else if (sc === "oworm") {                                // a thick worm, three arms, a gradient along it
    g.globalCompositeOperation = LIGHT ? "multiply" : "source-over"; s.spin += dt * (0.25 + mood * 0.8 + s.kick * 0.6);
    const arms = 3, cx = W / 2, cy = CY;
    for (let a = 0; a < arms; a++) {
      const base = s.spin + (a / arms) * 6.283, n = 70;
      for (let i = n; i >= 0; i--) {
        const u = i / n, r = S * (0.04 + u * 0.36), ang = base + u * 2.4 + Math.sin(t * 1.3 + u * 4 + a) * 0.25;
        const x = cx + Math.cos(ang) * r, y = cy + Math.sin(ang) * r, rad = S * (0.05 + lv[a * 2] * 0.03) * (1 - u * 0.15);
        const col = u < 0.5 ? mix("#5cc8ff", "#ff7a3a", u * 2) : mix("#ff7a3a", "#ff8fd8", (u - 0.5) * 2);
        g.fillStyle = col; g.beginPath(); g.arc(x, y, rad, 0, 6.283); g.fill();
      }
    }
  } else if (sc === "odiscs") {                               // a stack of discs; each hit runs up it as a wave
    if (h) s.discs[0].v -= S * (0.04 + mood * 0.05);
    for (let k = 0; k < s.discs.length; k++) {
      const d = s.discs[k];
      d.v += -d.y * 60 * dt - d.v * 6 * dt; d.y += d.v * dt * 10;
      if (k + 1 < s.discs.length) s.discs[k + 1].v += (d.y - s.discs[k + 1].y) * 8 * dt;
    }
    g.globalCompositeOperation = LIGHT ? "multiply" : "source-over";
    const n = s.discs.length, rw = S * 0.26, rh = rw * 0.32, gap = (H * 0.62) / n, cx = W / 2;
    for (let k = 0; k < n; k++) {
      const d = s.discs[k], y = H * 0.82 - k * gap + d.y, sw = Math.sin(t * 0.8 + k * 0.4) * S * 0.03 * (1 + lv[k % 6]);
      g.fillStyle = d.c; g.beginPath(); g.ellipse(cx + sw, y, rw * (1 + lv[k % 6] * 0.25), rh, 0, 0, 6.283); g.fill();
      
    }
  } else {                                                    // odots: a halftone; the dots' size from moving blobs
    g.globalCompositeOperation = LIGHT ? "multiply" : "source-over";
    for (const b of s.blobs) { b.x += b.vx * dt * (1 + mood * 3); b.y += b.vy * dt * (1 + mood * 3); if (b.x < 0 || b.x > 1) b.vx *= -1; if (b.y < 0 || b.y > 1) b.vy *= -1; }
    const cell = Math.max(10, S / 26), cols = Math.ceil(W / cell) + 1, rows = Math.ceil(H / cell) + 1;
    g.fillStyle = LIGHT ? "#111111" : "#d8ff3a";
    for (let j = 0; j < rows; j++) for (let i = 0; i < cols; i++) {
      const x = i * cell + (j % 2) * cell * 0.5, y = j * cell; let f = 0;
      s.blobs.forEach((b, k) => { const dx = x / W - b.x, dy = y / H - b.y; f += (0.03 + lv[k * 2] * 0.05 + s.kick * 0.02) / (dx * dx + dy * dy + 0.004); });
      const r = Math.min(cell * 0.62, Math.max(0, (f - 0.6) * cell * 0.08));
      if (r > 0.6) { g.beginPath(); g.arc(x, y, r, 0, 6.283); g.fill(); }
    }
  }
  g.globalCompositeOperation = "source-over"; g.globalAlpha = 1;
  g.restore();
  s.kick *= Math.pow(0.02, dt); s.snare *= Math.pow(0.02, dt); s.any *= Math.pow(0.05, dt);
}

function mix(a, b, k) {
  const p = (h) => [parseInt(h.slice(1, 3), 16), parseInt(h.slice(3, 5), 16), parseInt(h.slice(5, 7), 16)];
  const A = p(a), B = p(b); return `rgb(${(A[0] + (B[0] - A[0]) * k) | 0},${(A[1] + (B[1] - A[1]) * k) | 0},${(A[2] + (B[2] - A[2]) * k) | 0})`;
}
